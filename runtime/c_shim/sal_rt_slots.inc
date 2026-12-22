_Thread_local Slot *sal_slot_pages[PAGE_SIZE];
_Thread_local uint32_t sal_last_slot;
static _Thread_local uint32_t first_free;
static _Thread_local Slot *bump_current, *bump_end;

// A generation belongs to a slot, not an allocation anywhere in the arena.
// After freeing the table, restart above every generation it issued.
static _Thread_local uint32_t generation_floor, highest_generation;

static bool add_slot_page(void) {
    if (sal_last_slot == (frozen_snapshot ? INT32_MAX : UINT32_MAX) || generation_floor == INT32_MAX)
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
        generation = slot->generation;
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
    if (frozen_snapshot) index |= UINT32_C(1) << 31;
    return ((int64_t)generation << 32) | index;
}

static inline bool add_alias(Slot *slot) {
    if (slot->aliases == UINT32_MAX) return true;
    if (slot->aliases == UINT32_MAX - 1) return sal_rt_set_trap(1);
    ++slot->aliases;
    return true;
}

int64_t retain_alias(int64_t handle, Kind kind) {
    if (!handle && kind != STRING) return 0;
    Slot *slot = match_slot(handle);
    if (!slot) return kind == STRING ? sal_rt_set_trap(1) : 0;
    if (slot->block && slot->block->kind != kind) return sal_rt_set_trap(1);
    return add_alias(slot) ? handle : 0;
}

static inline void redirect(int64_t handle, Block *copy) {
    slot_at(local_index(handle))->block = copy;
}

static void clear_storage(void) {
    for (size_t page = 0; page <= (sal_last_slot >> PAGE_SHIFT); ++page) {
        free(sal_slot_pages[page]);
        sal_slot_pages[page] = NULL;
    }
    bump_current = bump_end = NULL;
    sal_last_slot = first_free = 0;
    generation_floor = highest_generation;
}

static inline void free_slot(Slot *slot, uint32_t index) {
    slot->block = NULL;
    if (slot->generation < INT32_MAX) {
        ++slot->generation;
        slot->next = first_free;
        first_free = index;
    } else {
        slot->generation = 0;
    }
}

int64_t sal_rt_handle_release(int64_t handle, int64_t keep) {
    if (handle <= 0 || handle == keep) return 0;
    Slot *slot = match_slot(handle);
    if (!slot) return 0;
    if (slot->aliases == UINT32_MAX) return 1;
    if (slot->aliases) { --slot->aliases; return 1; }
    Block *block = slot->block;
    free_slot(slot, local_index(handle));
    if (!block) return 1;
    strings -= block->kind == STRING;
    --live;
    if (block->references == UINT32_MAX || --block->references) return 1;
    destroy_block(block);
    return 1;
}

int64_t drop_block(int64_t handle, Kind kind) {
    bool strict = kind == LIST || kind == MAP;
    Slot *slot = match_slot(handle);
    if (!slot) return strict ? sal_rt_set_trap(1) : 0;
    Block *block = slot->block;
    if (block && block->kind != kind) return sal_rt_set_trap(1);
    if (kind == OWN) return sal_rt_handle_release(handle, 0);
    if (slot->aliases == UINT32_MAX) return 1;
    slot->block = NULL;
    if (slot->aliases) --slot->aliases;
    else free_slot(slot, local_index(handle));
    if (!block) return strict ? sal_rt_set_trap(1) : 0;
    strings -= block->kind == STRING;
    --live;
    if (block->references != UINT32_MAX && !--block->references) destroy_block(block);
    return 1;
}
