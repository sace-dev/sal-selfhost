// Only fresh, isolated direct workers rewind their allocation cursors.
// Keep the owning chains across tasks, but never carry over the free lists.
#ifndef SAL_RT_CHECKED_SLOTS
#include "sal_rt_asan.h"

enum { SLAB_BUCKETS = 4096 };
static _Thread_local Slab *worker_slabs[SLAB_BUCKETS];
static _Thread_local struct {
    Arena classes[CELL_CLASSES];
    Slab *first[CELL_CLASSES];
    uint64_t epoch;
} worker;

static inline bool rewinds_cells(void) { return worker.epoch; }

void sal_rt_worker_arena_begin(void) {
    if (!frozen_snapshot || worker.epoch || sal_rt_live_allocations()) {
        sal_rt_set_trap(1);
        return;
    }
    worker.epoch = 1;
    for (size_t group = 0; group < CELL_CLASSES; ++group)
        worker.classes[group].rewindable = true;
}

static inline bool worker_eligible(Kind kind) {
    // The ABI has no redaction bit for Own or Bytes. Exclude those and private strings.
    const unsigned eligible = (1u << STRING) | (1u << LIST) | (1u << MAP) |
                              (1u << DECIMAL) | (1u << POOL);
    return worker.epoch && ((eligible >> kind) & 1u);
}

static inline Arena *block_arena(size_t group, bool bump) {
    return bump ? &worker.classes[group] : &cells[group];
}

static void index_chunk(Slab *slab) {
    size_t bucket = (uintptr_t)slab / SLAB_BYTES % SLAB_BUCKETS;
    slab->next_bucket = worker_slabs[bucket];
    worker_slabs[bucket] = slab;
}

static Slab *next_chunk(Arena *pool, size_t stride) {
    size_t group = (size_t)(pool - worker.classes);
    Slab **link = pool->head ? &pool->head->previous : &worker.first[group];
    if (!*link) {
        // Cap growth at one index bucket so key lookup still probes two buckets.
        size_t bytes = pool->head ? pool->head->bytes * 2 : 4 * 1024;
        if (bytes > SLAB_BYTES) bytes = SLAB_BYTES;
        Slab *slab = malloc(bytes);
        if (!slab) {
            sal_rt_set_trap(1);
            return NULL;
        }
        *slab = (Slab){.bytes = bytes, .stride = stride};
        index_chunk(slab);
        *link = slab;
    }
    pool->head = *link;
    atomic_store_explicit(&pool->head->remaining, pool->head->bytes - sizeof(Slab), memory_order_relaxed);
    pool->head->epoch = worker.epoch;
    return pool->head;
}

void sal_rt_worker_arena_reset(void) {
    if (!worker.epoch) return;
    for (size_t group = 0; group < CELL_CLASSES; ++group) {
        worker.classes[group].head = NULL;
        worker.classes[group].spare = NULL;
#ifdef SAL_ADDRESS_SANITIZER
        Slab *slab = worker.first[group];
        while (slab && slab->epoch == worker.epoch) {
            ASAN_POISON_MEMORY_REGION(slab + 1, slab->bytes - sizeof(Slab));
            slab = slab->previous;
        }
#endif
    }
    ++worker.epoch;
}

static void free_worker_chunks(void) {
    if (!worker.epoch) return;
    for (size_t group = 0; group < CELL_CLASSES; ++group) {
        Slab *slab = worker.first[group];
        while (slab) {
            Slab *next = slab->previous;
            free(slab);
            slab = next;
        }
    }
    memset(&worker, 0, sizeof(worker));
    memset(worker_slabs, 0, sizeof(worker_slabs));
}
#else
static inline bool worker_eligible(Kind kind) { (void)kind; return false; }
static inline Arena *block_arena(size_t group, bool bump) {
    (void)bump;
    return &cells[group];
}
static inline Slab *next_chunk(Arena *pool, size_t stride) {
    (void)pool, (void)stride;
    return NULL;
}
static inline bool rewinds_cells(void) { return false; }
static inline void free_worker_chunks(void) {}
#endif
