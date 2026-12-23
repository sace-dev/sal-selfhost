static int64_t SAL_COLD failed_binding(Block *block) {
    recycle(block);
    return 0;
}

static int64_t SAL_NOINLINE bind_new(Block *block) {
    if (SAL_UNLIKELY(!block)) return 0;
    int64_t handle = bind_block(block);
    return SAL_LIKELY(handle) ? handle : failed_binding(block);
}

int64_t new_block(Kind kind, size_t width) {
    return bind_new(allocate_block(kind, width, 0));
}

// Remember that another thread may come to hold this handle. True if that is new.
static bool mark_roaming(int64_t handle) {
    _Atomic uint8_t *mark = roaming_mark(handle);
    if (!mark || atomic_load_explicit(mark, memory_order_relaxed)) return false;
    atomic_store_explicit(mark, 1, memory_order_relaxed);
    return true;
}

static int64_t SAL_NOINLINE bind_clone(Block *block) {
    bool shared = is_shared(block);
    if (!increment(&block->references, shared)) return 0;
#ifndef SAL_RT_CHECKED_SLOTS
    // A map owns another reference to a direct key, never a second cell.
    if (block->kind == STRING || block->kind == DECIMAL) return (intptr_t)block;
#endif
    // Explicit mutable clones need a redirectable cell of their own.
    int64_t clone = bind_block(block);
    if (SAL_UNLIKELY(!clone) && last_reference(block)) destroy_block(block);
    if (SAL_UNLIKELY(shared) && clone) {
        local.roaming |= SHARES_VALUES;
        mark_roaming(clone);
    }
    return clone;
}

int64_t clone_block(int64_t handle, Kind kind) {
    Block *block = require_block(handle, kind);
    if (!block) return 0;
    if (handle < 0 || (load_count(&block->references) == UINT32_MAX && (kind == STRING || kind == DECIMAL)))
        return handle;
    return bind_clone(block);
}
