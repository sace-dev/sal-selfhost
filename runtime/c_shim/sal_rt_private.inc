// Scrub abandoned writable copies before releasing their backing buffers.
// Ordinary compiler workloads skip the scan entirely.
static void clear_private_strings(void) {
    for (size_t group = 0; group < sizeof(cells) / sizeof(cells[0]); ++group) {
        if (!cells[group].has_private) continue;
        size_t stride = sizeof(Block) + inline_bytes[group];
        for (Slab *slab = cells[group].head; slab; slab = slab->previous) {
            size_t start = sizeof(Slab) + slab->remaining;
            for (size_t offset = start; offset < SLAB_BYTES; offset += stride) {
                Block *block = (Block *)((char *)slab + offset);
                if (block->references && (block->flags & SAL_FLAG_PRIVATE))
                    sal_rt_zeroize_mem((intptr_t)block->data, block->length);
            }
        }
    }
}
