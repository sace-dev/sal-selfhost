// The tables of `run_rows::RunRows` in its order, and as many counts from the
// start of `run_join::RunOffsets`: how many rows the runs before have.
enum { RUN_TABLES = 7, RUN_OFFSETS = 9 };
typedef struct { int64_t tables[RUN_TABLES]; } RunRows;
typedef struct { int64_t counts[RUN_OFFSETS]; } RunOffsets;
struct RunPlan {
    RunRows program;
    RunOffsets before[];
};

extern int64_t CHECK_ENTRY(nativeScanRun)(int64_t session, _Bool last);
extern int64_t CHECK_ENTRY(nativeStartJoin)(_Bool strict);
extern _Bool CHECK_ENTRY(nativeJoinScan)(int64_t *join, int64_t scan, RunOffsets *offsets);
extern void CHECK_ENTRY(nativeProgramRows)(int64_t join, RunRows *rows);
extern void CHECK_ENTRY(nativeMovedRows)(int64_t join, int64_t position, RunRows *rows);
extern int64_t CHECK_ENTRY(nativeResolveRun)(int64_t join, int64_t position);
extern void CHECK_ENTRY(nativeAddResolved)(int64_t *join, int64_t position, int64_t resolved);
extern int64_t CHECK_ENTRY(nativeFinishJoin)(int64_t *join);

// Run `index` holds the files whose bytes begin in its share of all bytes.
static void run_task(CheckBatch *batch, size_t index) {
    int64_t session = CHECK_ENTRY(nativeFlatSession)();
    uint64_t total = 0, before = 0;
    for (size_t position = 0; position < batch->count; ++position)
        total += (uint64_t)batch->files[position].bytes + 1;
    for (size_t position = 0; position < batch->count; ++position) {
        CheckFile *file = &batch->files[position];
        size_t owner = (size_t)(before * batch->phase.count / total);
        before += (uint64_t)file->bytes + 1;
        if (owner != index) continue;
        int64_t source = nativeReadFile(file->name, file->length);
        if (!source) {
            atomic_store_explicit(&batch->failed, 1, memory_order_relaxed);
            return;
        }
        CHECK_ENTRY(nativeFlatHeader)(&session, source, file->identifier);
    }
    batch->runs[index] = CHECK_ENTRY(nativeScanRun)(session, index + 1 == batch->phase.count);
}

// Joins the names of all runs and makes room for their rows.
static int plan_runs(CheckBatch *batch, size_t count) {
    struct RunPlan *plan = calloc(1, sizeof(*plan) + (count + 1) * sizeof(*plan->before));
    if (!plan) return 0;
    batch->plan = plan;
    batch->shared = CHECK_ENTRY(nativeStartJoin)(batch->strict);
    for (size_t index = 0; index < count; ++index)
        if (!CHECK_ENTRY(nativeJoinScan)(&batch->shared, batch->runs[index], &plan->before[index + 1]))
            return 0;
    CHECK_ENTRY(nativeProgramRows)(batch->shared, &plan->program);
    for (size_t table = 0; table < RUN_TABLES; ++table)
        if (!sal_rt_list_extend(plan->program.tables[table], plan->before[count].counts[table])) return 0;
    return !sal_rt_has_arith_error();
}

// Row 0 of each table is the same everywhere and already in place. No other
// run has rows where these go.
static void move_task(CheckBatch *batch, size_t index) {
    const struct RunPlan *plan = batch->plan;
    RunRows rows = {0};
    CHECK_ENTRY(nativeMovedRows)(batch->shared, (int64_t)index, &rows);
    for (size_t table = 0; table < RUN_TABLES; ++table)
        (void)sal_rt_list_fill(plan->program.tables[table], plan->before[index].counts[table] + 1,
                               rows.tables[table], 1);
}

static void resolve_task(CheckBatch *batch, size_t index) {
    batch->runs[index] = CHECK_ENTRY(nativeResolveRun)(batch->shared, (int64_t)index);
}

// Threads work on whole runs of files, and between those phases the
// coordinator joins what they found in the order of the files.
static int check_parallel(CheckBatch *batch) {
    size_t count = batch->workers;
    keep_slabs_on_the_heap();
    batch->runs = calloc(count, sizeof(*batch->runs));
    if (!batch->runs || !run_phase(batch, (CheckPhase){run_task, count, 1, 0, 0}) ||
        atomic_load_explicit(&batch->failed, memory_order_relaxed) || !plan_runs(batch, count) ||
        !run_phase(batch, (CheckPhase){move_task, count, 0, 1, 1}) ||
        !run_phase(batch, (CheckPhase){resolve_task, count, 1, 1, 1})) return 0;
    for (size_t index = 0; index < count; ++index)
        CHECK_ENTRY(nativeAddResolved)(&batch->shared, (int64_t)index, batch->runs[index]);
    batch->shared = CHECK_ENTRY(nativeFinishJoin)(&batch->shared);
    if (sal_rt_has_arith_error() || !sal_rt_list_len(batch->shared)) return 0;
    return run_phase(batch, (CheckPhase){files_task, batch->workers, 0, 1, 0}) &&
           !atomic_load_explicit(&batch->failed, memory_order_relaxed);
}

// Every handle except the CLI's own paths lives and dies with this thread.
// A fault here never leaves the caller's arena half updated.
static void *coordinate_check(void *argument) {
    CheckBatch *batch = argument;
    batch->success = check_parallel(batch);
    close_pool(batch);
    free(batch->runs);
    free(batch->plan);
    sal_rt_reset_runtime();
    return NULL;
}
