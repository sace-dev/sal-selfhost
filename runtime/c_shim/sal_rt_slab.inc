// Each cell has a 32-byte header and 0..64 inline bytes, aligned for Decimal.
// Reuse dead cells within each size class. Slab tails need no initialization.
enum { QUANTUM = 16, CLASSES = 5, SLAB_BYTES = 256 * 1024 };
typedef struct Slab {
    struct Slab *previous;
    size_t used;
} Slab;

typedef struct {
    Slab *head;
    Block *spare;
} Arena;

static Arena arenas[CLASSES];

static Block *allocate_block(Kind kind, size_t width, size_t bytes) {
    size_t group = bytes > (CLASSES - 1) * QUANTUM ? 0 : (bytes + QUANTUM - 1) / QUANTUM;
    Arena *arena = &arenas[group];
    Block *block = arena->spare;
    if (block) {
        arena->spare = block->data;
    } else {
        size_t stride = sizeof(Block) + group * QUANTUM;
        Slab *slab = arena->head;
        if (!slab || slab->used + stride > SLAB_BYTES) {
            slab = malloc(SLAB_BYTES);
            if (!slab) {
                sal_rt_set_trap(1);
                return NULL;
            }
            *slab = (Slab){arena->head, sizeof(Slab)};
            arena->head = slab;
        }
        block = (Block *)((char *)slab + slab->used);
        slab->used += stride;
    }
    *block = (Block){.kind = kind, .width = width, .group = group};
    if (group) block->data = block + 1;
    return block;
}

// Only overflow buffers carry links. A bulk reset visits these and the slabs,
// never individual inline values or handles.
static Buffer *buffers;

void free_data(Block *block) {
    if (!block->data || block->data == block + 1) return;
    Buffer *buffer = (Buffer *)block->data - 1;
    if (buffer->next) buffer->next->previous = buffer->previous;
    if (buffer->previous) buffer->previous->next = buffer->next;
    else buffers = buffer->next;
    free(buffer->index);
    free(buffer);
}

static void recycle(Block *block) {
    free_data(block);
    Arena *arena = &arenas[block->group];
    block->data = arena->spare;
    arena->spare = block;
}

static void free_arenas(void) {
    while (buffers) {
        Buffer *next = buffers->next;
        free(buffers->index);
        free(buffers);
        buffers = next;
    }
    for (size_t group = 0; group < CLASSES; ++group) {
        Slab *slab = arenas[group].head;
        while (slab) {
            Slab *previous = slab->previous;
            free(slab);
            slab = previous;
        }
        arenas[group] = (Arena){0};
    }
}

bool reserve(Block *block, size_t count) {
    bool external = block->data && block->data != block + 1;
    Buffer *old = external ? (Buffer *)block->data - 1 : NULL;
    size_t capacity = old ? old->capacity : block->group * QUANTUM / block->width;
    if (count <= capacity) return true;
    size_t limit = (PTRDIFF_MAX - sizeof(Buffer)) / block->width;
    if (count > limit) return sal_rt_set_trap(1);
    size_t target = capacity <= limit / 2 ? capacity * 2 : limit;
    if (target < count) target = count;
    Buffer *buffer = realloc(old, sizeof(Buffer) + target * block->width);
    if (!buffer) return sal_rt_set_trap(1);
    if (!external) {
        *buffer = (Buffer){.next = buffers};
        if (block->length) memcpy(buffer + 1, block->data, block->length * block->width);
    }
    if (buffer->previous) buffer->previous->next = buffer;
    else buffers = buffer;
    if (buffer->next) buffer->next->previous = buffer;
    buffer->capacity = target;
    block->data = buffer + 1;
    return true;
}
