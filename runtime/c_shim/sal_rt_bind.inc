static int64_t bind_new(Block *block) {
    if (!block) return 0;
    int64_t handle = bind_block(block);
    if (!handle) recycle(block);
    return handle;
}

int64_t new_block(Kind kind, size_t width) {
    return bind_new(allocate_block(kind, width, 0));
}

static inline int64_t bind_clone(Block *block) {
    // Explicit mutable clones still need a private redirectable cell.
    if (block->references == UINT32_MAX) return bind_block(block);
    if (block->references == UINT32_MAX - 1) return sal_rt_set_trap(1);
#ifndef SAL_RT_CHECKED_SLOTS
    // A map owns another reference to a direct key, never a second cell.
    if (block->kind == STRING || block->kind == DECIMAL) {
        ++block->references;
        return (intptr_t)block;
    }
#endif
    int64_t clone = bind_block(block);
    if (clone) ++block->references;
    return clone;
}

int64_t clone_block(int64_t handle, Kind kind) {
    Block *block = require_block(handle, kind);
    if (!block) return 0;
    if (handle < 0 || (block->references == UINT32_MAX && (kind == STRING || kind == DECIMAL)))
        return handle;
    return bind_clone(block);
}
