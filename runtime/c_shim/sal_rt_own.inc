// Every Own payload is immutable through a shared handle, so a retain is one
// more owner of the same cell. Only make_unique hands out writable storage.
// A clone gets its own cell, which make_unique can detach in place.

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

int64_t sal_rt_own_make_unique(int64_t handle) { return make_unique(handle, OWN); }

// Another owner may still read a shared payload. Zeroize it with its last
// reference instead, exactly like a private Bytes buffer.
void sal_rt_own_scrub(int64_t handle) {
    Block *block = require_block(handle, OWN);
    if (!block) return;
    if (load_count(&block->references) == UINT32_MAX) {
        sal_rt_set_trap(1);
        return;
    }
    if (!writable(block) || *alias_count(handle)) {
        mark_private(block);
        return;
    }
    scrub(handle, OWN);
}
