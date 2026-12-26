// Channels, and who waits for them. Pure-SAL `runtime/sal/channel_abi.sal` owns
// ring-buffer, wait-queue, lifecycle, and select mechanics.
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
               offsetof(SalChannel, senders) - offsetof(SalChannel, ends) == 8 &&
               offsetof(SalChannel, closed) - offsetof(SalChannel, senders) == 8 &&
               offsetof(SalChannel, holds_handles) - offsetof(SalChannel, senders) == 9 &&
               offsetof(SalChannel, sending) - offsetof(SalChannel, senders) == 16 &&
               offsetof(SalChannel, receiving) - offsetof(SalChannel, senders) == 32 &&
               offsetof(SalChannel, capacity) - offsetof(SalChannel, senders) == 48 &&
               offsetof(SalChannel, count) - offsetof(SalChannel, senders) == 56 &&
               offsetof(SalChannel, next) - offsetof(SalChannel, senders) == 64 &&
               offsetof(SalChannel, ring) - offsetof(SalChannel, senders) == 72,
               "SalChannel ABI offsets match channel_abi.sal");

// One per select. Whoever sets the winner first decides which arm it is.
enum { NOBODY_WON = -1, GAVE_UP = -2, FAILED = -3 };
typedef struct SelectWaiter { SalFiber *fiber; SalSelectArm *arms; _Atomic int64_t winner; } SelectWaiter;

void sal_channel_wake_fiber(uint64_t fiber) { sal_rt_fiber_wake((SalFiber *)(uintptr_t)fiber); }
void sal_channel_drop_slot(uint64_t slot) { sal_rt_drop_value((void *)(uintptr_t)slot); }
void sal_channel_free(uint64_t address) { free((void *)(uintptr_t)address); }

static bool claim_waiter(SelectWaiter *waiter, int64_t winner) {
    return sal_channel_claim_waiter((uint64_t)(uintptr_t)waiter, winner) != 0;
}

static SalChannel *new_channel(int64_t capacity, bool holds_handles) {
    const int64_t most = (INT64_MAX - (int64_t)sizeof(SalChannel)) / (int64_t)sizeof(int64_t);
    bool valid = capacity >= 0 && capacity <= most;
    SalChannel *channel = valid ? malloc(sizeof(*channel) + (size_t)capacity * sizeof(int64_t)) : NULL;
    if (!channel) { raise_trap(valid ? 1 : 5); return NULL; }
    *channel = (SalChannel){.ends = 2, .senders = 1, .capacity = capacity, .holds_handles = holds_handles};
    pthread_mutex_init(&channel->lock, NULL);
    return channel;
}

SalChannel *sal_rt_chan_new(int64_t capacity) { return new_channel(capacity, true); }
SalChannel *sal_rt_chan_new_plain(int64_t capacity) { return new_channel(capacity, false); }

SalChannel *sal_rt_chan_clone_sender(SalChannel *channel) {
    return (SalChannel *)(uintptr_t)sal_channel_clone_sender(
        (uint64_t)(uintptr_t)channel, (uint64_t)offsetof(SalChannel, senders));
}

void sal_rt_chan_close_sender(SalChannel *channel) {
    sal_channel_close_end((uint64_t)(uintptr_t)channel, (uint64_t)offsetof(SalChannel, senders), 0);
}

void sal_rt_chan_close_receiver(SalChannel *channel) {
    sal_channel_close_end((uint64_t)(uintptr_t)channel, (uint64_t)offsetof(SalChannel, senders), 1);
}

void sal_rt_chan_drop(SalChannel *channel) {
    sal_rt_chan_close_receiver(channel);
    sal_rt_chan_close_sender(channel);
}
