// Buckets contain dense entry offsets plus one. The entry buffer owns the
// index, so realloc preserves it and both drop and bulk reset reclaim it.
typedef struct {
    uint64_t epoch;
    size_t mask;
    uint32_t buckets[];
} MapIndex;

static uint64_t key_hash(int64_t key, bool managed) {
    int64_t seed = sal_rt_hash_init();
    Block *block = managed ? lookup(key) : NULL;
    if (!block) return sal_rt_hash_mix(seed, key);
    if (block->kind == DECIMAL) return sal_rt_dec_hash(seed, key);
    uint64_t hash = seed;
    const uint8_t *bytes = block->data;
    for (size_t index = 0; index < block->length; ++index)
        hash = (hash ^ bytes[index]) * UINT64_C(1099511628211);
    return hash;
}

static void add_bucket(MapIndex *table, Block *map, size_t index) {
    Entry entry = ((Entry *)map->data)[index];
    size_t slot = key_hash(entry.key, entry.managed) & table->mask;
    while (table->buckets[slot]) slot = (slot + 1) & table->mask;
    table->buckets[slot] = (uint32_t)(index + 1);
}

static void discard_index(Block *map) {
    if (!map->data) return;
    Buffer *buffer = (Buffer *)map->data - 1;
    free(buffer->index);
    buffer->index = NULL;
}

static MapIndex *map_index(Block *map) {
    if (map->length <= 8 || map->length > UINT32_MAX) return NULL;
    Buffer *buffer = (Buffer *)map->data - 1;
    MapIndex *table = buffer->index;
    if (table && table->epoch == key_epoch) return table;
    discard_index(map);
    size_t count = 32;
    while (count < 2 * map->length) count *= 2;
    table = calloc(1, sizeof(MapIndex) + count * sizeof(uint32_t));
    if (!table) return NULL; // The ordered entries still allow a linear lookup.
    table->mask = count - 1;
    table->epoch = key_epoch;
    for (size_t index = 0; index < map->length; ++index) add_bucket(table, map, index);
    buffer->index = table;
    return table;
}

static void index_last(Block *map) {
    MapIndex *table = ((Buffer *)map->data - 1)->index;
    if (!table) return;
    if (map->length > UINT32_MAX || map->length * 2 > table->mask + 1)
        discard_index(map);
    else
        add_bucket(table, map, map->length - 1);
}

static size_t probe(Block *map, int64_t key, uint64_t hash) {
    MapIndex *table = ((Buffer *)map->data - 1)->index;
    Entry *entries = map->data;
    size_t slot = hash & table->mask;
    while (table->buckets[slot]) {
        size_t index = table->buckets[slot] - 1;
        if (equal_key(entries[index], key)) return index;
        slot = (slot + 1) & table->mask;
    }
    return map->length;
}

static size_t find_key(Block *map, int64_t key) {
    if (map_index(map)) {
        bool managed = managed_key(key);
        size_t index = probe(map, key, key_hash(key, managed));
        // A raw integer inserted before a handle was issued can equal its bits.
        if (!managed) return index;
        size_t raw = probe(map, key, key_hash(key, false));
        return raw < index ? raw : index;
    }
    Entry *entries = map->data;
    for (size_t index = 0; index < map->length; ++index)
        if (equal_key(entries[index], key)) return index;
    return map->length;
}
