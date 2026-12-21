// Header workers finish before the coordinator consumes any handles.
// All slab links and live pointers refer to heap storage, never to TLS.
struct SalTransfer {
    Arena blocks[sizeof(cells) / sizeof(cells[0])];
    Arena buffers[sizeof(backing) / sizeof(backing[0])];
    Arena aliases;
    int64_t allocations, texts;
};

SalTransfer *sal_rt_detach_arenas(void) {
    SalTransfer *transfer = malloc(sizeof(*transfer));
    if (!transfer) return NULL;
    memcpy(transfer->blocks, cells, sizeof(cells));
    memcpy(transfer->buffers, backing, sizeof(backing));
    transfer->aliases = handles;
    transfer->allocations = live;
    transfer->texts = strings;
    memset(cells, 0, sizeof(cells));
    memset(backing, 0, sizeof(backing));
    handles = (Arena){0};
    live = strings = 0;
    sal_rt_reset_runtime();
    return transfer;
}

static void adopt_arena(Arena *target, Arena incoming) {
    for (Slab *slab = incoming.head; slab;) {
        Slab *previous = slab->previous;
        if (slab->stride) {
            size_t bucket = (uintptr_t)slab / SLAB_BYTES % SLAB_BUCKETS;
            slab->next_bucket = handle_slabs[bucket];
            handle_slabs[bucket] = slab;
        }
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
    for (size_t index = 0; index < sizeof(cells) / sizeof(cells[0]); ++index)
        adopt_arena(&cells[index], transfer->blocks[index]);
    for (size_t index = 0; index < sizeof(backing) / sizeof(backing[0]); ++index)
        adopt_arena(&backing[index], transfer->buffers[index]);
    adopt_arena(&handles, transfer->aliases);
    live += transfer->allocations;
    strings += transfer->texts;
    free(transfer);
}
