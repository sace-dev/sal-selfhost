#ifndef SAL_RT_CONTAINERS_SAL_H
#define SAL_RT_CONTAINERS_SAL_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifdef SAL_RT_CONTAINERS_SAL
// Pure-SAL container math and map-indexing ABI (compiled from runtime/sal/containers_abi.sal).
extern uint64_t sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersBufferGroup(uint64_t bytes);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersCheckedGrowthBytes(
    uint64_t count, uint64_t width, int64_t use_min_eight);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersHashMix(
    uint64_t accumulator, uint64_t word);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersHashInlineString(uint64_t packed_key);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersHashBytes(
    uint64_t data_address, uint64_t length);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersMapBucketCount(uint64_t length);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersMapNeedsRehash(
    uint64_t length, uint64_t mask);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersProbeNext(
    uint64_t slot, uint64_t mask);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersFindEmptySlot(
    uint64_t table_address, uint64_t hash);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersProbeRawKey(
    uint64_t map_address, int64_t key, uint64_t hash);
#define sal_containers_buffer_group sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersBufferGroup
#define sal_containers_checked_growth_bytes sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersCheckedGrowthBytes
#define sal_containers_hash_mix sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersHashMix
#define sal_containers_hash_inline_string sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersHashInlineString
#define sal_containers_hash_bytes sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersHashBytes
#define sal_containers_map_bucket_count sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersMapBucketCount
#define sal_containers_map_needs_rehash sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersMapNeedsRehash
#define sal_containers_probe_next sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersProbeNext
#define sal_containers_find_empty_slot sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersFindEmptySlot
#define sal_containers_probe_raw_key sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersProbeRawKey
#else
static inline uint64_t sal_containers_buffer_group(uint64_t bytes) {
    uint64_t group = 6;
    while (group < 63 && (UINT64_C(1) << group) < bytes) ++group;
    return group;
}
static inline uint64_t sal_containers_checked_growth_bytes(uint64_t count, uint64_t width, int64_t use_min_eight) {
    if (!count || !width) return 0;
    uint64_t limit = (uint64_t)(PTRDIFF_MAX - 16) / width;
    if (count > limit) return 0;
    if (use_min_eight && count < 8 && limit >= 8) count = 8;
    uint64_t bytes = count * width;
    return bytes <= (UINT64_C(1) << 62) ? bytes : 0;
}
static inline uint64_t sal_containers_hash_mix(uint64_t accumulator, uint64_t word) {
    uint64_t bits = accumulator * UINT64_C(1099511628211);
    bits ^= word + UINT64_C(0x9e3779b97f4a7c15);
    bits = (bits ^ (bits >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    bits = (bits ^ (bits >> 27)) * UINT64_C(0x94d049bb133111eb);
    return bits ^ (bits >> 31);
}
static inline uint64_t sal_containers_hash_inline_string(uint64_t packed_key) {
    uint64_t hash = UINT64_C(14695981039346656037), len = (packed_key >> 56) & 7;
    for (uint64_t i = 0; i < len; ++i)
        hash = (hash ^ (uint8_t)(packed_key >> (8 * i))) * UINT64_C(1099511628211);
    return hash;
}
static inline uint64_t sal_containers_hash_bytes(uint64_t data_address, uint64_t length) {
    uint64_t hash = UINT64_C(14695981039346656037);
    if (!data_address || !length) return hash;
    const uint8_t *bytes = (const uint8_t *)(uintptr_t)data_address;
    for (uint64_t i = 0; i < length; ++i) hash = (hash ^ bytes[i]) * UINT64_C(1099511628211);
    return hash;
}
static inline uint64_t sal_containers_map_bucket_count(uint64_t length) {
    if (length <= 8 || length > UINT32_MAX) return 0;
    uint64_t count = 32;
    while (count < 2 * length) count *= 2;
    return count;
}
static inline uint64_t sal_containers_map_needs_rehash(uint64_t length, uint64_t mask) {
    return (length > UINT32_MAX || (mask != UINT64_MAX && length * 2 > mask + 1)) ? 1 : 0;
}
static inline uint64_t sal_containers_probe_next(uint64_t slot, uint64_t mask) {
    return (slot + 1) & mask;
}
static inline uint64_t sal_containers_read_u64(const uint8_t *base, size_t offset) {
    uint64_t value = 0;
    memcpy(&value, base + offset, sizeof(value));
    return value;
}
static inline uint32_t sal_containers_read_u32(const uint8_t *base, size_t offset) {
    uint32_t value = 0;
    memcpy(&value, base + offset, sizeof(value));
    return value;
}
static inline uint64_t sal_containers_find_empty_slot(uint64_t table_address, uint64_t hash) {
    const uint8_t *table = (const uint8_t *)(uintptr_t)table_address;
    uint64_t mask = sal_containers_read_u64(table, 8);
    uint64_t slot = hash & mask;
    while (sal_containers_read_u32(table, 16 + (size_t)slot * sizeof(uint32_t))) slot = (slot + 1) & mask;
    return slot;
}
static inline uint64_t sal_containers_probe_raw_key(uint64_t map_address, int64_t key, uint64_t hash) {
    const uint8_t *block = (const uint8_t *)(uintptr_t)map_address;
    const uint8_t *entries = (const uint8_t *)(uintptr_t)sal_containers_read_u64(block, 16);
    uint64_t length = sal_containers_read_u64(block, 24), stride = sal_containers_read_u64(block, 32);
    const uint8_t *table = (const uint8_t *)(uintptr_t)sal_containers_read_u64(entries - 8, 0);
    uint64_t mask = sal_containers_read_u64(table, 8);
    uint64_t slot = hash & mask;
    for (;;) {
        uint32_t bucket = sal_containers_read_u32(table, 16 + (size_t)slot * sizeof(uint32_t));
        if (!bucket) return length;
        uint64_t index = (uint64_t)(bucket - 1);
        int64_t entry_key = 0;
        memcpy(&entry_key, entries + index * stride, sizeof(entry_key));
        if (entry_key == key) return index;
        slot = (slot + 1) & mask;
    }
}
#endif
#endif
