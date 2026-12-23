// Threads that end, reset or hand over local values while others hold them.
typedef enum { SHARE_AND_END, SHARE_AND_RESET, MOVE_AND_END, MOVE_AND_RESET } Departure;
typedef struct { Departure departure; int64_t list, large, key; } Leaver;

static void *leave_values(void *argument) {
    Leaver *leaver = argument;
    static const char bytes[600000];
    bool moves = leaver->departure >= MOVE_AND_END;
    if (moves) sal_rt_worker_register();
    leaver->list = nested_value();
    leaver->large = sal_rt_bytes_from_slice(bytes, sizeof(bytes));
    leaver->key = string("shared key 11");
    if (!moves) {
        sal_rt_share_promote(leaver->list);
        sal_rt_share_promote(leaver->large);
        sal_rt_share_promote(leaver->key);
        // Local values end with a reset, even next to shared ones.
        int64_t garbage = managed(sal_rt_list_new());
        assert(sal_rt_list_push(garbage, string("only used here")));
        if (leaver->departure == SHARE_AND_END) release(garbage);
    }
    if (leaver->departure == SHARE_AND_RESET || leaver->departure == MOVE_AND_RESET) {
        sal_rt_reset_runtime();
        assert(!sal_rt_live_allocations());
        release(string("a new start"));
    }
    return NULL;
}

static void *drop_values(void *argument) {
    Leaver *leaver = argument;
    release(leaver->list);
    release(leaver->large);
    release(leaver->key);
    assert(!sal_rt_live_allocations());
    return NULL;
}

static void run_thread(void *(*entry)(void *), void *argument) {
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, entry, argument) && !pthread_join(thread, NULL));
}

static void departed_owners(void) {
    for (int round = 0; round < 24; ++round) {
        Leaver leaver = {.departure = (Departure)(round % 4)};
        run_thread(leave_values, &leaver);
        assert(nested_word(leaver.list, 0, 11) == 11 && !sal_rt_bytes_get(leaver.large, 599999));
        // Keys of another thread still compare by contents.
        int64_t map = sal_rt_list_get(leaver.list, 2);
        assert(boxed_word(sal_rt_map_get(map, leaver.key)) == 2011);
        leaver.list = sal_rt_list_cow(leaver.list);
        leaver.large = sal_rt_bytes_cow(leaver.large);
        assert(sal_rt_list_push(leaver.list, 0) == 4 && sal_rt_bytes_push(leaver.large, 1) == 600001);
        if (round % 8 < 4) {
            sal_rt_share_promote(leaver.list);
            sal_rt_share_promote(leaver.large);
            sal_rt_share_promote(leaver.key);
            run_thread(drop_values, &leaver);
        } else {
            drop_values(&leaver);
        }
        assert(!sal_rt_live_allocations() && !sal_rt_has_arith_error());
    }
}

static void *drop_texts(void *argument) {
    int64_t *texts = argument;
    for (int index = 0; index < 1000; ++index) release(texts[index]);
    assert(!sal_rt_live_allocations());
    return NULL;
}

// Memory that comes back is used before any new slab.
static void returned_cells(void) {
    int64_t texts[1000];
    Block *blocks[1000];
    for (int index = 0; index < 1000; ++index) {
        texts[index] = sal_rt_share_promote(string("returned text"));
        blocks[index] = lookup(texts[index]);
    }
    run_thread(drop_texts, texts);
    assert(!sal_rt_live_allocations() && !sal_rt_live_strings());
    sal_rt_worker_drain_remote();
    for (int index = 0; index < 1000; ++index) {
        texts[index] = string("returned text");
        assert(lookup(texts[index]) == blocks[index] && !flags_of(texts[index]));
    }
    for (int index = 0; index < 1000; ++index) release(texts[index]);
}

#include "sal_rt_test_resets.inc"
#include "sal_rt_test_races.inc"

static void shared_values(void) {
    sal_rt_reset_runtime();
    promoted_values();
    shared_limits();
    shared_secrets();
    returned_cells();
    share_stress();
    departed_owners();
    shared_resets();
    flag_races();
    handle_races();
    // Nothing is left behind, so this thread may freeze again.
    sal_rt_reset_runtime();
    expect_no_owners();
    assert(sal_rt_freeze_immortal());
    sal_rt_reset_runtime();
}
