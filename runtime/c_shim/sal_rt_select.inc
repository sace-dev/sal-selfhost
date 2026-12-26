// Waiting for the first of several channels, a timeout or a cancellation.
// Pure-SAL `runtime/sal/channel_abi.sal` owns channel ordering, ready-arm
// execution, wait-queue enqueue/dequeue, and locked select teardown.
static bool valid_arms(const SalSelectArm *arms, int64_t count) {
    for (int64_t index = 0; index < count; ++index) {
        int64_t kind = arms[index].kind;
        if (kind == SAL_ARM_RECEIVE || kind == SAL_ARM_SEND ? !arms[index].channel
                                                            : kind != SAL_ARM_AFTER && kind != SAL_ARM_CANCELLED)
            return false;
    }
    return true;
}

static int64_t find_arm(const SalSelectArm *arms, int64_t count, SalArmKind kind) {
    int64_t found = -1;
    for (int64_t index = 0; index < count; ++index) {
        if (arms[index].kind != (int64_t)kind) continue;
        if (found < 0 || (kind == SAL_ARM_AFTER && arms[index].value < arms[found].value)) found = index;
    }
    return found;
}

static SAL_NOINLINE bool share_values(SalSelectArm *arms, int64_t count) {
    for (int64_t index = 0; index < count; ++index) {
        if (arms[index].kind != SAL_ARM_SEND || !arms[index].channel->holds_handles || arms[index].value <= 0) continue;
        if (!sal_rt_share_promote(arms[index].value)) return false;
    }
    return true;
}

static void lock_channels(SalSelectArm *arms, uint64_t count) {
    for (uint64_t ch = 0; (ch = sal_channel_next_channel((uint64_t)(uintptr_t)arms, count, ch));)
        pthread_mutex_lock(&((SalChannel *)(uintptr_t)ch)->lock);
}

static void unlock_channels(SalSelectArm *arms, uint64_t count) {
    for (uint64_t ch = sal_channel_next_channel((uint64_t)(uintptr_t)arms, count, 0), next; ch; ch = next) {
        next = sal_channel_next_channel((uint64_t)(uintptr_t)arms, count, ch);
        pthread_mutex_unlock(&((SalChannel *)(uintptr_t)ch)->lock);
    }
}

static int64_t try_arms(SalSelectArm *arms, int64_t count) {
    int64_t start = count > 1 ? (int64_t)(next_random() % (uint64_t)count) : 0;
    for (int64_t offset = 0; offset < count; ++offset) {
        int64_t index = (start + offset) % count;
        SalSelectArm *arm = &arms[index];
        uint64_t arm_addr = (uint64_t)(uintptr_t)arm;
        if (arm->kind == SAL_ARM_RECEIVE &&
            sal_channel_receive_now((uint64_t)(uintptr_t)&arm->channel->senders, arm_addr)) return index;
        if (arm->kind == SAL_ARM_SEND &&
            sal_channel_send_now((uint64_t)(uintptr_t)&arm->channel->senders, arm_addr)) return index;
    }
    return -1;
}

static void join_queues(SalSelectArm *arms, int64_t count, SelectWaiter *waiter) {
    for (int64_t index = 0; index < count; ++index) {
        SalSelectArm *arm = &arms[index];
        arm->waiter = waiter;
        arm->queue = NULL;
        if (arm->kind == SAL_ARM_RECEIVE)
            sal_channel_enqueue_arm((uint64_t)(uintptr_t)&arm->channel->receiving, (uint64_t)(uintptr_t)arm);
        if (arm->kind == SAL_ARM_SEND)
            sal_channel_enqueue_arm((uint64_t)(uintptr_t)&arm->channel->sending, (uint64_t)(uintptr_t)arm);
    }
}

static int64_t await_winner(SelectWaiter *waiter, int64_t timed, int64_t count) {
    Timer timer = {.waiter = waiter, .arm = timed};
    if (timed >= 0 && !start_timer(&timer, waiter->arms[timed].value) && claim_waiter(waiter, FAILED)) raise_trap(1);
    while (atomic_load(&waiter->winner) == NOBODY_WON) {
        if (sal_rt_fiber_is_cancelled()) claim_waiter(waiter, GAVE_UP);
        else sal_rt_fiber_park();
    }
    if (timed >= 0) stop_timer(&timer);
    if (count > 0) sal_channel_select_leave((uint64_t)(uintptr_t)waiter->arms, (uint64_t)count);
    return atomic_load(&waiter->winner);
}

int64_t sal_rt_select(SalSelectArm *arms, int64_t count) {
    if (!valid_arms(arms, count)) { raise_trap(1); return -1; }
    int64_t cancelled = find_arm(arms, count, SAL_ARM_CANCELLED), timed = find_arm(arms, count, SAL_ARM_AFTER);
    if (sal_rt_fiber_is_cancelled()) return cancelled;
    if (!share_values(arms, count)) return -1;
    SelectWaiter waiter = {.fiber = sal_rt_fiber_current(), .arms = arms, .winner = NOBODY_WON};
    uint64_t arm_count = count > 0 ? (uint64_t)count : 0;
    lock_channels(arms, arm_count);
    int64_t winner = try_arms(arms, count);
    if (winner < 0 && timed >= 0 && arms[timed].value <= 0) winner = timed;
    if (winner < 0) join_queues(arms, count, &waiter);
    unlock_channels(arms, arm_count);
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
