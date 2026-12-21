// Unit tests for all 7 sal-stdlib-ffi rt_bridge C-ABI runtime functions.
#ifdef SAL_TEST_SCRUB
extern _Thread_local int sal_test_scrubbed;
#endif

static void rt_bridge_strings(void) {
    const char *cases[] = {"", "a", "GET", "/tmp", "1234567", "\xc3\xa9", "hello world!"};
    for (size_t index = 0; index < sizeof(cases) / sizeof(*cases); ++index) {
        size_t len = strlen(cases[index]);
        int64_t h = sal_rt_str_from_utf8((intptr_t)cases[index], (int64_t)len);
        int64_t data = sal_rt_str_data(h);
        assert(data != 0 && sal_rt_str_len(h) == (int64_t)len);
        if (len) assert(!memcmp((const void *)(intptr_t)data, cases[index], len));
        release(h);
        int64_t owned = sal_rt_str_from_utf8_owned((intptr_t)cases[index], (int64_t)len);
        int64_t odata = sal_rt_str_data(owned);
        assert(owned > 0 && odata != 0 && sal_rt_str_len(owned) == (int64_t)len);
        if (len) assert(!memcmp((const void *)(intptr_t)odata, cases[index], len));
        release(owned);
    }
    int64_t a = string("GET"), b = string("/tmp"), empty = sal_rt_str_from_utf8(0, 0);
    int64_t pa = sal_rt_str_data(a), pb = sal_rt_str_data(b), pe = sal_rt_str_data(empty);
    assert(pa && pb && pe && pa != pb && pb != pe && pa != pe);
    assert(!memcmp((const void *)(intptr_t)pa, "GET", 3));
    assert(!memcmp((const void *)(intptr_t)pb, "/tmp", 4));
    assert(sal_rt_str_len(empty) == 0);
    int64_t empty_owned = sal_rt_str_from_utf8_owned(0, 0);
    assert(empty_owned > 0 && sal_rt_str_data(empty_owned) != 0 && !sal_rt_str_len(empty_owned));
    release(empty_owned);
    char large[3000];
    memset(large, 'K', sizeof(large));
    int64_t big = sal_rt_str_from_utf8_owned((intptr_t)large, sizeof(large));
    assert(big > 0 && sal_rt_str_len(big) == sizeof(large));
    assert(!memcmp((const void *)(intptr_t)sal_rt_str_data(big), large, sizeof(large)));
    release(big);
    assert(!sal_rt_str_from_utf8_owned((intptr_t)"\xff", 1));
    fault(4);
    assert(!sal_rt_str_from_utf8_owned((intptr_t)"a", -1));
    fault(5);
    assert(!sal_rt_live_allocations() && !sal_rt_live_strings());
}

static void rt_bridge_bytes_and_secrets(void) {
    int64_t empty = sal_rt_bytes_new();
    int64_t empty_slice = sal_rt_bytes_from_slice(NULL, 0);
    assert(empty > 0 && sal_rt_bytes_data(empty) != 0 && !sal_rt_bytes_len(empty));
    assert(empty_slice > 0 && sal_rt_bytes_data(empty_slice) != 0 && !sal_rt_bytes_len(empty_slice));
    assert(sal_rt_bytes_drop(empty) && sal_rt_bytes_drop(empty_slice));

    const char payload[] = {'s', 'e', 'c', 0, 'r', 'e', 't', '!'};
    int64_t secret = sal_rt_bytes_from_slice(payload, sizeof(payload));
    const uint8_t *raw = (const uint8_t *)(intptr_t)sal_rt_bytes_data(secret);
    assert(raw && sal_rt_bytes_len(secret) == sizeof(payload));
    sal_rt_secret_scrub_bytes(secret);
    assert(!memcmp(raw, payload, sizeof(payload)));
#ifdef SAL_TEST_SCRUB
    sal_test_scrubbed = 0;
#endif
    assert(sal_rt_handle_release(secret, 0) == 1);
    assert(!memcmp(raw, "\0\0\0\0\0\0\0\0", sizeof(payload)));
#ifdef SAL_TEST_SCRUB
    assert(sal_test_scrubbed == 1);
#endif

    int64_t grow = sal_rt_bytes_from_slice("k3y-material", 12);
    const uint8_t *old_raw = (const uint8_t *)(intptr_t)sal_rt_bytes_data(grow);
    sal_rt_secret_scrub_bytes(grow);
    for (int index = 0; index < 40; ++index) assert(sal_rt_bytes_push(grow, 'X') > 0);
    assert(!memcmp(old_raw, "\0\0\0\0\0\0\0\0\0\0\0\0", 12));
    assert(sal_rt_bytes_len(grow) == 52 && sal_rt_bytes_get(grow, 0) == 'k');
    const uint8_t *grown_raw = (const uint8_t *)(intptr_t)sal_rt_bytes_data(grow);
    assert(sal_rt_bytes_drop(grow) && !memcmp(grown_raw, "\0\0\0\0\0\0\0\0\0\0\0\0", 12));

    char large[3000];
    memset(large, 0x5a, sizeof(large));
    int64_t big = sal_rt_bytes_from_slice(large, sizeof(large));
    const uint8_t *big_raw = (const uint8_t *)(intptr_t)sal_rt_bytes_data(big);
    sal_rt_secret_scrub_bytes(big);
    assert(big_raw && big_raw[0] == 0x5a && big_raw[2999] == 0x5a);
    assert(sal_rt_handle_release(big, 0) == 1);
    assert(big_raw[0] == 0 && big_raw[2999] == 0);
    assert(!sal_rt_bytes_from_slice("x", -1));
    fault(5);
}

static void rt_bridge_invalid_handles(void) {
    int64_t str = sal_rt_str_from_utf8_owned((intptr_t)"abc", 3);
    int64_t bytes = sal_rt_bytes_from_slice("xyz", 3);
    int64_t bad[] = {0, -1, -7, (int64_t)UINT64_C(0x8000000000000000)};
    for (size_t index = 0; index < sizeof(bad) / sizeof(*bad); ++index) {
        assert(!sal_rt_str_data(bad[index]) && !sal_rt_str_len(bad[index]));
        assert(!sal_rt_bytes_data(bad[index]) && !sal_rt_bytes_len(bad[index]));
        sal_rt_secret_scrub_bytes(bad[index]);
        assert(!sal_rt_has_arith_error());
    }
    assert(!sal_rt_str_data(bytes) && !sal_rt_str_len(bytes));
    assert(!sal_rt_bytes_data(str) && !sal_rt_bytes_len(str));
    sal_rt_secret_scrub_bytes(str);
    assert(!sal_rt_has_arith_error());
    release(str);
    assert(sal_rt_bytes_drop(bytes));
#ifdef SAL_RT_CHECKED_SLOTS
    assert(!sal_rt_str_data(str) && !sal_rt_str_len(str));
    assert(!sal_rt_bytes_data(bytes) && !sal_rt_bytes_len(bytes));
    assert(!sal_rt_str_data(INT64_MAX) && !sal_rt_bytes_data(INT64_MAX));
    sal_rt_secret_scrub_bytes(bytes);
    sal_rt_secret_scrub_bytes(INT64_MAX);
    assert(!sal_rt_has_arith_error());
#endif
    assert(!sal_rt_live_allocations() && !sal_rt_live_strings());
}

static void rt_bridge_contract(void) {
    rt_bridge_strings();
    rt_bridge_bytes_and_secrets();
    rt_bridge_invalid_handles();
}
