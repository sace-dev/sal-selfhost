#ifndef SAL_RT_CHECKED_SLOTS
// Start each parser with the same compact layout. Otherwise identical records
// from different workers carry different spans and cannot share field indexes.
// An isolated owner can pin the borrowed layout without pinning CLI arguments.
static void *parse_with_layout(void *argument) {
    CheckBatch *batch = argument;
    batch->layout = CHECK_ENTRY(nativeEmptyLayout)();
    size_t first = atomic_fetch_add_explicit(&batch->next, 1, memory_order_relaxed);
    read_header(batch->dispatch[first], &batch->layout, 0);
    if (!sal_rt_has_arith_error()) batch->snapshot = sal_rt_freeze_immortal();
    int success = batch->snapshot && run_workers(batch);
    sal_rt_pin_immortal();
    batch->snapshot = NULL;
    batch->layout = 0;
    if (success) {
        SalTransfer *transfer = sal_rt_detach_arenas();
        if (transfer) return transfer;
    }
    sal_rt_reset_runtime();
    return NULL;
}
#endif

static int parse_headers(CheckBatch *batch) {
#ifndef SAL_RT_CHECKED_SLOTS
    // Never serialize an outlier. Seed only when the largest file costs
    // at most a quarter of one worker's fair share of the input bytes.
    if (batch->workers > 1 && batch->count >= 4 * batch->workers) {
        uint64_t total = 0;
        for (size_t index = 0; index < batch->count; ++index)
            total += batch->files[index].bytes;
        pthread_t owner;
        if ((uint64_t)batch->dispatch[0]->bytes <= total / batch->workers / 4 &&
            !start_worker(&owner, parse_with_layout, batch)) {
            void *result = NULL;
            if (pthread_join(owner, &result)) abort();
            if (!result) return 0;
            sal_rt_adopt_arenas(result);
            return 1;
        }
    }
#endif
    return run_workers(batch);
}
