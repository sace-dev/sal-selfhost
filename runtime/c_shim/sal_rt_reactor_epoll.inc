// Watches sockets on Linux. Each reports only changes, so it is added once.
#include <sys/epoll.h>
#include <sys/eventfd.h>

static int poller = -1, stop_signal = -1;

static void close_poller(void) {
    close_end(&poller);
    close_end(&stop_signal);
}

static bool open_poller(void) {
    struct epoll_event stop = {.events = EPOLLIN};
    poller = epoll_create1(EPOLL_CLOEXEC);
    stop_signal = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (poller >= 0 && stop_signal >= 0 && !epoll_ctl(poller, EPOLL_CTL_ADD, stop_signal, &stop)) return true;
    close_poller();
    return false;
}

static bool watch_socket(int socket, int64_t handle) {
    struct epoll_event event = {.events = EPOLLIN | EPOLLOUT | EPOLLRDHUP | EPOLLET, .data.u64 = (uint64_t)handle};
    return !epoll_ctl(poller, EPOLL_CTL_ADD, socket, &event);
}

// Closing it is not enough while a child that just started has it open as well.
static void unwatch_socket(int socket) { epoll_ctl(poller, EPOLL_CTL_DEL, socket, NULL); }

static void stop_poller(void) { eventfd_write(stop_signal, 1); }

// Reports what happened, and returns false when asked to stop.
static bool poll_sockets(void) {
    enum { MOST_EVENTS = 128, BROKEN = EPOLLERR | EPOLLHUP };
    struct epoll_event events[MOST_EVENTS];
    int count = epoll_wait(poller, events, MOST_EVENTS, -1);
    bool running = true;
    for (int index = 0; index < count; ++index) {
        int64_t handle = (int64_t)events[index].data.u64;
        uint32_t happened = events[index].events;
        if (!handle) running = false;
        if (happened & (EPOLLIN | EPOLLRDHUP | BROKEN)) report_change(handle, IO_READ);
        if (happened & (EPOLLOUT | BROKEN)) report_change(handle, IO_WRITE);
    }
    return running;
}
