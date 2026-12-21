static int64_t begin_paths(int64_t count, long workers) {
    if (workers < 1 || (uint64_t)count > (SIZE_MAX - sizeof(CheckBatch)) / sizeof(CheckFile))
        return 0;
    CheckBatch *batch = calloc(1, sizeof(CheckBatch) + (size_t)count * sizeof(CheckFile));
    if (!batch) return 0;
    batch->dispatch = calloc((size_t)count, sizeof(*batch->dispatch));
    if (!batch->dispatch) {
        free(batch);
        return 0;
    }
    batch->count = count;
    batch->workers = workers < count ? workers : count;
    atomic_init(&batch->next, 0);
    return (intptr_t)batch;
}

int64_t nativeBeginCheck(int64_t count) {
    if (count < 2 || (!requested_jobs && count < 16)) return 0;
    return begin_paths(count, requested_jobs ? requested_jobs : sysconf(_SC_NPROCESSORS_ONLN));
}

// All pointers belong to the same input array. Equal sizes keep input order.
static int largest_first(const void *left, const void *right) {
    CheckFile *first = *(CheckFile *const *)left;
    CheckFile *second = *(CheckFile *const *)right;
    if (first->bytes != second->bytes) return first->bytes > second->bytes ? -1 : 1;
    return (first > second) - (first < second);
}

void nativeQueuePath(int64_t handle, const char *data, int64_t length, uint32_t identifier) {
    CheckBatch *batch = (CheckBatch *)(intptr_t)handle;
    size_t index = batch->queued++;
    if (index >= batch->count) return;
    CheckFile *file = &batch->files[index];
    file->identifier = identifier;
    file->length = length;
    file->path = text(data, length);
    // Queued paths outlive all 32 foreign borrow slots and cross threads.
    if (file->path && length <= 7) {
        if (length) memcpy(file->short_name, data, (size_t)length);
        file->name = file->short_name;
    } else {
        file->name = (const char *)(intptr_t)sal_rt_str_data(file->path);
    }
    struct stat info;
    if (file->name && !stat(file->name, &info)) file->bytes = info.st_size;
    batch->dispatch[index] = file;
    if (batch->queued == batch->count)
        qsort(batch->dispatch, batch->count, sizeof(*batch->dispatch), largest_first);
}

static int prepare_stream(CheckBatch *batch) {
    NativeHeaders headers = {0};
    CHECK_ENTRY(nativeEmptyHeaders)(&headers);
    for (size_t index = 0; index < batch->count; ++index) {
        CheckFile *file = &batch->files[index];
        const void *parsed = (const void *)(intptr_t)sal_rt_own_data(file->header);
        CHECK_ENTRY(nativeCollectHeader)(&headers, parsed, file->path);
        nativeTextDrop(file->header);
        file->header = 0;
    }
    batch->order = CHECK_ENTRY(nativePrepareStream)(&headers, &batch->stream);
    nativeTextDrop(headers.modules);
    nativeTextDrop(headers.nodes);
    return !sal_rt_has_arith_error() && sal_rt_list_len(batch->order) == (int64_t)batch->count;
}

// The normal diagnostic renderer owns phase ordering and parse-only recovery.
// Workers only report whether the caller needs that path. Never expose a
// partial set of diagnostics, including when thread creation fails.
int64_t nativeParallelCheck(int64_t handle) {
    CheckBatch *batch = (CheckBatch *)(intptr_t)handle;
    int parsed = batch->queued == batch->count && parse_headers(batch);
    int success = 0;
    if (parsed && prepare_stream(batch)) {
        // Even one reader needs fresh TLS to rewind independently of the owner.
        batch->snapshot = sal_rt_freeze_immortal();
        success = batch->snapshot && run_workers(batch);
        sal_rt_thaw_immortal();
    }
    nativeTextDrop(batch->stream.trees);
    nativeTextDrop(batch->stream.indexes);
    nativeTextDrop(batch->order);
    for (size_t index = 0; index < batch->count; ++index) {
        CheckFile *file = &batch->files[index];
        if (file->errors) success = 0;
        nativeTextDrop(file->path);
        // A failed worker may already have reset its arena. In that case
        // reclaim adopted slabs in bulk at process exit, never touch stale handles.
        if (parsed) {
            nativeTextDrop(file->source);
            nativeTextDrop(file->header);
        }
    }
    free(batch->dispatch);
    free(batch);
    return success;
}
