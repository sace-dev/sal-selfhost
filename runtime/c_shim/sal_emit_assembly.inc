static int64_t import_text(EmitText value) {
    return text(value.bytes ? value.bytes : "", value.size);
}

static void clear_items(EmitBatch *batch) {
    for (size_t index = 0; batch->items && index < batch->count; ++index) {
        EmitItem item = batch->items[index];
        for (int64_t event = 0; item.demands && event < item.count; ++event)
            free(item.demands[event].name.bytes);
        free(item.demands);
        free(item.prototype.bytes);
        free(item.name.bytes);
    }
    free(batch->items);
    free(batch->wrapper.bytes);
    if (batch->spool) fclose(batch->spool);
}

static int64_t assemble_emit(EmitBatch *batch) {
    int64_t routines = sal_rt_list_new();
    int64_t empty = text("", 0);
    for (size_t index = 0; index < batch->count; ++index) {
        EmitItem *item = &batch->items[index];
        int64_t demands = sal_rt_list_new();
        for (int64_t event = 0; event < item->count; ++event) {
            EmitDemand request = item->demands[event];
            int64_t pair[] = {request.dimension, import_text(request.name)};
            if (!sal_rt_list_push(demands, sal_rt_own_new_bytes((intptr_t)pair, sizeof(pair)))) return 0;
        }
        Routine routine = {empty, empty, import_text(item->name), demands};
        if (!sal_rt_list_push(routines, sal_rt_own_new_bytes((intptr_t)&routine, sizeof(routine)))) return 0;
    }
    if (!batch->wrapper.size && sal_rt_str_len(batch->program.options.entry)) return 0;
    return CHECK_ENTRY(nativeEmitAssemble)(&batch->program, routines);
}
