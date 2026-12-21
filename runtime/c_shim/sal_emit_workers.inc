// SAL ABI. Records passed by address contain only native words or handles.
typedef struct { int64_t modules, trees, indexes, fragments, imports; _Bool distribute; } EmitProgram;
typedef struct { int64_t entry, triple, shards; } EmitOptions;
typedef struct { int64_t lookup, functions, sections; } EmitCode;
typedef struct { int64_t routine, lookup, entry, shards; } EmitTask;
typedef struct { int64_t demands, definition, prototype, wrapper, name; } EmitResult;

extern _Bool CHECK_ENTRY(nativeEmitResolve)(NativeHeaders *, EmitProgram *, _Bool);
extern _Bool CHECK_ENTRY(nativeExpandModule)(EmitProgram *, const void *);
extern _Bool CHECK_ENTRY(nativeResolveModule)(EmitProgram *, const void *);
extern void CHECK_ENTRY(nativeCollectModule)(EmitProgram *, int64_t, _Bool);
extern _Bool CHECK_ENTRY(nativeIndexModules)(EmitProgram *, _Bool);
extern void CHECK_ENTRY(nativeCollectFragment)(EmitProgram *, int64_t);
extern int64_t CHECK_ENTRY(nativeEmitNextModule)(int64_t *);
extern _Bool CHECK_ENTRY(nativeEmitCheck)(EmitProgram *, const void *);
extern int64_t CHECK_ENTRY(nativeEmitLower)(EmitProgram *, const EmitOptions *, EmitCode *);
extern int64_t CHECK_ENTRY(nativeEmitNextFunction)(int64_t *);
extern _Bool CHECK_ENTRY(nativeEmitRoutine)(const EmitTask *, EmitResult *);
extern int64_t CHECK_ENTRY(nativeEmitAssemble)(EmitCode *, int64_t, int64_t);

typedef struct { char *bytes; int64_t size; } EmitText;
typedef struct { int64_t dimension; EmitText name; } EmitDemand;
typedef struct {
    int64_t handle, count, fragment;
    EmitDemand *demands;
    EmitText definition, prototype, wrapper, name;
} EmitItem;
typedef struct {
    enum { EMIT_CHECK, EMIT_EXPAND, EMIT_RESOLVE } phase;
    const SalSnapshot *snapshot;
    EmitProgram program;
    EmitOptions options;
    EmitCode code;
    EmitItem *items;
    size_t count;
    atomic_size_t next;
} EmitBatch;

static int copy_text(EmitText *out, int64_t handle) {
    out->size = sal_rt_str_len(handle);
    if (!out->size) return !sal_rt_has_arith_error();
    out->bytes = malloc(out->size);
    if (!out->bytes) return 0;
    memcpy(out->bytes, (void *)(intptr_t)sal_rt_str_data(handle), out->size);
    return 1;
}

static int save_plan(EmitItem *item, EmitResult result) {
    item->count = sal_rt_list_len(result.demands);
    if (!item->count) return 1;
    item->demands = calloc(item->count, sizeof(EmitDemand));
    if (!item->demands) return 0;
    for (int64_t index = 0; index < item->count; ++index) {
        int64_t words[2];
        int64_t value = sal_rt_list_get(result.demands, index);
        const void *payload = (void *)(intptr_t)sal_rt_own_data(value);
        if (!payload) return 0;
        memcpy(words, payload, sizeof(words));
        item->demands[index].dimension = words[0];
        if (!copy_text(&item->demands[index].name, words[1])) return 0;
    }
    return 1;
}

static int emit_one(EmitBatch *batch, EmitItem *item) {
    if (!batch->code.lookup) {
        EmitProgram local = batch->program;
        const void *module = (void *)(intptr_t)sal_rt_own_data(item->handle);
        if (!module) return 0;
        if (batch->phase != EMIT_CHECK) {
            int success = batch->phase == EMIT_EXPAND ? CHECK_ENTRY(nativeExpandModule)(&local, module)
                                                      : CHECK_ENTRY(nativeResolveModule)(&local, module);
            item->fragment = local.modules;
            return success;
        }
        if (!CHECK_ENTRY(nativeEmitCheck)(&local, module)) return 0;
        if (local.distribute) item->fragment = local.fragments;
        return 1;
    }
    EmitTask task = {item->handle, batch->code.lookup, batch->options.entry,
                     batch->options.shards};
    EmitResult result = {0};
    int success = CHECK_ENTRY(nativeEmitRoutine)(&task, &result) &&
        save_plan(item, result) && copy_text(&item->name, result.name) &&
        copy_text(&item->definition, result.definition) &&
        copy_text(&item->prototype, result.prototype) && copy_text(&item->wrapper, result.wrapper);
    // Only the independent byte copies above cross the thread boundary.
    nativeTextDrop(result.demands);
    nativeTextDrop(result.definition);
    nativeTextDrop(result.prototype);
    nativeTextDrop(result.wrapper);
    nativeTextDrop(result.name);
    return success;
}

#include "sal_emit_pool.inc"
