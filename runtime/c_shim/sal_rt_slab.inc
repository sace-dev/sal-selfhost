// All cells are 16-byte aligned for Decimal. Large cells get a slab of their
// own. Only reset returns slabs to libc, even when the last handle drops.
enum { SLAB_BYTES = 256 * 1024 };
typedef struct Slab {
    struct Slab *previous;
    size_t remaining;
#ifndef SAL_RT_CHECKED_SLOTS
    struct Slab *next_bucket;
    size_t stride;
    _Alignas(16) uint64_t epoch;
    size_t bytes;
#endif
} Slab;

typedef struct {
    Slab *head;
    void *spare;
    bool has_private, rewindable;
} Arena;

const size_t inline_bytes[] = {0, 16, 32, 48, 64, 128, 256, 512, 1024, 2048};
static _Thread_local Arena cells[sizeof(inline_bytes) / sizeof(inline_bytes[0])];
static _Thread_local Arena backing[64];

#ifndef SAL_RT_CHECKED_SLOTS
// Only the untyped map-key ABI needs to distinguish pointers from integers.
enum { SLAB_BUCKETS = 4096 };
static _Thread_local Slab *handle_slabs[SLAB_BUCKETS];

static inline void index_slab(Slab *slab, size_t stride) {
    size_t bucket = (uintptr_t)slab / SLAB_BYTES % SLAB_BUCKETS;
    slab->next_bucket = handle_slabs[bucket];
    slab->stride = stride;
    handle_slabs[bucket] = slab;
}
#endif

#include "sal_rt_arena.inc"

static Slab *SAL_COLD block_alloc_slow(Arena *arena, size_t stride, bool indexed) {
#ifndef SAL_RT_CHECKED_SLOTS
    if (arena->rewindable) return arena_alloc_slow(arena, stride);
#endif
    size_t bytes = sizeof(Slab) + stride;
    if (bytes < SLAB_BYTES) bytes = SLAB_BYTES;
    Slab *slab = malloc(bytes);
    if (!slab) {
        if (indexed) sal_rt_set_trap(1);
        return NULL;
    }
    *slab = (Slab){.previous = arena->head, .remaining = bytes - sizeof(Slab)};
    arena->head = slab;
#ifndef SAL_RT_CHECKED_SLOTS
    slab->bytes = bytes;
    if (indexed) index_slab(slab, stride);
#endif
    return slab;
}

// A dead cell holds its freelist link in the first pointer-sized word.
static inline void *take_cell(Arena *arena, size_t stride, bool indexed) {
    void *cell = arena->spare;
    if (cell) {
        memcpy(&arena->spare, cell, sizeof(cell));
        return cell;
    }
    Slab *slab = arena->head;
    if (SAL_UNLIKELY(!slab || slab->remaining < stride)) {
        slab = block_alloc_slow(arena, stride, indexed);
        if (!slab) return NULL;
    }
    slab->remaining -= stride;
    cell = (char *)(slab + 1) + slab->remaining;
#ifdef SAL_ADDRESS_SANITIZER
    if (arena->rewindable) ASAN_UNPOISON_MEMORY_REGION(cell, stride);
#endif
    return cell;
}

static inline void put_cell(Arena *arena, void *cell) {
    memcpy(cell, &arena->spare, sizeof(cell));
    arena->spare = cell;
}

static inline size_t cell_group(size_t bytes) {
    if (bytes <= 64) return (bytes + 15) >> 4;
    if (bytes > 2048) return 0;
    // Classes 5..9 double from 128 to 2048. Index by 128-byte interval.
    static const uint8_t groups[] = {5, 6, 7, 7, 8, 8, 8, 8, 9, 9, 9, 9, 9, 9, 9, 9};
    return groups[(bytes - 1) >> 7];
}

static inline Block *allocate_block(Kind kind, size_t width, size_t bytes) {
    // Inline byte buffers include one terminator. External buffers start
    // empty so grow_buffer never copies an uninitialized payload.
    size_t group = cell_group(bytes);
    if (kind == BYTES && group == 1) group = 2;
    size_t stride = sizeof(Block) + inline_bytes[group];
    bool bump = worker_eligible(kind);
    Block *block = take_cell(block_arena(group, bump), stride, true);
    if (SAL_UNLIKELY(!block)) return NULL;
    *block = (Block){.flags = bump ? SAL_FLAG_BUMP : 0, .kind = kind,
                     .width = width, .group = group, .references = 1,
                     .data = group ? block + 1 : NULL, .length = group ? bytes - 1 : 0};
    return block;
}

#include "sal_rt_private.inc"

static inline void recycle(Block *block) {
    if (block->flags & SAL_FLAG_PRIVATE) sal_rt_zeroize_mem((intptr_t)block->data, block->length);
    if (block->data && block->data != block + 1) free_data(block);
    block->references = 0;
    put_cell(block_arena(block->group, block->flags & SAL_FLAG_BUMP), block);
}

#include "sal_rt_free.inc"
