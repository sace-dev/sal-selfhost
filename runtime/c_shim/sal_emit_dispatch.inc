static int resolve_emit(CheckBatch *paths, EmitBatch *batch) {
    if (paths->queued != paths->count || !run_workers(paths)) return 0;
    NativeHeaders headers = {0};
    CHECK_ENTRY(nativeEmptyHeaders)(&headers);
    for (size_t index = 0; index < paths->count; ++index) {
        CheckFile *file = &paths->files[index];
        if (!file->header) return 0;
        const void *parsed = (void *)(intptr_t)sal_rt_own_data(file->header);
        CHECK_ENTRY(nativeCollectHeader)(&headers, parsed, text(file->name, file->length));
        nativeTextDrop(file->header);
        nativeTextDrop(file->source);
    }
    // Checked slot indexes cannot migrate between thread-local arenas.
    int parallel = 0;
#ifndef SAL_RT_CHECKED_SLOTS
    parallel = 1;
#endif
    if (!CHECK_ENTRY(nativeEmitResolve)(&headers, &batch->program, parallel)) return 0;
    nativeTextDrop(headers.modules);
    nativeTextDrop(headers.nodes);
    batch->count = paths->count;
    batch->items = calloc(batch->count, sizeof(EmitItem));
    if (!batch->items) return 0;
    if (parallel) {
        batch->program.distribute = 1;
        batch->phase = EMIT_EXPAND;
        if (!module_pass(paths, batch)) return 0;
        batch->phase = EMIT_RESOLVE;
        if (!module_pass(paths, batch)) return 0;
    }
    batch->phase = EMIT_CHECK;
    batch->program.distribute = parallel && !sal_rt_str_len(batch->options.entry);
    if (!module_pass(paths, batch)) return 0;
    if (batch->program.distribute)
        for (size_t index = 0; index < batch->count; ++index)
            CHECK_ENTRY(nativeCollectFragment)(&batch->program, batch->items[index].fragment);
    return !sal_rt_has_arith_error();
}

static void clear_items(EmitBatch *batch) {
    if (!batch->items) return;
    for (size_t index = 0; index < batch->count; ++index) {
        EmitItem *item = &batch->items[index];
        nativeTextDrop(item->handle);
        if (item->demands)
            for (int64_t event = 0; event < item->count; ++event)
                free(item->demands[event].name.bytes);
        free(item->demands);
        free(item->definition.bytes);
        free(item->prototype.bytes);
        free(item->wrapper.bytes);
    }
    free(batch->items);
    batch->items = NULL;
}

static int lower_emit(EmitBatch *batch) {
    clear_items(batch);
    int64_t count = CHECK_ENTRY(nativeEmitLower)(&batch->program, &batch->options, &batch->code);
    if (count <= 0 || sal_rt_has_arith_error()) return 0;
    batch->program.distribute = 0;
    nativeTextDrop(batch->program.fragments);
    nativeTextDrop(batch->program.modules);
    nativeTextDrop(batch->program.trees);
    nativeTextDrop(batch->program.indexes);
    batch->count = count;
    batch->items = calloc(batch->count, sizeof(EmitItem));
    if (!batch->items) return 0;
    for (size_t index = 0; index < batch->count; ++index) {
        batch->items[index].handle = CHECK_ENTRY(nativeEmitNextFunction)(&batch->code.functions);
        batch->items[index].start = -1;
    }
    return !sal_rt_has_arith_error();
}

// Prefix sums preserve the seed compiler's module-wide register numbering.
// Replay global requests in precisely the same order as serial emission.
static int plan_emit(EmitBatch *batch) {
    int64_t demands = sal_rt_list_new();
    int64_t serial = 0;
    for (size_t index = 0; index < batch->count; ++index) {
        EmitItem *item = &batch->items[index];
        item->start = serial;
        if (item->end < 0 || item->end > INT64_MAX - serial) return 0;
        serial += item->end;
        item->end = serial;
        for (int64_t event = 0; event < item->count; ++event) {
            EmitDemand request = item->demands[event];
            int64_t pair[] = {request.dimension, text(request.name.bytes, request.name.size)};
            if (!sal_rt_list_push(demands, sal_rt_own_new_bytes((intptr_t)pair, sizeof(pair)))) return 0;
        }
    }
    return CHECK_ENTRY(nativeEmitGlobals)(&batch->code, demands) && !sal_rt_has_arith_error();
}

static int64_t assemble_emit(EmitBatch *batch) {
    int64_t routines = sal_rt_list_new();
    int64_t wrapper = 0;
    for (size_t index = 0; index < batch->count; ++index) {
        EmitItem *item = &batch->items[index];
        int64_t pair[] = {text(item->definition.bytes, item->definition.size),
                          text(item->prototype.bytes, item->prototype.size)};
        if (!sal_rt_list_push(routines, sal_rt_own_new_bytes((intptr_t)pair, sizeof(pair)))) return 0;
        if (item->wrapper.size) wrapper = text(item->wrapper.bytes, item->wrapper.size);
    }
    if (!wrapper && sal_rt_str_len(batch->options.entry)) return 0;
    return CHECK_ENTRY(nativeEmitAssemble)(&batch->code, routines, wrapper ? wrapper : text("", 0));
}
