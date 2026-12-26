#ifndef SAL_RT_SLAB_SAL_H
#define SAL_RT_SLAB_SAL_H
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>
#ifdef SAL_RT_SLAB_SAL
// Pure-SAL slab allocator ABI (compiled from runtime/sal/slab_{owner,core,abi}.sal).
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabCellHome(uint64_t cell_address);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabCellGroup(uint64_t byte_count);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabRequiredBytes(uint64_t stride_bytes);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabUnissuedBytes(uint64_t slab_address);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabPopSpare(uint64_t spare_field_address);
extern void sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabPushSpare(uint64_t spare_field_address, uint64_t cell_address);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabIssueCell(uint64_t slab_address, uint64_t stride_bytes);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabTakeFast(uint64_t arena_address, uint64_t stride_bytes);
extern void sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabPrepareOwner(uint64_t slab_address, uint64_t owner_address);
extern void sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabPrepareLayout(uint64_t slab_address, uint64_t stride_bytes, uint64_t home_index);
extern void sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabAttachHead(uint64_t arena_address, uint64_t slab_address);
extern void sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabInboxSend(uint64_t remote_head_address, uint64_t cell_address);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabInboxTakeAll(uint64_t remote_head_address);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabOwnerSettle(uint64_t held_field_address);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabOwnerRetireDelta(uint64_t held_field_address, uint64_t transferred_held);
#define sal_slab_cell_home sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabCellHome
#define sal_slab_cell_group sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabCellGroup
#define sal_slab_required_bytes sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabRequiredBytes
#define sal_slab_unissued_bytes sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabUnissuedBytes
#define sal_slab_pop_spare sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabPopSpare
#define sal_slab_push_spare sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabPushSpare
#define sal_slab_issue_cell sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabIssueCell
#define sal_slab_take_fast sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabTakeFast
#define sal_slab_prepare_owner sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabPrepareOwner
#define sal_slab_prepare_layout sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabPrepareLayout
#define sal_slab_attach_head sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabAttachHead
#define sal_slab_inbox_send sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabInboxSend
#define sal_slab_inbox_take_all sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabInboxTakeAll
#define sal_slab_owner_settle sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabOwnerSettle
#define sal_slab_owner_retire_delta sal_fn_runtime_3a_3asal_3a_3aslab_5fabi_3a_3aslabOwnerRetireDelta
#else
// Stage-0 seed-only fallback (used only when an older sal3 seed compiles C without sal_rt_slab_sal.o).
static inline uint64_t sal_slab_cell_home(uint64_t cell) { return cell & ~(uint64_t)(262144u - 1u); }
static inline uint64_t sal_slab_cell_group(uint64_t bytes) {
    if (bytes <= 64) return (bytes + 15) >> 4;
    if (bytes > 2048) return 0;
    static const uint8_t groups[] = {5, 6, 7, 7, 8, 8, 8, 8, 9, 9, 9, 9, 9, 9, 9, 9};
    return groups[(bytes - 1) >> 7];
}
static inline uint64_t sal_slab_required_bytes(uint64_t stride) {
    uint64_t total = 64u + stride;
    return total < 262144u ? 262144u : total;
}
static inline uint64_t sal_slab_unissued_bytes(uint64_t slab) {
    return atomic_load_explicit((_Atomic uint64_t *)(uintptr_t)(slab + 16u), memory_order_relaxed);
}
static inline uint64_t sal_slab_pop_spare(uint64_t spare_field) {
    uint64_t cell, next;
    memcpy(&cell, (void *)(uintptr_t)spare_field, sizeof(cell));
    memcpy(&next, (void *)(uintptr_t)cell, sizeof(next));
    memcpy((void *)(uintptr_t)spare_field, &next, sizeof(next));
    return cell;
}
static inline void sal_slab_push_spare(uint64_t spare_field, uint64_t cell) {
    uint64_t head;
    memcpy(&head, (void *)(uintptr_t)spare_field, sizeof(head));
    memcpy((void *)(uintptr_t)cell, &head, sizeof(head));
    memcpy((void *)(uintptr_t)spare_field, &cell, sizeof(cell));
}
static inline uint64_t sal_slab_issue_cell(uint64_t slab, uint64_t stride) {
    _Atomic uint64_t *rem = (_Atomic uint64_t *)(uintptr_t)(slab + 16u);
    uint64_t next = atomic_load_explicit(rem, memory_order_relaxed) - stride;
    atomic_store_explicit(rem, next, memory_order_relaxed);
    return slab + 64u + next;
}
static inline uint64_t sal_slab_take_fast(uint64_t arena, uint64_t stride) {
    uint64_t spare, head;
    memcpy(&spare, (void *)(uintptr_t)(arena + 8u), sizeof(spare));
    if (spare) return sal_slab_pop_spare(arena + 8u);
    memcpy(&head, (void *)(uintptr_t)arena, sizeof(head));
    if (!head || sal_slab_unissued_bytes(head) < stride) return 0;
    return sal_slab_issue_cell(head, stride);
}
static inline void sal_slab_prepare_owner(uint64_t slab, uint64_t owner) {
    uint64_t zero = 0;
    memcpy((void *)(uintptr_t)slab, &zero, sizeof(zero));
    memcpy((void *)(uintptr_t)(slab + 8u), &owner, sizeof(owner));
}
static inline void sal_slab_prepare_layout(uint64_t slab, uint64_t stride, uint64_t home) {
    uint64_t bytes = sal_slab_required_bytes(stride), packed = (uint64_t)(uint16_t)home, zero = 0;
    atomic_store_explicit((_Atomic uint64_t *)(uintptr_t)(slab + 16u), bytes - 64u, memory_order_relaxed);
    memcpy((void *)(uintptr_t)(slab + 24u), &stride, sizeof(stride));
    memcpy((void *)(uintptr_t)(slab + 32u), &bytes, sizeof(bytes));
    memcpy((void *)(uintptr_t)(slab + 40u), &packed, sizeof(packed));
    memcpy((void *)(uintptr_t)(slab + 48u), &zero, sizeof(zero));
    memcpy((void *)(uintptr_t)(slab + 56u), &zero, sizeof(zero));
}
static inline void sal_slab_attach_head(uint64_t arena, uint64_t slab) {
    uint64_t prev;
    memcpy(&prev, (void *)(uintptr_t)arena, sizeof(prev));
    memcpy((void *)(uintptr_t)slab, &prev, sizeof(prev));
    memcpy((void *)(uintptr_t)arena, &slab, sizeof(slab));
}
static inline void sal_slab_inbox_send(uint64_t stack_addr, uint64_t cell) {
    _Atomic uint64_t *stack = (_Atomic uint64_t *)(uintptr_t)stack_addr;
    uint64_t top = atomic_load_explicit(stack, memory_order_relaxed);
    do memcpy((void *)(uintptr_t)cell, &top, sizeof(top));
    while (!atomic_compare_exchange_weak_explicit(stack, &top, cell, memory_order_release, memory_order_relaxed));
}
static inline uint64_t sal_slab_inbox_take_all(uint64_t stack_addr) {
    _Atomic uint64_t *stack = (_Atomic uint64_t *)(uintptr_t)stack_addr;
    if (!atomic_load_explicit(stack, memory_order_relaxed)) return 0;
    return atomic_exchange_explicit(stack, 0, memory_order_acquire);
}
static inline uint64_t sal_slab_owner_settle(uint64_t held_addr) {
    return atomic_fetch_sub_explicit((_Atomic int64_t *)(uintptr_t)held_addr, 1, memory_order_acq_rel) == 1;
}
static inline uint64_t sal_slab_owner_retire_delta(uint64_t held_addr, uint64_t delta) {
    return (atomic_fetch_add_explicit((_Atomic uint64_t *)(uintptr_t)held_addr, delta, memory_order_acq_rel) + delta) == 0;
}
#endif
#endif
