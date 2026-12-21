struct SalSnapshot {
    Slab *buckets[SLAB_BUCKETS];
    uint32_t counts[];
};

// A slab can straddle two buckets. Only issued, stride-aligned live keys
// qualify. Neither raw integers nor inline data addresses are safe to read.
static Block *find_key_block(int64_t key, Slab *const *buckets) {
    uintptr_t address = (uintptr_t)key & ~(uintptr_t)1;
    if (address % 16) return NULL;
    for (size_t offset = 0; offset < 2; ++offset) {
        size_t bucket = (address / SLAB_BYTES - offset) % SLAB_BUCKETS;
        for (Slab *slab = buckets[bucket]; slab; slab = slab->next_bucket) {
            if (slab->epoch && slab->epoch != worker.epoch) continue;
            uintptr_t distance = (uintptr_t)slab + slab->bytes - address;
            if (!distance || distance > slab->bytes - sizeof(Slab) - slab->remaining ||
                distance % slab->stride) continue;
            if (slab->stride == sizeof(Cell)) {
                Cell *cell = (Cell *)address;
                return (key & 1) && cell->kind == OWN ? cell->block : NULL;
            }
            Block *block = (Block *)address;
            if ((key & 1) || !block->references) return NULL;
            return block->kind == STRING || block->kind == DECIMAL ? block : NULL;
        }
    }
    return NULL;
}

Block *key_block(int64_t key) {
    if (key <= 0) return key < 0 ? literal_block(key) : NULL;
    Block *local = find_key_block(key, handle_slabs);
    if (local || !frozen_snapshot) return local;
    return find_key_block(key, frozen_snapshot->buckets);
}
