#include "sal_rt_transfer.inc"

// What sal_rt_retire.inc does with handles. Direct ones are plain cells.
static inline void free_kept_pages(SalOwner *owner) { (void)owner; }
static inline int64_t retire_handles(SalOwner *owner) { return (void)owner, 0; }

static int64_t drain_handles(SalOwner *owner) {
    int64_t count = 0;
    for (void *cell = take_remote(&owner->remote_cells), *next; cell; cell = next, ++count) {
        memcpy(&next, cell, sizeof(next));
        put_cell(&local.arenas[HANDLE_HOME], cell);
    }
    return count;
}

// A dead cell has the kind of text, which never needs one.
static inline bool is_local_handle(Cell *cell) {
    return !atomic_load_explicit((_Atomic uint8_t *)&cell->roaming, memory_order_relaxed) && cell->kind != STRING;
}

static void visit_handles(void (*visit)(Block *block, uint32_t *aliases)) {
    for (Slab *slab = local.arenas[HANDLE_HOME].head; slab; slab = slab->previous) {
        Cell *end = (Cell *)((char *)slab + slab->bytes);
        for (Cell *cell = (Cell *)((char *)(slab + 1) + unissued(slab)); cell < end; ++cell)
            if (is_local_handle(cell)) visit(cell->block, &cell->aliases);
    }
}

static void reclaim_handle(void *address) {
    Cell *cell = address;
    if (!is_local_handle(cell)) return;
    cell->kind = STRING;
    put_cell(&local.arenas[HANDLE_HOME], cell);
}

// Free each handle that never left this thread.
static void reclaim_handles(void) {
    if (local.roaming) visit_cells(&local.arenas[HANDLE_HOME], reclaim_handle);
}
