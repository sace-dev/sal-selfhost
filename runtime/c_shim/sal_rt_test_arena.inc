static void utf8_boundaries(void) {
    char bytes[40];
    for (int offset = 0; offset < 8; ++offset) {
        for (int prefix = 0; prefix < 17; ++prefix) {
            char *start = bytes + offset;
            memset(start, 'x', prefix);
            memcpy(start + prefix, "\xf0\x9f\x98\x80", 4);
            int64_t text = sal_rt_str_from_utf8((intptr_t)start, prefix + 4);
            assert(sal_rt_str_len(text) == prefix + 4);
            release(text);
            assert(!sal_rt_str_from_utf8((intptr_t)start, prefix + 3));
            fault(4);
            start[prefix + 2] = 'x';
            assert(!sal_rt_str_from_utf8((intptr_t)start, prefix + 4));
            fault(4);
        }
    }
}

static void pooled_buffers(void) {
    char bytes[4097];
    memset(bytes, 'z', sizeof(bytes));
    for (int boundary = 16; boundary <= 4096; boundary *= 2) {
        for (int length = boundary - 1; length <= boundary + 1; ++length) {
            int64_t original = sal_rt_own_new_bytes((intptr_t)bytes, length);
            int64_t clone = sal_rt_own_clone(original);
            clone = sal_rt_own_make_unique(clone);
            assert(clone && clone != original);
            sal_rt_own_scrub(original);
            release(original);
            const char *data = (const char *)(intptr_t)sal_rt_own_data(clone);
            assert(!memcmp(data, bytes, length));
            release(clone);
            int64_t buffer = sal_rt_bytes_from_slice(bytes, length);
            assert(sal_rt_bytes_append(buffer, buffer) == 2 * length);
            assert(sal_rt_bytes_get(buffer, 2 * length - 1) == 'z');
#ifdef SAL_RT_CHECKED_SLOTS
            assert(!sal_rt_handle_release(clone, 0));
#endif
            release(buffer);
        }
    }
    assert(!sal_rt_live_allocations());
    int64_t list = sal_rt_list_new_words(3);
    for (int index = 0; index < 10000; ++index) {
        int64_t words[] = {index, index + 1, index + 2};
        assert(sal_rt_list_push_words(list, words, NULL) == index + 1);
    }
    for (int index = 0; index < 10000; ++index) {
        int64_t words[3];
        assert(sal_rt_list_get_words(list, index, words));
        assert(words[0] == index && words[1] == index + 1 && words[2] == index + 2);
    }
    release(list);
    assert(!sal_rt_live_allocations());
}

static void arena_stress(void) {
    utf8_boundaries();
    pooled_buffers();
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
    for (int index = 0; index < 65537; ++index) assert(sal_rt_str_clone(original) == original);
    assert(sal_rt_live_strings() == 2);
    for (int index = 0; index < 65537; ++index) release(original);
    for (int index = 0; index < 65537; ++index) last = sal_rt_str_from_utf8((intptr_t)bytes, 48);
    assert(sal_rt_str_eq(last, original) && sal_rt_str_eq(last, last));
    release(last);
    int64_t replacement = sal_rt_str_clone(original);
    assert(replacement == original);
#ifdef SAL_RT_CHECKED_SLOTS
    assert(last != replacement && !sal_rt_handle_release(last, 0));
    assert(!sal_rt_str_eq(last, last));
    fault(1);
#endif
    sal_rt_set_trap(6);
    sal_rt_reset_runtime();
    assert(!sal_rt_live_allocations() && !sal_rt_live_strings() && !sal_rt_has_arith_error());
    int64_t fresh = string("next");
#ifdef SAL_RT_CHECKED_SLOTS
    assert(!sal_rt_handle_release(original, 0));
    assert(!sal_rt_handle_release(replacement, 0));
#endif
    release(fresh);
}
