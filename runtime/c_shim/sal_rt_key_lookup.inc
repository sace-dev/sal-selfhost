// A chunk can straddle two buckets.
static Slab *worker_chunk(uintptr_t address) {
    for (size_t offset = 0; worker.epoch && offset < 2; ++offset) {
        Slab *slab = worker_slabs[(address / SLAB_BYTES - offset) % SLAB_BUCKETS];
        for (; slab; slab = slab->next_bucket)
            if (slab->epoch == worker.epoch && address - (uintptr_t)slab < slab->bytes) return slab;
    }
    return NULL;
}

// Only issued, stride-aligned live keys qualify, from any thread. Neither raw
// integers nor inline data addresses are safe to read.
Block *key_block(int64_t key) {
    if (key <= 0) return key < 0 ? literal_block(key) : NULL;
    uintptr_t address = (uintptr_t)key & ~(uintptr_t)1;
    if (address % 16) return NULL;
    Slab *slab = registered_slab(address);
    if (!slab) slab = worker_chunk(address);
    if (!slab) return NULL;
    size_t distance = (uintptr_t)slab + slab->bytes - address;
    if (distance > slab->bytes - sizeof(Slab) - unissued(slab) || distance % slab->stride) return NULL;
    if (slab->stride == sizeof(Cell)) {
        Cell *cell = (Cell *)address;
        return (key & 1) && cell->kind == OWN ? cell->block : NULL;
    }
    Block *block = (Block *)address;
    if ((key & 1) || !load_count(&block->references)) return NULL;
    return block->kind == STRING || block->kind == DECIMAL ? block : NULL;
}
