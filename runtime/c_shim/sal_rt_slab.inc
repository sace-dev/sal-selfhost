// All cells are 16-byte aligned for Decimal. Large cells get a slab of their
// own. Only a reset or the end of a thread returns slabs to libc.
#include "sal_rt_owner.inc"
enum { SLAB_BYTES = 256 * 1024, OPENED_BYTES = 16 * 1024 };
typedef struct Slab {
    struct Slab *previous;
    SalOwner *owner;
    // Bytes not handed out yet. Key lookup on another thread reads it too.
    _Atomic size_t remaining;
    size_t stride, bytes;
    // Its place in local.arenas, and cells found free as the thread ends.
    uint16_t home, unused;
    uint32_t closed; // Bytes at the bottom that no cell may come from yet.
    // Only for the smaller chunks of worker arenas, which are not aligned.
    struct Slab *next_bucket;
    uint64_t epoch;
} Slab;
_Static_assert(sizeof(Slab) % 16 == 0, "cells keep the alignment of the slab");

const size_t inline_bytes[] = {0, 16, 32, 48, 64, 128, 256, 512, 1024, 2048};
_Static_assert(sizeof(inline_bytes) / sizeof(inline_bytes[0]) == CELL_CLASSES, "one arena per class");

// Every cell starts within the first SLAB_BYTES of its slab, even a large one.
static inline Slab *slab_of(void *cell) {
    return (Slab *)((uintptr_t)cell & ~(uintptr_t)(SLAB_BYTES - 1));
}

static inline SalOwner *home_owner(Block *block) {
    return load_flags(block) & SAL_FLAG_BUMP ? local.owner : slab_of(block)->owner;
}

static inline size_t unissued(Slab *slab) {
    return atomic_load_explicit(&slab->remaining, memory_order_relaxed);
}

#include "sal_rt_registry.inc"
#include "sal_rt_arena.inc"

static inline void *issue_cell(Arena *arena, Slab *slab, size_t stride) {
    size_t remaining = unissued(slab) - stride;
    atomic_store_explicit(&slab->remaining, remaining, memory_order_relaxed);
    char *cell = (char *)(slab + 1) + remaining;
#ifdef SAL_ADDRESS_SANITIZER
    if (arena->rewindable) ASAN_UNPOISON_MEMORY_REGION(cell, stride);
#else
    (void)arena;
#endif
    return cell;
}

// A dead cell holds its freelist link in the first pointer-sized word.
static inline void *reuse_cell(Arena *arena) {
    void *cell = arena->spare;
    memcpy(&arena->spare, cell, sizeof(cell));
    return cell;
}

static inline void put_cell(Arena *arena, void *cell) {
    memcpy(cell, &arena->spare, sizeof(cell));
    arena->spare = cell;
}

// On workers a slab opens in steps from the top. Before each, cells that came
// back from other threads are used again, so pages below stay untouched until
// then. Plain threads are few, and spawn about 5% slower with so few cells.
static bool open_slab(Slab *slab, size_t stride) {
    size_t remaining = unissued(slab), needed = stride + OPENED_BYTES;
    if (remaining < stride) return false;
    bool in_steps = local.roaming & MOVES_FIBERS;
    slab->closed = in_steps && remaining > needed ? (uint32_t)(remaining - needed) : 0;
    return true;
}

static Slab *new_slab(Arena *arena, size_t stride) {
    size_t home = (size_t)(arena - local.arenas), bytes = sizeof(Slab) + stride;
    bool holds_data = home >= CELL_CLASSES && home != HANDLE_HOME;
    if (bytes < SLAB_BYTES) bytes = SLAB_BYTES;
    void *memory = NULL;
    if (ensure_owner() && !posix_memalign(&memory, SLAB_BYTES, bytes)) {
        Slab *slab = memory;
        *slab = (Slab){.previous = arena->head, .owner = local.owner, .stride = stride,
                       .bytes = bytes, .home = (uint16_t)home, .remaining = bytes - sizeof(Slab)};
        open_slab(slab, stride);
        if (holds_data || register_slab(slab)) return arena->head = slab;
        free(slab);
    }
    // Callers that need data report the failure themselves.
    if (!holds_data) sal_rt_set_trap(1);
    return NULL;
}

static bool drain_remote(void);

static void *SAL_COLD refill_cell(Arena *arena, size_t stride) {
    if (!arena->rewindable && drain_remote() && arena->spare) return reuse_cell(arena);
    Slab *slab = arena->head;
    if (arena->rewindable) slab = next_chunk(arena, stride);
    else if (!slab || !open_slab(slab, stride)) slab = new_slab(arena, stride);
    return slab ? issue_cell(arena, slab, stride) : NULL;
}

static inline void *take_cell(Arena *arena, size_t stride) {
    if (arena->spare) return reuse_cell(arena);
    Slab *slab = arena->head;
    if (SAL_UNLIKELY(!slab || unissued(slab) < slab->closed + stride)) return refill_cell(arena, stride);
    return issue_cell(arena, slab, stride);
}

// Return a cell to the thread it came from. Only a foreign one costs atomics.
static inline void give_cell(size_t home, void *cell) {
    SalOwner *owner = slab_of(cell)->owner;
    if (SAL_LIKELY(owner == local.owner)) put_cell(&local.arenas[home], cell);
    else remote_free(owner, home == HANDLE_HOME ? &owner->remote_cells : &owner->remote_blocks, cell);
}

#include "sal_rt_blocks.inc"
