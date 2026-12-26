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
typedef struct {
    int64_t path;
    const char *name;
    char short_name[8];
    int64_t length;
    uint32_t identifier;
    off_t bytes;
} CheckFile;

typedef struct CheckBatch CheckBatch;
typedef struct CheckPool CheckPool;

// Tasks of one phase run in any order. A phase either hands its handles to the
// coordinator or drops everything a task allocated before the next one starts.
// Frozen inputs stay so, unless the phase thaws them for the coordinator. Then
// nothing that it hands over may refer to them.
typedef struct {
    void (*run)(CheckBatch *batch, size_t index);
    size_t count;
    _Bool adopt, frozen, thaw;
} CheckPhase;

struct CheckBatch {
    const SalSnapshot *snapshot;
    int64_t entry, triple, shared;
    _Bool calls_runtime, emit_noalias, elide_proved;
    int64_t *runs;
    void *emission;
    struct RunPlan *plan;
    size_t count, workers, queued;
    atomic_size_t next, taken;
    atomic_int failed;
    CheckPhase phase;
    CheckPool *pool;
    _Bool strict, success;
    CheckFile **dispatch;
    CheckFile files[];
};

#include "sal_check_pool.inc"
#include "sal_check_phases.inc"
#include "sal_check_flat.inc"
#include "sal_check_runs.inc"
#include "sal_check_batch.inc"
