// Watches sockets on macOS/BSD via kqueue (edge-triggered; closing a socket unwatches it).
#include <sys/event.h>
static int poller = -1;
static void close_poller(void) { close_end(&poller); }
static bool change_poller(const struct kevent *changes, int count) {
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
static void stop_poller(void) {
    struct kevent stop;
    EV_SET(&stop, 0, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
    change_poller(&stop, 1);
}
static bool poll_sockets(void) {
    struct kevent events[128];
    int count = kevent(poller, NULL, 0, events, 128, NULL);
    bool running = true;
    for (int i = 0; i < count; ++i)
        if (events[i].filter == EVFILT_USER) running = false;
        else report_change((intptr_t)events[i].udata, events[i].filter == EVFILT_READ ? IO_READ : IO_WRITE);
    return running;
}
