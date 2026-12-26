#include "sal_rt_containers_sal.h"

_Static_assert(offsetof(Block, data) == 16 && offsetof(Block, length) == 24 && offsetof(Block, width) == 32,
               "containers_abi Block layout");
_Static_assert(sizeof(Buffer) == 16 && offsetof(Buffer, index) == 8, "containers_abi Buffer layout");
_Static_assert(sizeof(MapIndex) == 16 && offsetof(MapIndex, mask) == 8, "containers_abi MapIndex layout");
_Static_assert(offsetof(Entry, key) == 0, "containers_abi Entry.key offset");

// Inline keys need no retain. Raw integers may have either sign, so only
// compare against a validated string block and require canonical padding.
static bool equal_inline_key(int64_t key, Block *block) {
    return block && block->kind == STRING && block->length == inline_length(key) &&
           pack_string(block->data, block->length) == key;
}

static bool equal_key(Entry entry, int64_t key) {
    if (entry.key == key) return true;
    if (!entry.managed) {
        if (!inline_string(entry.key) || inline_string(key)) return false;
        return equal_inline_key(entry.key, key_block(key));
    }
    Block *first = lookup(entry.key);
    if (inline_string(key)) return equal_inline_key(key, first);
    Block *second = key_block(key);
    if (!first || !second || first->kind != second->kind) return false;
    if (first->kind == DECIMAL) return sal_rt_dec_equals(entry.key, key);
    return first->length == second->length && !memcmp(first->data, second->data, first->length);
}

static uint64_t key_hash(int64_t key, bool managed) {
    if (inline_string(key)) return sal_containers_hash_inline_string((uint64_t)key);
    int64_t seed = sal_rt_hash_init();
    Block *block = managed ? lookup(key) : NULL;
    if (!block) return sal_rt_hash_mix(seed, key);
    if (block->kind == DECIMAL) return sal_rt_dec_hash(seed, key);
    return sal_containers_hash_bytes((uint64_t)(uintptr_t)block->data, (uint64_t)block->length);
}

static void add_bucket(MapIndex *table, Block *map, size_t index) {
    Entry entry = ((Entry *)map->data)[index];
    size_t slot = (size_t)sal_containers_find_empty_slot(
        (uint64_t)(uintptr_t)table, key_hash(entry.key, entry.managed));
    table->buckets[slot] = (uint32_t)(index + 1);
    if (entry.managed) table->has_handles = true;
    else if (inline_string(entry.key)) table->has_inline = true;
}

static void discard_index(Block *map) {
    if (!map->data) return;
    Buffer *buffer = (Buffer *)map->data - 1;
    if (buffer->index) return_index(buffer->index);
    buffer->index = NULL;
}

static MapIndex *map_index(Block *map) {
    if (map->length <= 8 || map->length > UINT32_MAX) return NULL;
    Buffer *buffer = (Buffer *)map->data - 1;
    MapIndex *table = buffer->index;
    // Freezing and sharing both build the index first. Readers never install
    // or invalidate one, even after scrubbing a private key.
    uint64_t epoch = atomic_load_explicit(&key_epoch, memory_order_relaxed) & ((UINT64_C(1) << 62) - 1);
    if (is_shared(map) || map->references == UINT32_MAX || (table && table->epoch == epoch)) return table;
    discard_index(map);
    size_t count = (size_t)sal_containers_map_bucket_count((uint64_t)map->length);
    if (!count) return NULL;
    table = take_index(count);
    if (!table) return NULL; // Ordered entries still allow a linear lookup.
    table->epoch = epoch;
    for (size_t index = 0; index < map->length; ++index) add_bucket(table, map, index);
    buffer->index = table;
    return table;
}

void prepare_map_index(Block *map) { (void)map_index(map); }

static void index_last(Block *map) {
    MapIndex *table = ((Buffer *)map->data - 1)->index;
    if (!table) return;
    if (sal_containers_map_needs_rehash((uint64_t)map->length, (uint64_t)table->mask))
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
        slot = (size_t)sal_containers_probe_next((uint64_t)slot, (uint64_t)table->mask);
    }
    return map->length;
}

// Between integers, the bits of a key decide. One that looks like a handle of
// another thread must not be followed, as that thread may free it meanwhile.
static size_t find_key(Block *map, int64_t key) {
    MapIndex *table = map_index(map);
    if (table && !table->has_handles && !table->has_inline)
        return (size_t)sal_containers_probe_raw_key((uint64_t)(uintptr_t)map, key, key_hash(key, false));
    if (table) {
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
