// Run on an isolated coordinator. Pinning its inputs never reaches the CLI.
static int run_phase(CheckBatch *batch, CheckPhase phase) {
    batch->phase = phase;
    atomic_store_explicit(&batch->next, 0, memory_order_relaxed);
#ifdef SAL_RT_CHECKED_SLOTS
    // Page/index pairs cannot migrate across arenas. Build shared trees
    // locally, then publish them just like direct handles.
    if (phase.adopt) return run_tasks(batch);
#else
    if (phase.adopt && batch->workers == 1) return run_tasks(batch);
#endif
    if (!batch->pool && !(batch->pool = open_pool(batch->workers))) return 0;
    if (phase.frozen && !(batch->snapshot = sal_rt_freeze_immortal())) return 0;
    int success = run_round(batch);
    batch->snapshot = NULL;
#ifdef SAL_RT_CHECKED_SLOTS
    sal_rt_thaw_immortal();
#else
    // Adopted trees may borrow the frozen inputs, so those stay pinned
    // until the coordinator resets.
    if (phase.frozen) sal_rt_pin_immortal();
#endif
    for (size_t index = 0; index < batch->pool->started; ++index) {
        void *result = batch->pool->results[index];
        batch->pool->results[index] = NULL;
        if (result == batch) success = 0;
#ifndef SAL_RT_CHECKED_SLOTS
        else if (result) sal_rt_adopt_arenas(result);
#endif
    }
    return success;
}

static void header_task(CheckBatch *batch, size_t index, int64_t *layout) {
    if (!*layout)
        *layout = batch->layout ? sal_rt_own_clone(batch->layout) : CHECK_ENTRY(nativeEmptyLayout)();
    CheckFile *file = batch->dispatch[index];
    if (!file->header) read_header(file, layout);
}

// Start each parser with the same compact layout. Otherwise identical records
// from different workers carry different spans and cannot share field indexes.
// Never serialize an outlier. Seed only when the largest file costs at most
// a quarter of one worker's fair share of the input bytes.
static int read_headers(CheckBatch *batch) {
#ifndef SAL_RT_CHECKED_SLOTS
    if (batch->workers > 1 && batch->count >= 4 * batch->workers) {
        uint64_t total = 0;
        for (size_t index = 0; index < batch->count; ++index)
            total += batch->files[index].bytes;
        if ((uint64_t)batch->dispatch[0]->bytes <= total / batch->workers / 4) {
            batch->layout = CHECK_ENTRY(nativeEmptyLayout)();
            read_header(batch->dispatch[0], &batch->layout);
            if (sal_rt_has_arith_error()) return 0;
        }
    }
#endif
    int success = run_phase(batch, (CheckPhase){header_task, batch->count, 1, batch->layout != 0});
    batch->layout = 0;
    return success;
}

// Emission parses headers on its own compilation thread and later starts
// workers with a smaller scratch budget.
static int parse_headers(CheckBatch *batch) {
    int success = read_headers(batch);
    close_pool(batch);
    return success;
}
