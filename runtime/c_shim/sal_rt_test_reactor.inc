// Sockets: what ends a wait, stale handles, datagrams and names. No file may
// stay open and no value may be left after each round.
#include <fcntl.h>
#include "sal_rt_test_echo.inc"

typedef struct { int64_t listener, stream, silent, socket; _Atomic int64_t waiting; } Lounge;
enum { LONG_WAIT = 60000, SHORT_WAIT = 25, WAIT_KINDS = 5, ROUNDS_OF_WAITS = 8 };

static int64_t wait_somehow(Lounge *lounge, int64_t kind, int64_t timeout) {
    if (kind == 0) return sal_rt_tcp_accept(lounge->listener, timeout);
    if (kind == 4) {
        int64_t bytes = bytes_of(1 << 20, 0), status = 1; // Nobody reads it, so it can't all fit.
        while (status > 0) status = sal_rt_tcp_write(lounge->stream, bytes, timeout);
        release(bytes);
        return status;
    }
    if (kind == 3) return sal_rt_fiber_sleep_ms(timeout);
    int64_t bytes = kind == 1 ? sal_rt_tcp_read(lounge->stream, 100, timeout)
                              : sal_rt_udp_recv(lounge->socket, 100, timeout);
    assert(!bytes);
    return sal_rt_net_last_error();
}

static void wait_for_end(void *argument) {
    Lounge *lounge = argument;
    int64_t kind = atomic_fetch_add(&lounge->waiting, 1) % WAIT_KINDS;
    int64_t status = wait_somehow(lounge, kind, kind % 2 ? LONG_WAIT : -1);
    assert(status == (kind == 3 ? -1 : SAL_NET_CANCELLED) && sal_rt_fiber_is_cancelled());
    if (kind != 3) assert(sal_rt_net_last_error() == SAL_NET_CANCELLED);
    assert(sal_rt_udp_send_to(0, 0, 0, 0) == SAL_NET_CANCELLED); // Before it looks at the arguments.
}

static Lounge open_lounge(void) {
    Lounge lounge = {.listener = sal_rt_tcp_listen(string(""), 0), .socket = sal_rt_udp_bind(string(""), 0)};
    lounge.stream = sal_rt_tcp_connect(string(""), sal_rt_tcp_local_port(lounge.listener), -1);
    lounge.silent = sal_rt_tcp_accept(lounge.listener, -1);
    assert(lounge.listener > 0 && lounge.stream > 0 && lounge.silent > 0 && lounge.socket > 0);
    return lounge;
}

static void close_lounge(Lounge *lounge) {
    const int64_t handles[] = {lounge->listener, lounge->stream, lounge->silent, lounge->socket};
    for (int index = 0; index < 4; ++index)
        assert(!sal_rt_net_close(handles[index]) && sal_rt_net_close(handles[index]) == SAL_NET_CLOSED);
}

static void cancelled_waits(void) {
    Lounge lounge = open_lounge();
    SalScope *scope = sal_rt_scope_enter();
    for (int index = 0; index < WAIT_KINDS * ROUNDS_OF_WAITS; ++index) spawn(scope, wait_for_end, &lounge);
    while (atomic_load(&lounge.waiting) < WAIT_KINDS * ROUNDS_OF_WAITS) sal_rt_fiber_yield();
    sal_rt_fiber_sleep_ms(30);
    int64_t start = milliseconds();
    sal_rt_scope_cancel(scope);
    assert(!sal_rt_scope_exit(scope) && milliseconds() - start < 100);
    close_lounge(&lounge);
}

static void timed_waits(void *argument) {
    Lounge lounge = open_lounge();
    for (int64_t kind = 0; kind < WAIT_KINDS; ++kind) {
        int64_t start = milliseconds(), status = wait_somehow(&lounge, kind, SHORT_WAIT);
        assert(status == (kind == 3 ? 0 : SAL_NET_TIMED_OUT) && milliseconds() - start >= SHORT_WAIT - 1);
        assert(wait_somehow(&lounge, kind, 0) == status && !argument);
    }
    close_lounge(&lounge);
}

static void wait_for_close(void *argument) {
    Lounge *lounge = argument;
    int64_t kind = atomic_fetch_add(&lounge->waiting, 1) % 3;
    assert(wait_somehow(lounge, kind, -1) == SAL_NET_CLOSED && sal_rt_net_last_error() == SAL_NET_CLOSED);
}

// New sockets take the places of the closed ones. The old handles must not
// reach them.
static void closed_waits(void) {
    Lounge lounge = open_lounge();
    SalScope *scope = sal_rt_scope_enter();
    for (int index = 0; index < 30; ++index) spawn(scope, wait_for_close, &lounge);
    while (atomic_load(&lounge.waiting) < 30) sal_rt_fiber_yield();
    sal_rt_fiber_sleep_ms(5);
    close_lounge(&lounge);
    Lounge next = open_lounge();
    const int64_t stale[] = {lounge.listener, lounge.stream, lounge.silent, lounge.socket};
    for (int index = 0; index < 4; ++index) {
        assert(sal_rt_tcp_local_port(stale[index]) == SAL_NET_CLOSED);
        assert(sal_rt_net_close(stale[index]) == SAL_NET_CLOSED);
    }
    assert(!sal_rt_scope_exit(scope));
    close_lounge(&next);
}

#include "sal_rt_test_datagrams.inc"

static int open_files(void) {
    int count = 0;
    for (int file = 0; file < 4096; ++file) count += fcntl(file, F_GETFD) != -1;
    return count;
}

static void networks(void) {
    names(); // The first lookup of a process on macOS opens files that stay.
    sal_rt_reactor_shutdown();
    int files = open_files();
    echoes(worker_count > 2 ? 1000 : 100);
    cancelled_waits();
    timed_waits(NULL); // On the main thread, and then on fibers.
    run_fibers(timed_waits, NULL, 10);
    run_fibers(empty_reads, NULL, 1);
    closed_waits();
    datagrams();
    names();
    sal_rt_reactor_shutdown();
    assert(open_files() == files);
}
