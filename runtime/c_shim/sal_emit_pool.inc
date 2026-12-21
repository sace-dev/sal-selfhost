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

static void *emit_worker(void *argument) {
    EmitBatch *batch = argument;
    sal_rt_attach_immortal(batch->snapshot);
    int success = 1;
    while (success && !sal_rt_has_arith_error()) {
        size_t index = atomic_fetch_add_explicit(&batch->next, 1, memory_order_relaxed);
        if (index >= batch->count) break;
        sal_rt_worker_arena_begin();
        success = emit_file(batch, batch->paths->dispatch[index]) && !sal_rt_has_arith_error();
        sal_rt_worker_arena_reset();
        sal_rt_reset_runtime();
        sal_rt_attach_immortal(batch->snapshot);
    }
    success = success && !sal_rt_has_arith_error();
    sal_rt_reset_runtime();
    return success ? NULL : argument;
}

static int emit_workers(EmitBatch *batch) {
    size_t jobs = batch->paths->workers;
    if (jobs > batch->count) jobs = batch->count;
    // Bound the aggregate scratch budget of simultaneous AST/MIR traversals.
    // Header parsing and final shard writers use the full requested job count.
    size_t available = 416 * 1024;
    for (size_t index = 0; index < jobs; ++index) {
        // Reserve a minimum per active slab set even for tiny input files.
        size_t cost = (size_t)batch->paths->dispatch[index]->bytes + 4096;
        if (cost > available) {
            jobs = index ? index : 1;
            break;
        }
        available -= cost;
    }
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
        if (result) success = 0;
    }
    sal_rt_thaw_immortal();
    free(threads);
    return success;
}
