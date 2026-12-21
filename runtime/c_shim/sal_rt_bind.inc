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

static int64_t SAL_NOINLINE bind_clone_slow(Block *block) {
    // Explicit mutable clones still need a private redirectable cell.
    bool frozen = block->references == UINT32_MAX;
    if (SAL_UNLIKELY(block->references == UINT32_MAX - 1)) return sal_rt_set_trap(1);
#ifndef SAL_RT_CHECKED_SLOTS
    // A map owns another reference to a direct key, never a second cell.
    if (block->kind == STRING || block->kind == DECIMAL) {
        if (!frozen) ++block->references;
        return (intptr_t)block;
    }
#endif
    int64_t clone = bind_block(block);
    if (clone && !frozen) ++block->references;
    return clone;
}

static int64_t SAL_NOINLINE bind_clone(Block *block) {
#ifndef SAL_RT_CHECKED_SLOTS
    // Most temporary Own clones immediately reuse a redirect cell.
    if (SAL_LIKELY(handles.spare && block->kind == OWN && block->references < UINT32_MAX - 1)) {
        ++block->references;
        return bind_block(block);
    }
#endif
    return bind_clone_slow(block);
}

int64_t clone_block(int64_t handle, Kind kind) {
    Block *block = require_block(handle, kind);
    if (!block) return 0;
    if (handle < 0 || (block->references == UINT32_MAX && (kind == STRING || kind == DECIMAL)))
        return handle;
    return bind_clone(block);
}
