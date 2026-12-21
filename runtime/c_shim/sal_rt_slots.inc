Slot *sal_slot_pages[PAGE_SIZE];
uint32_t sal_last_slot;
static uint32_t first_free;
static Slot *bump_current, *bump_end;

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

static bool add_slot_page(void) {
    if (sal_last_slot == UINT32_MAX || generation_floor == INT32_MAX)
        return sal_rt_set_trap(1);
    uint32_t page = (sal_last_slot + 1) >> PAGE_SHIFT;
    Slot *start = malloc(PAGE_SIZE * sizeof(Slot));
    if (!start) return sal_rt_set_trap(1);
    sal_slot_pages[page] = start;
    bump_current = start + (page == 0); // Slot zero is never issued.
    bump_end = start + PAGE_SIZE;
    return true;
}

static inline int64_t bind_block(Block *block) {
    uint32_t index = first_free;
    uint32_t generation;
    Slot *slot;
    if (index) {
        slot = slot_at(index);
        first_free = slot->next;
        generation = slot->generation + 1;
    } else {
        if (bump_current == bump_end && !add_slot_page()) return 0;
        slot = bump_current++;
        index = ++sal_last_slot;
        generation = generation_floor + 1;
    }
    highest_generation = generation > highest_generation ? generation : highest_generation;
    *slot = (Slot){.block = block, .generation = generation, .aliases = 0};
    ++live;
    strings += block->kind == STRING;
    return ((int64_t)generation << 32) | index;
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

static inline bool add_alias(Slot *slot) {
    if (slot->aliases == UINT32_MAX) return sal_rt_set_trap(1);
    ++slot->aliases;
    return true;
}

int64_t retain_alias(int64_t handle, Kind kind) {
    Slot *slot = live_slot(handle);
    if (!slot || slot->block->kind != kind) return sal_rt_set_trap(1);
    return add_alias(slot) ? handle : 0;
}

static inline int64_t bind_clone(Block *block) {
    int64_t clone = bind_block(block);
    if (clone) ++block->references;
    return clone;
}

int64_t clone_block(int64_t handle, Kind kind) {
    Block *block = require_block(handle, kind);
    if (!block) return 0;
    return handle < 0 ? handle : bind_clone(block);
}
