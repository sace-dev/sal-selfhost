enum { INPUT, OUTPUT, ERRORS, LAUNCH, CHANNELS, STREAM_LIMIT = 64 << 20 };
typedef struct {
    pid_t child;
    int parent[CHANNELS], remote[CHANNELS];
    Block streams[LAUNCH];
    size_t sent;
    int64_t deadline;
    char *folder; // NULL for the current one
} Launch;

// Another thread must not fork between pipe and close-on-exec. Its child
// would hold our pipe open, and this child would never see end of file.
static pthread_mutex_t launching = PTHREAD_MUTEX_INITIALIZER;

static int64_t clock_ms(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static void close_end(int *end) {
    if (*end >= 0) close(*end);
    *end = -1;
}

// Duplicate above the standard streams so dup2 in the child cannot collide.
static bool open_channel(Launch *launch, int channel) {
    int raw[2];
    if (pipe(raw)) return false;
    bool writes = channel == INPUT;
    launch->parent[channel] = fcntl(raw[writes], F_DUPFD_CLOEXEC, 3);
    launch->remote[channel] = fcntl(raw[!writes], F_DUPFD_CLOEXEC, 3);
    close(raw[0]);
    close(raw[1]);
    return launch->parent[channel] >= 0 && launch->remote[channel] >= 0 &&
           (channel == LAUNCH || !fcntl(launch->parent[channel], F_SETFL, O_NONBLOCK));
}

// Only async-signal-safe work is allowed here: other threads may hold locks.
static _Noreturn void run_child(const Launch *launch, char **words, const sigset_t *mask) {
    setpgid(0, 0);
    bool ready = !sigprocmask(SIG_SETMASK, mask, NULL);
    for (int channel = INPUT; channel < LAUNCH; ++channel)
        ready = ready && dup2(launch->remote[channel], channel) >= 0;
    if (ready && (!launch->folder || !chdir(launch->folder))) execvp(words[0], words);
    int problem = errno;
    while (write(launch->remote[LAUNCH], &problem, sizeof(problem)) < 0 && errno == EINTR) {}
    _exit(127);
}

static int start_child(Launch *launch, char **words, const sigset_t *mask) {
    int problem = 0;
    pthread_mutex_lock(&launching);
    for (int channel = INPUT; channel < CHANNELS && !problem; ++channel)
        if (!open_channel(launch, channel)) problem = errno;
    if (!problem) launch->child = fork();
    if (!launch->child) run_child(launch, words, mask);
    if (!problem && launch->child < 0) problem = errno;
    for (int channel = INPUT; channel < CHANNELS; ++channel) close_end(&launch->remote[channel]);
    pthread_mutex_unlock(&launching);
    return problem;
}

// The launch channel closes on a successful exec and carries errno otherwise.
static int exec_problem(const Launch *launch) {
    int problem = 0;
    while (read(launch->parent[LAUNCH], &problem, sizeof(problem)) < 0 && errno == EINTR) {}
    return problem;
}

static int receive(Launch *launch, int channel) {
    Block *stream = &launch->streams[channel];
    if (stream->length > STREAM_LIMIT) return EFBIG;
    if (!reserve(stream, stream->length + 65536)) return ENOMEM;
    ssize_t count = read(launch->parent[channel], (char *)stream->data + stream->length, 65536);
    if (count > 0) stream->length += (size_t)count;
    else if (!count) close_end(&launch->parent[channel]);
    else if (errno != EAGAIN && errno != EINTR) return errno;
    return 0;
}

static void send_input(Launch *launch, const StringView *input) {
    ssize_t count = write(launch->parent[INPUT], input->data + launch->sent, input->length - launch->sent);
    if (count > 0) launch->sent += (size_t)count;
    bool broken = count < 0 && errno != EAGAIN && errno != EINTR;
    if (broken || launch->sent == input->length) close_end(&launch->parent[INPUT]);
}

// Zero once both streams close, ETIMEDOUT at the deadline, or an errno.
static int exchange(Launch *launch, const StringView *input) {
    if (!input->length) close_end(&launch->parent[INPUT]);
    while (launch->parent[OUTPUT] >= 0 || launch->parent[ERRORS] >= 0) {
        int64_t rest = launch->deadline - clock_ms();
        if (rest <= 0) return ETIMEDOUT;
        struct pollfd ends[LAUNCH];
        for (int channel = INPUT; channel < LAUNCH; ++channel)
            ends[channel] = (struct pollfd){launch->parent[channel], channel ? POLLIN : POLLOUT, 0};
        int ready = poll(ends, LAUNCH, rest < INT_MAX ? (int)rest : INT_MAX);
        if (ready < 0 && errno != EINTR) return errno;
        if (ready <= 0) continue;
        if (ends[INPUT].revents) send_input(launch, input);
        for (int channel = OUTPUT; channel < LAUNCH; ++channel) {
            int problem = ends[channel].revents ? receive(launch, channel) : 0;
            if (problem) return problem;
        }
    }
    return 0;
}
