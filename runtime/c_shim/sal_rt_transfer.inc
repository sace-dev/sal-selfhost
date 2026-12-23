// Header workers finish before the coordinator consumes any handles.
// All slab links and live pointers refer to heap storage, never to TLS.
struct SalTransfer {
    Arena arenas[HANDLE_HOME + 1];
    int64_t allocations, texts;
};

SalTransfer *sal_rt_detach_arenas(void) {
    if (worker.epoch || local.roaming) return NULL;
    SalTransfer *transfer = malloc(sizeof(*transfer));
    if (!transfer) return NULL;
    memcpy(transfer->arenas, local.arenas, sizeof(local.arenas));
    transfer->allocations = local.live;
    transfer->texts = local.strings;
    memset(local.arenas, 0, sizeof(local.arenas));
    sal_rt_reset_runtime();
    return transfer;
}

static void adopt_arena(Arena *target, Arena incoming) {
    target->has_private |= incoming.has_private;
    for (Slab *slab = incoming.head; slab;) {
        Slab *previous = slab->previous;
        slab->owner = local.owner;
        slab->previous = target->head;
        target->head = slab;
        slab = previous;
    }
    while (incoming.spare) {
        void *cell = incoming.spare;
        memcpy(&incoming.spare, cell, sizeof(cell));
        put_cell(target, cell);
    }
}

void sal_rt_adopt_arenas(SalTransfer *transfer) {
    if (!ensure_owner()) sal_rt_set_trap(1);
    for (size_t home = 0; home <= HANDLE_HOME; ++home)
        adopt_arena(&local.arenas[home], transfer->arenas[home]);
    local.live += transfer->allocations;
    local.strings += transfer->texts;
    free(transfer);
}
