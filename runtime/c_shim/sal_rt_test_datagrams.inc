static void take_turn(void *argument) { atomic_fetch_add((_Atomic int64_t *)argument, 1); }

// A read that may not wait never lets go of its worker. So if there is just one,
// the other fiber can't run before all of them are done.
static void empty_reads(void *argument) {
    enum { STREAM = 1, SOCKET = 2, READS = 100 };
    _Atomic int64_t runs = 0;
    Lounge lounge = open_lounge();
    SalScope *scope = sal_rt_scope_enter();
    spawn(scope, take_turn, &runs);
    for (int index = 0; index < READS; ++index) {
        assert(wait_somehow(&lounge, STREAM, 0) == SAL_NET_TIMED_OUT);
        assert(wait_somehow(&lounge, SOCKET, 0) == SAL_NET_TIMED_OUT);
    }
    assert((worker_count > 1 || !atomic_load(&runs)) && !argument);
    assert(!sal_rt_scope_exit(scope) && atomic_load(&runs) == 1);
    close_lounge(&lounge);
    assert(wait_somehow(&lounge, STREAM, 0) == SAL_NET_CLOSED && wait_somehow(&lounge, SOCKET, 0) == SAL_NET_CLOSED);
}

static void expect_datagram(int64_t socket, int64_t most, int64_t expected) {
    int64_t bytes = sal_rt_udp_recv(socket, most, 20000);
    assert(bytes && !sal_rt_net_last_error() && sal_rt_bytes_eq(bytes, expected));
    release(bytes);
    release(expected);
}

static void datagrams(void) {
    int64_t home = string("127.0.0.1"), away = string("::1");
    int64_t first = sal_rt_udp_bind(home, 0), second = sal_rt_udp_bind(string(""), 0);
    int64_t port = sal_rt_udp_local_port(second);
    assert(first > 0 && second > 0 && port > 0 && port != sal_rt_udp_local_port(first));
    for (int64_t length = 0; length < 9000; length = length * 3 + 1) {
        int64_t bytes = bytes_of(length, 3);
        assert(sal_rt_udp_send_to(first, length % 2 ? home : string(""), port, bytes) == length);
        expect_datagram(second, 9000, bytes);
    }
    int64_t bytes = bytes_of(100, 3);
    assert(sal_rt_udp_send_to(first, home, port, bytes) == 100);
    expect_datagram(second, 40, bytes_of(40, 3));
    assert(sal_rt_udp_send_to(first, away, port, bytes) == SAL_NET_ERROR); // It only speaks version 4.
    assert(sal_rt_udp_send_to(first, home, 65536, bytes) == SAL_NET_ERROR);
    assert(!sal_rt_net_close(first) && sal_rt_udp_send_to(first, home, port, bytes) == SAL_NET_CLOSED);
    assert(sal_rt_udp_send_to(first, home, 65536, bytes) == SAL_NET_CLOSED); // Before it looks at the host.
    assert(!sal_rt_net_close(second));
    release(bytes);
    release(home);
    release(away);
}

// Some never wait for the lookup, and some give up on it while it may be running.
static void look_up_home(void *argument) {
    Lounge *lounge = argument;
    int64_t timeout = atomic_fetch_add(&lounge->waiting, 1) % 3 - 1, host = string("localhost");
    int64_t stream = sal_rt_tcp_connect(host, lounge->socket, timeout);
    release(host);
    assert(stream > 0 || (timeout >= 0 && stream == SAL_NET_TIMED_OUT));
    if (stream > 0) assert(!sal_rt_net_close(stream));
}

static void names(void) {
    int64_t listener = sal_rt_tcp_listen(string(""), 0), port = sal_rt_tcp_local_port(listener);
    Lounge lounge = {.socket = port};
    run_fibers(look_up_home, &lounge, 40);
    char label[300] = "a\0b"; // No name can have a zero byte, or be so long.
    int64_t broken = sal_rt_str_from_utf8((intptr_t)label, 3);
    memset(label, 'a', sizeof(label) - 1);
    int64_t long_name = string(label);
    assert(sal_rt_tcp_connect(broken, port, -1) == SAL_NET_ERROR);
    assert(sal_rt_tcp_connect(long_name, port, -1) == SAL_NET_ERROR);
    release(long_name);
    assert(sal_rt_tcp_connect(string(""), -1, -1) == SAL_NET_ERROR && sal_rt_net_last_error() == SAL_NET_ERROR);
    assert(sal_rt_tcp_listen(string(""), port) == SAL_NET_ERROR);
    assert(!sal_rt_tcp_read(listener, 0, -1) && sal_rt_net_last_error() == SAL_NET_ERROR);
    assert(!sal_rt_net_close(listener) && sal_rt_net_close(0) == SAL_NET_CLOSED);
    assert(sal_rt_tcp_connect(string(""), port, -1) == SAL_NET_ERROR); // Refused, now that nobody listens.
    assert(!sal_rt_has_arith_error());
}
