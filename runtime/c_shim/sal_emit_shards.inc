// One frozen plan, one private prefix per active worker. Only the
// combined stream waits for preceding shard numbers. Directory writes never do.
#include "sal_emit_render.inc"

typedef struct {
    const SalSnapshot *snapshot;
    EmitBatch *batch;
    int64_t plans, count;
    const char *directory;
    FILE *stream;
    atomic_size_t next;
    pthread_mutex_t lock;
    pthread_cond_t ready;
    int64_t turn;
} ShardPool;

static int write_shard(ShardPool *pool, int64_t index) {
    Shard shard = {index, !pool->directory && pool->count > 1, 0};
    shard.output = sal_rt_bytes_new();
    int64_t parts = CHECK_ENTRY(nativeEmitShard)(pool->batch->program.lookup, pool->plans, &shard);
    int success = parts && sal_rt_bytes_len(shard.output) > 0 && !sal_rt_has_arith_error();
    if (pool->directory) {
        success = success && publish_shard(pool->directory, pool->batch, &shard, parts);
    } else {
        pthread_mutex_lock(&pool->lock);
        while (success && pool->turn >= 0 && index != pool->turn)
            pthread_cond_wait(&pool->ready, &pool->lock);
        success = success && pool->turn >= 0 &&
                  stream_shard(pool->stream, pool->batch, &shard, parts);
        pool->turn = success ? index + 1 : -1;
        pthread_cond_broadcast(&pool->ready);
        pthread_mutex_unlock(&pool->lock);
    }
    return success;
}

static void *shard_worker(void *argument) {
    ShardPool *pool = argument;
    for (;;) {
        size_t index = atomic_fetch_add_explicit(&pool->next, 1, memory_order_relaxed);
        if (index >= (size_t)pool->count) return NULL;
        sal_rt_attach_immortal(pool->snapshot);
        int success = write_shard(pool, (int64_t)index);
        // Reset also returns large backing slabs, including the prefix.
        sal_rt_reset_runtime();
        if (!success) {
            atomic_store_explicit(&pool->next, pool->count, memory_order_relaxed);
            return argument;
        }
    }
}

static int run_shards(ShardPool *pool, size_t jobs) {
    if (pool->count == 1) return write_shard(pool, 0);
    if (jobs > (size_t)pool->count) jobs = pool->count;
    pthread_t *threads = calloc(jobs, sizeof(*threads));
    if (!threads) return 0;
    pool->snapshot = sal_rt_freeze_immortal();
    size_t started = 0;
    while (pool->snapshot && started < jobs &&
           !start_worker(&threads[started], shard_worker, pool)) ++started;
    int success = started != 0;
    for (size_t index = 0; index < started; ++index) {
        void *result = NULL;
        if (pthread_join(threads[index], &result)) abort();
        if (result) success = 0;
    }
    free(threads);
#ifndef SAL_RT_CHECKED_SLOTS
    sal_rt_pin_immortal(); // Owner resets immediately after this final pass.
#else
    sal_rt_thaw_immortal();
#endif
    return success;
}

static int output_shards(EmitRequest *request, EmitBatch *batch, int64_t plans) {
    ShardPool pool = {.batch = batch, .plans = plans, .count = request->shards,
                      .directory = request->directory, .lock = PTHREAD_MUTEX_INITIALIZER,
                      .ready = PTHREAD_COND_INITIALIZER};
    atomic_init(&pool.next, 0);
    if (!pool.directory) {
        pool.stream = stdout;
        if (request->length) {
            char *path = strndup(request->path, request->length);
            pool.stream = path && strlen(path) == (size_t)request->length ? fopen(path, "wb") : NULL;
            free(path);
        }
    }
    int success = request->only >= 0 ? write_shard(&pool, request->only)
                                     : (pool.directory || pool.stream) && run_shards(&pool, request->jobs);
    if (pool.stream && (pool.stream == stdout ? fflush(stdout) : fclose(pool.stream))) success = 0;
    pthread_cond_destroy(&pool.ready);
    pthread_mutex_destroy(&pool.lock);
    return success;
}
