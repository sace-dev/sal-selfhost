// Sockets that never block, aren't inherited by children and raise no signal
// when the other side is gone.
#include <netinet/tcp.h>

#ifdef __linux__
enum { SOCKET_FLAGS = SOCK_NONBLOCK | SOCK_CLOEXEC, SEND_FLAGS = MSG_NOSIGNAL };
static SAL_NOINLINE int open_socket(int family, int type) { return socket(family, type | SOCKET_FLAGS, 0); }
static int accept_socket(int listener) { return accept4(listener, NULL, NULL, SOCKET_FLAGS); }
#else
enum { SEND_FLAGS = 0 };

// No other thread may start a child before this is done. It fails for a
// connection that is already gone.
static int set_up_socket(int socket) {
    int on = 1;
    if (socket < 0 || (!fcntl(socket, F_SETFD, FD_CLOEXEC) && !fcntl(socket, F_SETFL, O_NONBLOCK) &&
                       !setsockopt(socket, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on))))
        return socket;
    close(socket);
    errno = ECONNABORTED;
    return -1;
}

static SAL_NOINLINE int open_socket(int family, int type) {
    pthread_mutex_lock(&launching);
    int result = set_up_socket(socket(family, type, 0));
    pthread_mutex_unlock(&launching);
    return result;
}

static int accept_socket(int listener) {
    pthread_mutex_lock(&launching);
    int result = set_up_socket(accept(listener, NULL, NULL));
    pthread_mutex_unlock(&launching);
    return result;
}
#endif

// A connection that is gone before anyone accepts it is no reason to stop.
static SAL_NOINLINE int64_t try_accept(IoCall *call) {
    int socket = accept_socket(call->slot->socket), on = 1;
    if (socket < 0) return errno == ECONNABORTED || errno == EPROTO ? -EINTR : -errno;
    setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
    return socket;
}

static SAL_NOINLINE int64_t try_send(IoCall *call) {
    while (call->sent < call->length || call->address) {
        ssize_t count = sendto(call->slot->socket, call->data + call->sent, call->length - call->sent, SEND_FLAGS,
                               call->address, call->address_length);
        if (count < 0) return -errno;
        call->sent += (size_t)count;
        if (call->address) break;
    }
    return (int64_t)call->sent;
}

static SAL_NOINLINE int64_t try_receive(IoCall *call) {
    enum { MOST_RECEIVED = 64 * 1024 };
    static _Thread_local uint8_t received[MOST_RECEIVED];
    size_t most = call->length < MOST_RECEIVED ? call->length : MOST_RECEIVED;
    ssize_t count = recv(call->slot->socket, received, most, 0);
    if (count < 0) return -errno;
    call->bytes = sal_rt_bytes_from_slice((const char *)received, count);
    return call->bytes ? count : -ENOMEM;
}

// A socket that is still connecting has no error yet, and no other side either.
static SAL_NOINLINE int64_t try_connected(IoCall *call) {
    SocketAddress address;
    int problem = 0;
    socklen_t size = sizeof(problem), length = sizeof(address);
    if (getsockopt(call->slot->socket, SOL_SOCKET, SO_ERROR, &problem, &size)) return -errno;
    if (problem) return -problem;
    if (!getpeername(call->slot->socket, &address.any, &length)) return 0;
    return errno == ENOTCONN ? -EAGAIN : -errno;
}

// Returns a handle that may still be connecting, or an error.
static SAL_NOINLINE int64_t start_connecting(const SocketAddress *address) {
    int socket = open_socket(address->any.sa_family, SOCK_STREAM), on = 1;
    if (socket < 0) return SAL_NET_ERROR;
    setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
    if (!connect(socket, &address->any, address_length(address)) || errno == EINPROGRESS || errno == EINTR)
        return adopt_socket(socket);
    close(socket);
    return SAL_NET_ERROR;
}

static SAL_NOINLINE int64_t bind_socket(const SocketAddress *address, int type) {
    int socket = open_socket(address->any.sa_family, type), on = 1;
    if (socket < 0) return SAL_NET_ERROR;
    bool listens = type == SOCK_STREAM;
    if ((!listens || !setsockopt(socket, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on))) &&
        !bind(socket, &address->any, address_length(address)) && (!listens || !listen(socket, SOMAXCONN)))
        return adopt_socket(socket);
    close(socket);
    return SAL_NET_ERROR;
}
