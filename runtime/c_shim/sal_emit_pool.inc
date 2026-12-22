static int save_file(EmitBatch *batch, EmitFile *file, EmitResult result) {
    file->count = sal_rt_list_len(result.routines);
    file->items = calloc(file->count, sizeof(*file->items));
    if (file->count && !file->items) return 0;
    for (size_t index = 0; index < file->count; ++index) {
        Routine routine;
        if (!read_record(result.routines, index, &routine, sizeof(routine)) ||
            !save_routine(batch, &file->items[index], routine)) return 0;
    }
    size_t calls = sal_rt_list_len(result.requests);
    file->needs = calls + sal_rt_list_len(result.layouts);
    file->requests = calloc(file->needs, sizeof(*file->requests));
    if (file->needs && !file->requests) return 0;
    for (size_t index = 0; index < file->needs; ++index) {
        EmitNeed *need = &file->requests[index];
        if (index < calls) {
            InstanceRequest request;
            if (!read_record(result.requests, index, &request, sizeof(request))) return 0;
            need->file = request.file;
            if (!copy_text(&need->name, request.name) || !copy_text(&need->target, request.target) ||
                !copy_text(&need->arguments, request.arguments)) return 0;
        } else {
            need->file = -1;
            if (!copy_text(&need->arguments, sal_rt_list_get(result.layouts, index - calls))) return 0;
        }
    }
    return copy_text(&file->wrapper, result.wrapper);
}

static int emit_file(EmitBatch *batch, CheckFile *path) {
    size_t index = path->identifier;
    EmitFile *file = calloc(1, sizeof(*file));
    if (!file) return 0;
    file->previous = batch->files[index];
    batch->files[index] = file;
    EmitProgram local = batch->program;
    EmitTask task = {read_snapshot(path), path->identifier, batch->requests[index]};
    if (!task.source) return 0;
    EmitResult result = {0};
    int success = CHECK_ENTRY(nativeEmitFile)(&local, &task, &result) &&
                  !sal_rt_has_arith_error() && save_file(batch, file, result);
    if (result.whole)
        atomic_store_explicit(&batch->whole, 1, memory_order_relaxed);
    nativeTextDrop(task.source);
    nativeTextDrop(result.routines);
    nativeTextDrop(result.requests);
    nativeTextDrop(result.layouts);
    nativeTextDrop(result.wrapper);
    nativeTextDrop(local.lookup);
    return success;
}

// A thread keeps the heap of the largest file it has traversed. The budget
// counts those peaks in source bytes. Threads take the largest files up to
// the first limit, then the smallest ones from the other end up to the second.
enum { LARGE_BUDGET = 416 * 1024, TOTAL_BUDGET = 512 * 1024 };
typedef struct {
    EmitBatch *batch;
    pthread_mutex_t lock;
    size_t first, last, reserved;
} EmitPool;

static _Bool reserve_file(EmitPool *pool, size_t position, size_t limit, size_t *held) {
    // Count a minimum per active slab set even for tiny input files.
    size_t cost = (size_t)pool->batch->paths->dispatch[position]->bytes + 4096;
    if (cost <= *held) return 1;
    if (pool->reserved && pool->reserved - *held + cost > limit) return 0;
    pool->reserved += cost - *held;
    *held = cost;
    return 1;
}

// The largest file always runs, and its thread has room for all others. None
// is left behind when the remaining threads find nothing that fits.
static CheckFile *take_file(EmitPool *pool, size_t *held) {
    size_t position = pool->batch->count;
    pthread_mutex_lock(&pool->lock);
    if (pool->first < pool->last) {
        if (reserve_file(pool, pool->first, LARGE_BUDGET, held)) position = pool->first++;
        else if (reserve_file(pool, pool->last - 1, TOTAL_BUDGET, held)) position = --pool->last;
    }
    pthread_mutex_unlock(&pool->lock);
    return position < pool->batch->count ? pool->batch->paths->dispatch[position] : NULL;
}

static void *emit_worker(void *argument) {
    EmitPool *pool = argument;
    CheckFile *file;
    size_t held = 0;
    int success = 1;
    while (success && (file = take_file(pool, &held))) {
        sal_rt_attach_immortal(pool->batch->snapshot);
        sal_rt_worker_arena_begin();
        success = emit_file(pool->batch, file) && !sal_rt_has_arith_error();
        sal_rt_worker_arena_reset();
        sal_rt_reset_runtime();
    }
    return success ? NULL : argument;
}

static int emit_workers(EmitBatch *batch) {
    size_t jobs = batch->paths->workers < batch->count ? batch->paths->workers : batch->count;
    pthread_t *threads = calloc(jobs, sizeof(*threads));
    if (!threads) return 0;
    EmitPool pool = {batch, PTHREAD_MUTEX_INITIALIZER, 0, batch->count, 0};
    batch->snapshot = sal_rt_freeze_immortal();
    size_t started = 0;
    while (batch->snapshot && started < jobs &&
           !start_worker(&threads[started], emit_worker, &pool)) ++started;
    int success = started != 0;
    for (size_t index = 0; index < started; ++index) {
        void *result = NULL;
        if (pthread_join(threads[index], &result)) abort();
        if (result) success = 0;
    }
    pthread_mutex_destroy(&pool.lock);
    sal_rt_thaw_immortal();
    free(threads);
    return success;
}
