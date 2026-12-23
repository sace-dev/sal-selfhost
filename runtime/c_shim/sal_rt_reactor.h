#ifndef SAL_RT_REACTOR_H
#define SAL_RT_REACTOR_H
#include <stdint.h>

// Sockets that make only their fiber wait. A plain thread may use them too, and
// then waits itself. A thread that watches all sockets starts with the first.
//
// Handles are positive and never come back, so a handle that was closed stays
// invalid forever. Any number of fibers may use a socket at once, and one may
// close it while others wait for it. They get told that it is closed.
//
// A timeout is in milliseconds, for the whole call. Zero means not to wait, and
// a negative one to wait forever. In a cancelled scope every call that could
// wait gives up at once, even if it would not have to.
enum {
    SAL_NET_ERROR = -1,     // The system refused, or an argument makes no sense.
    SAL_NET_TIMED_OUT = -2,
    SAL_NET_CANCELLED = -3,
    SAL_NET_CLOSED = -4,    // The handle is not open, or was closed meanwhile.
};
// How the last call of this fiber went, other than a close: zero or one of these.
int64_t sal_rt_net_last_error(void);

// Returns zero once the time is over, or -1 if cancelled.
int64_t sal_rt_fiber_sleep_ms(int64_t millis);

// A host is a name or an address of either version. An empty one means all
// addresses of this machine to listen on, and this machine to connect to. Only
// names have to be looked up, which happens on a thread for calls that block.
// These return a handle. Port zero picks a free one.
// At most 128 connections may wait to be accepted on macOS, which resets the rest.
int64_t sal_rt_tcp_listen(int64_t host_str, int64_t port);
int64_t sal_rt_tcp_accept(int64_t listener_handle, int64_t timeout_ms);
int64_t sal_rt_tcp_connect(int64_t host_str, int64_t port, int64_t timeout_ms);
int64_t sal_rt_tcp_local_port(int64_t listener_handle);

// Returns new Bytes with what has arrived, at most 64 KiB at a time. Empty ones
// mean that the other side is done. Zero means it failed, for the reason above.
int64_t sal_rt_tcp_read(int64_t stream_handle, int64_t max_bytes, int64_t timeout_ms);
// Writes all of it and returns the length. If it fails, some may be sent. The
// Bytes must stay as they are until then.
int64_t sal_rt_tcp_write(int64_t stream_handle, int64_t bytes_handle, int64_t timeout_ms);

int64_t sal_rt_udp_bind(int64_t host_str, int64_t port);
int64_t sal_rt_udp_local_port(int64_t sock_handle);
// Returns the length. The Bytes must stay as they are until then.
int64_t sal_rt_udp_send_to(int64_t sock_handle, int64_t host_str, int64_t port, int64_t bytes_handle);
// One datagram, which may be empty. What exceeds the maximum is lost.
int64_t sal_rt_udp_recv(int64_t sock_handle, int64_t max_bytes, int64_t timeout_ms);

// Works on every kind of socket, and in a cancelled scope. Returns zero, or
// SAL_NET_CLOSED if the handle is not open, such as when another call closed it.
int64_t sal_rt_net_close(int64_t handle);

// Closes all sockets that are left and ends the threads that watch them and look
// up names. It waits for lookups that still run. Call it from a plain thread
// while no fiber uses a socket. The next socket starts it all again. The thread
// for timeouts also serves sleeps and selects, so sal_rt_sched_shutdown() ends it.
void sal_rt_reactor_shutdown(void);

#endif
