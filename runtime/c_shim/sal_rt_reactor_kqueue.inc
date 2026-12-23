// Watches sockets on macOS and BSD. Each reports only changes, so it is added
// once. Closing a socket removes it, and no child inherits the queue.
#include <sys/event.h>

static int poller = -1;

static void close_poller(void) { close_end(&poller); }

static bool change_poller(const struct kevent *changes, int count) {
    // An interrupted call has made its changes.
    return !kevent(poller, changes, count, NULL, 0, NULL) || errno == EINTR;
}

static bool open_poller(void) {
    struct kevent stop;
    EV_SET(&stop, 0, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, NULL);
    poller = kqueue();
    if (poller >= 0 && change_poller(&stop, 1)) return true;
    close_poller();
    return false;
}

static bool watch_socket(int socket, int64_t handle) {
    struct kevent changes[IO_SIDES];
    EV_SET(&changes[IO_READ], socket, EVFILT_READ, EV_ADD | EV_CLEAR, 0, 0, (void *)(intptr_t)handle);
    EV_SET(&changes[IO_WRITE], socket, EVFILT_WRITE, EV_ADD | EV_CLEAR, 0, 0, (void *)(intptr_t)handle);
    return change_poller(changes, IO_SIDES);
}

static void unwatch_socket(int socket) { (void)socket; } // Closing it does that.

static void stop_poller(void) {
    struct kevent stop;
    EV_SET(&stop, 0, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
    change_poller(&stop, 1);
}

// Reports what happened, and returns false when asked to stop.
static bool poll_sockets(void) {
    enum { MOST_EVENTS = 128 };
    struct kevent events[MOST_EVENTS];
    int count = kevent(poller, NULL, 0, events, MOST_EVENTS, NULL);
    bool running = true;
    for (int index = 0; index < count; ++index) {
        if (events[index].filter == EVFILT_USER) running = false;
        else report_change((intptr_t)events[index].udata, events[index].filter == EVFILT_READ ? IO_READ : IO_WRITE);
    }
    return running;
}
