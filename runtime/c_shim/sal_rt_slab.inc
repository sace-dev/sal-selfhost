// All cells are 16-byte aligned for Decimal. Large cells get a slab of their
// own. Only reset returns slabs to libc, even when the last handle drops.
enum { SLAB_BYTES = 256 * 1024 };
typedef struct Slab {
    struct Slab *previous;
    size_t remaining;
} Slab;

typedef struct {
    Slab *head;
    void *spare;
} Arena;

const size_t inline_bytes[] = {0, 16, 32, 48, 64, 128, 256, 512, 1024, 2048};
static Arena cells[sizeof(inline_bytes) / sizeof(inline_bytes[0])];
static Arena backing[64];

static void *bump_cell(Arena *arena, size_t stride) {
    Slab *slab = arena->head;
    if (!slab || slab->remaining < stride) {
        size_t bytes = sizeof(Slab) + stride;
        if (bytes < SLAB_BYTES) bytes = SLAB_BYTES;
        slab = malloc(bytes);
        if (!slab) return NULL;
        *slab = (Slab){arena->head, bytes - sizeof(Slab)};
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

static inline size_t cell_group(size_t bytes) {
    if (bytes <= 64) return (bytes + 15) >> 4;
    if (bytes > 2048) return 0;
    return 5 + (bytes > 128) + (bytes > 256) + (bytes > 512) + (bytes > 1024);
}

static inline Block *allocate_block(Kind kind, size_t width, size_t bytes) {
    size_t group = cell_group(bytes);
    Block *block = take_cell(&cells[group], sizeof(Block) + inline_bytes[group]);
    if (!block) {
        sal_rt_set_trap(1);
        return NULL;
    }
    *block = (Block){.kind = kind, .width = width, .group = group, .references = 1,
                     .data = group ? block + 1 : NULL};
    return block;
}

static inline void recycle(Block *block) {
    if (block->data && block->data != block + 1) free_data(block);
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
