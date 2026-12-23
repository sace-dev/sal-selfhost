#include "sal_rt_key_lookup.inc"

// Set while another thread may hold the handle. Text has no cell to mark.
static _Atomic uint8_t *roaming_mark(int64_t handle) {
    return handle & 1 ? (_Atomic uint8_t *)&handle_cell(handle)->roaming : NULL;
}

static inline int64_t bind_block(Block *block) {
    Kind kind = block->kind;
    int64_t handle = (intptr_t)block;
    if (kind == OWN || kind == LIST || kind == MAP || kind == BYTES) {
        Cell *cell = take_cell(&local.arenas[HANDLE_HOME], sizeof(Cell));
        if (SAL_UNLIKELY(!cell)) return 0;
        *cell = (Cell){.block = block, .kind = kind};
        handle = (intptr_t)cell | 1;
    } else {
        local.strings += kind == STRING;
    }
    ++local.live;
    return handle;
}

int64_t retain_alias(int64_t handle, Kind kind) {
    if (!handle) return kind == STRING ? sal_rt_set_trap(1) : 0;
    if (handle < 0) return sal_rt_set_trap(1);
    if (kind == STRING) {
        if (handle & 1) return sal_rt_set_trap(1);
        Block *block = (Block *)(uintptr_t)handle;
        if (block->kind != STRING) return sal_rt_set_trap(1);
        return increment(&block->references, is_shared(block)) ? handle : 0;
    }
    if (!(handle & 1)) return sal_rt_set_trap(1);
    Cell *cell = handle_cell(handle);
    if (cell->kind != kind) return sal_rt_set_trap(1);
    return increment(&cell->aliases, is_shared(cell->block)) ? handle : 0;
}

// Only a sole owner may do this. At home, nobody else can hold the handle then.
static inline void redirect(int64_t handle, Block *copy) {
    Cell *cell = handle_cell(handle);
    cell->block = copy;
    if (cell->roaming && slab_of(cell)->owner == local.owner) cell->roaming = 0;
}

static int64_t SAL_COLD release_last(Block *block) {
    forget_handle(home_owner(block), block->kind == STRING);
    destroy_block(block);
    return 1;
}

static int64_t SAL_NOINLINE release_shared_block(Block *block) {
    return last_shared_owner(&block->references, 1) ? release_last(block) : 1;
}

static inline void free_handle(Cell *cell) {
    cell->kind = STRING;
    give_cell(HANDLE_HOME, cell);
}

// Redirectable handles count aliases separately. The other owners of a handle
// keep its contents, and a clone can still point at a frozen block.
static int64_t SAL_NOINLINE release_cell(Cell *cell) {
    Block *block = cell->block;
    if (!last_alias(&cell->aliases, is_shared(block))) return 1;
    forget_handle(slab_of(cell)->owner, false);
    free_handle(cell);
    if (last_reference(block)) destroy_block(block);
    return 1;
}

int64_t SAL_HOT sal_rt_handle_release(int64_t handle, int64_t keep) {
    if (handle <= 0 || handle == keep) return 0;
    if (handle & 1) return release_cell(handle_cell(handle));
    Block *block = (Block *)(uintptr_t)handle;
    if (SAL_UNLIKELY(is_shared(block))) return release_shared_block(block);
    if (SAL_LIKELY(block->references > 1)) {
        if (block->references != UINT32_MAX) --block->references;
        return 1;
    }
    block->references = 0;
    return release_last(block);
}

int64_t drop_block(int64_t handle, Kind kind) {
    bool strict = kind == LIST || kind == MAP;
    if (handle <= 0) return strict ? sal_rt_set_trap(1) : 0;
    if (kind == DECIMAL || kind == POOL) {
        Block *block = lookup(handle);
        return block && block->kind == kind ? sal_rt_handle_release(handle, 0) : 0;
    }
    if (!(handle & 1)) return sal_rt_set_trap(1);
    Cell *cell = handle_cell(handle);
    return cell->kind == kind ? release_cell(cell) : sal_rt_set_trap(1);
}
