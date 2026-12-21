static void *emit_worker(void *argument) {
    EmitBatch *batch = argument;
    sal_rt_attach_immortal(batch->snapshot);
    // Resolving and distributing modules transfers live graphs to the owner.
    // Only scalar checks and routines copied into EmitText can rewind here.
    int isolated = !batch->program.distribute && (batch->code.lookup || batch->phase == EMIT_CHECK);
    if (isolated) sal_rt_worker_arena_begin();
    int success = 1;
    while (success && !sal_rt_has_arith_error()) {
        size_t index = atomic_fetch_add_explicit(&batch->next, 1, memory_order_relaxed);
        if (index >= batch->count) break;
        success = emit_one(batch, &batch->items[index]);
        if (isolated) sal_rt_worker_arena_reset();
    }
    success = success && !sal_rt_has_arith_error();
#ifndef SAL_RT_CHECKED_SLOTS
    if (batch->program.distribute && success) {
        SalTransfer *transfer = sal_rt_detach_arenas();
        if (transfer) return transfer;
        success = 0;
    }
#endif
    sal_rt_reset_runtime();
    return success ? NULL : argument;
}

static int emit_workers(EmitBatch *batch, size_t jobs) {
    if (jobs > batch->count) jobs = batch->count;
    pthread_t *threads = calloc(jobs, sizeof(*threads));
    if (!threads) return 0;
    atomic_init(&batch->next, 0);
    batch->snapshot = sal_rt_freeze_immortal();
    size_t started = 0;
    while (batch->snapshot && started < jobs &&
           !start_worker(&threads[started], emit_worker, batch)) ++started;
    int success = started != 0;
    for (size_t index = 0; index < started; ++index) {
        void *result = NULL;
        if (pthread_join(threads[index], &result)) abort();
        if (result == batch) success = 0;
#ifndef SAL_RT_CHECKED_SLOTS
        else if (result) sal_rt_adopt_arenas(result);
#endif
    }
#ifndef SAL_RT_CHECKED_SLOTS
    if (batch->program.distribute) sal_rt_pin_immortal();
    else
#endif
        sal_rt_thaw_immortal();
    free(threads);
    return success;
}

static int module_pass(CheckBatch *paths, EmitBatch *batch) {
    int64_t cursor = sal_rt_own_clone(batch->program.modules);
    for (size_t index = 0; index < batch->count; ++index)
        batch->items[index].handle = CHECK_ENTRY(nativeEmitNextModule)(&cursor);
    nativeTextDrop(cursor);
    if (sal_rt_has_arith_error() || !emit_workers(batch, paths->workers)) return 0;
    if (batch->phase == EMIT_CHECK) return 1;
    for (size_t index = batch->count; index > 0; --index)
        CHECK_ENTRY(nativeCollectModule)(&batch->program, batch->items[index - 1].fragment,
                                           index == batch->count);
    return CHECK_ENTRY(nativeIndexModules)(&batch->program, batch->phase == EMIT_RESOLVE);
}
