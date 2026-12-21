// Reuse the captured source snapshot when reachability or escaping closures
// require the global worklist. No partial streamed definitions are published.
static int whole_program(EmitBatch *batch) {
    NativeHeaders headers = {0};
    CHECK_ENTRY(nativeEmptyHeaders)(&headers);
    for (size_t index = 0; index < batch->paths->count; ++index) {
        CheckFile *file = &batch->paths->files[index];
        int64_t source = read_snapshot(file);
        if (!source) return 0;
        int64_t header = CHECK_ENTRY(nativeEmitParse)(source, file->identifier);
        nativeTextDrop(source);
        const void *parsed = (void *)(intptr_t)sal_rt_own_data(header);
        if (!parsed) return 0;
        CHECK_ENTRY(nativeCollectHeader)(&headers, parsed, text(file->name, file->length));
        nativeTextDrop(header);
    }
    EmitResult result = {0};
    if (!CHECK_ENTRY(nativeEmitWhole)(&batch->program, &headers, &result)) return 0;
    EmitFile *file = calloc(1, sizeof(*file));
    if (!file) return 0;
    file->previous = batch->files[0];
    batch->files[0] = file;
    return save_file(batch, file, result);
}
