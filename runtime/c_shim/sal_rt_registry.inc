// Slabs are aligned, so an address names the slab around it. A map key may be
// any integer though, so key lookup first asks this table whether a slab is
// there. It covers all threads and the 48 address bits Linux and macOS hand out.
#ifndef SAL_SLOTS_ABI
#define SAL_SLOTS_ABI(name) sal_fn_runtime_3a_3asal_3a_3aslots_5fabi_3a_3a##name
extern uint64_t SAL_SLOTS_ABI(slotsRegistryLookupSlab)(uint64_t leaves_table, uint64_t address);
extern uint64_t SAL_SLOTS_ABI(slotsRegistryInstallLeaf)(uint64_t entry_address, uint64_t fresh_flags);
extern void SAL_SLOTS_ABI(slotsRegistrySetFlag)(uint64_t leaves_table, uint64_t address, uint8_t active);
extern uint64_t SAL_SLOTS_ABI(slotsWorkerEligible)(uint64_t worker_epoch, uint64_t kind_code);
extern uint64_t SAL_SLOTS_ABI(slotsWorkerNextChunkBytes)(uint64_t current_head_bytes);
extern void SAL_SLOTS_ABI(slotsWorkerIndexChunk)(uint64_t slab_address, uint64_t buckets_table);
extern void SAL_SLOTS_ABI(slotsWorkerActivateChunk)(uint64_t slab_address, uint64_t epoch);
extern void SAL_SLOTS_ABI(slotsEndSlot)(uint64_t slot_address);
extern uint64_t SAL_SLOTS_ABI(slotsTryTakeVacant)(uint64_t page_address);
extern void SAL_SLOTS_ABI(slotsPrepareRefilledPage)(uint64_t page_address, uint64_t owner_address, uint32_t floor);
extern uint32_t SAL_SLOTS_ABI(slotsReuseSlot)(uint64_t page_address, uint32_t slot_index, uint32_t first_free);
extern void SAL_SLOTS_ABI(slotsRemotePushIndex)(uint64_t remote_cells, uint64_t slot_address, uint32_t slot_index);
extern void SAL_SLOTS_ABI(slotsVacatePage)(uint64_t page_address);
extern uint64_t SAL_SLOTS_ABI(slotsRetirePage)(uint64_t page_address, uint32_t highest_gen, uint64_t owner_pages);
extern uint64_t SAL_SLOTS_ABI(slotsSlabHeldCount)(uint64_t slab_address, uint64_t unissued_bytes);
extern uint64_t SAL_SLOTS_ABI(slotsIsLocalBlock)(uint64_t flags, uint64_t references);
extern uint64_t SAL_SLOTS_ABI(slotsReclaimPlan)(uint64_t roaming_flags, uint32_t state_bits);
extern uint64_t SAL_SLOTS_ABI(slotsMarkRoaming)(uint64_t mark_address);
extern uint64_t SAL_SLOTS_ABI(slotsInBounds)(int64_t index, uint64_t length);
extern uint64_t SAL_SLOTS_ABI(slotsValidRange)(int64_t start_index, int64_t end_index, uint64_t length);
extern uint64_t SAL_SLOTS_ABI(slotsDetachBlocked)(uint8_t is_shared, uint32_t aliases, uint32_t references);
#endif

enum { SLAB_SHIFT = 18, LEAF_SHIFT = 15, LEAF_COUNT = 1 << 15 };
_Static_assert(SLAB_BYTES == 1 << SLAB_SHIFT, "one flag per slab");
typedef _Atomic uint8_t SlabFlag;
static _Atomic(SlabFlag *) slab_leaves[LEAF_COUNT];

// Leaves stay until the process ends. One covers eight gigabytes.
static bool register_slab(Slab *slab) {
    size_t leaf = (uintptr_t)slab >> SLAB_SHIFT >> LEAF_SHIFT;
    if (leaf >= LEAF_COUNT) return false;
    if (!atomic_load_explicit(&slab_leaves[leaf], memory_order_acquire)) {
        SlabFlag *flags = calloc(1 << LEAF_SHIFT, sizeof(*flags));
        if (!flags) return false;
        if (!SAL_SLOTS_ABI(slotsRegistryInstallLeaf)((uint64_t)(uintptr_t)&slab_leaves[leaf], (uint64_t)(uintptr_t)flags))
            free(flags);
    }
    SAL_SLOTS_ABI(slotsRegistrySetFlag)((uint64_t)(uintptr_t)slab_leaves, (uint64_t)(uintptr_t)slab, 1);
    return true;
}

static void forget_slab(Slab *slab) {
    SAL_SLOTS_ABI(slotsRegistrySetFlag)((uint64_t)(uintptr_t)slab_leaves, (uint64_t)(uintptr_t)slab, 0);
}

static inline Slab *registered_slab(uintptr_t address) {
    return (Slab *)(uintptr_t)SAL_SLOTS_ABI(slotsRegistryLookupSlab)((uint64_t)(uintptr_t)slab_leaves, (uint64_t)address);
}
