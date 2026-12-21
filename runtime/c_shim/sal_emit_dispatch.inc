static int64_t import_text(EmitText value) {
    return text(value.bytes ? value.bytes : "", value.size);
}

static int collect_requests(EmitBatch *batch) {
    int64_t incoming = sal_rt_list_new();
    for (size_t index = 0; index < batch->count; ++index) {
        size_t position = batch->paths->dispatch[index]->identifier;
        EmitFile *file = batch->files[position];
        batch->requests[position] = 0;
        for (size_t cursor = 0; cursor < file->needs; ++cursor) {
            EmitNeed need = file->requests[cursor];
            int64_t arguments = import_text(need.arguments);
            InstanceRequest request = {need.file, import_text(need.name), import_text(need.target), arguments};
            if (!sal_rt_list_push(incoming, sal_rt_own_new_bytes((intptr_t)&request, sizeof(request)))) return 0;
        }
    }
    int64_t pending = CHECK_ENTRY(nativeEmitQueue)(&batch->program, incoming);
    batch->count = 0;
    for (int64_t index = 0; index < sal_rt_list_len(pending); ++index) {
        InstanceRequest request;
        if (!read_record(pending, index, &request, sizeof(request)) ||
            (uint64_t)request.file >= batch->paths->count) return 0;
        int64_t *requests = &batch->requests[request.file];
        if (!*requests) {
            *requests = sal_rt_list_new();
            batch->paths->dispatch[batch->count++] = &batch->paths->files[request.file];
        }
        if (!sal_rt_list_push(*requests, sal_rt_own_clone(sal_rt_list_get(pending, index)))) return 0;
    }
    qsort(batch->paths->dispatch, batch->count, sizeof(CheckFile *), largest_first);
    return !sal_rt_has_arith_error();
}

#include "sal_emit_fallback.inc"

static int stream_files(EmitBatch *batch) {
    CheckBatch *paths = batch->paths;
    if (paths->queued != paths->count || !index_sources(batch) || !parse_headers(paths)) return 0;
    // Path handles are owned by the outer CLI, while the source and header
    // handles live on this isolated compilation thread.
    NativeHeaders headers = {0};
    CHECK_ENTRY(nativeEmptyHeaders)(&headers);
    for (size_t index = 0; index < paths->count; ++index) {
        CheckFile *file = &paths->files[index];
        if (!file->header) return 0;
        const void *parsed = (void *)(intptr_t)sal_rt_own_data(file->header);
        CHECK_ENTRY(nativeCollectHeader)(&headers, parsed, text(file->name, file->length));
        nativeTextDrop(file->header);
    }
    int64_t order = CHECK_ENTRY(nativePrepareStream)(&headers, &batch->program.stream);
    nativeTextDrop(headers.modules);
    nativeTextDrop(headers.nodes);
    if (sal_rt_list_len(order) != (int64_t)paths->count ||
        !CHECK_ENTRY(nativeEmitIndex)(&batch->program)) return 0;
    batch->count = paths->count;
    batch->files = calloc(batch->count, sizeof(*batch->files));
    batch->requests = calloc(batch->count, sizeof(*batch->requests));
    if (!batch->files || !batch->requests) return 0;
    int64_t empty = sal_rt_list_new();
    for (size_t index = 0; index < batch->count; ++index) batch->requests[index] = empty;
    atomic_init(&batch->whole, 0);
    if (sal_rt_str_len(batch->program.options.entry)) return whole_program(batch);
    while (batch->count) {
        if (!emit_workers(batch))
            return atomic_load_explicit(&batch->whole, memory_order_relaxed) && whole_program(batch);
        if (!collect_requests(batch)) return 0;
    }
    return !sal_rt_has_arith_error();
}

#include "sal_emit_assembly.inc"
