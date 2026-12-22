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

static void body_task(CheckBatch *batch, size_t index, int64_t *layout) {
    (void)layout;
    CheckFile *file = batch->dispatch[index];
    NativeStream local = batch->stream;
    file->errors = CHECK_ENTRY(nativeCheckWorkerFile)(&local, file->source, file->identifier);
}

// Every handle except the CLI's own paths lives and dies with this thread.
// A fault here never leaves the caller's arena half updated.
static void *coordinate_check(void *argument) {
    CheckBatch *batch = argument;
    // Even one reader needs fresh TLS to rewind independently of the owner.
    batch->success = read_headers(batch) && prepare_stream(batch) &&
                     run_phase(batch, (CheckPhase){body_task, batch->count, 0, 1});
    for (size_t index = 0; index < batch->count; ++index)
        if (batch->files[index].errors) batch->success = 0;
    close_pool(batch);
    sal_rt_reset_runtime();
    return NULL;
}

// The normal diagnostic renderer owns phase ordering and parse-only recovery.
// Workers only report whether the caller needs that path. Never expose a
// partial set of diagnostics, including when thread creation fails.
int64_t nativeParallelCheck(int64_t handle) {
    CheckBatch *batch = (CheckBatch *)(intptr_t)handle;
    pthread_t coordinator;
    if (batch->queued == batch->count && !start_worker(&coordinator, coordinate_check, batch) &&
        pthread_join(coordinator, NULL)) abort();
    int64_t success = batch->success;
    for (size_t index = 0; index < batch->count; ++index) nativeTextDrop(batch->files[index].path);
    free(batch->dispatch);
    free(batch);
    return success;
}
