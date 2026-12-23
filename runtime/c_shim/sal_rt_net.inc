// The calls that programs use. See the header for what they promise.
#include "sal_rt_net_wait.inc"
#include "sal_rt_blocking_pool.inc"
#include "sal_rt_reactor.inc"
#include "sal_rt_net_names.inc"
#include "sal_rt_net_sockets.inc"

static int64_t bind_host(int64_t host, int64_t port, int type) {
    HostName name = {.host = host, .port = port, .due = FOREVER, .otherwise = "0.0.0.0"};
    HostLookup lookup;
    int64_t status = find_host(&lookup, &name);
    if (status) return net_result(status);
    int64_t handle = SAL_NET_ERROR;
    for (int index = 0; index < lookup.count && handle < 0; ++index) handle = bind_socket(&lookup.found[index], type);
    return net_result(handle);
}

int64_t sal_rt_tcp_listen(int64_t host_str, int64_t port) { return bind_host(host_str, port, SOCK_STREAM); }
int64_t sal_rt_udp_bind(int64_t host_str, int64_t port) { return bind_host(host_str, port, SOCK_DGRAM); }

// Zero, or an error.
static int64_t own_address(int64_t handle, SocketAddress *address) {
    NetSlot *slot = hold_socket(handle);
    if (!slot) return SAL_NET_CLOSED;
    socklen_t length = sizeof(*address);
    int problem = getsockname(slot->socket, &address->any, &length);
    let_go(slot);
    return problem ? SAL_NET_ERROR : 0;
}

int64_t sal_rt_tcp_local_port(int64_t listener_handle) {
    SocketAddress address;
    int64_t status = net_result(own_address(listener_handle, &address));
    if (status) return status;
    return ntohs(address.any.sa_family == AF_INET6 ? address.six.sin6_port : address.four.sin_port);
}

int64_t sal_rt_udp_local_port(int64_t sock_handle) { return sal_rt_tcp_local_port(sock_handle); }

int64_t sal_rt_tcp_accept(int64_t listener_handle, int64_t timeout_ms) {
    IoCall call = {.handle = listener_handle, .side = IO_READ, .due = due_after(timeout_ms)};
    int64_t result = run_call(&call, try_accept);
    return net_result(result < 0 ? result : adopt_socket((int)result));
}

int64_t sal_rt_tcp_connect(int64_t host_str, int64_t port, int64_t timeout_ms) {
    HostName name = {.host = host_str, .port = port, .due = due_after(timeout_ms), .otherwise = "127.0.0.1"};
    HostLookup lookup;
    int64_t status = find_host(&lookup, &name);
    if (status) return net_result(status);
    for (int index = 0; index < lookup.count; ++index) {
        int64_t handle = start_connecting(&lookup.found[index]);
        if (handle < 0) continue;
        IoCall call = {.handle = handle, .side = IO_WRITE, .due = name.due};
        status = run_call(&call, try_connected);
        if (!status) return net_result(handle);
        sal_rt_net_close(handle);
        if (status != SAL_NET_ERROR) return net_result(status);
    }
    return net_result(SAL_NET_ERROR);
}

static int64_t receive_bytes(int64_t handle, int64_t most, int64_t timeout) {
    IoCall call = {.handle = handle, .side = IO_READ, .due = due_after(timeout), .length = (size_t)most};
    net_result(most > 0 ? run_call(&call, try_receive) : SAL_NET_ERROR);
    return call.bytes;
}

int64_t sal_rt_tcp_read(int64_t stream_handle, int64_t max_bytes, int64_t timeout_ms) {
    return receive_bytes(stream_handle, max_bytes, timeout_ms);
}

int64_t sal_rt_udp_recv(int64_t sock_handle, int64_t max_bytes, int64_t timeout_ms) {
    return receive_bytes(sock_handle, max_bytes, timeout_ms);
}

static SAL_NOINLINE bool view_bytes(IoCall *call, int64_t bytes) {
    static const uint8_t none = 0;
    Block *block = require_block(bytes, BYTES);
    if (!block) return false;
    call->data = block->length ? block->data : &none;
    call->length = block->length;
    return true;
}

int64_t sal_rt_tcp_write(int64_t stream_handle, int64_t bytes_handle, int64_t timeout_ms) {
    IoCall call = {.handle = stream_handle, .side = IO_WRITE, .due = due_after(timeout_ms)};
    return net_result(view_bytes(&call, bytes_handle) ? run_call(&call, try_send) : SAL_NET_ERROR);
}

int64_t sal_rt_udp_send_to(int64_t sock_handle, int64_t host_str, int64_t port, int64_t bytes_handle) {
    IoCall call = {.handle = sock_handle, .side = IO_WRITE, .due = FOREVER};
    HostName name = {.host = host_str, .port = port, .due = FOREVER, .otherwise = "127.0.0.1"};
    HostLookup lookup;
    SocketAddress own;
    // A lookup can take long, so everything else is checked before it.
    int64_t status = sal_rt_fiber_is_cancelled() ? SAL_NET_CANCELLED : own_address(sock_handle, &own);
    if (!status && !view_bytes(&call, bytes_handle)) status = SAL_NET_ERROR;
    if (!status) status = find_host(&lookup, &name);
    if (status) return net_result(status);
    // A name can have addresses of both versions, but the socket has only one.
    for (int index = lookup.count; index--;) {
        if (lookup.found[index].any.sa_family != own.any.sa_family) continue;
        call.address = &lookup.found[index].any;
        call.address_length = address_length(&lookup.found[index]);
    }
    return net_result(call.address ? run_call(&call, try_send) : SAL_NET_ERROR);
}
