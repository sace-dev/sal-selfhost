#ifndef SAL_RT_CONTAINERS_FAST_H
#define SAL_RT_CONTAINERS_FAST_H
#include <stdint.h>
#if defined(__GNUC__) || defined(__clang__)
#define SAL_CONTAINERS_PURE __attribute__((pure))
#else
#define SAL_CONTAINERS_PURE
#endif
#ifdef SAL_RT_CONTAINERS_SAL
// Pure-SAL container fast paths (compiled from runtime/sal/containers_abi.sal).
extern int64_t SAL_CONTAINERS_PURE sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersListLength(
    uint64_t handle);
extern uint64_t SAL_CONTAINERS_PURE sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersListSlotRaw(
    uint64_t handle, uint64_t index);
extern int64_t SAL_CONTAINERS_PURE sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersStringLength(
    uint64_t handle);
extern int64_t SAL_CONTAINERS_PURE sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersStringByteAt(
    uint64_t handle, uint64_t index);
extern int64_t SAL_CONTAINERS_PURE sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersStringEqualsFast(
    uint64_t left, uint64_t right);
extern uint64_t SAL_CONTAINERS_PURE sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersCowFast(
    uint64_t handle, uint8_t kind);
extern uint64_t SAL_CONTAINERS_PURE sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersMapFindRawSlot(
    uint64_t handle, uint64_t key);
extern int64_t sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersMapSetExistingRaw(
    uint64_t handle, uint64_t key, int64_t value);
#define sal_containers_list_len sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersListLength
#define sal_containers_list_slot_raw sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersListSlotRaw
#define sal_containers_str_len sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersStringLength
#define sal_containers_str_byte_at sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersStringByteAt
#define sal_containers_str_eq_fast sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersStringEqualsFast
#define sal_containers_cow_fast sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersCowFast
#define sal_containers_map_find_raw_slot sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersMapFindRawSlot
#define sal_containers_map_set_existing_raw \
    sal_fn_runtime_3a_3asal_3a_3acontainers_5fabi_3a_3acontainersMapSetExistingRaw
#else
// Stage-0 C fallback: decline fast path so callers execute the C slow path.
static inline int64_t sal_containers_list_len(uint64_t handle) { (void)handle; return -1; }
static inline uint64_t sal_containers_list_slot_raw(uint64_t handle, uint64_t index) {
    (void)handle; (void)index; return 0;
}
static inline int64_t sal_containers_str_len(uint64_t handle) { (void)handle; return -1; }
static inline int64_t sal_containers_str_byte_at(uint64_t handle, uint64_t index) {
    (void)handle; (void)index; return -1;
}
static inline int64_t sal_containers_str_eq_fast(uint64_t left, uint64_t right) {
    (void)left; (void)right; return -1;
}
static inline uint64_t sal_containers_cow_fast(uint64_t handle, uint8_t kind) {
    (void)handle; (void)kind; return 0;
}
static inline uint64_t sal_containers_map_find_raw_slot(uint64_t handle, uint64_t key) {
    (void)handle; (void)key; return 0;
}
static inline int64_t sal_containers_map_set_existing_raw(uint64_t handle, uint64_t key, int64_t value) {
    (void)handle; (void)key; (void)value; return 0;
}
#endif
#endif
