#include <pthread.h>
#include <stdatomic.h>
#include "sal_rt_freeze.h"
static int start_worker(pthread_t *thread, void *(*entry)(void *), void *argument) {
    pthread_attr_t attributes;
    if (pthread_attr_init(&attributes)) return -1;
    (void)pthread_attr_setstacksize(&attributes, 8u * 1024u * 1024u);
    int status = pthread_create(thread, &attributes, entry, argument);
    (void)pthread_attr_destroy(&attributes);
    return status;
}
// SAL's native ABI passes Own, String and List as i64 handles, edit as
// a pointer to the handle and borrowed records by their payload address.
#define CHECK_ENTRY(name) sal_fn_shell_3a_3anative_5fentry_3a_3a##name
typedef struct { int64_t modules, nodes; _Bool parse_only; } NativeHeaders;
typedef struct { int64_t trees, indexes; } NativeStream;
extern void CHECK_ENTRY(nativeEmptyHeaders)(NativeHeaders *);
extern int64_t CHECK_ENTRY(nativeEmptyLayout)(void);
extern int64_t CHECK_ENTRY(nativeWorkerHeader)(int64_t, uint32_t, int64_t *);
extern void CHECK_ENTRY(nativeCollectHeader)(NativeHeaders *, const void *, int64_t);
extern int64_t CHECK_ENTRY(nativePrepareStream)(NativeHeaders *, NativeStream *);
extern int64_t CHECK_ENTRY(nativeCheckWorkerFile)(NativeStream *, int64_t, uint32_t);

typedef struct {
    int64_t path, source, header;
    const char *name;
    char short_name[8];
    int64_t length;
    uint32_t identifier;
    int64_t errors;
} CheckFile;

typedef struct {
    const SalSnapshot *snapshot;
    NativeStream stream;
    int64_t order, entry, triple;
    size_t count, workers, queued;
    atomic_size_t next;
    CheckFile files[];
} CheckBatch;

extern int64_t CHECK_ENTRY(nativeEmitParse)(int64_t, uint32_t);
static void read_header(CheckFile *file, int64_t *layout, int emit) {
    file->source = nativeReadFile(file->name, file->length);
    if (file->source)
        file->header = emit ? CHECK_ENTRY(nativeEmitParse)(file->source, file->identifier)
                            : CHECK_ENTRY(nativeWorkerHeader)(file->source, file->identifier, layout);
}

static void *check_files(void *argument) {
    CheckBatch *batch = argument;
    int64_t layout = 0;
    if (batch->snapshot) sal_rt_attach_immortal(batch->snapshot);
    if (batch->snapshot && batch->order) sal_rt_worker_arena_begin();
    if (!batch->order) layout = CHECK_ENTRY(nativeEmptyLayout)();
    // Keep adjacent file layouts together for signature-index reuse.
    size_t chunk = batch->order || batch->count < batch->workers * 4 ? 1 :
                   (batch->count + batch->workers - 1) / batch->workers;
    while (!sal_rt_has_arith_error()) {
        size_t index = atomic_fetch_add_explicit(&batch->next, chunk, memory_order_relaxed);
        if (index >= batch->count) break;
        if (!batch->order) {
            size_t end = index + chunk;
            if (end > batch->count) end = batch->count;
            for (; index < end && !sal_rt_has_arith_error(); ++index)
                read_header(&batch->files[index], &layout, batch->entry != 0);
            continue;
        }
        int64_t position = sal_rt_list_get(batch->order, (int64_t)index);
        CheckFile *file = &batch->files[position];
        NativeStream local = batch->stream;
        file->errors = CHECK_ENTRY(nativeCheckWorkerFile)(&local, file->source, file->identifier);
        if (batch->snapshot) sal_rt_worker_arena_reset();
    }
    nativeTextDrop(layout);
    int failed = sal_rt_has_arith_error() != 0;
    if (batch->workers == 1 && !batch->snapshot) return failed ? argument : NULL;
#ifndef SAL_RT_CHECKED_SLOTS
    if (!batch->order && !failed) {
        SalTransfer *transfer = sal_rt_detach_arenas();
        if (transfer) return transfer;
        failed = 1;
    }
#endif
    sal_rt_reset_runtime();
    return failed ? argument : NULL;
}
static int run_workers(CheckBatch *batch) {
    atomic_store_explicit(&batch->next, 0, memory_order_relaxed);
    if (batch->workers == 1 && !batch->snapshot) return !check_files(batch);
#ifdef SAL_RT_CHECKED_SLOTS
    // Page/index pairs cannot migrate across arenas. Build the headers
    // locally, then publish them just like direct handles for pass two.
    if (!batch->order) {
        int64_t layout = CHECK_ENTRY(nativeEmptyLayout)();
        for (size_t index = 0; index < batch->count; ++index)
            read_header(&batch->files[index], &layout, batch->entry != 0);
        nativeTextDrop(layout);
        return !sal_rt_has_arith_error();
    }
#endif
    pthread_t *threads = calloc(batch->workers, sizeof(*threads));
    if (!threads) return 0;
    size_t started = 0;
    while (started < batch->workers &&
           !start_worker(&threads[started], check_files, batch)) ++started;
    int success = started != 0;
    for (size_t index = 0; index < started; ++index) {
        void *result = NULL;
        if (pthread_join(threads[index], &result)) abort();
        if (result == batch) success = 0;
#ifndef SAL_RT_CHECKED_SLOTS
        else if (result) sal_rt_adopt_arenas(result);
#endif
    }
    free(threads);
    return success;
}

#include "sal_check_batch.inc"
