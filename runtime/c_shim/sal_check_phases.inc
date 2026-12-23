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
    if (phase.thaw) sal_rt_thaw_immortal();
    else if (phase.frozen) sal_rt_pin_immortal();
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
