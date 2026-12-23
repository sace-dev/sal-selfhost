static void strings(void) {
    int64_t text = sal_rt_str_from_utf8_owned((intptr_t)"a\xc3\xa9", 3);
    int64_t clone = sal_rt_str_clone(text);
    assert(clone == text && sal_rt_live_strings() == 1);
    assert(sal_rt_str_len(text) == 3 && sal_rt_str_byte_at(text, 1) == 195 && !sal_rt_str_byte_at(text, 3));
    fault(5);
    assert(!sal_rt_str_slice(text, 2, 3));
    fault(5);
    assert(!sal_rt_str_slice(text, 0, 2));
    fault(5);
    assert(!sal_rt_str_slice(text, -1, 2));
    fault(5);
    int64_t tail = sal_rt_str_slice(text, 1, 3);
    int64_t prefix = sal_rt_str_from_utf8_owned((intptr_t)"a", 1);
    int64_t joined = sal_rt_str_concat(prefix, tail);
    assert(sal_rt_str_eq(text, joined) && sal_rt_str_equals(text, clone));
    assert(sal_rt_str_lt(prefix, text) && sal_rt_str_lt(text, tail));
    assert(!strcmp((const char *)(intptr_t)sal_rt_str_data(joined), "a\xc3\xa9"));
    assert(!sal_rt_io_print_str(joined) && !sal_rt_io_print_i64(42));
    release(text);
    sal_rt_secret_scrub_str(clone);
    assert(!sal_rt_str_byte_at(clone, 1));
    release(clone);
    release(tail);
    release(prefix);
    release(joined);
    assert(!sal_rt_live_strings());
}

static void aliases(void) {
    // Release aliases in non-creation order while the string stays live.
    int64_t handles[100];
    for (int index = 0; index < 100; ++index)
        handles[index] = index ? sal_rt_str_clone(handles[0]) : string("shared text");
    for (int index = 0; index < 100; index += 2) release(handles[index]);
    int64_t empty = sal_rt_own_new_bytes(0, 0);
    int64_t copy = sal_rt_own_clone(empty);
    copy = sal_rt_own_make_unique(copy);
    assert(copy && copy != empty && sal_rt_own_data(copy) && sal_rt_own_data(empty));
    assert(handles[98] == handles[99] && sal_rt_live_strings() == 1);
    for (int index = 1; index < 100; index += 2) {
        assert(sal_rt_str_len(handles[index]) == 11);
        release(handles[index]);
    }
    release(empty);
    release(copy);
}
