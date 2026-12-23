// How a call on a socket tries, waits and tries again. It counts the changes of
// the socket before each try. If one came since, it tries again at once, so none
// can get lost, no matter how many fibers use the socket.
#include <sys/socket.h>

typedef enum { IO_READ, IO_WRITE, IO_SIDES } IoSide;
// Who ended a wait, next to a timeout, which is arm zero, and those of a select.
enum { WAIT_LIMIT, WAIT_DONE, WAIT_CLOSED };
enum { FOREVER = -1 };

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
// Tries once and returns a result or a negative error number. It uses errno,
// which belongs to the thread, so it must stay a call of its own.
typedef int64_t IoStep(IoCall *call);

static int64_t due_after(int64_t milliseconds) {
    if (milliseconds < 0) return FOREVER;
    int64_t now = now_nanos(), most = (INT64_MAX - now) / NANOS_PER_MILLI;
    return now + (milliseconds > most ? most : milliseconds) * NANOS_PER_MILLI;
}

static bool is_over(int64_t due) { return due != FOREVER && due <= now_nanos(); }

static int64_t net_result(int64_t status) {
    sal_rt_fiber_current()->net_error = status < 0 ? status : 0;
    return status;
}

int64_t sal_rt_net_last_error(void) { return sal_rt_fiber_current()->net_error; }

int64_t sal_rt_fiber_sleep_ms(int64_t millis) {
    SalSelectArm arm = {.kind = SAL_ARM_AFTER, .value = millis};
    return sal_rt_select(&arm, 1);
}

// Waits until someone claims the waiter. Zero means done. If the time is over
// already, it needs no timer and only has to be faster than all others.
static int64_t wait_until(SelectWaiter *waiter, int64_t due) {
    int64_t left = due == FOREVER ? 0 : due - now_nanos(), winner = WAIT_LIMIT;
    SalSelectArm limit = {.value = (left - 1) / NANOS_PER_MILLI + 1};
    waiter->arms = &limit;
    if (due == FOREVER) winner = await_winner(waiter, -1, 0);
    else if (left > 0) winner = await_winner(waiter, WAIT_LIMIT, 0);
    else if (!claim_waiter(waiter, WAIT_LIMIT)) winner = atomic_load(&waiter->winner);
    switch (winner) {
    case WAIT_DONE: return 0;
    case WAIT_LIMIT: return SAL_NET_TIMED_OUT;
    case WAIT_CLOSED: return SAL_NET_CLOSED;
    case GAVE_UP: return SAL_NET_CANCELLED;
    default: return SAL_NET_ERROR;
    }
}
