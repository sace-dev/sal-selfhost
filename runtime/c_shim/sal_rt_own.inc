// Every Own payload is immutable through a shared handle, so a retain is one
// more owner of the same cell. Only make_unique hands out writable storage.
// A clone gets its own cell, which make_unique can detach in place.
static inline uint32_t handle_aliases(int64_t handle) {
#ifdef SAL_RT_CHECKED_SLOTS
    return match_slot(handle)->aliases;
#else
    return handle_cell(handle)->aliases;
#endif
}

int64_t sal_rt_own_new(int64_t word) {
    return sal_rt_own_new_bytes((intptr_t)&word, sizeof(word));
}

int64_t sal_rt_own_clone(int64_t handle) { return clone_block(handle, OWN); }

int64_t SAL_HOT sal_rt_own_retain(int64_t handle) {
    int64_t alias = handle > 0 ? retain_alias(handle, OWN) : 0;
    return SAL_LIKELY(alias) ? alias : sal_rt_set_trap(1);
}

int64_t sal_rt_own_drop(int64_t handle) { return drop_block(handle, OWN); }

int64_t sal_rt_own_data(int64_t handle) {
    Block *block = require_block(handle, OWN);
    return block ? (intptr_t)block->data : 0;
}

// The caller gives up its share of an aliased cell for a private one. The
// other owners keep the old cell and payload, even when both are frozen.
int64_t sal_rt_own_make_unique(int64_t handle) {
    Block *block = require_block(handle, OWN);
    if (!block) return 0;
    if (!handle_aliases(handle)) return detach(handle, OWN) ? handle : 0;
    int64_t copy = bind_clone(block);
    if (!copy) return 0;
    if (!detach(copy, OWN)) {
        sal_rt_handle_release(copy, 0);
        return 0;
    }
    sal_rt_handle_release(handle, 0);
    return copy;
}

// Another owner may still read a shared payload. Zeroize it with its last
// reference instead, exactly like a private Bytes buffer.
void sal_rt_own_scrub(int64_t handle) {
    Block *block = require_block(handle, OWN);
    if (!block) return;
    if (block->references == UINT32_MAX) {
        sal_rt_set_trap(1);
        return;
    }
    if (block->references > 1 || handle_aliases(handle)) {
        block->flags |= SAL_FLAG_PRIVATE;
        cells[block->group].has_private = true;
        return;
    }
    scrub(handle, OWN);
}
