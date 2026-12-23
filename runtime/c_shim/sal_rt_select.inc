// Waiting for the first of several channels, a timeout or a cancellation. A
// select locks all its channels at once, in the order of their addresses. So
// it either finds an arm that can go ahead, or waits in all queues before
// anyone can see it in just some.
static bool valid_arms(const SalSelectArm *arms, int64_t count) {
    for (int64_t index = 0; index < count; ++index) {
        const SalSelectArm *arm = &arms[index];
        if (is_channel_arm(arm) ? !arm->channel : arm->kind != SAL_ARM_AFTER && arm->kind != SAL_ARM_CANCELLED)
            return false;
    }
    return true;
}

static SalChannel *next_channel(SalSelectArm *arms, int64_t count, SalChannel *after) {
    SalChannel *next = NULL;
    for (int64_t index = 0; index < count; ++index) {
        uintptr_t address = is_channel_arm(&arms[index]) ? (uintptr_t)arms[index].channel : 0;
        if (address > (uintptr_t)after && (!next || address < (uintptr_t)next)) next = arms[index].channel;
    }
    return next;
}

static void lock_channels(SalSelectArm *arms, int64_t count) {
    for (SalChannel *channel = NULL; (channel = next_channel(arms, count, channel));)
        pthread_mutex_lock(&channel->lock);
}

static void unlock_channels(SalSelectArm *arms, int64_t count) {
    for (SalChannel *channel = next_channel(arms, count, NULL), *next; channel; channel = next) {
        next = next_channel(arms, count, channel);
        pthread_mutex_unlock(&channel->lock);
    }
}

// The first arm of this kind, or the shortest timeout.
static int64_t find_arm(SalSelectArm *arms, int64_t count, SalArmKind kind) {
    int64_t found = -1;
    for (int64_t index = 0; index < count; ++index) {
        if (arms[index].kind != (int64_t)kind) continue;
        if (found < 0 || (kind == SAL_ARM_AFTER && arms[index].value < arms[found].value)) found = index;
    }
    return found;
}

// The first ready arm from a random one on, so that none can starve.
static int64_t try_arms(SalSelectArm *arms, int64_t count) {
    int64_t start = count > 1 ? (int64_t)(next_random() % (uint64_t)count) : 0;
    for (int64_t offset = 0; offset < count; ++offset) {
        int64_t index = (start + offset) % count;
        SalSelectArm *arm = &arms[index];
        if (arm->kind == SAL_ARM_RECEIVE && receive_now(arm->channel, arm)) return index;
        if (arm->kind == SAL_ARM_SEND && send_now(arm->channel, arm)) return index;
    }
    return -1;
}

static void join_queues(SalSelectArm *arms, int64_t count, SelectWaiter *waiter) {
    for (int64_t index = 0; index < count; ++index) {
        SalSelectArm *arm = &arms[index];
        arm->waiter = waiter;
        arm->queue = NULL;
        if (arm->kind == SAL_ARM_RECEIVE) enqueue_arm(&arm->channel->receiving, arm);
        if (arm->kind == SAL_ARM_SEND) enqueue_arm(&arm->channel->sending, arm);
    }
}

// Lets other threads own the values to send. The channel is not locked yet.
static SAL_NOINLINE bool share_values(SalSelectArm *arms, int64_t count) {
    for (int64_t index = 0; index < count; ++index) {
        SalSelectArm *arm = &arms[index];
        if (arm->kind != SAL_ARM_SEND || !arm->channel->holds_handles || arm->value <= 0) continue;
        if (!sal_rt_share_promote(arm->value)) return false;
    }
    return true;
}

static int64_t await_winner(SelectWaiter *waiter, int64_t timed, int64_t count) {
    Timer timer = {.waiter = waiter, .arm = timed};
    if (timed >= 0 && !start_timer(&timer, waiter->arms[timed].value) && claim_waiter(waiter, FAILED)) raise_trap(1);
    while (atomic_load(&waiter->winner) == NOBODY_WON) {
        if (sal_rt_fiber_is_cancelled()) claim_waiter(waiter, GAVE_UP);
        else sal_rt_fiber_park();
    }
    // Whoever decided it still holds the lock that it needs to fill in the arm.
    if (timed >= 0) stop_timer(&timer);
    lock_channels(waiter->arms, count);
    for (int64_t index = 0; index < count; ++index) dequeue_arm(&waiter->arms[index]);
    unlock_channels(waiter->arms, count);
    return atomic_load(&waiter->winner);
}

int64_t sal_rt_select(SalSelectArm *arms, int64_t count) {
    if (!valid_arms(arms, count)) {
        raise_trap(1);
        return -1;
    }
    int64_t cancelled = find_arm(arms, count, SAL_ARM_CANCELLED), timed = find_arm(arms, count, SAL_ARM_AFTER);
    if (sal_rt_fiber_is_cancelled()) return cancelled;
    if (!share_values(arms, count)) return -1;
    SelectWaiter waiter = {.fiber = sal_rt_fiber_current(), .arms = arms, .winner = NOBODY_WON};
    lock_channels(arms, count);
    int64_t winner = try_arms(arms, count);
    if (winner < 0 && timed >= 0 && arms[timed].value <= 0) winner = timed;
    if (winner < 0) join_queues(arms, count, &waiter);
    unlock_channels(arms, count);
    if (winner < 0) winner = await_winner(&waiter, timed, count);
    return winner == GAVE_UP ? cancelled : winner == FAILED ? -1 : winner;
}

int64_t sal_rt_chan_send(SalChannel *channel, int64_t value) {
    SalSelectArm arm = {.kind = SAL_ARM_SEND, .channel = channel, .value = value};
    return sal_rt_select(&arm, 1) < 0 ? SAL_CHANNEL_CANCELLED : arm.status;
}

int64_t sal_rt_chan_recv(SalChannel *channel, int64_t *output) {
    SalSelectArm arm = {.kind = SAL_ARM_RECEIVE, .channel = channel};
    int64_t winner = sal_rt_select(&arm, 1);
    *output = arm.value;
    return winner < 0 ? SAL_CHANNEL_CANCELLED : arm.status;
}
