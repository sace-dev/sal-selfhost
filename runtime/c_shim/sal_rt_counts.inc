// Counter updates for shared blocks. See sal_rt_counts.h.
bool SAL_NOINLINE share_count(uint32_t *count) {
    SharedCount *shared = (SharedCount *)count;
    uint32_t seen = atomic_load_explicit(shared, memory_order_relaxed);
    // Far from the limit, no number of racing threads can reach it.
    if (SAL_LIKELY(seen < INT32_MAX)) {
        atomic_fetch_add_explicit(shared, 1, memory_order_relaxed);
        return true;
    }
    do {
        if (seen == UINT32_MAX) return true;
        if (seen == UINT32_MAX - 1) return sal_rt_set_trap(1);
    } while (!atomic_compare_exchange_weak_explicit(shared, &seen, seen + 1, memory_order_relaxed,
                                                    memory_order_relaxed));
    return true;
}

// The last owner must see every access the others made before they let go.
// ThreadSanitizer doesn't model fences, but it does model an acquiring load.
static inline void acquire_released(SharedCount *count) {
#ifdef SAL_THREAD_SANITIZER
    (void)atomic_load_explicit(count, memory_order_acquire);
#else
    (void)count;
    atomic_thread_fence(memory_order_acquire);
#endif
}

bool SAL_NOINLINE last_shared_owner(uint32_t *count, uint32_t last) {
    SharedCount *shared = (SharedCount *)count;
    if (atomic_load_explicit(shared, memory_order_relaxed) == UINT32_MAX) return false;
    if (atomic_fetch_sub_explicit(shared, 1, memory_order_release) != last) return false;
    acquire_released(shared);
    return true;
}

// The last owner erases the block. Until then, others may read its flags.
static void mark_private(Block *block) {
    add_flags(block, SAL_FLAG_PRIVATE);
    if (home_owner(block) == local.owner) cells[block->group].has_private = true;
}
