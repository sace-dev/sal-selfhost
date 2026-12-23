// A reset ends local values, but values of other threads that they hold only
// lose an owner. LeakSanitizer also checks that all their memory comes home. In
// checked builds the pages still lead to it, but those then keep their owner.
static void expect_no_owners(void) {
#ifdef SAL_RT_CHECKED_SLOTS
    for (uint32_t number = 0; number < PAGE_SIZE; ++number) {
        SlotPage *page = atomic_load(&sal_slot_pages[number]);
        assert(!page || (atomic_load(&page->vacant) && !page->owner));
    }
#endif
}

static _Atomic int64_t dropped_texts;
static void drop_counted(void *address) {
    sal_rt_drop_value(address);
    atomic_fetch_add(&dropped_texts, 1);
}

// Its hook tells when the contents end. Only the last owner runs it.
static int64_t counted_list(void) {
    int64_t list = sal_rt_list_new();
    sal_rt_set_hooks(list, sal_rt_retain_value, drop_counted);
    assert(sal_rt_list_push(list, string("counted text")));
    return list;
}

// A list in a map in a box, next to local text at every level.
static void hold_locally(int64_t value) {
    int64_t list = managed(sal_rt_list_new()), map = managed(sal_rt_map_new()), key = string("a local key");
    assert(sal_rt_list_push(list, string("local text")) && sal_rt_list_push(list, value));
    assert(sal_rt_map_set(map, key, list) && sal_rt_map_set(map, 1, list));
    release(list);
    int64_t box = sal_rt_own_new(map);
    sal_rt_set_hooks(box, sal_rt_retain_value, sal_rt_drop_value);
    sal_rt_own_clone(box);
    sal_rt_list_push(managed(sal_rt_list_new()), key);
}

typedef struct { int64_t lists[4], key; } Borrowed;

// This thread shares nothing itself, so only the values it got tell.
static void *reset_borrower(void *argument) {
    Borrowed *borrowed = argument;
    hold_locally(borrowed->lists[0]);
    int64_t map = sal_rt_map_new();
    assert(sal_rt_map_set(map, borrowed->key, 1));
    release(borrowed->key);
    sal_rt_reset_runtime();
    return NULL;
}

// Here the handles are local, but lead to contents of the other thread. One of
// those also holds local text, which must not end twice.
static void *reset_writer(void *argument) {
    Borrowed *borrowed = argument;
    int64_t clone = sal_rt_list_clone(borrowed->lists[1]);
    release(borrowed->lists[1]);
    assert(sal_rt_list_cow(clone) == clone && sal_rt_list_push(clone, string("more local text")) == 2);
    int64_t written = sal_rt_list_cow(borrowed->lists[2]);
    assert(written == borrowed->lists[2] && sal_rt_list_push(written, string("more local text")) == 2);
    hold_locally(written);
    sal_rt_reset_runtime();
    return NULL;
}

static void *reset_owner(void *argument) {
    int64_t *kept = argument, list = counted_list(), stale = sal_rt_list_new();
    sal_rt_share_promote(list);
    hold_locally(sal_rt_list_retain(list));
    hold_locally(list);
    *kept = sal_rt_share_promote(counted_list());
    hold_locally(sal_rt_list_clone(*kept));
    sal_rt_reset_runtime();
    assert(atomic_load(&dropped_texts) == 1 && !sal_rt_live_allocations());
#ifdef SAL_RT_CHECKED_SLOTS
    // The page stays for the sake of the kept list, but the slot is over.
    assert(!sal_rt_handle_release(stale, 0) && !sal_rt_list_retain(stale) && !sal_rt_bytes_drop(stale));
#endif
    release(sal_rt_list_push(stale = sal_rt_list_new(), 1) == 1 ? stale : 0);
    return NULL;
}

static void expect_drops(int64_t count) { assert(atomic_exchange(&dropped_texts, 0) == count); }

static void shared_resets(void) {
    int64_t kept = 0;
    run_thread(reset_owner, &kept);
    expect_drops(1);
    assert(sal_rt_list_rc(kept) == 1 && sal_rt_str_len(sal_rt_list_get(kept, 0)) == 12);
    release(kept);
    expect_drops(1);
    Borrowed borrowed = {.key = sal_rt_share_promote(string("a shared key"))};
    for (int index = 0; index < 3; ++index) borrowed.lists[index] = sal_rt_share_promote(counted_list());
    borrowed.lists[3] = sal_rt_list_retain(borrowed.lists[0]);
    run_thread(reset_borrower, &borrowed);
    expect_drops(0);
    assert(sal_rt_list_rc(borrowed.lists[3]) == 1 && sal_rt_list_drop(borrowed.lists[3]));
    run_thread(reset_writer, &borrowed);
    expect_drops(5);
    assert(!sal_rt_live_allocations() && !sal_rt_live_strings() && !sal_rt_has_arith_error());
}
