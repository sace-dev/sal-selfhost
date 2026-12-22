// One set of threads serves every phase of a command. The coordinator only
// touches the runtime between phases, while all workers wait for a round.
struct CheckPool {
    pthread_mutex_t lock;
    pthread_cond_t wake, idle;
    size_t started, active, slots;
    uint64_t round;
    _Bool closing;
    void **results;
    pthread_t threads[];
};

static int run_tasks(CheckBatch *batch) {
    int64_t layout = 0;
    while (!sal_rt_has_arith_error()) {
        size_t index = atomic_fetch_add_explicit(&batch->next, 1, memory_order_relaxed);
        if (index >= batch->phase.count) break;
        batch->phase.run(batch, index, &layout);
        if (!batch->phase.adopt) sal_rt_worker_arena_reset();
    }
    nativeTextDrop(layout);
    return !sal_rt_has_arith_error();
}

// Returns a transfer, the batch itself on failure, or nothing to adopt.
static void *work_phase(CheckBatch *batch) {
    if (batch->snapshot) sal_rt_attach_immortal(batch->snapshot);
    if (!batch->phase.adopt) sal_rt_worker_arena_begin();
    void *result = run_tasks(batch) ? NULL : batch;
#ifndef SAL_RT_CHECKED_SLOTS
    if (batch->phase.adopt && !result) {
        SalTransfer *transfer = sal_rt_detach_arenas();
        return transfer ? (void *)transfer : batch;
    }
#endif
    sal_rt_reset_runtime();
    return result;
}

static void *pool_worker(void *argument) {
    CheckBatch *batch = argument;
    CheckPool *pool = batch->pool;
    uint64_t seen = 0;
    pthread_mutex_lock(&pool->lock);
    size_t slot = pool->slots++;
    for (;;) {
        while (pool->round == seen && !pool->closing) pthread_cond_wait(&pool->wake, &pool->lock);
        if (pool->round == seen) break;
        seen = pool->round;
        pthread_mutex_unlock(&pool->lock);
        void *result = work_phase(batch);
        pthread_mutex_lock(&pool->lock);
        pool->results[slot] = result;
        if (!--pool->active) pthread_cond_signal(&pool->idle);
    }
    pthread_mutex_unlock(&pool->lock);
    return NULL;
}

static CheckPool *open_pool(size_t workers) {
    CheckPool *pool = calloc(1, sizeof(*pool) + workers * sizeof(pthread_t));
    if (!pool) return NULL;
    pool->results = calloc(workers, sizeof(*pool->results));
    if (pool->results && !pthread_mutex_init(&pool->lock, NULL)) {
        if (!pthread_cond_init(&pool->wake, NULL)) {
            if (!pthread_cond_init(&pool->idle, NULL)) return pool;
            pthread_cond_destroy(&pool->wake);
        }
        pthread_mutex_destroy(&pool->lock);
    }
    free(pool->results);
    free(pool);
    return NULL;
}

static void close_pool(CheckBatch *batch) {
    CheckPool *pool = batch->pool;
    if (!pool) return;
    pthread_mutex_lock(&pool->lock);
    pool->closing = 1;
    pthread_cond_broadcast(&pool->wake);
    pthread_mutex_unlock(&pool->lock);
    for (size_t index = 0; index < pool->started; ++index)
        if (pthread_join(pool->threads[index], NULL)) abort();
    pthread_cond_destroy(&pool->idle);
    pthread_cond_destroy(&pool->wake);
    pthread_mutex_destroy(&pool->lock);
    free(pool->results);
    free(pool);
    batch->pool = NULL;
}

// Waiting workers begin at once. The first round also starts the threads.
static int run_round(CheckBatch *batch) {
    CheckPool *pool = batch->pool;
    pthread_mutex_lock(&pool->lock);
    pool->active = pool->started;
    ++pool->round;
    pthread_cond_broadcast(&pool->wake);
    for (_Bool more = 1; more && pool->started < batch->workers;) {
        ++pool->active;
        pthread_mutex_unlock(&pool->lock);
        more = !start_worker(&pool->threads[pool->started], pool_worker, batch);
        pthread_mutex_lock(&pool->lock);
        if (more) ++pool->started;
        else --pool->active;
    }
    while (pool->active) pthread_cond_wait(&pool->idle, &pool->lock);
    pthread_mutex_unlock(&pool->lock);
    return pool->started != 0;
}
