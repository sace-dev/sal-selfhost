#include "sal_rt_test_cow.inc"

static int64_t boxed(const void *bytes, int64_t size) {
    return sal_rt_own_new_bytes((intptr_t)bytes, size);
}

static void set_words(void) {
    int64_t set = sal_rt_set_new();
    assert(sal_rt_set_insert(set, 4) == 1 && !sal_rt_set_insert(set, 4));
    for (int64_t item = 40; item > 4; --item) assert(sal_rt_set_insert(set, item));
    int64_t copy = sal_rt_set_clone(set);
    assert(sal_rt_set_rc(set) == 2 && sal_rt_set_ref_count(copy) == 2);
    // A present insert or an absent remove leaves the buffer shared.
    assert(!sal_rt_set_insert(copy, 9) && !sal_rt_set_remove(copy, 77) && sal_rt_set_rc(set) == 2);
    assert(sal_rt_set_remove(copy, 4) && sal_rt_set_contains(set, 4) && !sal_rt_set_contains(copy, 4));
    assert(sal_rt_set_len(set) == 37 && sal_rt_set_len(copy) == 36);
    assert(sal_rt_set_get_at(set, 0) == 4 && sal_rt_set_get_at(copy, 0) == 40);
    assert(!sal_rt_set_get_at(copy, 36));
    fault(5);
    assert(!sal_rt_set_get_at(copy, -1));
    fault(5);
    int64_t alias = sal_rt_set_retain(set);
    assert(alias == set && sal_rt_handle_release(alias, 0));
    assert(sal_rt_set_drop(copy) && sal_rt_set_drop(set));
}

// Wide and composite keys are byte boxes. The container keeps its own copy.
static void boxed_keys(void) {
    __int128 wide[3] = {1, ((__int128)1 << 64) | 1, -1};
    int64_t set = sal_rt_set_new(), map = sal_rt_map_new();
    for (int round = 0; round < 2; ++round) {
        for (int index = 0; index < 3; ++index) {
            int64_t key = boxed(&wide[index], sizeof(*wide));
            assert(sal_rt_set_insert(set, key) == !round);
            assert(sal_rt_map_set(map, key, index + 10 * round));
            release(key);
        }
    }
    assert(sal_rt_set_len(set) == 3 && sal_rt_map_len(map) == 3);
    int64_t probe = boxed(&wide[1], sizeof(*wide));
    assert(sal_rt_map_get(map, probe) == 11 && sal_rt_set_contains(set, probe));
    int64_t stored = sal_rt_set_get_at(set, 2);
    assert(!memcmp((void *)(intptr_t)sal_rt_own_data(stored), &wide[2], sizeof(*wide)));
    assert(sal_rt_set_remove(set, probe) && !sal_rt_set_contains(set, probe));
    release(probe);
    assert(sal_rt_set_drop(set) && sal_rt_map_drop(map));
}

static void queue_words(void) {
    int64_t queue = sal_rt_queue_new();
    assert(!sal_rt_queue_len(queue) && !sal_rt_queue_peek(queue));
    fault(1);
    int64_t next = 0;
    // Interleave so that the popped prefix compacts at many sizes.
    for (int64_t value = 0; value < 3000; ++value) {
        assert(sal_rt_queue_push(queue, value - 5) == value - next + 1);
        if (value % 3 == 0) continue;
        assert(sal_rt_queue_peek(queue) == next - 5 && sal_rt_queue_pop(queue) == next - 5);
        ++next;
    }
    int64_t copy = sal_rt_queue_clone(queue);
    assert(sal_rt_queue_rc(copy) == 2 && sal_rt_queue_ref_count(queue) == 2);
    for (; next < 3000; ++next) assert(sal_rt_queue_pop(queue) == next - 5);
    assert(!sal_rt_queue_len(queue) && sal_rt_queue_len(copy) == 1000);
    assert(!sal_rt_queue_pop(queue));
    fault(1);
    assert(sal_rt_queue_push(queue, 8) == 1 && sal_rt_queue_pop(queue) == 8);
    assert(sal_rt_queue_drop(queue) && sal_rt_queue_drop(copy));
}

static void queue_owners(void) {
    int64_t queue = sal_rt_queue_new();
    sal_rt_set_hooks(queue, sal_rt_retain_value, sal_rt_drop_value);
    for (int index = 0; index < 5; ++index) sal_rt_queue_push(queue, string("a queued string"));
    int64_t first = sal_rt_queue_pop(queue);
    int64_t copy = sal_rt_queue_clone(queue);
    int64_t alias = sal_rt_queue_retain(queue);
    int64_t second = sal_rt_queue_pop(alias);
    assert(sal_rt_queue_len(queue) == 3 && sal_rt_queue_len(copy) == 4);
    assert(sal_rt_queue_peek(copy) == second && sal_rt_str_eq(first, second));
    release(first);
    release(second);
    release(alias);
    assert(sal_rt_queue_drop(queue) && sal_rt_str_len(sal_rt_queue_peek(copy)) == 15);
    assert(sal_rt_queue_drop(copy) && !sal_rt_live_strings());
}

static void ordered(void) {
    set_words();
    boxed_keys();
    queue_words();
    queue_owners();
    copy_on_write();
    assert(!sal_rt_queue_len(0));
    fault(1);
}
