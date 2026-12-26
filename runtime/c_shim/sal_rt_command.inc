#include "sal_rt_process.inc"
extern uint64_t SAL_PABI(processCommandArgvEffectiveLength)(uint64_t data, uint64_t raw);
extern uint64_t SAL_PABI(processCommandArgvSlotCount)(uint64_t data, uint64_t eff);
extern uint64_t SAL_PABI(processCommandArgvBufferBytes)(uint64_t slots, uint64_t eff);
extern uint64_t SAL_PABI(processCommandArgvPopulate)(uint64_t words, uint64_t data, uint32_t eff);
extern int32_t SAL_PABI(processReapNextPauseMillis)(int32_t pause);
extern int64_t SAL_PABI(processDecodeWaitStatus)(int32_t status);
extern int64_t SAL_PABI(processDecodeWaitDetail)(int32_t status);
extern int64_t SAL_PABI(processClassifyProblem)(int32_t problem, int32_t timed_out);
_Static_assert(sizeof(char *) == 8 && SAL_PROC_EXITED == 0 && SAL_PROC_SIGNALED == 1 && SAL_PROC_TIMED_OUT == 2 && SAL_PROC_FAILED == 4, "process_abi.sal");
static char **split_words(const StringView *text) {
    uint64_t data = (uint64_t)(uintptr_t)text->data;
    uint64_t eff = SAL_PABI(processCommandArgvEffectiveLength)(data, (uint64_t)text->length);
    if (!eff || eff > UINT32_MAX) return NULL;
    uint64_t bytes = SAL_PABI(processCommandArgvBufferBytes)(SAL_PABI(processCommandArgvSlotCount)(data, eff), eff);
    char **words = bytes ? malloc((size_t)bytes) : NULL;
    if (words) SAL_PABI(processCommandArgvPopulate)((uint64_t)(uintptr_t)words, data, (uint32_t)eff);
    return words;
}
static int reap(Launch *launch, int *state) {
    for (int pause = 0;; pause = (int)SAL_PABI(processReapNextPauseMillis)((int32_t)pause)) {
        pid_t found = waitpid(launch->child, state, WNOHANG);
        if (found == launch->child) return 0;
        if (found < 0 && errno != EINTR) return errno;
        if (clock_ms() >= launch->deadline) return ETIMEDOUT;
        poll(NULL, 0, pause);
    }
}
static void kill_group(Launch *launch, int *state) {
    if (kill(-launch->child, SIGKILL)) kill(launch->child, SIGKILL);
    while (waitpid(launch->child, state, 0) < 0 && errno == EINTR) {}
}
static void supervise(Launch *launch, const StringView *input, SalProcess *process) {
    int state = 0;
    setpgid(launch->child, launch->child);
    int problem = exec_problem(launch);
    if (problem) {
        while (waitpid(launch->child, &state, 0) < 0 && errno == EINTR) {}
        process->status = SAL_PROC_MISSING; process->detail = problem;
        return;
    }
    problem = exchange(launch, input);
    if (!problem) problem = reap(launch, &state);
    if (problem) {
        kill_group(launch, &state);
        process->status = SAL_PABI(processClassifyProblem)((int32_t)problem, (int32_t)ETIMEDOUT);
        process->detail = problem;
    } else {
        process->status = SAL_PABI(processDecodeWaitStatus)((int32_t)state);
        process->detail = SAL_PABI(processDecodeWaitDetail)((int32_t)state);
    }
}
static void launch_command(char **words, char *folder, const StringView *input, SalProcess *process) {
    int64_t deadline = SAL_PABI(processDeadlineMillis)(clock_ms(), process->timeout_ms);
    Launch launch = {.child = -1, .deadline = deadline, .folder = folder,
                     .parent = {-1, -1, -1, -1}, .remote = {-1, -1, -1, -1},
                     .streams = {{.width = 1}, {.width = 1}, {.width = 1}}};
    sigset_t broken, saved, waiting;
    sigemptyset(&broken); sigaddset(&broken, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &broken, &saved); sigpending(&waiting);
    bool earlier = sigismember(&waiting, SIGPIPE) == 1;
    process->detail = start_child(&launch, words, &saved);
    if (!process->detail) supervise(&launch, input, process);
    for (int channel = INPUT; channel < CHANNELS; ++channel) close_end(&launch.parent[channel]);
    sigpending(&waiting); int consumed;
    if (!earlier && sigismember(&waiting, SIGPIPE) == 1) sigwait(&broken, &consumed);
    pthread_sigmask(SIG_SETMASK, &saved, NULL);
    for (int channel = OUTPUT; channel < LAUNCH; ++channel) {
        Block *stream = &launch.streams[channel];
        *(channel == OUTPUT ? &process->output : &process->errors) =
            sal_rt_bytes_from_slice(stream->length ? stream->data : "", (int64_t)stream->length);
        free_data(stream);
    }
}
int64_t sal_rt_proc_run(SalProcess *process) {
    StringView arguments, input, folder = {0};
    process->status = SAL_PROC_FAILED; process->detail = EINVAL; process->output = process->errors = 0;
    if (!view_string(&arguments, process->arguments) || !view_string(&input, process->input) ||
        (process->folder && !view_string(&folder, process->folder))) return process->status;
    char **words = process->timeout_ms > 0 ? split_words(&arguments) : NULL;
    char *name = words && folder.length ? strndup((const char *)folder.data, folder.length) : NULL;
    if (words && (name || !folder.length)) launch_command(words, name, &input, process);
    else sal_rt_set_trap(4);
    free(name); free(words);
    return process->status;
}
