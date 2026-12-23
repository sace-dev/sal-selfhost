// Slabs are aligned, so an address names the slab around it. A map key may be
// any integer though, so key lookup first asks this table whether a slab is
// there. It covers all threads, since a key can come from any of them, and the
// 48 address bits that Linux and macOS hand out.
enum { SLAB_SHIFT = 18, LEAF_SHIFT = 15, LEAF_COUNT = 1 << 15 };
_Static_assert(SLAB_BYTES == 1 << SLAB_SHIFT, "one flag per slab");
typedef _Atomic uint8_t SlabFlag;
static _Atomic(SlabFlag *) slab_leaves[LEAF_COUNT];

static SlabFlag *slab_flag(uintptr_t address) {
    size_t slab = address >> SLAB_SHIFT, leaf = slab >> LEAF_SHIFT;
    if (leaf >= LEAF_COUNT) return NULL;
    SlabFlag *flags = atomic_load_explicit(&slab_leaves[leaf], memory_order_acquire);
    return flags ? flags + slab % (1 << LEAF_SHIFT) : NULL;
}

// Leaves stay until the process ends. One covers eight gigabytes.
static bool register_slab(Slab *slab) {
    size_t leaf = (uintptr_t)slab >> SLAB_SHIFT >> LEAF_SHIFT;
    if (leaf >= LEAF_COUNT) return false;
    if (!atomic_load_explicit(&slab_leaves[leaf], memory_order_acquire)) {
        SlabFlag *flags = calloc(1 << LEAF_SHIFT, sizeof(*flags)), *expected = NULL;
        if (!flags) return false;
        if (!atomic_compare_exchange_strong_explicit(&slab_leaves[leaf], &expected, flags,
                                                     memory_order_acq_rel, memory_order_acquire))
            free(flags);
    }
    atomic_store_explicit(slab_flag((uintptr_t)slab), 1, memory_order_release);
    return true;
}

static void forget_slab(Slab *slab) {
    atomic_store_explicit(slab_flag((uintptr_t)slab), 0, memory_order_relaxed);
}

static inline Slab *registered_slab(uintptr_t address) {
    SlabFlag *flag = slab_flag(address);
    return flag && atomic_load_explicit(flag, memory_order_acquire) ? slab_of((void *)address) : NULL;
}
