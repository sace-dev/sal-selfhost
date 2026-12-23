// An echo server with a fiber per connection, and many clients at once. Each
// client sends bytes of its own and has to get back exactly those.
enum { CROWD = 300, AT_THE_DOOR = 100, MESSAGES = 6, IN_TURN = 50, FLOOD_BYTES = 3 << 20, FLOOD_PART = 200000 };
typedef struct { int64_t listener, port, crowd; _Atomic int64_t clients, accepted, connected, served; } Server;
typedef struct { Server *server; int64_t stream; } Visit;

static int64_t bytes_of(int64_t length, int64_t seed) {
    uint8_t *data = malloc((size_t)length + 1);
    assert(data);
    for (int64_t index = 0; index < length; ++index) data[index] = (uint8_t)((index ^ index >> 8) * 7 + seed);
    int64_t bytes = sal_rt_bytes_from_slice((const char *)data, length);
    free(data);
    return bytes;
}

static void serve_client(void *argument) {
    Visit visit = *(Visit *)argument;
    free(argument);
    for (int64_t length = 1; length;) {
        int64_t bytes = sal_rt_tcp_read(visit.stream, 1 << 20, -1);
        assert(bytes && !sal_rt_net_last_error());
        length = sal_rt_bytes_len(bytes);
        assert(sal_rt_tcp_write(visit.stream, bytes, -1) == length);
        release(bytes);
    }
    assert(!sal_rt_net_close(visit.stream));
    atomic_fetch_add(&visit.server->served, 1);
}

static void run_server(void *argument) {
    Server *server = argument;
    SalScope *scope = sal_rt_scope_enter();
    for (int64_t stream; (stream = sal_rt_tcp_accept(server->listener, -1)) != SAL_NET_CANCELLED;) {
        assert(stream > 0);
        atomic_fetch_add(&server->accepted, 1);
        Visit *visit = malloc(sizeof(*visit));
        assert(visit);
        *visit = (Visit){server, stream};
        spawn(scope, serve_client, visit);
    }
    assert(!sal_rt_scope_exit(scope));
}

static int64_t join_server(Server *server) {
    int64_t host = string("127.0.0.1"), stream = sal_rt_tcp_connect(host, server->port, 20000);
    assert(stream > 0 && !sal_rt_net_last_error());
    release(host);
    return stream;
}

static void expect_echo(int64_t stream, int64_t sent) {
    int64_t length = sal_rt_bytes_len(sent), whole = sal_rt_bytes_new();
    while (sal_rt_bytes_len(whole) < length) {
        int64_t part = sal_rt_tcp_read(stream, length - sal_rt_bytes_len(whole), 20000);
        assert(sal_rt_bytes_len(part) > 0 && sal_rt_bytes_append(whole, part));
        release(part);
    }
    assert(sal_rt_bytes_eq(whole, sent));
    release(whole);
}

// All of the crowd are connected at once before the first one talks. But macOS
// resets connections if more than 128 wait for the server to accept them.
static void visit_server(void *argument) {
    Server *server = argument;
    int64_t self = atomic_fetch_add(&server->clients, 1);
    while (self - atomic_load(&server->accepted) >= AT_THE_DOOR) assert(!sal_rt_fiber_sleep_ms(1));
    int64_t stream = join_server(server);
    atomic_fetch_add(&server->connected, 1);
    while (atomic_load(&server->connected) < server->crowd) assert(!sal_rt_fiber_sleep_ms(1));
    for (int64_t message = 0; message < (server->crowd ? MESSAGES : 1); ++message) {
        int64_t bytes = bytes_of(1 + (self * 131 + message * 977) % 5000, self + message);
        assert(sal_rt_tcp_write(stream, bytes, 20000) == sal_rt_bytes_len(bytes));
        expect_echo(stream, bytes);
        release(bytes);
    }
    assert(!sal_rt_net_close(stream));
}

static void visit_in_turn(void *argument) {
    for (int turn = 0; turn < IN_TURN; ++turn) visit_server(argument);
}

static void send_flood(void *argument) {
    int64_t bytes = bytes_of(FLOOD_PART, 5);
    for (int64_t sent = 0; sent < FLOOD_BYTES; sent += FLOOD_PART)
        assert(sal_rt_tcp_write(*(int64_t *)argument, bytes, -1) == FLOOD_PART);
    release(bytes);
}

// Far more than the system buffers, so both sides have to wait for each other.
static void flood_server(void *argument) {
    int64_t stream = join_server(argument), bytes = bytes_of(FLOOD_PART, 5);
    SalScope *scope = sal_rt_scope_enter();
    spawn(scope, send_flood, &stream);
    for (int64_t got = 0; got < FLOOD_BYTES; got += FLOOD_PART) expect_echo(stream, bytes);
    assert(!sal_rt_scope_exit(scope) && !sal_rt_net_close(stream));
    release(bytes);
}

// Each connection keeps its port busy for a while, and macOS has only 16384. So
// just one round has as many in turn as it should.
static void echoes(int64_t in_turn) {
    Server server = {.listener = sal_rt_tcp_listen(string(""), 0), .crowd = CROWD};
    server.port = sal_rt_tcp_local_port(server.listener);
    assert(server.listener > 0 && server.port > 0);
    SalScope *scope = sal_rt_scope_enter();
    for (int index = 0; index < 3; ++index) spawn(scope, run_server, &server); // They share the listener.
    run_fibers(visit_server, &server, CROWD);
    server.crowd = 0;
    run_fibers(visit_in_turn, &server, in_turn / IN_TURN);
    run_fibers(flood_server, &server, 4);
    while (atomic_load(&server.served) < CROWD + in_turn + 4) sal_rt_fiber_sleep_ms(1);
    sal_rt_scope_cancel(scope);
    assert(!sal_rt_scope_exit(scope) && !sal_rt_net_close(server.listener));
}
