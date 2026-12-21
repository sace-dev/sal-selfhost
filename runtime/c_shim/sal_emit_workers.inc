// SAL ABI. Only the owner stores runtime handles between waves.
typedef struct { int64_t entry, triple, shards; } EmitOptions;
typedef struct {
    NativeStream stream;
    EmitOptions options;
    int64_t declarations, lookup, layouts, heads, entries;
} EmitProgram;
typedef struct { int64_t source, identifier, requests; } EmitTask;
typedef struct { int64_t routines, requests, layouts, wrapper; _Bool whole; } EmitResult;
typedef struct { int64_t file, name, target, arguments; } InstanceRequest;
typedef struct { int64_t definition, prototype, name, demands; } Routine;

extern _Bool CHECK_ENTRY(nativeEmitWhole)(EmitProgram *, NativeHeaders *, EmitResult *);
extern _Bool CHECK_ENTRY(nativeEmitIndex)(EmitProgram *);
extern _Bool CHECK_ENTRY(nativeEmitFile)(EmitProgram *, const EmitTask *, EmitResult *);
extern int64_t CHECK_ENTRY(nativeEmitQueue)(EmitProgram *, int64_t);
extern int64_t CHECK_ENTRY(nativeEmitAssemble)(EmitProgram *, int64_t, int64_t);

typedef struct { char *bytes; int64_t size; } EmitText;
typedef struct { int64_t dimension; EmitText name; } EmitDemand;
typedef struct {
    int64_t offset, size, count;
    EmitDemand *demands;
    EmitText prototype, name;
} EmitItem;
typedef struct {
    int64_t file;
    EmitText name, target, arguments;
} EmitNeed;
typedef struct EmitFile {
    struct EmitFile *previous;
    size_t count, needs;
    EmitNeed *requests;
    EmitItem *items;
    EmitText wrapper;
} EmitFile;
typedef struct {
    CheckBatch *paths;
    const SalSnapshot *snapshot;
    EmitProgram program;
    EmitFile **files;
    int64_t *requests;
    EmitItem **sorted;
    EmitText wrapper;
    size_t count;
    atomic_size_t next;
    atomic_int whole;
    FILE *spool;
    atomic_int_least64_t end;
} EmitBatch;

static int copy_text(EmitText *out, int64_t handle) {
    out->size = sal_rt_str_len(handle);
    if (!out->size) return !sal_rt_has_arith_error();
    out->bytes = malloc(out->size);
    if (!out->bytes) return 0;
    memcpy(out->bytes, (void *)(intptr_t)sal_rt_str_data(handle), out->size);
    return 1;
}

static int read_record(int64_t list, int64_t index, void *out, size_t size) {
    int64_t handle = sal_rt_list_get(list, index);
    const void *payload = (void *)(intptr_t)sal_rt_own_data(handle);
    if (!payload) return 0;
    memcpy(out, payload, size);
    return 1;
}

static int save_routine(EmitBatch *batch, EmitItem *item, Routine routine) {
    item->size = sal_rt_str_len(routine.definition);
    item->offset = atomic_fetch_add_explicit(&batch->end, item->size, memory_order_relaxed);
    const char *data = (const char *)(intptr_t)sal_rt_str_data(routine.definition);
    if (!data || item->size <= 0 || item->offset < 0 || item->offset > INT64_MAX - item->size ||
        pwrite(fileno(batch->spool), data, item->size, item->offset) != item->size) return 0;
    if (!copy_text(&item->name, routine.name) || !copy_text(&item->prototype, routine.prototype)) return 0;
    item->count = sal_rt_list_len(routine.demands);
    if (!item->count) return 1;
    item->demands = calloc(item->count, sizeof(EmitDemand));
    if (!item->demands) return 0;
    for (int64_t index = 0; index < item->count; ++index) {
        int64_t words[2];
        if (!read_record(routine.demands, index, words, sizeof(words))) return 0;
        item->demands[index].dimension = words[0];
        if (!copy_text(&item->demands[index].name, words[1])) return 0;
    }
    return 1;
}

#include "sal_emit_sources.inc"
#include "sal_emit_pool.inc"
