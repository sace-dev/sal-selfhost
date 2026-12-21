#ifdef SAL_SELFHOST
#include "sal_emit_workers.inc"
#include "sal_emit_dispatch.inc"

int64_t nativeBeginEmit(int64_t count) {
    if (count < 1 || requested_jobs == 1 || (!requested_jobs && count < 16)) return 0;
    long jobs = requested_jobs ? requested_jobs : sysconf(_SC_NPROCESSORS_ONLN);
    return jobs > 1 ? begin_paths(count, jobs) : 0;
}

void nativeEmitOptions(int64_t handle, const char *entry, int64_t length,
                       const char *triple, int64_t size) {
    CheckBatch *paths = (CheckBatch *)(intptr_t)handle;
    paths->entry = text(entry, length);
    paths->triple = text(triple, size);
}

typedef struct {
    CheckBatch *paths;
    size_t jobs;
    const char *path, *entry, *triple;
    int64_t length, entry_size, triple_size, shards, status;
} EmitRequest;

// Keep pinned compiler inputs out of the CLI arena. If any stage fails,
// the ordinary diagnostic path still has its original, fully mutable state.
static void *compile_emit(void *argument) {
    EmitRequest *request = argument;
    CheckBatch *paths = request->paths;
    EmitOptions options = {text(request->entry, request->entry_size),
                           text(request->triple, request->triple_size), request->shards};
    EmitBatch batch = {.options = options};
    size_t jobs = request->jobs;
    if (resolve_emit(paths, &batch) && lower_emit(&batch) &&
        emit_workers(&batch, jobs) && plan_emit(&batch) && emit_workers(&batch, jobs)) {
        int64_t output = assemble_emit(&batch);
        if (output && !sal_rt_has_arith_error()) {
            const char *bytes = (const char *)(intptr_t)sal_rt_str_data(output);
            request->status = !nativeWriteFile(request->path, request->length, bytes, sal_rt_str_len(output));
        }
    }
    clear_items(&batch);
    sal_rt_reset_runtime();
    return NULL;
}

int64_t nativeParallelEmit(int64_t handle, const char *path, int64_t length, int64_t shards) {
    CheckBatch *paths = (CheckBatch *)(intptr_t)handle;
    size_t jobs = requested_jobs ? (size_t)requested_jobs : paths->workers;
    EmitRequest request = {paths, jobs, path, (const char *)(intptr_t)sal_rt_str_data(paths->entry),
        (const char *)(intptr_t)sal_rt_str_data(paths->triple), length, sal_rt_str_len(paths->entry),
        sal_rt_str_len(paths->triple), shards, -1};
    pthread_t owner;
    if (!pthread_create(&owner, NULL, compile_emit, &request))
        if (pthread_join(owner, NULL)) abort();
    for (size_t index = 0; index < paths->count; ++index) nativeTextDrop(paths->files[index].path);
    nativeTextDrop(paths->entry);
    nativeTextDrop(paths->triple);
    free(paths);
    if (request.status == 1)
        fprintf(stderr, "cannot write %.*s\n", length ? (int)length : 6, length ? path : "stdout");
    return request.status;
}
#else
int64_t nativeBeginEmit(int64_t count) { (void)count; return 0; }
void nativeEmitOptions(int64_t batch, const char *entry, int64_t length,
                       const char *triple, int64_t size) {
    (void)batch; (void)entry; (void)length; (void)triple; (void)size;
}

int64_t nativeParallelEmit(int64_t batch, const char *path, int64_t length, int64_t shards) {
    (void)batch; (void)path; (void)length; (void)shards;
    return -1;
}
#endif
