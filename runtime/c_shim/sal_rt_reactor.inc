// The reactor watches sockets in a fixed table; handles pair a unique serial with a slot place.
#include "sal_rt_reactor_sal.h"
enum { PLACE_BITS = 20, SLOTS_PER_PAGE = 1024, MOST_PAGES = (1 << PLACE_BITS) / SLOTS_PER_PAGE };
_Static_assert(PLACE_BITS == 20 && SLOTS_PER_PAGE == 1024 && MOST_PAGES == 1024 &&
                   SAL_NET_CLOSED == -4 && SAL_NET_TIMED_OUT == -2 && FOREVER == -1,
               "Reactor ABI constants match reactor_abi.sal");

typedef struct NetSlot {
    pthread_mutex_t lock;
    int64_t handle, place; // The handle is zero once closed.
    int64_t users; // The calls in progress and the open handle. The last one closes the socket.
    int socket;    // Or -1.
    _Atomic uint32_t changes[IO_SIDES];
    IoCall *waiting[IO_SIDES];
    struct NetSlot *next_free;
} NetSlot;

static struct {
    pthread_mutex_t lock;
    _Atomic(NetSlot *) pages[MOST_PAGES];
    int64_t count, serial;
    NetSlot *free;
    bool running;
    pthread_t thread;
} reactor = {.lock = PTHREAD_MUTEX_INITIALIZER};

static NetSlot *find_slot(int64_t handle) {
    int64_t page_index = sal_reactor_handle_page_index(handle);
    NetSlot *page = page_index >= 0 ? atomic_load(&reactor.pages[page_index]) : NULL;
    return page ? &page[sal_reactor_handle_slot_index(handle)] : NULL;
}

// A woken fiber needs the lock that the caller holds before it can go on.
static void wake_side(NetSlot *slot, IoSide side, int64_t winner) {
    for (IoCall *call = slot->waiting[side]; call; call = call->next)
        if (claim_waiter(&call->waiter, winner)) sal_rt_fiber_wake(call->waiter.fiber);
}

static void report_change(int64_t handle, IoSide side) {
    NetSlot *slot = find_slot(handle);
    if (!slot) return;
    pthread_mutex_lock(&slot->lock);
    if (sal_reactor_slot_matches_handle(slot->handle, handle)) {
        atomic_fetch_add(&slot->changes[side], 1);
        wake_side(slot, side, WAIT_DONE);
    }
    pthread_mutex_unlock(&slot->lock);
}

#ifdef __linux__
#include "sal_rt_reactor_epoll.inc"
#else
#include "sal_rt_reactor_kqueue.inc"
#endif

static void *run_reactor(void *unused) {
    while (poll_sockets()) {}
    return unused;
}

static NetSlot *hold_socket(int64_t handle) {
    NetSlot *slot = find_slot(handle);
    if (!slot) return NULL;
    pthread_mutex_lock(&slot->lock);
    bool open = sal_reactor_slot_matches_handle(slot->handle, handle) != 0;
    if (open) ++slot->users;
    pthread_mutex_unlock(&slot->lock);
    return open ? slot : NULL;
}

static void let_go(NetSlot *slot) {
    pthread_mutex_lock(&slot->lock);
    bool last = !--slot->users;
    pthread_mutex_unlock(&slot->lock);
    if (!last) return;
    unwatch_socket(slot->socket);
    close_end(&slot->socket);
    pthread_mutex_lock(&reactor.lock);
    slot->next_free = reactor.free;
    reactor.free = slot;
    pthread_mutex_unlock(&reactor.lock);
}

static int64_t wait_for_change(IoCall *call) {
    NetSlot *slot = call->slot;
    call->waiter = (SelectWaiter){.fiber = sal_rt_fiber_current(), .winner = NOBODY_WON};
    pthread_mutex_lock(&slot->lock);
    (void)is_over;
    int64_t status = sal_reactor_wait_status(sal_reactor_slot_matches_handle(slot->handle, call->handle), call->due, now_nanos());
    bool waits = !status && atomic_load(&slot->changes[call->side]) == call->seen;
    if (waits) {
        call->next = slot->waiting[call->side];
        slot->waiting[call->side] = call;
    }
    pthread_mutex_unlock(&slot->lock);
    if (!waits) return status;
    status = wait_until(&call->waiter, call->due);
    pthread_mutex_lock(&slot->lock);
    IoCall **link = &slot->waiting[call->side];
    while (*link != call) link = &(*link)->next;
    *link = call->next;
    pthread_mutex_unlock(&slot->lock);
    return status;
}

static int64_t run_call(IoCall *call, IoStep *step) {
    if (sal_rt_fiber_is_cancelled()) return SAL_NET_CANCELLED;
    call->slot = hold_socket(call->handle);
    if (!call->slot) return SAL_NET_CLOSED;
    int64_t result, status = 0;
    do {
        call->seen = atomic_load(&call->slot->changes[call->side]);
        result = step(call);
        if (result == -EAGAIN || result == -EWOULDBLOCK) status = wait_for_change(call);
        else if (result < 0 && result != -EINTR) status = SAL_NET_ERROR;
    } while (result < 0 && !status);
    let_go(call->slot);
    return status ? status : result;
}
#include "sal_rt_reactor_start.inc"
