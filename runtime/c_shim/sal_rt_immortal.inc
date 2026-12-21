static _Thread_local SalSnapshot *owned_snapshot;

// Walk issued cells only. Dead blocks have zero references and dead cells
// keep their free-list link in word zero. The owner stays idle until thaw,
// so a second traversal restores exact counts in the same order.
static size_t visit_counts(uint32_t *counts, bool restore) {
    size_t used = 0;
    for (size_t group = 0; group < sizeof(cells) / sizeof(cells[0]); ++group) {
        size_t stride = sizeof(Block) + inline_bytes[group];
        for (Slab *slab = cells[group].head; slab; slab = slab->previous) {
            size_t start = sizeof(Slab) + slab->remaining;
            if (!counts) {
                used += (SLAB_BYTES - start) / stride;
                continue;
            }
            for (size_t offset = start; offset < SLAB_BYTES; offset += stride) {
                Block *block = (Block *)((char *)slab + offset);
                if (restore) block->references = counts[used++];
                else {
                    counts[used++] = block->references;
                    if (!block->references) continue;
                    if (block->kind == MAP) prepare_map_index(block);
                    block->references = UINT32_MAX;
                }
            }
        }
    }
#ifdef SAL_RT_CHECKED_SLOTS
    if (!counts) return used + sal_last_slot;
    for (uint32_t index = 1; index <= sal_last_slot; ++index) {
        Slot *slot = slot_at(index);
        if (restore) slot->aliases = counts[used++];
        else {
            counts[used++] = slot->aliases;
            // Dropped aliases can survive a null payload. Protect their
            // slot too. The saved union word restores free-list links.
            slot->aliases = UINT32_MAX;
        }
    }
#else
    for (Slab *slab = handles.head; slab; slab = slab->previous) {
        size_t start = sizeof(Slab) + slab->remaining;
        if (!counts) {
            used += (SLAB_BYTES - start) / sizeof(Cell);
            continue;
        }
        for (size_t offset = start; offset < SLAB_BYTES; offset += sizeof(Cell)) {
            Cell *cell = (Cell *)((char *)slab + offset);
            if (restore) cell->aliases = counts[used++];
            else {
                counts[used++] = cell->aliases;
                if (cell->kind != STRING) cell->aliases = UINT32_MAX;
            }
        }
    }
#endif
    return used;
}

const SalSnapshot *sal_rt_freeze_immortal(void) {
    if (owned_snapshot || frozen_snapshot) return NULL;
#ifdef SAL_RT_CHECKED_SLOTS
    if (sal_last_slot > INT32_MAX) return NULL;
#endif
    size_t count = visit_counts(NULL, false);
    SalSnapshot *snapshot = malloc(sizeof(*snapshot) + count * sizeof(uint32_t));
    if (!snapshot) return NULL;
    visit_counts(snapshot->counts, false);
#ifdef SAL_RT_CHECKED_SLOTS
    memcpy(snapshot->pages, sal_slot_pages, sizeof(snapshot->pages));
    snapshot->last = sal_last_slot;
#else
    memcpy(snapshot->buckets, handle_slabs, sizeof(snapshot->buckets));
#endif
    owned_snapshot = snapshot;
    return snapshot;
}

void sal_rt_attach_immortal(const SalSnapshot *snapshot) {
    frozen_snapshot = snapshot;
}

#ifndef SAL_RT_CHECKED_SLOTS
void sal_rt_pin_immortal(void) {
    free(owned_snapshot);
    owned_snapshot = NULL;
}
#endif

void sal_rt_thaw_immortal(void) {
    if (!owned_snapshot) return;
    visit_counts(owned_snapshot->counts, true);
    free(owned_snapshot);
    owned_snapshot = NULL;
}
