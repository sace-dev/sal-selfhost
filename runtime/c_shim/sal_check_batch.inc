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
    atomic_init(&batch->taken, 0);
    atomic_init(&batch->failed, 0);
    return (intptr_t)batch;
}

// Starting threads costs more than checking a few files.
int64_t nativeBeginCheck(int64_t count) {
    if (count < 1) return 0;
    if (requested_jobs) return begin_paths(count, requested_jobs);
    return begin_paths(count, count < 16 ? 1 : sysconf(_SC_NPROCESSORS_ONLN));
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

// The normal diagnostic renderer owns phase ordering and parse-only recovery.
// Workers only report whether the caller needs that path. Never expose a
// partial set of diagnostics, including when thread creation fails.
int64_t nativeParallelCheck(int64_t handle, _Bool strict) {
    CheckBatch *batch = (CheckBatch *)(intptr_t)handle;
    pthread_t coordinator;
    batch->strict = strict;
    if (batch->queued != batch->count) batch->success = 0;
    else if (batch->workers == 1) batch->success = check_serial(batch);
    else if (!start_worker(&coordinator, coordinate_check, batch) &&
             pthread_join(coordinator, NULL)) abort();
    int64_t success = batch->success;
    for (size_t index = 0; index < batch->count; ++index) nativeTextDrop(batch->files[index].path);
    free(batch->dispatch);
    free(batch);
    return success;
}
