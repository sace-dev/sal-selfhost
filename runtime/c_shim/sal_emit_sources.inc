// Snapshot the exact bytes used for headers. Later body and template reads
// never race a rewrite of the source tree or retain its contents in RAM.
static int index_sources(EmitBatch *batch) {
    off_t offset = 0;
    for (size_t index = 0; index < batch->paths->count; ++index) {
        CheckFile *file = &batch->paths->files[index];
        if (file->bytes < 0 || file->bytes > INT64_MAX - offset) return 0;
        file->spool = batch->spool;
        file->source_offset = offset;
        offset += file->bytes;
    }
    atomic_init(&batch->end, offset);
    return 1;
}

static int64_t read_snapshot(CheckFile *file) {
    char *bytes = malloc((size_t)file->bytes + 1);
    if (!bytes) return 0;
    int64_t source = 0;
    if (pread(fileno(file->spool), bytes, file->bytes, file->source_offset) == file->bytes)
        source = text(bytes, file->bytes);
    free(bytes);
    return source;
}

static void store_snapshot(CheckFile *file) {
    int64_t size = sal_rt_str_len(file->source);
    const void *data = (void *)(intptr_t)sal_rt_str_data(file->source);
    if (size != file->bytes || !data ||
        pwrite(fileno(file->spool), data, size, file->source_offset) != size) file->header = 0;
    nativeTextDrop(file->source);
    file->source = 0;
}
