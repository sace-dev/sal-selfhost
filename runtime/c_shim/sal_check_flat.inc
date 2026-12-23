#ifdef __GLIBC__
#include <malloc.h>
#endif
extern int64_t CHECK_ENTRY(nativeFlatSession)(void);
extern void CHECK_ENTRY(nativeFlatParse)(int64_t *session, int64_t source, uint32_t identifier);
extern _Bool CHECK_ENTRY(nativeFlatCheck)(int64_t *session, _Bool strict);
extern void CHECK_ENTRY(nativeFlatHeader)(int64_t *session, int64_t source, uint32_t identifier);
extern void CHECK_ENTRY(nativeFlatJoin)(int64_t *session, int64_t later);
extern int64_t CHECK_ENTRY(nativeFlatIndex)(int64_t *session, _Bool strict);
extern int64_t CHECK_ENTRY(nativeFlatWorker)(int64_t shared);
extern _Bool CHECK_ENTRY(nativeFlatFile)(int64_t *worker, int64_t position);

// A session with all files in full, or 0 if one can't be read.
static int64_t parse_files(CheckBatch *batch) {
    int64_t session = CHECK_ENTRY(nativeFlatSession)();
    for (size_t index = 0; index < batch->count; ++index) {
        CheckFile *file = &batch->files[index];
        int64_t source = nativeReadFile(file->name, file->length);
        if (!source) return 0;
        CHECK_ENTRY(nativeFlatParse)(&session, source, file->identifier);
    }
    return session;
}

// One pass on the thread of the command: no pool, no merge, no copies.
static int check_serial(CheckBatch *batch) {
    int64_t session = parse_files(batch);
    return session && CHECK_ENTRY(nativeFlatCheck)(&session, batch->strict) && !sal_rt_has_arith_error();
}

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
    batch->runs[index] = session;
}

// One task per worker, whose copy of the index lasts for all files that it
// takes. The first error ends the phase, since nobody reads the others.
static void files_task(CheckBatch *batch, size_t index) {
    (void)index;
    int64_t worker = CHECK_ENTRY(nativeFlatWorker)(batch->shared);
    while (!atomic_load_explicit(&batch->failed, memory_order_relaxed) && !sal_rt_has_arith_error()) {
        size_t next = atomic_fetch_add_explicit(&batch->taken, 1, memory_order_relaxed);
        if (next >= batch->count) return;
        if (!CHECK_ENTRY(nativeFlatFile)(&worker, batch->dispatch[next] - batch->files))
            atomic_store_explicit(&batch->failed, 1, memory_order_relaxed);
    }
}

// Every slab of an arena is one large block. By default each of them is mapped
// and unmapped on its own, and all threads queue for the address space.
static void keep_slabs_on_the_heap(void) {
#ifdef __GLIBC__
    (void)mallopt(M_MMAP_THRESHOLD, 32 << 20);
    (void)mallopt(M_TOP_PAD, 4 << 20);
#endif
}

static int check_parallel(CheckBatch *batch) {
    keep_slabs_on_the_heap();
    batch->runs = calloc(batch->workers, sizeof(*batch->runs));
    if (!batch->runs || !run_phase(batch, (CheckPhase){run_task, batch->workers, 1, 0}) ||
        atomic_load_explicit(&batch->failed, memory_order_relaxed)) return 0;
    for (size_t index = 1; index < batch->workers; ++index)
        CHECK_ENTRY(nativeFlatJoin)(&batch->runs[0], batch->runs[index]);
    batch->shared = CHECK_ENTRY(nativeFlatIndex)(&batch->runs[0], batch->strict);
    if (sal_rt_has_arith_error() || !sal_rt_list_len(batch->shared)) return 0;
    return run_phase(batch, (CheckPhase){files_task, batch->workers, 0, 1}) &&
           !atomic_load_explicit(&batch->failed, memory_order_relaxed);
}

// Every handle except the CLI's own paths lives and dies with this thread.
// A fault here never leaves the caller's arena half updated.
static void *coordinate_check(void *argument) {
    CheckBatch *batch = argument;
    batch->success = check_parallel(batch);
    close_pool(batch);
    free(batch->runs);
    sal_rt_reset_runtime();
    return NULL;
}
