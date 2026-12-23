enum { SHARED_VALUES = 8 };
typedef struct {
    int64_t values[SHARED_VALUES]; // List, set, queue, bytes, box, secret, text, decimal.
    _Atomic int64_t mailboxes[SHARE_THREADS];
    _Atomic int next, arrived;
} ShareStage;

static void meet(ShareStage *stage, int phase) {
    atomic_fetch_add_explicit(&stage->arrived, 1, memory_order_acq_rel);
    while (atomic_load_explicit(&stage->arrived, memory_order_acquire) < phase * SHARE_THREADS) sched_yield();
}

static void check_shared(const int64_t *values) {
    assert(nested_word(values[0], 1, 9) == 1009 && sal_rt_list_len(values[0]) == 3);
    assert(sal_rt_set_len(values[1]) == SHARE_KEYS && sal_rt_set_contains(values[1], 31));
    assert(sal_rt_queue_len(values[2]) == 3 && sal_rt_str_len(sal_rt_queue_peek(values[2])) == 11);
    assert(sal_rt_bytes_len(values[3]) == 5000 && sal_rt_bytes_get(values[3], 4999) == 'b');
    assert(boxed_word(values[4]) == 41 && sal_rt_dec_mantissa(values[7]) == 42);
    assert(!memcmp((void *)(intptr_t)sal_rt_bytes_data(values[5]), "top secret bytes", 16));
    assert(sal_rt_str_eq(values[6], values[6]) && sal_rt_str_byte_at(values[6], 0) == 's');
}

// Each writer consumes the owner it retains, and leaves the others their contents.
static int64_t write_copies(const int64_t *values, int round) {
    assert(sal_rt_list_drop(sal_rt_list_retain(values[0])) && sal_rt_bytes_len(values[3]) == 5000);
    int64_t set = sal_rt_set_cow(sal_rt_set_retain(values[1]));
    assert(set != values[1] && sal_rt_set_insert(set, 1000 + round) && sal_rt_set_remove(set, 31));
    release(set);
    int64_t queue = sal_rt_queue_cow(sal_rt_queue_retain(values[2]));
    release(sal_rt_queue_pop(queue));
    assert(sal_rt_queue_push(queue, string("from a writer")) == 3 && sal_rt_queue_drop(queue));
    for (int index = 3; index < 6; index += 2) { // The second one is private.
        int64_t bytes = values[index];
        sal_rt_retain_value(&bytes);
        bytes = sal_rt_bytes_cow(bytes);
        assert(bytes != values[index] && sal_rt_bytes_set(bytes, 0, 'w') && sal_rt_bytes_drop(bytes));
    }
    int64_t box = sal_rt_own_make_unique(sal_rt_own_clone(values[4]));
    *(int64_t *)(intptr_t)sal_rt_own_data(box) = round;
    release(box);
    int64_t list = sal_rt_list_cow(sal_rt_list_clone(values[0]));
    int64_t map = sal_rt_map_cow(sal_rt_map_clone(sal_rt_list_get(list, 1)));
    assert(sal_rt_map_set(map, 77, 0) && sal_rt_list_set(list, 1, map));
    return list;
}

static void *share_worker(void *argument) {
    ShareStage *stage = argument;
    int self = atomic_fetch_add_explicit(&stage->next, 1, memory_order_relaxed);
    for (int round = 0; round < SHARE_ROUNDS; ++round) {
        check_shared(stage->values);
        // A copy moves on to the next thread, which extends or drops it.
        int64_t sent = sal_rt_share_promote(write_copies(stage->values, round));
        _Atomic int64_t *mailbox = &stage->mailboxes[(self + round) % SHARE_THREADS];
        int64_t received = atomic_exchange_explicit(mailbox, sent, memory_order_acq_rel);
        if (!received) continue;
        assert(nested_word(received, 2, 3) == 2003 && sal_rt_map_len(sal_rt_list_get(received, 1)) == SHARE_KEYS + 1);
        received = sal_rt_list_cow(received);
        assert(sal_rt_list_push(received, string("on its new thread")) == 4);
        release(received);
    }
    meet(stage, 1);
    int64_t left = atomic_exchange_explicit(&stage->mailboxes[self], 0, memory_order_acq_rel);
    if (left) release(left);
    for (int index = 0; index < SHARED_VALUES; ++index) release(stage->values[index]);
    meet(stage, 2);
    sal_rt_worker_drain_remote();
    assert(!sal_rt_live_allocations() && !sal_rt_live_strings() && !sal_rt_has_arith_error());
    if (self % 2) sal_rt_reset_runtime(); // The others leave it to the end of the thread.
    return NULL;
}

static void run_share_threads(void *(*entry)(void *), void *argument) {
    pthread_t threads[SHARE_THREADS];
    for (int index = 0; index < SHARE_THREADS; ++index)
        assert(!pthread_create(&threads[index], NULL, entry, argument));
    for (int index = 0; index < SHARE_THREADS; ++index) assert(!pthread_join(threads[index], NULL));
}

static void share_stress(void) {
    static ShareStage stage;
    memset(&stage, 0, sizeof(stage));
    char bytes[5000];
    memset(bytes, 'b', sizeof(bytes));
    int64_t values[] = {nested_value(), sal_rt_set_new(), managed(sal_rt_queue_new()),
                        sal_rt_bytes_from_slice(bytes, sizeof(bytes)), sal_rt_own_new(41),
                        sal_rt_bytes_from_slice("top secret bytes", 16), string("shared text"), sal_rt_dec_from_int(42)};
    for (int index = 0; index < SHARE_KEYS; ++index) assert(sal_rt_set_insert(values[1], index));
    for (int index = 0; index < 3; ++index) assert(sal_rt_queue_push(values[2], sal_rt_str_clone(values[6])));
    sal_rt_secret_scrub_bytes(values[5]);
    const char *secret = (const char *)(intptr_t)sal_rt_bytes_data(values[5]);
    for (int index = 0; index < SHARED_VALUES; ++index) {
        assert(sal_rt_share_promote(values[index]) == values[index]);
        for (int owner = 1; owner < SHARE_THREADS; ++owner) sal_rt_retain_value(&values[index]);
    }
    memcpy(stage.values, values, sizeof(values));
    run_share_threads(share_worker, &stage);
    sal_rt_worker_drain_remote();
    assert(!memcmp(secret, (char[16]){0}, 16));
    assert(!sal_rt_live_allocations() && !sal_rt_live_strings() && !sal_rt_has_arith_error());
}

#include "sal_rt_test_share_ends.inc"
