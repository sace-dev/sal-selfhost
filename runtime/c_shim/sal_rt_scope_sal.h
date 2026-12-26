#ifndef SAL_RT_SCOPE_SAL_H
#define SAL_RT_SCOPE_SAL_H
#include <stdint.h>
// Pure-SAL structured concurrency scope ABI (compiled from runtime/sal/scope_abi.sal).
extern uint64_t sal_scope_is_cancelled(uint64_t scope_address);
extern void sal_scope_enter_setup(uint64_t scope_address, uint64_t owner_address, uint64_t scope_offset);
extern void sal_scope_cancel_tree(uint64_t root_address, uint64_t later_offset);
extern void sal_scope_attach_fiber(uint64_t scope_address, uint64_t fiber_address, uint64_t earlier_offset);
extern void sal_scope_detach_fiber(uint64_t scope_address, uint64_t fiber_address, uint64_t packed_offsets);
extern int64_t sal_scope_exit_drain(uint64_t scope_address, uint64_t scope_offset);
#endif
