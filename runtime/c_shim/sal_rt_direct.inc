static Arena handles;

// A slab can straddle two buckets. Only issued, stride-aligned live keys
// qualify. Neither raw integers nor inline data addresses are safe to read.
Block *key_block(int64_t key) {
    if (key <= 0) return key < 0 ? literal_block(key) : NULL;
    uintptr_t address = (uintptr_t)key & ~(uintptr_t)1;
    if (address % 16) return NULL;
    for (size_t offset = 0; offset < 2; ++offset) {
        size_t bucket = (address / SLAB_BYTES - offset) % SLAB_BUCKETS;
        for (Slab *slab = handle_slabs[bucket]; slab; slab = slab->next_bucket) {
            uintptr_t distance = (uintptr_t)slab + SLAB_BYTES - address;
            if (!distance || distance > SLAB_BYTES - sizeof(Slab) - slab->remaining ||
                distance % slab->stride) continue;
            if (slab->stride == sizeof(Cell)) {
                Cell *cell = (Cell *)address;
                return (key & 1) && cell->kind == OWN ? cell->block : NULL;
            }
            Block *block = (Block *)address;
            if ((key & 1) || !block->references) return NULL;
            return block->kind == STRING || block->kind == DECIMAL ? block : NULL;
        }
    }
    return NULL;
}

static inline bool increment(uint32_t *count) {
    if (*count == UINT32_MAX) return sal_rt_set_trap(1);
    ++*count;
    return true;
}

static inline int64_t bind_block(Block *block) {
    Kind kind = block->kind;
    int64_t handle = (intptr_t)block;
    if (kind == OWN || kind == LIST || kind == MAP || kind == BYTES) {
        Cell *cell = take_handle(&handles, sizeof(Cell));
        if (!cell) return sal_rt_set_trap(1);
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

int64_t sal_rt_handle_release(int64_t handle, int64_t keep) {
    if (handle <= 0 || handle == keep) return 0;
    Block *block;
    if (handle & 1) {
        Cell *cell = handle_cell(handle);
        if (cell->aliases) {
            --cell->aliases;
            return 1;
        }
        block = cell->block;
        cell->kind = STRING; // Exclude recycled cells from raw key lookup.
        put_cell(&handles, cell);
        if (!block) return 1;
        --live;
        if (--block->references) return 1;
    } else {
        block = (Block *)(uintptr_t)handle;
        if (--block->references) return 1;
        strings -= block->kind == STRING;
        --live;
    }
    destroy_block(block);
    return 1;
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
    Block *block = cell->block;
    cell->block = NULL;
    if (cell->aliases) --cell->aliases;
    else { cell->kind = STRING; put_cell(&handles, cell); }
    if (!block) return strict ? sal_rt_set_trap(1) : 0;
    --live;
    if (!--block->references) destroy_block(block);
    return 1;
}
