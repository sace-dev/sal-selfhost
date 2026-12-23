// Threads that reset while others still use what they shared, or look for keys
// that happen to equal their handles.
enum { RESET_ROUNDS = 400, CHURN_THREADS = 4, CHURN_VALUES = 64 };

static void *share_and_reset(void *argument) {
    _Atomic int64_t *mailbox = argument;
    for (int round = 0; round < RESET_ROUNDS; ++round) {
        int64_t list = managed(sal_rt_list_new());
        assert(sal_rt_list_push(list, sal_rt_bytes_from_slice("a shared buffer", 15)));
        sal_rt_share_promote(list);
        while (atomic_load(mailbox)) sched_yield();
        atomic_store(mailbox, list);
        sal_rt_reset_runtime(); // Reads the flags that the only owner now changes.
    }
    return NULL;
}

static void flag_races(void) {
    _Atomic int64_t mailbox = 0;
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, share_and_reset, (void *)&mailbox));
    for (int round = 0; round < RESET_ROUNDS; ++round) {
        int64_t list;
        while (!(list = atomic_exchange(&mailbox, 0))) sched_yield();
        int64_t bytes = sal_rt_list_get(list, 0);
        assert(sal_rt_list_cow(list) == list && sal_rt_bytes_cow(bytes) == bytes);
        sal_rt_secret_scrub_bytes(bytes);
        assert(sal_rt_share_promote(list) == list && is_shared(lookup(bytes)));
        release(list);
    }
    assert(!pthread_join(thread, NULL) && !sal_rt_live_allocations());
}

typedef struct { _Atomic int64_t handles[CHURN_THREADS][CHURN_VALUES]; _Atomic int next, done; } Churn;

static void *churn_handles(void *argument) {
    Churn *churn = argument;
    int self = atomic_fetch_add(&churn->next, 1);
    for (int round = 0; round < RESET_ROUNDS; ++round) {
        for (int index = 0; index < CHURN_VALUES; ++index) {
            int64_t handle = index % 2 ? string("text of a thread") : sal_rt_own_new(index);
            atomic_store_explicit(&churn->handles[self][index], handle, memory_order_relaxed);
            if (index % 4 < 2) release(handle);
        }
        sal_rt_reset_runtime();
    }
    atomic_fetch_add(&churn->done, 1);
    return NULL;
}

// An integer may equal any handle, dead or alive, of any thread.
static void *find_integers(void *argument) {
    Churn *churn = argument;
    int64_t numbers = sal_rt_map_new(), mixed = sal_rt_map_new(), text = string("a text key");
    for (int64_t key = 1; key < 33; ++key) assert(sal_rt_map_set(numbers, -key, key) && sal_rt_map_set(mixed, -key, key));
    assert(sal_rt_map_set(mixed, text, 0) && sal_rt_map_has(mixed, text));
    while (atomic_load(&churn->done) < CHURN_THREADS) {
        for (int index = 0; index < CHURN_THREADS * CHURN_VALUES; ++index) {
            int64_t handle = atomic_load_explicit(&churn->handles[0][0] + index, memory_order_relaxed);
            assert(!handle || !sal_rt_map_has(numbers, handle));
        }
        for (int64_t key = 0; key < 1024; ++key) {
            assert(!sal_rt_map_has(numbers, (key / 16 + 1) << 32 | (key % 16) << 16));
#ifdef SAL_RT_CHECKED_SLOTS
            // This one looks at the slot, as a map of text has to.
            assert(!sal_rt_map_has(mixed, (int64_t)(INT32_MAX - 1) << 32 | (key % 16) << 16 | key / 16));
#endif
        }
    }
    release(text);
    release(numbers);
    release(mixed);
    return NULL;
}

static void *issue_handle(void *argument) {
    *(int64_t *)argument = string("only on this thread");
    sal_rt_reset_runtime();
    return NULL;
}

static void handle_races(void) {
    static Churn churn;
    pthread_t threads[CHURN_THREADS + 1];
    for (int index = 0; index <= CHURN_THREADS; ++index)
        assert(!pthread_create(&threads[index], NULL, index ? churn_handles : find_integers, &churn));
    for (int index = 0; index <= CHURN_THREADS; ++index) assert(!pthread_join(threads[index], NULL));
    int64_t earlier = 0, later = 0;
    run_thread(issue_handle, &earlier);
    run_thread(issue_handle, &later);
    assert(earlier && later);
#ifdef SAL_RT_CHECKED_SLOTS
    // Threads hand on a few pages, and never issue a handle of an earlier one.
    assert((uint32_t)earlier == (uint32_t)later && earlier < later && !atomic_load(&sal_slot_pages[32]));
    assert(!lookup(earlier) && !lookup(later) && !sal_rt_handle_release(earlier, 0));
#endif
}
