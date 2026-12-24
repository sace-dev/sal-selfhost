#ifdef __GLIBC__
#include <malloc.h>
#endif
extern int64_t CHECK_ENTRY(nativeFlatSession)(void);
extern void CHECK_ENTRY(nativeFlatParse)(int64_t *session, int64_t source, uint32_t identifier);
extern _Bool CHECK_ENTRY(nativeFlatCheck)(int64_t *session, _Bool strict, int64_t *hints);
extern void CHECK_ENTRY(nativeFlatHeader)(int64_t *session, int64_t source, uint32_t identifier);
extern int64_t CHECK_ENTRY(nativeFlatWorker)(int64_t shared);
extern _Bool CHECK_ENTRY(nativeFlatFile)(int64_t *worker, int64_t position, int64_t *hints);

// The hints of a check until the command takes them. They have to outlive the
// memory of the worker that found them.
static struct { pthread_mutex_t lock; char *rows; size_t length; } kept_hints = {PTHREAD_MUTEX_INITIALIZER, NULL, 0};

static void keep_hints(int64_t hints) {
    size_t length = (size_t)sal_rt_str_len(hints);
    if (!length) return;
    pthread_mutex_lock(&kept_hints.lock);
    char *rows = realloc(kept_hints.rows, kept_hints.length + length);
    if (!rows) abort();
    memcpy(rows + kept_hints.length, (const char *)(intptr_t)sal_rt_str_data(hints), length);
    kept_hints.rows = rows;
    kept_hints.length += length;
    pthread_mutex_unlock(&kept_hints.lock);
}

int64_t nativeTakeHints(void) {
    int64_t hints = text(kept_hints.rows ? kept_hints.rows : "", (int64_t)kept_hints.length);
    free(kept_hints.rows);
    kept_hints.rows = NULL;
    kept_hints.length = 0;
    return hints;
}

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
    int64_t hints = text("", 0);
    int success = session && CHECK_ENTRY(nativeFlatCheck)(&session, batch->strict, &hints) && !sal_rt_has_arith_error();
    keep_hints(hints);
    return success;
}

// One task per worker, whose copy of the index lasts for all files that it
// takes. The first error ends the phase, since nobody reads the others.
static void files_task(CheckBatch *batch, size_t index) {
    (void)index;
    int64_t worker = CHECK_ENTRY(nativeFlatWorker)(batch->shared), hints = text("", 0);
    while (!atomic_load_explicit(&batch->failed, memory_order_relaxed) && !sal_rt_has_arith_error()) {
        size_t next = atomic_fetch_add_explicit(&batch->taken, 1, memory_order_relaxed);
        if (next >= batch->count) break;
        if (!CHECK_ENTRY(nativeFlatFile)(&worker, batch->dispatch[next] - batch->files, &hints))
            atomic_store_explicit(&batch->failed, 1, memory_order_relaxed);
    }
    keep_hints(hints);
}

// Every slab of an arena is one large block. By default each of them is mapped
// and unmapped on its own, and all threads queue for the address space.
static void keep_slabs_on_the_heap(void) {
#ifdef __GLIBC__
    (void)mallopt(M_MMAP_THRESHOLD, 32 << 20);
    (void)mallopt(M_TOP_PAD, 4 << 20);
#endif
}
