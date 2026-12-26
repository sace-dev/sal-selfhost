Block *detach(int64_t handle, Kind kind) {
    Block *block = require_block(handle, kind);
    if (!block || writable(block)) return block;
    return detach_shared(handle, block);
}

static Block *reclaim_shared(int64_t handle, Block *block) {
    uint8_t marks = SAL_FLAG_SHARED;
    if (home_owner(block) == local.owner) marks |= SAL_FLAG_ROAMING;
    remove_flags(block, marks);
    redirect(handle, block);
    return block;
}

Block *detach_shared(int64_t handle, Block *block) {
    SharedCount *aliases = (SharedCount *)alias_count(handle);
    bool shared = is_shared(block);
    uint32_t alias_val = shared ? atomic_load_explicit(aliases, memory_order_acquire) : load_count(alias_count(handle));
    if (SAL_SLOTS_ABI(slotsDetachBlocked)((uint8_t)shared, alias_val, shared ? 0u : block->references)) { sal_rt_set_trap(1); return NULL; }
    SharedCount *references = (SharedCount *)&block->references;
    if (is_shared(block) && atomic_load_explicit(references, memory_order_acquire) == 1)
        return reclaim_shared(handle, block);
    Kind kind = block->kind;
    size_t count = kind == OWN && !block->length ? 1 : block->length;
    Block *copy = allocate_block(kind, block->width, kind == OWN ? count : 0);
    if (!copy) return NULL;
    if (!reserve(copy, count)) { recycle(copy); return NULL; }
    copy->length = block->length;
    if (load_flags(block) & SAL_FLAG_PRIVATE) {
        copy->flags |= SAL_FLAG_PRIVATE;
        cells[copy->group].has_private = true;
    }
    if (copy->length) memcpy(copy->data, block->data, copy->length * copy->width);
    if (kind == MAP && !clone_keys(copy)) { recycle(copy); return NULL; }
    if (block->retain) { copy->retain = block->retain; copy->drop = block->drop; visit_payload(copy, copy->retain); }
    redirect(handle, copy);
    if (last_reference(block)) destroy_block(block);
    return copy;
}

void sal_rt_reset_runtime(void) {
    sal_rt_thaw_immortal();
    frozen_snapshot = NULL;
    release_storage();
    pending = 0;
}

bool in_bounds(Block *block, int64_t index) {
    if (block && SAL_SLOTS_ABI(slotsInBounds)(index, (uint64_t)block->length)) return true;
    return sal_rt_set_trap(5);
}

bool valid_range(Block *block, int64_t start, int64_t end) {
    if (block && SAL_SLOTS_ABI(slotsValidRange)(start, end, (uint64_t)block->length)) return true;
    return sal_rt_set_trap(5);
}

static Block *SAL_COLD large_buffer(Block *block, size_t bytes) {
    if (grow_buffer(block, bytes)) return block;
    recycle(block);
    return NULL;
}

static inline Block *sized_block(Kind kind, size_t size, size_t bytes) {
    Block *block = allocate_block(kind, 1, bytes);
    if (SAL_UNLIKELY(!block)) return NULL;
    if (SAL_UNLIKELY(!block->group && !large_buffer(block, bytes))) return NULL;
    block->length = size;
    return block;
}

static inline Block *new_buffer(Kind kind, size_t size) {
    Block *block = sized_block(kind, size, size + 1);
    if (SAL_LIKELY(block)) ((uint8_t *)block->data)[size] = 0;
    return block;
}

int64_t copy_buffer(Kind kind, const void *source, int64_t size) {
    if (size < 0 || (size && !source)) return sal_rt_set_trap(5);
    Block *block = new_buffer(kind, size);
    if (block && size) memcpy(block->data, source, size);
    return bind_new(block);
}

static Block *SAL_NOINLINE new_own_buffer(size_t size, size_t group) {
    if (SAL_UNLIKELY(!group || !cells[group].spare)) return sized_block(OWN, size, size + !size);
    Block *block = take_cell(&cells[group], sizeof(Block) + inline_bytes[group]);
    *block = (Block){.kind = OWN, .width = 1, .group = group, .references = 1, .data = block + 1, .length = size};
    return block;
}

#ifdef __clang__
__attribute__((always_inline))
#endif
int64_t SAL_HOT sal_rt_own_new_bytes(int64_t pointer, int64_t size) {
    if (SAL_UNLIKELY(size < 0 || (size && !pointer))) return sal_rt_set_trap(5);
    Block *block = new_own_buffer(size, cell_group((size_t)size + !size));
    if (block && size) memcpy(block->data, (const void *)(intptr_t)pointer, size);
    return bind_new(block);
}
