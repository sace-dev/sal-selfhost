_Atomic(SlotPage *) sal_slot_pages[PAGE_SIZE];
static _Thread_local SlotPage *slot_page;
static _Thread_local uint32_t first_free, generation_floor, highest_generation;
_Static_assert(offsetof(Slot, block) == 0 && offsetof(Slot, generation) == 8 && offsetof(Slot, next) == 12 &&
                   offsetof(SlotPage, previous) == 0 && offsetof(SlotPage, owner) == 8 &&
                   offsetof(SlotPage, number) == 16 && offsetof(SlotPage, issued) == 20 &&
                   offsetof(SlotPage, exhausted) == 24 && offsetof(SlotPage, unused) == 28 &&
                   offsetof(SlotPage, floor) == 32 && offsetof(SlotPage, vacant) == 36 &&
                   offsetof(SlotPage, roaming) == 37 && offsetof(SlotPage, slots) == 65576,
               "Slot/SlotPage ABI offsets match slots_abi.sal");

static SlotPage *claim_page(void) {
    SlotPage *fresh = NULL, *page = NULL;
    for (uint32_t number = 0; number < PAGE_SIZE; ++number) {
        page = atomic_load_explicit(&sal_slot_pages[number], memory_order_acquire);
        if (!page) {
            if (!fresh && !(fresh = calloc(1, sizeof(*fresh)))) return NULL;
            fresh->number = number;
            if (atomic_compare_exchange_strong_explicit(&sal_slot_pages[number], &page, fresh,
                                                        memory_order_acq_rel, memory_order_acquire)) return fresh;
        }
        if (SAL_SLOTS_ABI(slotsTryTakeVacant)((uint64_t)(uintptr_t)page)) break;
        page = NULL;
    }
    free(fresh);
    return page;
}

static bool SAL_COLD refill_slots(void) {
    if (drain_remote() && first_free) return true;
    SlotPage *page = generation_floor < INT32_MAX && ensure_owner() ? claim_page() : NULL;
    if (!page) return sal_rt_set_trap(1);
    SAL_SLOTS_ABI(slotsPrepareRefilledPage)((uint64_t)(uintptr_t)page, (uint64_t)(uintptr_t)local.owner, generation_floor);
    page->previous = slot_page;
    slot_page = page;
    return true;
}

static inline void write_slot(Slot *slot, Block *block, uint32_t generation) {
    atomic_store_explicit((_Atomic(Block *) *)&slot->block, block, memory_order_relaxed);
    atomic_store_explicit((SharedCount *)&slot->generation, generation, memory_order_relaxed);
}
static inline void end_slot(Slot *slot) {
    SAL_SLOTS_ABI(slotsEndSlot)((uint64_t)(uintptr_t)slot);
}
static _Atomic uint8_t *roaming_mark(int64_t handle) { return &page_at((uint32_t)handle)->roaming[handle & (PAGE_SIZE - 1)]; }

static inline int64_t bind_block(Block *block) {
    if (!first_free && (!slot_page || slot_page->issued == PAGE_SIZE) && !refill_slots()) return 0;
    uint32_t index = first_free, generation;
    if (index) { first_free = slot_at(index)->next; generation = slot_at(index)->generation; }
    else { index = (slot_page->number << PAGE_SHIFT) + slot_page->issued++; generation = slot_page->floor + 1; }
    if (generation > highest_generation) highest_generation = generation;
    write_slot(slot_at(index), block, generation);
    slot_at(index)->aliases = 0;
    ++local.live;
    local.strings += block->kind == STRING;
    return (int64_t)sal_glue_handle_encode(generation, index);
}

int64_t retain_alias(int64_t handle, Kind kind) {
    if (!handle && kind != STRING) return 0;
    Slot *slot = match_slot(handle);
    if (!slot) return kind == STRING ? sal_rt_set_trap(1) : 0;
    if (slot->block && slot->block->kind != kind) return sal_rt_set_trap(1);
    return increment(&slot->aliases, is_shared(slot->block)) ? handle : 0;
}

static inline void redirect(int64_t handle, Block *copy) {
    SlotPage *page = page_at((uint32_t)handle);
    Slot *slot = slot_at((uint32_t)handle);
    write_slot(slot, copy, slot->generation);
    if (page->owner == local.owner) atomic_store_explicit(&page->roaming[handle & (PAGE_SIZE - 1)], 0, memory_order_relaxed);
}

static void reuse_slot(SlotPage *page, uint32_t index) {
    first_free = SAL_SLOTS_ABI(slotsReuseSlot)((uint64_t)(uintptr_t)page, index, first_free);
}

static void free_slot(Slot *slot, uint32_t index) {
    SlotPage *page = page_at(index); SalOwner *owner = page->owner;
    end_slot(slot);
    if (owner == local.owner) { reuse_slot(page, index); return; }
    SAL_SLOTS_ABI(slotsRemotePushIndex)((uint64_t)(uintptr_t)&owner->remote_cells, (uint64_t)(uintptr_t)slot, index);
    settle_cell(owner);
}
