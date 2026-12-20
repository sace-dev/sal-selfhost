// Single-threaded bootstrap runtime. A generation protects reused slots from
// stale releases. Copies name the same slot; clones share only its block.
typedef struct {
    Block *block;
    uint32_t generation, next;
    // Aliases share a mutable slot; only distinct slots contribute to CoW.
    size_t aliases;
} Slot;

static Slot *slots;
static size_t capacity;
static uint32_t first_free;
// A generation belongs to a slot, not an allocation anywhere in the arena.
// After freeing the table, restart above every generation it issued.
static uint32_t generation_floor, highest_generation;
static int64_t pending, live, strings;

int64_t sal_rt_set_trap(int64_t code) {
    if (!pending) pending = code >= 1 && code <= 6 ? code : 1;
    return 0;
}

int64_t sal_rt_has_arith_error(void) { return pending; }
int64_t sal_rt_set_arith_error(void) { return sal_rt_set_trap(1); }

int64_t sal_rt_take_arith_error(void) {
    int64_t code = pending;
    pending = 0;
    return code;
}

void sal_rt_abort_on_trap(void) {
    if (pending) {
        fprintf(stderr, "SAL runtime trap %" PRId64 "\n", pending);
        exit(1);
    }
}

int64_t sal_rt_live_allocations(void) { return live; }
int64_t sal_rt_live_strings(void) { return strings; }

static int64_t bind_block(Block *block) {
    if (generation_floor == INT32_MAX) return sal_rt_set_trap(1);
    if (!first_free) {
        size_t count = capacity ? capacity * 2 : 32;
        if (count > UINT32_MAX || count > SIZE_MAX / sizeof(Slot))
            return sal_rt_set_trap(1);
        Slot *grown = realloc(slots, count * sizeof(Slot));
        if (!grown) return sal_rt_set_trap(1);
        slots = grown;
        for (size_t index = count - 1; index > 0 && index >= capacity; --index) {
            slots[index] = (Slot){.generation = generation_floor, .next = first_free};
            first_free = (uint32_t)index;
        }
        capacity = count;
    }
    uint32_t index = first_free;
    first_free = slots[index].next;
    uint32_t generation = slots[index].generation + 1;
    if (generation > highest_generation) highest_generation = generation;
    slots[index] = (Slot){.block = block, .generation = generation};
    ++block->references;
    ++live;
    strings += block->kind == STRING;
    return ((int64_t)generation << 32) | index;
}

Block *lookup(int64_t handle) {
    uint32_t index = (uint32_t)handle;
    if (!index || index >= capacity || slots[index].generation != (uint64_t)handle >> 32)
        return NULL;
    return slots[index].block;
}

Block *require_block(int64_t handle, Kind kind) {
    Block *block = lookup(handle);
    if (block && block->kind == kind) return block;
    sal_rt_set_trap(1);
    return NULL;
}

int64_t new_block(Kind kind, size_t width) {
    Block *block = calloc(1, sizeof(Block));
    if (!block) return sal_rt_set_trap(1);
    block->kind = kind;
    block->width = width;
    int64_t handle = bind_block(block);
    if (!handle) free(block);
    return handle;
}

int64_t retain_alias(int64_t handle, Kind kind) {
    if (!require_block(handle, kind)) return 0;
    Slot *slot = &slots[(uint32_t)handle];
    if (slot->aliases == SIZE_MAX) return sal_rt_set_trap(1);
    ++slot->aliases;
    return handle;
}

int64_t clone_block(int64_t handle, Kind kind) {
    Block *block = require_block(handle, kind);
    return block ? bind_block(block) : 0;
}

bool reserve(Block *block, size_t count) {
    if (count <= block->capacity) return true;
    size_t limit = PTRDIFF_MAX / block->width;
    if (count > limit) return sal_rt_set_trap(1);
    size_t target = block->capacity <= limit / 2 ? block->capacity * 2 : limit;
    if (target < count) target = count;
    void *data = realloc(block->data, target * block->width);
    if (!data) return sal_rt_set_trap(1);
    block->data = data;
    block->capacity = target;
    return true;
}
