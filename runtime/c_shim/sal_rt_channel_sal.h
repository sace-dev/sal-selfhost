#ifndef SAL_RT_CHANNEL_SAL_H
#define SAL_RT_CHANNEL_SAL_H
#include <stdint.h>
// Pure-SAL channel ring-buffer, wait-queue, lifecycle, and select ABI (runtime/sal/channel_abi.sal).
extern uint64_t sal_channel_claim_waiter(uint64_t waiter_address, int64_t winner);
extern void sal_channel_enqueue_arm(uint64_t queue_address, uint64_t arm_address);
extern uint64_t sal_channel_receive_now(uint64_t state_address, uint64_t arm_address);
extern uint64_t sal_channel_send_now(uint64_t state_address, uint64_t arm_address);
extern uint64_t sal_channel_clone_sender(uint64_t channel_address, uint64_t state_offset);
extern void sal_channel_close_end(uint64_t channel_address, uint64_t state_offset, uint64_t is_receiver);
extern uint64_t sal_channel_next_channel(uint64_t arms_address, uint64_t count, uint64_t after_address);
extern void sal_channel_select_leave(uint64_t arms_address, uint64_t count);
#endif
