// Single-threaded bootstrap runtime. A generation protects reused slots from
// stale releases. Copies name the same slot; clones share only its block.
typedef struct {
    Block *block;
    uint32_t generation;
    union { uint32_t next, aliases; };
} Slot;
_Static_assert(sizeof(Slot) == 16, "slot table stride");

enum { PAGE_SIZE = 65536 };
static Slot *pages[PAGE_SIZE];
static uint32_t first_free, last_slot;

static Slot *slot_at(uint32_t index) {
    return &pages[index / PAGE_SIZE][index % PAGE_SIZE];
}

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
    uint32_t index = first_free;
    uint32_t generation;
    if (index) {
        Slot *slot = slot_at(index);
        first_free = slot->next;
        generation = slot->generation + 1;
    } else {
        if (last_slot == UINT32_MAX) return sal_rt_set_trap(1);
        index = last_slot + 1;
        Slot **page = &pages[index / PAGE_SIZE];
        if (!*page) {
            *page = malloc(PAGE_SIZE * sizeof(Slot));
            if (!*page) return sal_rt_set_trap(1);
        }
        last_slot = index;
        generation = generation_floor + 1;
    }
    if (generation > highest_generation) highest_generation = generation;
    *slot_at(index) = (Slot){.block = block, .generation = generation, .aliases = 0};
    ++block->references;
    ++live;
    strings += block->kind == STRING;
    return ((int64_t)generation << 32) | index;
}

Block *lookup(int64_t handle) {
    uint32_t index = (uint32_t)handle;
    if (!index || index > last_slot) return NULL;
    Slot *slot = slot_at(index);
    return slot->generation == (uint64_t)handle >> 32 ? slot->block : NULL;
}

Block *require_block(int64_t handle, Kind kind) {
    Block *block = lookup(handle);
    if (block && block->kind == kind) return block;
    sal_rt_set_trap(1);
    return NULL;
}

static int64_t bind_new(Block *block) {
    if (!block) return 0;
    int64_t handle = bind_block(block);
    if (!handle) recycle(block);
    return handle;
}

int64_t new_block(Kind kind, size_t width) {
    return bind_new(allocate_block(kind, width, 0));
}

int64_t retain_alias(int64_t handle, Kind kind) {
    if (!require_block(handle, kind)) return 0;
    Slot *slot = slot_at((uint32_t)handle);
    if (slot->aliases == UINT32_MAX) return sal_rt_set_trap(1);
    ++slot->aliases;
    return handle;
}

int64_t clone_block(int64_t handle, Kind kind) {
    Block *block = require_block(handle, kind);
    return block ? bind_block(block) : 0;
}
