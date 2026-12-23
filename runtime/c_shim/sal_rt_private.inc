static void visit_cells(Arena *arena, void (*visit)(void *cell)) {
    for (Slab *slab = arena->head; slab; slab = slab->previous)
        for (size_t offset = sizeof(Slab) + unissued(slab); offset < slab->bytes; offset += slab->stride)
            visit((char *)slab + offset);
}

static void scrub_private(void *cell) {
    Block *block = cell;
    if (block->references && (block->flags & SAL_FLAG_PRIVATE))
        sal_rt_zeroize_mem((intptr_t)block->data, block->length);
}

// Scrub abandoned writable copies before releasing their backing buffers.
// Ordinary compiler workloads skip the scan entirely.
static void clear_private_strings(void) {
    for (size_t group = 0; group < CELL_CLASSES; ++group)
        if (cells[group].has_private) visit_cells(&cells[group], scrub_private);
}
