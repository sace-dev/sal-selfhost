#ifndef SAL_RT_CHECKED_SLOTS
#include "sal_rt_asan.h"

static void worker_snapshots(void) {
    int64_t list = sal_rt_list_new();
    assert(lookup(list)->flags & SAL_FLAG_BUMP);
    sal_rt_set_hooks(list, sal_rt_retain_value, sal_rt_drop_value);
    int64_t secret = sal_rt_str_from_utf8_owned((intptr_t)"secret", 6);
    assert(secret > 0 && lookup(secret)->flags == SAL_FLAG_PRIVATE);
    assert(sal_rt_list_push(list, secret));
    int64_t copy = sal_rt_list_clone(list);
    assert(sal_rt_list_rc(copy) == 2);
    assert(sal_rt_list_set(copy, 0, string("new")));
    assert(lookup(copy) != lookup(list) && (lookup(copy)->flags & SAL_FLAG_BUMP));
    assert(sal_rt_str_eq(sal_rt_list_get(list, 0), string("secret")));
    assert(sal_rt_list_get(copy, 0) == string("new"));
    assert(sal_rt_live_strings() == 1);
    release(list);
    assert(!sal_rt_live_strings());
    release(copy);
    int64_t map = sal_rt_map_new();
    int64_t key = string("worker key");
    assert(lookup(key)->flags & SAL_FLAG_BUMP);
    assert(sal_rt_map_set(map, key, 7));
    release(key);
    int64_t equal = string("worker key");
    assert(sal_rt_map_get(map, equal) == 7);
    release(equal);
    release(map);
    assert(!sal_rt_live_allocations());
}

static void *worker_reuse(void *argument) {
    sal_rt_attach_immortal(argument);
    sal_rt_worker_arena_begin();
    assert(!sal_rt_detach_arenas());
    worker_snapshots();
    sal_rt_worker_arena_reset();
    int64_t first = string("first allocation");
    Block *address = lookup(first);
    assert(address->flags & SAL_FLAG_BUMP);
    release(first);
    // Exercise growth with live keys, then reuse freed cells in the same task.
    int64_t keys[8192];
    for (size_t index = 0; index < 8192; ++index) {
        keys[index] = string("first allocation");
        assert(key_block(keys[index]) == lookup(keys[index]));
    }
    for (size_t index = 0; index < 8192; ++index) {
        release(keys[index]);
        assert(!key_block(keys[index]));
    }
    int64_t last = 0;
    for (int index = 0; index < 16000; ++index) {
        last = string("first allocation");
        assert(lookup(last)->flags & SAL_FLAG_BUMP);
        release(last);
    }
    assert(last != first && !sal_rt_live_allocations());
    sal_rt_worker_arena_reset();
#ifdef SAL_ADDRESS_SANITIZER
    assert(__asan_address_is_poisoned(address));
    assert(__asan_address_is_poisoned((const void *)(intptr_t)last));
#endif
    assert(!key_block(last));
    int64_t reused = string("first allocation");
    assert(reused == first && sal_rt_str_byte_at(reused, 0) == 'f');
#ifdef SAL_ADDRESS_SANITIZER
    assert(!__asan_address_is_poisoned(address));
    assert(__asan_address_is_poisoned((const void *)(intptr_t)last));
#endif
    // A value that reaches into the arena can't leave this thread, not even in part.
    int64_t boxes[40] = {reused};
    for (int depth = 1; depth < 40; ++depth) {
        boxes[depth] = sal_rt_own_new(boxes[depth - 1]);
        sal_rt_set_hooks(boxes[depth], sal_rt_retain_value, sal_rt_drop_value);
    }
    assert(!sal_rt_share_promote(boxes[39]) && !is_shared(address));
    fault(1);
    for (int depth = 1; depth < 40; ++depth)
        assert(!lookup(boxes[depth])->flags && !handle_cell(boxes[depth])->roaming);
    release(boxes[39]);
    worker_snapshots();
    assert(!sal_rt_has_arith_error());
    sal_rt_reset_runtime();
    return NULL;
}

static void worker_arenas(void) {
    int64_t ordinary = string("owner string");
    assert(!(lookup(ordinary)->flags & SAL_FLAG_BUMP));
    const SalSnapshot *snapshot = sal_rt_freeze_immortal();
    pthread_t thread;
    assert(snapshot && !pthread_create(&thread, NULL, worker_reuse, (void *)snapshot));
    assert(!pthread_join(thread, NULL));
    sal_rt_thaw_immortal();
    assert(sal_rt_str_len(ordinary) == 12);
    release(ordinary);
}
#else
static void worker_arenas(void) {
    sal_rt_worker_arena_begin();
    int64_t text = string("checked slot");
    assert(!(lookup(text)->flags & SAL_FLAG_BUMP));
    sal_rt_worker_arena_reset();
    assert(sal_rt_str_len(text) == 12);
    release(text);
}
#endif
