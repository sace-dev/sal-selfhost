static _Thread_local Arena handles;

#include "sal_rt_key_lookup.inc"

static inline bool increment(uint32_t *count) {
    if (*count == UINT32_MAX) return true;
    if (*count == UINT32_MAX - 1) return sal_rt_set_trap(1);
    ++*count;
    return true;
}

static inline int64_t bind_block(Block *block) {
    Kind kind = block->kind;
    int64_t handle = (intptr_t)block;
    if (kind == OWN || kind == LIST || kind == MAP || kind == BYTES) {
        Cell *cell = take_cell(&handles, sizeof(Cell), true);
        if (SAL_UNLIKELY(!cell)) return 0;
        *cell = (Cell){.block = block, .kind = kind};
        handle = (intptr_t)cell | 1;
    } else {
        strings += kind == STRING;
    }
    ++live;
    return handle;
}

int64_t retain_alias(int64_t handle, Kind kind) {
    if (!handle) return kind == STRING ? sal_rt_set_trap(1) : 0;
    if (handle < 0) return sal_rt_set_trap(1);
    if (kind == STRING) {
        if (handle & 1) return sal_rt_set_trap(1);
        Block *block = (Block *)(uintptr_t)handle;
        if (block->kind != STRING) return sal_rt_set_trap(1);
        return increment(&block->references) ? handle : 0;
    }
    if (!(handle & 1)) return sal_rt_set_trap(1);
    Cell *cell = handle_cell(handle);
    if (cell->kind != kind) return sal_rt_set_trap(1);
    return increment(&cell->aliases) ? handle : 0;
}

static inline void redirect(int64_t handle, Block *copy) {
    handle_cell(handle)->block = copy;
}

static void clear_storage(void) {
    memset(handle_slabs, 0, sizeof(handle_slabs));
    free_arena(&handles);
}

static int64_t SAL_COLD release_zero_block(Block *block) {
    strings -= block->kind == STRING;
    --live;
    destroy_block(block);
    return 1;
}

// Redirectable handles count aliases separately. A tombstone has already
// paid its live-count debit, and a clone can still point at a frozen block.
static int64_t SAL_NOINLINE release_cell(Cell *cell) {
    if (SAL_UNLIKELY(cell->aliases)) {
        if (cell->aliases == UINT32_MAX) return 1;
        --cell->aliases;
        return 1;
    }
    Block *block = cell->block;
    cell->kind = STRING;
    put_cell(&handles, cell);
    if (!block) return 1;
    --live;
    if (block->references != UINT32_MAX && !--block->references) destroy_block(block);
    return 1;
}

int64_t SAL_HOT sal_rt_handle_release(int64_t handle, int64_t keep) {
    if (handle <= 0 || handle == keep) return 0;
    if (handle & 1) return release_cell(handle_cell(handle));
    Block *block = (Block *)(uintptr_t)handle;
    if (SAL_LIKELY(block->references > 1)) {
        if (block->references != UINT32_MAX) --block->references;
        return 1;
    }
    block->references = 0;
    return release_zero_block(block);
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
    if (cell->kind != kind) return sal_rt_set_trap(1);
    if (kind == OWN) return release_cell(cell);
    Block *block = cell->block;
    if (cell->aliases == UINT32_MAX) return 1;
    cell->block = NULL;
    if (cell->aliases) --cell->aliases;
    else { cell->kind = STRING; put_cell(&handles, cell); }
    if (!block) return strict ? sal_rt_set_trap(1) : 0;
    --live;
    if (block->references != UINT32_MAX && !--block->references) destroy_block(block);
    return 1;
}
