// Reactor C shim: slot table, hold/release, and page lifecycle delegated to reactor_abi.sal.
#include "sal_rt_reactor_sal.h"
uint64_t sal_reactor_realloc(uint64_t p, uint64_t s) { return (uint64_t)(uintptr_t)realloc((void *)(uintptr_t)p, (size_t)s); }
enum { PLACE_BITS = 20, SLOTS_PER_PAGE = 1024, MOST_PAGES = (1 << PLACE_BITS) / SLOTS_PER_PAGE };
typedef struct NetSlot {
    int64_t handle, place, users;
    int socket;
    _Atomic uint32_t changes[IO_SIDES];
    IoCall *waiting[IO_SIDES];
    struct NetSlot *next_free;
    pthread_mutex_t lock;
} NetSlot;
_Static_assert(PLACE_BITS == 20 && SLOTS_PER_PAGE == 1024 && MOST_PAGES == 1024 && SAL_NET_CLOSED == -4 &&
                   SAL_NET_TIMED_OUT == -2 && FOREVER == -1 && offsetof(NetSlot, handle) == 0 &&
                   offsetof(NetSlot, place) == 8 && offsetof(NetSlot, users) == 16 && offsetof(NetSlot, socket) == 24 &&
                   offsetof(NetSlot, changes) == 28 && offsetof(NetSlot, waiting) == 40 &&
                   offsetof(NetSlot, next_free) == 56 && offsetof(NetSlot, lock) == 64,
               "Reactor and NetSlot ABI layout matches reactor_abi.sal");
static struct {
    pthread_mutex_t lock;
    _Atomic(NetSlot *) pages[MOST_PAGES];
    int64_t count, serial;
    NetSlot *free;
    bool running;
    pthread_t thread;
} reactor = {.lock = PTHREAD_MUTEX_INITIALIZER};
static NetSlot *find_slot(int64_t h) { return (NetSlot *)(uintptr_t)sal_reactor_find_slot((uint64_t)(uintptr_t)reactor.pages, sizeof(NetSlot), h); }
static void wake_side(NetSlot *slot, IoSide side, int64_t winner) {
    for (IoCall *c = slot->waiting[side]; c; c = c->next)
        if (claim_waiter(&c->waiter, winner)) sal_rt_fiber_wake(c->waiter.fiber);
}
static void report_change(int64_t handle, IoSide side) {
    NetSlot *slot = find_slot(handle);
    if (!slot) return;
    pthread_mutex_lock(&slot->lock);
    if (sal_reactor_slot_matches_handle(slot->handle, handle)) { atomic_fetch_add(&slot->changes[side], 1); wake_side(slot, side, WAIT_DONE); }
    pthread_mutex_unlock(&slot->lock);
}
#ifdef __linux__
#include "sal_rt_reactor_epoll.inc"
static uint64_t unwatch_cb(uint64_t fd) { unwatch_socket((int)fd); return 0; }
#define SAL_UNWATCH_CB ((uint64_t)(uintptr_t)unwatch_cb)
#else
#include "sal_rt_reactor_kqueue.inc"
#define SAL_UNWATCH_CB ((uint64_t)0)
#endif
static void *run_reactor(void *unused) { while (poll_sockets()) {} return unused; }
static NetSlot *hold_socket(int64_t h) { return (NetSlot *)(uintptr_t)sal_reactor_hold_slot((uint64_t)(uintptr_t)reactor.pages, sizeof(NetSlot), h); }
static void let_go(NetSlot *slot) {
    sal_reactor_release_slot((uint64_t)(uintptr_t)slot, (uint64_t)(uintptr_t)&reactor.lock, (uint64_t)(uintptr_t)&reactor.free, SAL_UNWATCH_CB);
}
static int64_t wait_for_change(IoCall *call) {
    NetSlot *slot = call->slot;
    call->waiter = (SelectWaiter){.fiber = sal_rt_fiber_current(), .winner = NOBODY_WON};
    pthread_mutex_lock(&slot->lock);
    int64_t st = sal_reactor_wait_status(sal_reactor_slot_matches_handle(slot->handle, call->handle), call->due, now_nanos());
    bool waits = !st && atomic_load(&slot->changes[call->side]) == call->seen;
    if (waits) { call->next = slot->waiting[call->side]; slot->waiting[call->side] = call; }
    pthread_mutex_unlock(&slot->lock);
    if (!waits) return st;
    st = wait_until(&call->waiter, call->due);
    pthread_mutex_lock(&slot->lock);
    IoCall **link = &slot->waiting[call->side];
    while (*link != call) link = &(*link)->next;
    *link = call->next;
    pthread_mutex_unlock(&slot->lock);
    return st;
}
static int64_t run_call(IoCall *call, IoStep *step) {
    if (sal_rt_fiber_is_cancelled()) return SAL_NET_CANCELLED;
    if (!(call->slot = hold_socket(call->handle))) return SAL_NET_CLOSED;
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
static bool start_reactor(void) {
    if (!open_poller()) return false;
    if (!(reactor.running = !pthread_create(&reactor.thread, NULL, run_reactor, NULL))) close_poller();
    return reactor.running;
}
int64_t sal_rt_net_close(int64_t handle) {
    NetSlot *slot = hold_socket(handle);
    if (!slot) return SAL_NET_CLOSED;
    pthread_mutex_lock(&slot->lock);
    bool first = slot->handle == handle;
    if (first) { slot->handle = 0; --slot->users; wake_side(slot, IO_READ, WAIT_CLOSED); wake_side(slot, IO_WRITE, WAIT_CLOSED); }
    pthread_mutex_unlock(&slot->lock);
    let_go(slot);
    return first ? 0 : SAL_NET_CLOSED;
}
static SAL_NOINLINE int64_t adopt_socket(int socket) {
    pthread_mutex_lock(&reactor.lock);
    NetSlot *slot = reactor.running || start_reactor() ? (NetSlot *)(uintptr_t)sal_reactor_take_slot(
        (uint64_t)(uintptr_t)reactor.pages, (uint64_t)(uintptr_t)&reactor.count, (uint64_t)(uintptr_t)&reactor.free, sizeof(NetSlot)) : NULL;
    int64_t handle = slot ? (int64_t)((uint64_t)++reactor.serial << PLACE_BITS) | slot->place : 0;
    pthread_mutex_unlock(&reactor.lock);
    if (!slot) { close(socket); return SAL_NET_ERROR; }
    pthread_mutex_lock(&slot->lock);
    slot->handle = handle; slot->socket = socket; slot->users = 1;
    pthread_mutex_unlock(&slot->lock);
    if (watch_socket(socket, handle)) return handle;
    sal_rt_net_close(handle);
    return SAL_NET_ERROR;
}
static uint64_t free_cb(uint64_t p) { free((void *)(uintptr_t)p); return 0; }
void sal_rt_reactor_shutdown(void) {
    pthread_mutex_lock(&reactor.lock);
    if (reactor.running) { stop_poller(); pthread_join(reactor.thread, NULL); close_poller(); }
    reactor.running = false;
    sal_reactor_destroy_pages((uint64_t)(uintptr_t)reactor.pages, (uint64_t)(uintptr_t)&reactor.count, (uint64_t)(uintptr_t)&reactor.free, sizeof(NetSlot), (uint64_t)(uintptr_t)free_cb);
    pthread_mutex_unlock(&reactor.lock);
    end_blocking_pool();
}
