// Insertion-order map. Snapshot structural keys with a private handle so
// releasing the caller's string (or detaching its Own) cannot invalidate a key.
typedef struct {
    int64_t key, value;
    bool managed;
} Entry;

void visit_map_values(Block *map, SalValueHook visit) {
    Entry *entries = map->data;
    for (size_t index = 0; index < map->length; ++index) visit(&entries[index].value);
}

static bool managed_key(int64_t key) {
    Block *block = key_block(key);
    return block && (block->kind == STRING || block->kind == OWN || block->kind == DECIMAL);
}

static bool copy_key(Entry *entry) {
    if (!entry->managed) return true;
    Block *block = lookup(entry->key);
    if (!block) return sal_rt_set_trap(1);
    entry->key = clone_block(entry->key, block->kind);
    return entry->key != 0;
}

void release_keys(Block *map) {
    Entry *entries = map->data;
    for (size_t index = 0; index < map->length; ++index)
        if (entries[index].managed) sal_rt_handle_release(entries[index].key, 0);
}

bool clone_keys(Block *map) {
    Entry *entries = map->data;
    for (size_t index = 0; index < map->length; ++index) {
        if (!copy_key(&entries[index])) {
            map->length = index;
            release_keys(map);
            return false;
        }
    }
    return true;
}

static bool equal_key(Entry entry, int64_t key) {
    if (!entry.managed) return entry.key == key;
    Block *first = lookup(entry.key);
    Block *second = key_block(key);
    if (!first || !second || first->kind != second->kind) return false;
    if (first->kind == DECIMAL) return sal_rt_dec_equals(entry.key, key);
    return first->length == second->length && !memcmp(first->data, second->data, first->length);
}

#include "sal_rt_map_index.inc"

int64_t sal_rt_map_new(void) { return new_block(MAP, sizeof(Entry)); }
int64_t sal_rt_map_clone(int64_t handle) { return clone_block(handle, MAP); }
int64_t sal_rt_map_retain(int64_t handle) { return retain_alias(handle, MAP); }
int64_t sal_rt_map_drop(int64_t handle) { return drop_block(handle, MAP); }
int64_t sal_rt_map_len(int64_t handle) { return length_of(handle, MAP); }
int64_t sal_rt_map_ref_count(int64_t handle) { return references(handle, MAP); }
int64_t sal_rt_map_rc(int64_t handle) { return sal_rt_map_ref_count(handle); }

int64_t sal_rt_map_set(int64_t handle, int64_t key, int64_t value) {
    Block *map = detach(handle, MAP);
    if (!map) return 0;
    size_t index = find_key(map, key);
    if (index == map->length) {
        if (!reserve(map, index + 1)) return 0;
        Entry entry = {key, value, managed_key(key)};
        if (!copy_key(&entry)) return 0;
        if (map->retain) map->retain(&entry.value);
        ((Entry *)map->data)[map->length++] = entry;
        index_last(map);
    } else {
        int64_t *destination = &((Entry *)map->data)[index].value;
        if (map->retain) map->retain(&value);
        if (map->drop) map->drop(destination);
        *destination = value;
    }
    return 1;
}

int64_t sal_rt_map_get(int64_t handle, int64_t key) {
    Block *map = require_block(handle, MAP);
    if (!map) return 0;
    size_t index = find_key(map, key);
    if (index == map->length) return sal_rt_set_trap(1);
    return ((Entry *)map->data)[index].value;
}

int64_t sal_rt_map_has(int64_t handle, int64_t key) {
    Block *map = require_block(handle, MAP);
    return map && find_key(map, key) < map->length;
}

int64_t sal_rt_map_remove(int64_t handle, int64_t key) {
    Block *map = require_block(handle, MAP);
    if (!map) return 0;
    size_t index = find_key(map, key);
    if (index == map->length) return 0;
    map = detach(handle, MAP);
    if (!map) return 0;
    Entry *entry = (Entry *)map->data + index;
    if (entry->managed) sal_rt_handle_release(entry->key, 0);
    if (map->drop) map->drop(&entry->value);
    discard_index(map);
    memmove(entry, entry + 1, (--map->length - index) * sizeof(Entry));
    return 1;
}

int64_t sal_rt_map_key_at(int64_t handle, int64_t index) {
    Block *map = require_block(handle, MAP);
    return in_bounds(map, index) ? ((Entry *)map->data)[index].key : 0;
}

int64_t sal_rt_map_val_at(int64_t handle, int64_t index) {
    Block *map = require_block(handle, MAP);
    return in_bounds(map, index) ? ((Entry *)map->data)[index].value : 0;
}
