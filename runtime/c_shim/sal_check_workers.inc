#include <pthread.h>
#include <sys/stat.h>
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
typedef struct { int64_t modules; NativeStream names; int64_t imports; } NativePlan;
typedef struct { int64_t trees[3], indexes[3]; } NativeParts;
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
    off_t bytes, source_offset;
    FILE *spool;
} CheckFile;

typedef struct CheckBatch CheckBatch;
typedef struct CheckPool CheckPool;

// Tasks of one phase run in any order. A worker's layout survives between
// its tasks. A phase either hands its handles to the coordinator or drops
// everything a task allocated before the next one starts.
typedef struct {
    void (*run)(CheckBatch *batch, size_t index, int64_t *layout);
    size_t count;
    _Bool adopt, frozen;
} CheckPhase;

struct CheckBatch {
    const SalSnapshot *snapshot;
    NativeStream stream;
    NativePlan plan;
    NativeParts parts;
    int64_t order, entry, triple, layout;
    size_t count, workers, queued;
    atomic_size_t next;
    CheckPhase phase;
    CheckPool *pool;
    _Bool settled, success;
    CheckFile **dispatch;
    CheckFile files[];
};

extern int64_t CHECK_ENTRY(nativeEmitParse)(int64_t, uint32_t);
static void store_snapshot(CheckFile *file);
static void read_header(CheckFile *file, int64_t *layout) {
    file->source = nativeReadFile(file->name, file->length);
    if (file->source)
        file->header = CHECK_ENTRY(nativeWorkerHeader)(file->source, file->identifier, layout);
    if (file->spool && file->source) store_snapshot(file);
}

#include "sal_check_pool.inc"
#include "sal_check_layout.inc"
#include "sal_check_prepare.inc"
#include "sal_check_batch.inc"
