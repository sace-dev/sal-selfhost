// Channels, and who waits for them. All waiting goes through a select, even for
// a single send or receive. The lock of a channel guards all of it but `ends`.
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

// One per select. Whoever sets the winner first decides which arm it is, and
// then fills in that arm. That can be another fiber, a timer or a cancelled
// caller itself. A select has failed if its timeout can't start.
enum { NOBODY_WON = -1, GAVE_UP = -2, FAILED = -3 };
typedef struct SelectWaiter {
    SalFiber *fiber;
    SalSelectArm *arms;
    _Atomic int64_t winner;
} SelectWaiter;

static bool is_channel_arm(const SalSelectArm *arm) {
    return arm->kind == SAL_ARM_RECEIVE || arm->kind == SAL_ARM_SEND;
}

static bool claim_waiter(SelectWaiter *waiter, int64_t winner) {
    int64_t nobody = NOBODY_WON;
    return atomic_compare_exchange_strong(&waiter->winner, &nobody, winner);
}

static void enqueue_arm(WaitQueue *queue, SalSelectArm *arm) {
    arm->queue = queue;
    arm->later = NULL;
    arm->earlier = queue->last;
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

// The arm that waited longest and has not lost to another one of its select.
static SalSelectArm *claim_arm(WaitQueue *queue) {
    for (SalSelectArm *arm; (arm = queue->first);) {
        dequeue_arm(arm);
        if (claim_waiter(arm->waiter, arm - arm->waiter->arms)) return arm;
    }
    return NULL;
}

// The woken fiber needs the lock that the caller holds before it goes on.
static void complete_arm(SalSelectArm *arm, int64_t status) {
    arm->status = status;
    sal_rt_fiber_wake(arm->waiter->fiber);
}

static void put_value(SalChannel *channel, int64_t value) {
    channel->ring[(channel->next + channel->count++) % channel->capacity] = value;
}

// Both return false if the arm has to wait.
static bool receive_now(SalChannel *channel, SalSelectArm *arm) {
    bool buffered = channel->count > 0;
    if (buffered) {
        arm->value = channel->ring[channel->next];
        channel->next = (channel->next + 1) % channel->capacity;
        --channel->count;
    }
    SalSelectArm *sender = claim_arm(&channel->sending);
    if (sender) {
        if (buffered) put_value(channel, sender->value);
        else arm->value = sender->value;
        complete_arm(sender, SAL_CHANNEL_DONE);
    }
    bool done = buffered || sender;
    if (!done && channel->senders) return false;
    if (!done) arm->value = 0;
    arm->status = done ? SAL_CHANNEL_DONE : SAL_CHANNEL_CLOSED;
    return true;
}

static bool send_now(SalChannel *channel, SalSelectArm *arm) {
    arm->status = channel->closed ? SAL_CHANNEL_CLOSED : SAL_CHANNEL_DONE;
    if (channel->closed) return true;
    SalSelectArm *receiver = claim_arm(&channel->receiving);
    if (receiver) {
        receiver->value = arm->value;
        complete_arm(receiver, SAL_CHANNEL_DONE);
    } else if (channel->count < channel->capacity) {
        put_value(channel, arm->value);
    } else {
        return false;
    }
    return true;
}

static void close_queue(WaitQueue *queue) {
    for (SalSelectArm *arm; (arm = claim_arm(queue));) {
        if (arm->kind == SAL_ARM_RECEIVE) arm->value = 0;
        complete_arm(arm, SAL_CHANNEL_CLOSED);
    }
}

#include "sal_rt_chan_ends.inc"
