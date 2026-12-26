// Channels, and who waits for them. All waiting goes through a select, even for
// a single send or receive. The lock of a channel guards all of it but `ends`.
#include "sal_rt_channel_sal.h"

typedef struct WaitQueue { SalSelectArm *first, *last; } WaitQueue;

struct SalChannel {
    pthread_mutex_t lock;
    _Atomic int64_t ends; // Open ends of either kind. The last one frees it.
    int64_t senders;
    bool closed; // By the receiver.
    bool holds_handles;
    WaitQueue sending, receiving;
    int64_t capacity, count, next;
    int64_t ring[];
};
_Static_assert(sizeof(bool) == 1 && sizeof(void *) == 8 && sizeof(WaitQueue) == 16 &&
               offsetof(SalChannel, closed) - offsetof(SalChannel, senders) == 8 &&
               offsetof(SalChannel, holds_handles) - offsetof(SalChannel, senders) == 9 &&
               offsetof(SalChannel, sending) - offsetof(SalChannel, senders) == 16 &&
               offsetof(SalChannel, receiving) - offsetof(SalChannel, senders) == 32 &&
               offsetof(SalChannel, capacity) - offsetof(SalChannel, senders) == 48 &&
               offsetof(SalChannel, count) - offsetof(SalChannel, senders) == 56 &&
               offsetof(SalChannel, next) - offsetof(SalChannel, senders) == 64 &&
               offsetof(SalChannel, ring) - offsetof(SalChannel, senders) == 72,
               "SalChannel ring-state ABI offsets match channel_abi.sal");

// One per select. Whoever sets the winner first decides which arm it is.
enum { NOBODY_WON = -1, GAVE_UP = -2, FAILED = -3 };
typedef struct SelectWaiter { SalFiber *fiber; SalSelectArm *arms; _Atomic int64_t winner; } SelectWaiter;

static bool is_channel_arm(const SalSelectArm *arm) {
    return arm->kind == SAL_ARM_RECEIVE || arm->kind == SAL_ARM_SEND;
}
static bool claim_waiter(SelectWaiter *waiter, int64_t winner) {
    int64_t nobody = NOBODY_WON;
    return atomic_compare_exchange_strong(&waiter->winner, &nobody, winner);
}
static void enqueue_arm(WaitQueue *queue, SalSelectArm *arm) {
    arm->queue = queue; arm->later = NULL; arm->earlier = queue->last;
    if (queue->last) queue->last->later = arm;
    else queue->first = arm;
    queue->last = arm;
}
static void dequeue_arm(SalSelectArm *arm) {
    WaitQueue *queue = arm->queue;
    if (!queue) return;
    if (arm->earlier) arm->earlier->later = arm->later;
    else queue->first = arm->later;
    if (arm->later) arm->later->earlier = arm->earlier;
    else queue->last = arm->earlier;
    arm->queue = NULL;
}
static SalSelectArm *claim_arm(WaitQueue *queue) {
    for (SalSelectArm *arm; (arm = queue->first);) {
        dequeue_arm(arm);
        if (claim_waiter(arm->waiter, arm - arm->waiter->arms)) return arm;
    }
    return NULL;
}
static void complete_arm(SalSelectArm *arm, int64_t status) {
    arm->status = status;
    sal_rt_fiber_wake(arm->waiter->fiber);
}

#ifdef SAL_RT_CHANNEL_SAL
#define CHAN_STATE(c) ((uint64_t)(uintptr_t)&(c)->senders)
static bool chan_push(SalChannel *c, int64_t v) { return sal_channel_ring_push(CHAN_STATE(c), (uint64_t)v) != 0; }
static bool chan_pop(SalChannel *c, int64_t *out) { return sal_channel_pop_i64(CHAN_STATE(c), out); }
static bool chan_closed(SalChannel *c) { return sal_channel_is_closed(CHAN_STATE(c)) != 0; }
static bool chan_has_senders(SalChannel *c) { return sal_channel_has_senders(CHAN_STATE(c)) != 0; }
#else
static bool chan_push(SalChannel *c, int64_t v) {
    if (c->count >= c->capacity) return false;
    c->ring[(c->next + c->count++) % c->capacity] = v;
    return true;
}
static bool chan_pop(SalChannel *c, int64_t *out) {
    if (c->count <= 0) return false;
    *out = c->ring[c->next]; c->next = (c->next + 1) % c->capacity; --c->count;
    return true;
}
static bool chan_closed(SalChannel *c) { return c->closed; }
static bool chan_has_senders(SalChannel *c) { return c->senders != 0; }
#endif

// Both return false if the arm has to wait.
static bool receive_now(SalChannel *channel, SalSelectArm *arm) {
    bool buffered = chan_pop(channel, &arm->value);
    SalSelectArm *sender = claim_arm(&channel->sending);
    if (sender) {
        if (buffered) (void)chan_push(channel, sender->value);
        else arm->value = sender->value;
        complete_arm(sender, SAL_CHANNEL_DONE);
    }
    bool done = buffered || sender;
    if (!done && chan_has_senders(channel)) return false;
    if (!done) arm->value = 0;
    arm->status = done ? SAL_CHANNEL_DONE : SAL_CHANNEL_CLOSED;
    return true;
}
static bool send_now(SalChannel *channel, SalSelectArm *arm) {
    bool closed = chan_closed(channel);
    arm->status = closed ? SAL_CHANNEL_CLOSED : SAL_CHANNEL_DONE;
    if (closed) return true;
    SalSelectArm *receiver = claim_arm(&channel->receiving);
    if (receiver) { receiver->value = arm->value; complete_arm(receiver, SAL_CHANNEL_DONE); }
    else if (!chan_push(channel, arm->value)) return false;
    return true;
}
static void close_queue(WaitQueue *queue) {
    for (SalSelectArm *arm; (arm = claim_arm(queue));) {
        if (arm->kind == SAL_ARM_RECEIVE) arm->value = 0;
        complete_arm(arm, SAL_CHANNEL_CLOSED);
    }
}

#include "sal_rt_chan_ends.inc"
