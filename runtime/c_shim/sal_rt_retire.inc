// The end of a thread and its reset. Cells that another thread may still hold
// keep their slab, and the owner stays behind to count them in.
static void free_slab(Slab *slab) {
    if (slab->home < CELL_CLASSES || slab->home == HANDLE_HOME) forget_slab(slab);
    free(slab);
}

static void free_owner(SalOwner *owner) {
    for (Slab *slab = owner->slabs, *previous; slab; slab = previous) {
        previous = slab->previous;
        free_slab(slab);
    }
    free_kept_pages(owner);
    free(owner);
}

static bool drain_remote(void) {
    SalOwner *owner = local.owner;
    if (!owner) return false;
    int64_t earlier = owner->drained;
    for (void *cell = take_remote(&owner->remote_blocks), *next; cell; cell = next) {
        memcpy(&next, cell, sizeof(next));
        put_cell(&local.arenas[slab_of(cell)->home], cell);
        ++owner->drained;
    }
    owner->drained += drain_handles(owner);
    return owner->drained != earlier;
}

void sal_rt_worker_drain_remote(void) {
    drain_remote();
    settle_returned();
}

void sal_rt_worker_register(void) {
    local.roaming |= MOVES_FIBERS;
    note_sharing();
}

static int64_t retire_arena(Arena *arena, SalOwner *owner) {
    int64_t held = 0;
    for (void *cell = arena->spare; cell; memcpy(&cell, cell, sizeof(cell))) ++slab_of(cell)->unused;
    for (Slab *slab = arena->head, *previous; slab; slab = previous) {
        previous = slab->previous;
        size_t issued = (slab->bytes - sizeof(Slab) - unissued(slab)) / slab->stride;
        if (issued == slab->unused) {
            free_slab(slab);
            continue;
        }
        held += (int64_t)(issued - slab->unused);
        slab->previous = owner->slabs;
        owner->slabs = slab;
    }
    *arena = (Arena){0};
    return held;
}

static void retire_owner(void) {
    SalOwner *owner = local.owner;
    if (!owner) return;
    drain_remote();
    int64_t held = owner->drained + retire_handles(owner);
    for (size_t home = 0; home <= HANDLE_HOME; ++home) held += retire_arena(&local.arenas[home], owner);
    local.owner = NULL;
    if (sal_slab_owner_retire_delta((uint64_t)(uintptr_t)&owner->held, (uint64_t)held)) free_owner(owner);
}

static void end_thread(void *unused) {
    (void)unused;
    local.watched = false;
    free_worker_chunks();
    retire_owner();
    local.live = local.strings = 0;
}
