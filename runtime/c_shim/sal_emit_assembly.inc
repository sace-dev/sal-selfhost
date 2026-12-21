static int compare_items(const void *left, const void *right) {
    const EmitItem *first = *(EmitItem *const *)left;
    const EmitItem *second = *(EmitItem *const *)right;
    int64_t size = first->name.size < second->name.size ? first->name.size : second->name.size;
    int order = memcmp(first->name.bytes, second->name.bytes, size);
    if (order) return order;
    return (first->name.size > second->name.size) - (first->name.size < second->name.size);
}

static void clear_items(EmitBatch *batch) {
    for (size_t index = 0; batch->files && index < batch->paths->count; ++index) {
        EmitFile *file = batch->files[index];
        while (file) {
            EmitFile *previous = file->previous;
            for (size_t cursor = 0; file->items && cursor < file->count; ++cursor) {
                EmitItem item = file->items[cursor];
                for (int64_t event = 0; item.demands && event < item.count; ++event)
                    free(item.demands[event].name.bytes);
                free(item.demands);
                free(item.prototype.bytes);
                free(item.name.bytes);
            }
            for (size_t cursor = 0; file->requests && cursor < file->needs; ++cursor) {
                free(file->requests[cursor].name.bytes);
                free(file->requests[cursor].target.bytes);
                free(file->requests[cursor].arguments.bytes);
            }
            free(file->wrapper.bytes);
            free(file->items);
            free(file->requests);
            free(file);
            file = previous;
        }
    }
    free(batch->sorted);
    free(batch->files);
    free(batch->requests);
    if (batch->spool) fclose(batch->spool);
}

// Derived helpers can occur in several files. Generic functions, in contrast,
// have exactly one scheduled owner even with cyclic instantiation requests.
static int64_t assemble_emit(EmitBatch *batch) {
    size_t count = 0;
    for (size_t index = 0; index < batch->paths->count; ++index)
        for (EmitFile *file = batch->files[index]; file; file = file->previous)
            count += file->count;
    batch->sorted = calloc(count + 1, sizeof(*batch->sorted));
    if (!batch->sorted) return 0;
    size_t cursor = 0;
    for (size_t index = 0; index < batch->paths->count; ++index) {
        for (EmitFile *file = batch->files[index]; file; file = file->previous) {
            for (size_t position = 0; position < file->count; ++position)
                batch->sorted[cursor++] = &file->items[position];
            if (file->wrapper.size) batch->wrapper = file->wrapper;
        }
    }
    if (atomic_load_explicit(&batch->whole, memory_order_relaxed)) {
        EmitFile *file = batch->files[0];
        count = file->count;
        for (size_t index = 0; index < count; ++index) batch->sorted[index] = &file->items[index];
    }
    qsort(batch->sorted, count, sizeof(*batch->sorted), compare_items);
    int64_t routines = sal_rt_list_new();
    int64_t empty = text("", 0);
    batch->count = 0;
    for (size_t index = 0; index < count; ++index) {
        EmitItem *item = batch->sorted[index];
        if (batch->count && !compare_items(&batch->sorted[batch->count - 1], &item)) continue;
        batch->sorted[batch->count++] = item;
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
    return CHECK_ENTRY(nativeEmitAssemble)(&batch->program, routines, empty);
}
