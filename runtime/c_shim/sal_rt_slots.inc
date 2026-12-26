_Atomic(SlotPage *) sal_slot_pages[PAGE_SIZE];
static _Thread_local SlotPage *slot_page;
static _Thread_local uint32_t first_free;

// A generation belongs to a slot, not an allocation anywhere in the arena.
// After leaving its pages, a thread restarts above every generation it issued.
static _Thread_local uint32_t generation_floor, highest_generation;

// Look for a page that a thread left behind before adding one to the table.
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
        if (atomic_load_explicit(&page->vacant, memory_order_relaxed) &&
            atomic_exchange_explicit(&page->vacant, 0, memory_order_acquire)) break;
        page = NULL;
    }
    free(fresh);
    return page;
}

static bool SAL_COLD refill_slots(void) {
    if (drain_remote() && first_free) return true;
    SlotPage *page = generation_floor < INT32_MAX && ensure_owner() ? claim_page() : NULL;
    if (!page) return sal_rt_set_trap(1);
    if (page->floor < generation_floor) page->floor = generation_floor;
    page->owner = local.owner;
    page->issued = page->number == 0; // Slot zero is never issued.
    page->exhausted = page->unused = 0;
    page->previous = slot_page;
    slot_page = page;
    return true;
}

static inline void write_slot(Slot *slot, Block *block, uint32_t generation) {
    atomic_store_explicit((_Atomic(Block *) *)&slot->block, block, memory_order_relaxed);
    atomic_store_explicit((SharedCount *)&slot->generation, generation, memory_order_relaxed);
}

// End the generation of a slot, so that no handle to it matches any more.
static inline void end_slot(Slot *slot) {
    write_slot(slot, NULL, slot->generation < INT32_MAX ? slot->generation + 1 : 0);
}

// Set while another thread may hold the handle.
static _Atomic uint8_t *roaming_mark(int64_t handle) {
    return &page_at((uint32_t)handle)->roaming[handle & (PAGE_SIZE - 1)];
}

static inline int64_t bind_block(Block *block) {
    if (!first_free && (!slot_page || slot_page->issued == PAGE_SIZE) && !refill_slots()) return 0;
    uint32_t index = first_free, generation;
    if (index) {
        first_free = slot_at(index)->next;
        generation = slot_at(index)->generation;
    } else {
        index = (slot_page->number << PAGE_SHIFT) + slot_page->issued++;
        generation = slot_page->floor + 1;
    }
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

// Only a sole owner may do this. At home, nobody else can hold the handle then.
static inline void redirect(int64_t handle, Block *copy) {
    SlotPage *page = page_at((uint32_t)handle);
    Slot *slot = slot_at((uint32_t)handle);
    write_slot(slot, copy, slot->generation);
    if (page->owner == local.owner)
        atomic_store_explicit(&page->roaming[handle & (PAGE_SIZE - 1)], 0, memory_order_relaxed);
}

// Back on its own thread, a slot can be issued again.
static void reuse_slot(SlotPage *page, uint32_t index) {
    Slot *slot = slot_at(index);
    atomic_store_explicit(&page->roaming[index & (PAGE_SIZE - 1)], 0, memory_order_relaxed);
    if (!slot->generation) {
        ++page->exhausted;
        return;
    }
    slot->next = first_free;
    first_free = index;
}

static void free_slot(Slot *slot, uint32_t index) {
    SlotPage *page = page_at(index);
    SalOwner *owner = page->owner;
    end_slot(slot);
    if (owner == local.owner) {
        reuse_slot(page, index);
        return;
    }
    // Slots link by index, because a stale handle may still read the pointer.
    void *top = atomic_load_explicit(&owner->remote_cells, memory_order_relaxed);
    do slot->next = (uint32_t)(uintptr_t)top;
    while (!atomic_compare_exchange_weak_explicit(&owner->remote_cells, &top, (void *)(uintptr_t)index,
                                                  memory_order_release, memory_order_relaxed));
    settle_cell(owner);
}
