// Functions cost little each, so a worker takes a few at a time. What it
// renders goes to the spool. Only names and demands stay in memory.
enum { ROUTINE_RUN = 8 };

static void emit_task(CheckBatch *paths, size_t index) {
    EmitBatch *batch = paths->emission;
    if (atomic_load_explicit(&paths->failed, memory_order_relaxed)) return;
    size_t first = index * ROUTINE_RUN;
    EmitRun run = {first, batch->count - first < ROUTINE_RUN ? batch->count - first : ROUTINE_RUN};
    EmitProgram local = batch->program;
    EmitResult result = {0};
    int success = CHECK_ENTRY(nativeEmitRoutines)(&local, &run, &result) &&
                  sal_rt_list_len(result.routines) == run.count;
    for (int64_t position = 0; success && position < run.count; ++position) {
        Routine routine;
        success = read_record(result.routines, position, &routine, sizeof(routine)) &&
                  save_routine(batch, &batch->items[first + position], routine);
    }
    // At most one function is the entry, so no other thread writes this.
    if (success && sal_rt_str_len(result.wrapper)) success = copy_text(&batch->wrapper, result.wrapper);
    if (!success || sal_rt_has_arith_error())
        atomic_store_explicit(&paths->failed, 1, memory_order_relaxed);
}

static int emit_program(EmitBatch *batch) {
    CheckBatch *paths = batch->paths;
    if (paths->queued != paths->count) return 0;
    keep_slabs_on_the_heap();
    int64_t session = parse_files(paths);
    if (!session) return 0;
    int64_t count = CHECK_ENTRY(nativeEmitLower)(&session, &batch->program);
    nativeTextDrop(session);
    if (count < 0 || sal_rt_has_arith_error()) return 0;
    batch->count = count;
    batch->items = calloc(batch->count + 1, sizeof(*batch->items));
    if (!batch->items) return 0;
    paths->emission = batch;
    size_t runs = (batch->count + ROUTINE_RUN - 1) / ROUTINE_RUN;
    int success = run_phase(paths, (CheckPhase){emit_task, runs, 0, 1, 0}) &&
                  !atomic_load_explicit(&paths->failed, memory_order_relaxed);
    close_pool(paths);
    return success;
}
