// Selects that compete for the same channels. Each value must arrive once.
enum { TRACKS = 4, RIVALS = 6, PASSES = 2000 };
typedef struct { SalChannel *tracks[TRACKS]; _Atomic int64_t sum, count, left; } Yard;

static void send_anywhere(void *argument) {
    Yard *yard = argument;
    for (int64_t pass = 1; pass <= PASSES; ++pass) {
        SalSelectArm arms[TRACKS];
        for (int index = 0; index < TRACKS; ++index)
            arms[index] = (SalSelectArm){.kind = SAL_ARM_SEND, .channel = yard->tracks[index], .value = pass};
        int64_t winner = sal_rt_select(arms, TRACKS);
        assert(winner >= 0 && arms[winner].status == SAL_CHANNEL_DONE);
    }
    if (atomic_fetch_sub(&yard->left, 1) != 1) return;
    for (int index = 0; index < TRACKS; ++index) sal_rt_chan_close_sender(yard->tracks[index]);
}

static void receive_anywhere(void *argument) {
    Yard *yard = argument;
    for (int open = TRACKS; open;) {
        SalSelectArm arms[TRACKS + 1];
        for (int index = 0; index < TRACKS; ++index)
            arms[index] = (SalSelectArm){.kind = index < open ? SAL_ARM_RECEIVE : SAL_ARM_CANCELLED,
                                         .channel = yard->tracks[index]};
        arms[TRACKS] = (SalSelectArm){.kind = SAL_ARM_AFTER, .value = 1};
        int64_t winner = sal_rt_select(arms, TRACKS + 1);
        if (winner == TRACKS) continue;
        assert(winner >= 0 && winner < open);
        if (arms[winner].status == SAL_CHANNEL_CLOSED) break; // They all close together.
        atomic_fetch_add(&yard->sum, arms[winner].value);
        atomic_fetch_add(&yard->count, 1);
    }
    for (int index = 0; index < TRACKS; ++index) {
        int64_t word;
        while (sal_rt_chan_recv(yard->tracks[index], &word) == SAL_CHANNEL_DONE) {
            atomic_fetch_add(&yard->sum, word);
            atomic_fetch_add(&yard->count, 1);
        }
    }
}

static void contention(int64_t capacity) {
    Yard yard = {.left = RIVALS};
    for (int index = 0; index < TRACKS; ++index) yard.tracks[index] = sal_rt_chan_new_plain(capacity);
    SalScope *scope = sal_rt_scope_enter();
    for (int index = 0; index < RIVALS; ++index) {
        spawn(scope, send_anywhere, &yard);
        spawn(scope, receive_anywhere, &yard);
    }
    assert(!sal_rt_scope_exit(scope));
    assert(atomic_load(&yard.count) == RIVALS * PASSES);
    assert(atomic_load(&yard.sum) == (int64_t)RIVALS * PASSES * (PASSES + 1) / 2);
    for (int index = 0; index < TRACKS; ++index) sal_rt_chan_close_receiver(yard.tracks[index]);
}

static int64_t milliseconds(void) {
    struct timespec now;
    assert(!clock_gettime(CLOCK_MONOTONIC, &now));
    return now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static void nap(void *argument) {
    int64_t length = 1 + atomic_fetch_add((_Atomic int64_t *)argument, 7) % 40, start = milliseconds();
    SalSelectArm arm = {.kind = SAL_ARM_AFTER, .value = length};
    assert(!sal_rt_select(&arm, 1) && milliseconds() >= start + length - 1);
}

static void naps(void) {
    SalChannel *channel = sal_rt_chan_new_plain(1);
    SalSelectArm arms[] = {{.kind = SAL_ARM_AFTER}, {.kind = SAL_ARM_RECEIVE, .channel = channel}};
    assert(!sal_rt_select(arms, 2));
    assert(sal_rt_chan_send(channel, 7) == 1 && sal_rt_select(arms, 2) == 1 && arms[1].value == 7);
    arms[0].value = 2;
    assert(!sal_rt_select(arms, 2));
    // With two arms ready each time, both have to win now and then.
    SalChannel *other = sal_rt_chan_new_plain(200);
    int64_t wins[2] = {0};
    for (int round = 0; round < 200; ++round) {
        SalSelectArm pair[] = {{.kind = SAL_ARM_SEND, .channel = other}, {.kind = SAL_ARM_AFTER},
                               {.kind = SAL_ARM_SEND, .channel = other}};
        ++wins[sal_rt_select(pair, 3) / 2];
    }
    assert(wins[0] > 20 && wins[1] > 20);
    sal_rt_chan_drop(other);
    sal_rt_chan_drop(channel);
    _Atomic int64_t lengths = 0;
    run_fibers(nap, &lengths, 400);
}

// A bad arm traps before the select touches any channel.
static void refused_arms(void) {
    SalChannel *channel = sal_rt_chan_new_plain(1);
    SalSelectArm refused[] = {{.kind = -1, .channel = channel}, {.kind = SAL_ARM_CANCELLED + 1},
                              {.kind = SAL_ARM_RECEIVE}, {.kind = SAL_ARM_SEND}};
    for (int index = 0; index < 4; ++index) {
        SalSelectArm arms[] = {{.kind = SAL_ARM_SEND, .channel = channel}, refused[index]};
        assert(sal_rt_select(arms, 2) == -1);
        fault(1);
    }
    int64_t word = 1;
    assert(sal_rt_chan_recv(NULL, &word) == SAL_CHANNEL_CANCELLED && !word);
    fault(1);
    // The value of a cancelled arm means nothing, so the first of them wins.
    SalSelectArm arms[] = {{.kind = SAL_ARM_CANCELLED, .value = 9}, {.kind = SAL_ARM_CANCELLED, .value = -9}};
    SalScope *scope = sal_rt_scope_enter();
    sal_rt_scope_cancel(scope);
    assert(!sal_rt_select(arms, 2) && !sal_rt_scope_exit(scope));
    sal_rt_chan_drop(channel);
}

static void channels(void) {
    ping_pong(NULL); // The main thread takes part.
    run_fibers(ping_pong, NULL, 4);
    for (int64_t capacity = 0; capacity < 20; capacity += 7) exchange(capacity);
    closing();
    for (int64_t capacity = 0; capacity < 3; ++capacity) contention(capacity);
    naps();
    refused_arms();
}
