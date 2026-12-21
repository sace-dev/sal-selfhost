// All cells are 16-byte aligned for Decimal. Large cells get a slab of their
// own. Only reset returns slabs to libc, even when the last handle drops.
enum { SLAB_BYTES = 256 * 1024 };
typedef struct Slab {
    struct Slab *previous;
    size_t remaining;
#ifndef SAL_RT_CHECKED_SLOTS
    struct Slab *next_bucket;
    size_t stride;
#endif
} Slab;

typedef struct {
    Slab *head;
    void *spare;
} Arena;

const size_t inline_bytes[] = {0, 16, 32, 48, 64, 128, 256, 512, 1024, 2048};
static _Thread_local Arena cells[sizeof(inline_bytes) / sizeof(inline_bytes[0])];
static _Thread_local Arena backing[64];

static void *bump_cell(Arena *arena, size_t stride) {
    Slab *slab = arena->head;
    if (!slab || slab->remaining < stride) {
        size_t bytes = sizeof(Slab) + stride;
        if (bytes < SLAB_BYTES) bytes = SLAB_BYTES;
        slab = malloc(bytes);
        if (!slab) return NULL;
        *slab = (Slab){.previous = arena->head, .remaining = bytes - sizeof(Slab)};
        arena->head = slab;
    }
    slab->remaining -= stride;
    return (char *)(slab + 1) + slab->remaining;
}

// A dead cell holds its freelist link in the first pointer-sized word.
static inline void *take_cell(Arena *arena, size_t stride) {
    void *cell = arena->spare;
    if (!cell) return bump_cell(arena, stride);
    memcpy(&arena->spare, cell, sizeof(cell));
    return cell;
}

static inline void put_cell(Arena *arena, void *cell) {
    memcpy(cell, &arena->spare, sizeof(cell));
    arena->spare = cell;
}

#ifndef SAL_RT_CHECKED_SLOTS
// Only the untyped map-key ABI needs to distinguish pointers from integers.
// Index entire fixed-size handle slabs once, never individual allocations.
enum { SLAB_BUCKETS = 4096 };
static _Thread_local Slab *handle_slabs[SLAB_BUCKETS];
#endif

static inline void *take_handle(Arena *arena, size_t stride) {
#ifdef SAL_RT_CHECKED_SLOTS
    return take_cell(arena, stride);
#else
    if (arena->spare) return take_cell(arena, stride);
    Slab *previous = arena->head;
    void *value = bump_cell(arena, stride);
    Slab *slab = arena->head;
    if (slab != previous) {
        size_t bucket = (uintptr_t)slab / SLAB_BYTES % SLAB_BUCKETS;
        slab->next_bucket = handle_slabs[bucket];
        slab->stride = stride;
        handle_slabs[bucket] = slab;
    }
    return value;
#endif
}

static inline size_t cell_group(size_t bytes) {
    if (bytes <= 64) return (bytes + 15) >> 4;
    if (bytes > 2048) return 0;
    return 5 + (bytes > 128) + (bytes > 256) + (bytes > 512) + (bytes > 1024);
}

static inline Block *allocate_block(Kind kind, size_t width, size_t bytes) {
    // Inline byte buffers include one terminator. External buffers start
    // empty so grow_buffer never copies an uninitialized payload.
    size_t group = cell_group(kind == BYTES && bytes && bytes < 32 ? 32 : bytes);
    Block *block = take_handle(&cells[group], sizeof(Block) + inline_bytes[group]);
    if (!block) {
        sal_rt_set_trap(1);
        return NULL;
    }
    *block = (Block){.kind = kind, .width = width, .group = group, .references = 1,
                     .data = group ? block + 1 : NULL, .length = group ? bytes - 1 : 0};
    return block;
}

static inline void recycle(Block *block) {
    if (block->data && block->data != block + 1) free_data(block);
    block->references = 0;
    put_cell(&cells[block->group], block);
}

static void free_arena(Arena *arena) {
    Slab *slab = arena->head;
    while (slab) {
        Slab *previous = slab->previous;
        free(slab);
        slab = previous;
    }
    *arena = (Arena){0};
}

static void free_arenas(void) {
    for (size_t group = 0; group < sizeof(cells) / sizeof(cells[0]); ++group)
        free_arena(&cells[group]);
    for (size_t group = 0; group < sizeof(backing) / sizeof(backing[0]); ++group)
        free_arena(&backing[group]);
}
