// Socket wait types and thin C shims delegating deadline/status math to reactor_abi.sal.
#include <sys/socket.h>
#include "sal_rt_reactor_sal.h"

typedef enum { IO_READ, IO_WRITE, IO_SIDES } IoSide;
enum { WAIT_LIMIT, WAIT_DONE, WAIT_CLOSED };
enum { FOREVER = -1 };
_Static_assert(WAIT_LIMIT == 0 && WAIT_DONE == 1 && WAIT_CLOSED == 2 && GAVE_UP == -2 &&
                   SAL_NET_ERROR == -1 && SAL_NET_TIMED_OUT == -2 && SAL_NET_CANCELLED == -3 &&
                   SAL_NET_CLOSED == -4,
               "Wait status constants match reactor_abi.sal");

struct NetSlot;
typedef struct IoCall {
    int64_t handle, due;
    IoSide side;
    struct NetSlot *slot;
    uint32_t seen; // Changes before the last try.
    SelectWaiter waiter;
    struct IoCall *next;
    const uint8_t *data; // To send, if anything.
    size_t length, sent;
    const struct sockaddr *address;
    socklen_t address_length;
    int64_t bytes; // Received.
} IoCall;
typedef int64_t IoStep(IoCall *call);

static int64_t due_after(int64_t milliseconds) {
    return sal_reactor_due_after(now_nanos(), milliseconds);
}

static int64_t net_result(int64_t status) {
    sal_rt_fiber_current()->net_error = status < 0 ? status : 0;
    return status;
}

int64_t sal_rt_net_last_error(void) { return sal_rt_fiber_current()->net_error; }

int64_t sal_rt_fiber_sleep_ms(int64_t millis) {
    SalSelectArm arm = {.kind = SAL_ARM_AFTER, .value = millis};
    return sal_rt_select(&arm, 1);
}

static int64_t wait_until(SelectWaiter *waiter, int64_t due) {
    int64_t now = now_nanos(), left = sal_reactor_remaining_nanos(due, now), winner = WAIT_LIMIT;
    SalSelectArm limit = {.value = sal_reactor_wait_millis(due, now)};
    waiter->arms = &limit;
    if (due == FOREVER) winner = await_winner(waiter, -1, 0);
    else if (left > 0) winner = await_winner(waiter, WAIT_LIMIT, 0);
    else if (!claim_waiter(waiter, WAIT_LIMIT)) winner = atomic_load(&waiter->winner);
    return sal_reactor_winner_status(winner);
}
