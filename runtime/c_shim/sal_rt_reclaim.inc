// The reset of a thread. It ends all values that never left the thread, and
// gives up their share of those that did. First, the counts of local values are
// pinned like frozen ones. The hooks of a local container then release only what
// it holds of other values, while its local parts wait for the sweep.
static inline bool is_local(Block *block) {
    uint8_t flags = load_flags(block);
    return SAL_SLOTS_ABI(slotsIsLocalBlock)((uint64_t)flags, (flags & SAL_FLAG_ROAMING) ? 0u : (uint64_t)block->references) != 0;
}

static void pin_block(void *cell) {
    Block *block = cell;
    if (is_local(block)) block->references = UINT32_MAX;
}

static void pin_handle(Block *block, uint32_t *aliases) {
    (void)block;
    *aliases = UINT32_MAX;
}

static void release_payload(void *cell) {
    Block *block = cell;
    if (!is_local(block)) return;
    if (block->kind == MAP) release_keys(block);
    if (block->drop) visit_payload(block, block->drop);
}

// A local handle can also lead to a block of another thread.
static void release_contents(Block *block, uint32_t *aliases) {
    (void)aliases;
    if (last_reference(block)) destroy_block(block);
}

static void visit_blocks(void (*visit)(void *cell)) {
    for (size_t group = 0; group < CELL_CLASSES; ++group) visit_cells(&cells[group], visit);
}

static void release_others(void) {
    visit_blocks(pin_block);
    visit_handles(pin_handle);
    visit_blocks(release_payload);
    visit_handles(release_contents);
}

static void reclaim_block(void *cell) {
    if (is_local(cell)) recycle(cell);
}

// Without shared values, no scan of the cells is needed. The values of a thread
// that runs fibers stay, and a worker arena never holds shared ones.
static void release_storage(void) {
    drain_remote();
    uint32_t state_bits = (rewinds_cells() ? 1u : 0u) |
                          (atomic_load_explicit(&sharing, memory_order_relaxed) ? 2u : 0u);
    uint64_t plan = SAL_SLOTS_ABI(slotsReclaimPlan)((uint64_t)local.roaming, state_bits);
    bool ends_values = (plan & 1u) != 0;
    if (plan & 2u) release_others();
    free_worker_chunks();
    if (ends_values) reclaim_handles();
    if (!local.roaming) {
        clear_private_strings();
        for (size_t home = 0; home <= HANDLE_HOME; ++home) {
            for (Slab *slab = local.arenas[home].head, *previous; slab; slab = previous) {
                previous = slab->previous;
                free_slab(slab);
            }
            local.arenas[home] = (Arena){0};
        }
    } else if (ends_values) {
        visit_blocks(reclaim_block);
    }
    retire_owner();
    local.live = local.strings = 0;
    local.roaming &= MOVES_FIBERS;
}
