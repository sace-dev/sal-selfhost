static void arena_stress(void) {
    char bytes[128];
    memset(bytes, 'a', sizeof(bytes));
    int64_t original = sal_rt_str_from_utf8((intptr_t)bytes, 48);
    int64_t joined = sal_rt_str_concat(original, original);
    assert(sal_rt_str_len(joined) == 96);
    assert(!memcmp((void *)(intptr_t)sal_rt_str_data(joined), bytes, 96));
    int64_t buffer = sal_rt_bytes_from_slice(bytes, 16);
    for (int index = 0; index < 6; ++index) assert(sal_rt_bytes_append(buffer, buffer));
    assert(sal_rt_bytes_get(buffer, 1023) == 'a');
    int64_t last = 0;
    for (int index = 0; index < 65537; ++index) last = sal_rt_str_clone(original);
    assert(sal_rt_str_eq(last, original) && sal_rt_str_eq(last, last));
    release(last);
    int64_t replacement = sal_rt_str_clone(original);
    assert(last != replacement && !sal_rt_handle_release(last, 0));
    assert(!sal_rt_str_eq(last, last));
    fault(1);
    sal_rt_set_trap(6);
    sal_rt_reset_runtime();
    assert(!sal_rt_live_allocations() && !sal_rt_live_strings() && !sal_rt_has_arith_error());
    int64_t fresh = string("next");
    assert(!sal_rt_handle_release(original, 0));
    assert(!sal_rt_handle_release(replacement, 0));
    release(fresh);
}
