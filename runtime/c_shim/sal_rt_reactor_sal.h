#ifndef SAL_RT_REACTOR_SAL_H
#define SAL_RT_REACTOR_SAL_H
#include <limits.h>
#include <stdint.h>
#ifdef SAL_RT_REACTOR_SAL
// Pure-SAL reactor timer, deadline, and slot-matching ABI (compiled from runtime/sal/reactor_abi.sal).
extern int64_t sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorDeadlineFromDelay(
    int64_t now_nanos, int64_t delay_millis);
extern int64_t sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorRemainingNanos(
    int64_t deadline_nanos, int64_t now_nanos);
extern int64_t sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorWaitMillis(
    int64_t deadline_nanos, int64_t now_nanos);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorIsDeadlineExpired(
    int64_t deadline_nanos, int64_t now_nanos);
extern int64_t sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorEarliestDeadline(
    int64_t first_deadline, int64_t second_deadline);
extern int64_t sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorSelectEarliestDeadlineIndex(
    uint64_t deadlines_address, int64_t count);
extern int64_t sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorCountExpiredDeadlines(
    uint64_t deadlines_address, int64_t count, int64_t now_nanos);
extern int64_t sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorHandlePlace(int64_t handle);
extern int64_t sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorHandlePageIndex(int64_t handle);
extern int64_t sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorHandleSlotIndex(int64_t handle);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorSlotMatchesHandle(
    int64_t slot_handle, int64_t expected_handle);
extern int64_t sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorWaitStatus(
    uint64_t handle_matches, int64_t deadline_nanos, int64_t now_nanos);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorTimerHeapNextCapacity(
    uint64_t current_capacity, uint64_t current_count);
#define sal_reactor_deadline_from_delay sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorDeadlineFromDelay
#define sal_reactor_remaining_nanos sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorRemainingNanos
#define sal_reactor_wait_millis sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorWaitMillis
#define sal_reactor_is_deadline_expired sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorIsDeadlineExpired
#define sal_reactor_earliest_deadline sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorEarliestDeadline
#define sal_reactor_select_earliest_index sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorSelectEarliestDeadlineIndex
#define sal_reactor_count_expired sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorCountExpiredDeadlines
#define sal_reactor_handle_place sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorHandlePlace
#define sal_reactor_handle_page_index sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorHandlePageIndex
#define sal_reactor_handle_slot_index sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorHandleSlotIndex
#define sal_reactor_slot_matches_handle sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorSlotMatchesHandle
#define sal_reactor_wait_status sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorWaitStatus
#define sal_reactor_timer_heap_next_capacity sal_fn_runtime_3a_3asal_3a_3areactor_5fabi_3a_3areactorTimerHeapNextCapacity
#else
// Stage-0 seed-only fallback (used when compiling C without sal_rt_reactor_sal.o).
static inline int64_t sal_reactor_deadline_from_delay(int64_t now_nanos, int64_t delay_millis) {
    if (delay_millis <= 0) return now_nanos;
    int64_t most = (INT64_MAX - now_nanos) / 1000000;
    return delay_millis > most ? INT64_MAX : now_nanos + delay_millis * 1000000;
}
static inline int64_t sal_reactor_handle_page_index(int64_t handle) {
    return handle > 0 ? ((handle & ((1 << 20) - 1)) / 1024) : -1;
}
static inline int64_t sal_reactor_handle_slot_index(int64_t handle) {
    return handle > 0 ? (handle & 1023) : -1;
}
static inline uint64_t sal_reactor_slot_matches_handle(int64_t slot_handle, int64_t expected_handle) {
    return expected_handle > 0 && slot_handle == expected_handle ? 1 : 0;
}
static inline int64_t sal_reactor_wait_status(
    uint64_t handle_matches, int64_t deadline_nanos, int64_t now_nanos) {
    if (!handle_matches) return -4;
    if (deadline_nanos >= 0 && deadline_nanos <= now_nanos) return -2;
    return 0;
}
static inline uint64_t sal_reactor_timer_heap_next_capacity(uint64_t current_capacity, uint64_t current_count) {
    if (current_count + 1 < current_capacity) return current_capacity;
    return current_capacity ? 2 * current_capacity : 64;
}
#endif
#endif
