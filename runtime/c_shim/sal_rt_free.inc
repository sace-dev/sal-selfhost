static void free_arena(Arena *arena) {
    Slab *slab = arena->head;
    while (slab) {
        Slab *previous = slab->previous;
        free(slab);
        slab = previous;
    }
    *arena = (Arena){0};
}

static void free_arenas(void) {
    free_worker_chunks();
    clear_private_strings();
    for (size_t group = 0; group < sizeof(cells) / sizeof(cells[0]); ++group)
        free_arena(&cells[group]);
    for (size_t group = 0; group < sizeof(backing) / sizeof(backing[0]); ++group)
        free_arena(&backing[group]);
}
