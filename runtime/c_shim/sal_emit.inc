#ifdef SAL_SELFHOST
#include "sal_emit_workers.inc"
#include "sal_emit_dispatch.inc"

int64_t nativeBeginEmit(int64_t count) {
    if (count < 1 || (!requested_out_dir && requested_jobs <= 1 && count < 16)) return 0;
    long jobs = requested_jobs ? requested_jobs : sysconf(_SC_NPROCESSORS_ONLN);
    return begin_paths(count, jobs);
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
    const char *path, *entry, *triple, *directory;
    int64_t length, entry_size, triple_size, shards, status;
} EmitRequest;

#include "sal_emit_shards.inc"

// Keep pinned compiler inputs out of the CLI arena. If any stage fails,
// the ordinary diagnostic path still has its original, fully mutable state.
static void *compile_emit(void *argument) {
    EmitRequest *request = argument;
    CheckBatch *paths = request->paths;
    EmitOptions options = {text(request->entry, request->entry_size),
                           text(request->triple, request->triple_size), request->shards};
    EmitBatch batch = {.options = options};
    size_t jobs = request->jobs;
    int64_t plans = 0;
    if (resolve_emit(paths, &batch)) {
        if (lower_emit(&batch)) {
            if (emit_workers(&batch, jobs, NULL)) plans = assemble_emit(&batch);
        } else if (batch.code.lookup && !batch.items && !sal_rt_has_arith_error()) {
            // A module containing only declarations has no worker tasks.
            batch.count = 0;
            plans = assemble_emit(&batch);
        }
    }
    clear_items(&batch);
    if (plans && sal_rt_list_len(plans) == 1 && !sal_rt_has_arith_error())
        request->status = !output_shards(request, batch.code.lookup, plans);
    sal_rt_reset_runtime();
    return NULL;
}

int64_t nativeParallelEmit(int64_t handle, const char *path, int64_t length, int64_t shards) {
    CheckBatch *paths = (CheckBatch *)(intptr_t)handle;
    size_t jobs = requested_jobs ? (size_t)requested_jobs : paths->workers;
    EmitRequest request = {paths, jobs, path, (const char *)(intptr_t)sal_rt_str_data(paths->entry),
        (const char *)(intptr_t)sal_rt_str_data(paths->triple), requested_out_dir, length, sal_rt_str_len(paths->entry),
        sal_rt_str_len(paths->triple), shards, -1};
    pthread_t owner;
    if (requested_out_dir && (length || shards <= 1)) {
        fprintf(stderr, "--out-dir requires --shards N (N > 1) and conflicts with -o\n");
        request.status = 2;
    } else if (!start_worker(&owner, compile_emit, &request)) {
        if (pthread_join(owner, NULL)) abort();
    }
    for (size_t index = 0; index < paths->count; ++index) nativeTextDrop(paths->files[index].path);
    nativeTextDrop(paths->entry);
    nativeTextDrop(paths->triple);
    free(paths->dispatch);
    free(paths);
    if (request.status == 1 && requested_out_dir)
        fprintf(stderr, "cannot write shards to %s\n", requested_out_dir);
    else if (request.status == 1)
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
