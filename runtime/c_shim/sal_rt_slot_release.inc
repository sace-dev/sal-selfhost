int64_t sal_rt_handle_release(int64_t handle, int64_t keep) {
    if (handle <= 0 || handle == keep) return 0;
    Slot *slot = match_slot(handle);
    Block *block = slot ? slot->block : NULL;
    if (!block) return 0;
    if (!last_alias(&slot->aliases, is_shared(block))) return 1;
    forget_handle(page_at((uint32_t)handle)->owner, block->kind == STRING);
    free_slot(slot, (uint32_t)handle);
    if (last_reference(block)) destroy_block(block);
    return 1;
}

// Gives up one owner. The others keep the contents.
int64_t drop_block(int64_t handle, Kind kind) {
    Slot *slot = match_slot(handle);
    Block *block = slot ? slot->block : NULL;
    if (!block) return kind == LIST || kind == MAP ? sal_rt_set_trap(1) : 0;
    return block->kind == kind ? sal_rt_handle_release(handle, 0) : sal_rt_set_trap(1);
}

// Leave a page without handles to the next thread that needs one. Slots keep
// their generations, for a stale handle or a raw map key may still look there.
static void vacate_page(SlotPage *page) {
    memset((void *)page->roaming, 0, page->issued);
    page->owner = NULL;
    if (page->floor < INT32_MAX) atomic_store_explicit(&page->vacant, 1, memory_order_release);
}

static void visit_handles(void (*visit)(Block *block, uint32_t *aliases)) {
    for (SlotPage *page = slot_page; page; page = page->previous) {
        for (uint32_t offset = 0; offset < page->issued; ++offset) {
            if (atomic_load_explicit(&page->roaming[offset], memory_order_relaxed)) continue;
            Slot *slot = &page->slots[offset];
            if (slot->block) visit(slot->block, &slot->aliases);
        }
    }
}

// Every slot that never left this thread is free again after its reset.
static void reclaim_handles(void) {
    first_free = 0;
    for (SlotPage *page = slot_page; page; page = page->previous) {
        page->exhausted = 0;
        for (uint32_t offset = page->number == 0; offset < page->issued; ++offset) {
            if (atomic_load_explicit(&page->roaming[offset], memory_order_relaxed)) continue;
            Slot *slot = &page->slots[offset];
            if (slot->block) end_slot(slot);
            reuse_slot(page, (page->number << PAGE_SHIFT) + offset);
        }
    }
}

// Keep the pages with slots that are still out, and count those slots.
static int64_t retire_handles(SalOwner *owner) {
    int64_t held = 0;
    for (uint32_t index = first_free; index; index = slot_at(index)->next) ++page_at(index)->unused;
    for (SlotPage *page = slot_page, *previous; page; page = previous) {
        previous = page->previous;
        uint32_t out = page->issued - (page->number == 0) - page->exhausted - page->unused;
        page->floor = highest_generation > page->floor ? highest_generation : page->floor;
        if (!out) {
            vacate_page(page);
            continue;
        }
        held += out;
        page->previous = owner->pages;
        owner->pages = page;
    }
    slot_page = NULL;
    first_free = 0;
    generation_floor = highest_generation;
    return held;
}

static void free_kept_pages(SalOwner *owner) {
    for (SlotPage *page = owner->pages, *previous; page; page = previous) {
        previous = page->previous;
        vacate_page(page);
    }
}

static int64_t drain_handles(SalOwner *owner) {
    int64_t count = 0;
    for (uint32_t index = (uint32_t)(uintptr_t)take_remote(&owner->remote_cells), next; index; index = next) {
        next = slot_at(index)->next;
        reuse_slot(page_at(index), index);
        ++count;
    }
    return count;
}
