_Static_assert(sizeof(Entry) == 24 && offsetof(Entry, key) == 0 && offsetof(Entry, value) == 8,
               "containers_abi Entry layout");
_Static_assert(offsetof(Block, retain) == 0 && offsetof(Block, drop) == 8 && offsetof(Block, references) == 40 &&
                   offsetof(Block, kind) == 44 && offsetof(Block, flags) == 46 && STRING == 0 && LIST == 1 && MAP == 2,
               "containers_abi Block fast-path layout");
#ifndef SAL_RT_CHECKED_SLOTS
_Static_assert(offsetof(Cell, block) == 0 && offsetof(Cell, aliases) == 8, "containers_abi Cell layout");
#endif

static int64_t SAL_COLD map_set_slow(int64_t handle, int64_t key, int64_t value) {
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

int64_t SAL_HOT sal_rt_map_set(int64_t handle, int64_t key, int64_t value) {
#ifndef SAL_RT_CHECKED_SLOTS
    if (SAL_LIKELY(sal_containers_map_set_existing_raw((uint64_t)handle, (uint64_t)key, value) != 0))
        return 1;
#endif
    return map_set_slow(handle, key, value);
}

static int64_t SAL_COLD map_get_slow(int64_t handle, int64_t key) {
    Block *map = require_block(handle, MAP);
    if (!map) return 0;
    size_t index = find_key(map, key);
    if (index == map->length) return sal_rt_set_trap(1);
    return ((Entry *)map->data)[index].value;
}

int64_t SAL_HOT sal_rt_map_get(int64_t handle, int64_t key) {
#ifndef SAL_RT_CHECKED_SLOTS
    uint64_t slot = sal_containers_map_find_raw_slot((uint64_t)handle, (uint64_t)key);
    if (SAL_LIKELY(slot > 1)) return *(const int64_t *)(uintptr_t)slot;
#endif
    return map_get_slow(handle, key);
}

static int64_t SAL_COLD map_has_slow(int64_t handle, int64_t key) {
    Block *map = require_block(handle, MAP);
    return map && find_key(map, key) < map->length;
}

int64_t SAL_HOT sal_rt_map_has(int64_t handle, int64_t key) {
#ifndef SAL_RT_CHECKED_SLOTS
    uint64_t slot = sal_containers_map_find_raw_slot((uint64_t)handle, (uint64_t)key);
    if (SAL_LIKELY(slot != 0)) return slot > 1 ? 1 : 0;
#endif
    return map_has_slow(handle, key);
}
