static void short_encodings(void) {
    const uint8_t bytes[] = {'a', 0, 'c', 'd', 'e', 'f', 'g', 'h'};
    uint64_t payload = 0;
    for (int64_t length = 0; length <= 7; ++length) {
        int64_t handle = sal_rt_str_from_utf8((intptr_t)bytes, length);
        assert((uint64_t)handle == (UINT64_C(0xc000000000000000) | (uint64_t)length << 56 | payload));
        assert(sal_rt_str_len(handle) == length && sal_rt_str_clone(handle) == handle);
        sal_rt_retain_value(&handle);
        sal_rt_drop_value(&handle);
        assert(!sal_rt_handle_release(handle, 0) && !sal_rt_live_allocations());
        const uint8_t *data = (const uint8_t *)(intptr_t)sal_rt_str_data(handle);
        assert(!memcmp(data, bytes, length) && data[length] == 0);
        for (int64_t index = 0; index < length; ++index)
            assert(sal_rt_str_byte_at(handle, index) == bytes[index]);
        assert(!sal_rt_str_byte_at(handle, -1));
        fault(5);
        int64_t buffer = sal_rt_bytes_from_str(handle);
        assert(sal_rt_bytes_to_str(buffer) == handle);
        release(buffer);
        int64_t secret = sal_rt_str_from_utf8_owned((intptr_t)bytes, length);
        assert(secret > 0 && sal_rt_str_eq(secret, handle) && sal_rt_str_eq(handle, secret));
        assert(sal_rt_str_concat(string(""), secret) == handle);
        assert(sal_rt_str_concat(secret, string("")) == handle);
        sal_rt_secret_scrub_str(secret);
        for (int64_t index = 0; index < length; ++index)
            assert(!sal_rt_str_byte_at(secret, index));
        release(secret);
        payload |= (uint64_t)bytes[length] << (8 * length);
    }
    assert(!sal_rt_str_byte_at(0, 0));
    fault(1);
    assert(!sal_rt_str_eq(0, 0));
    fault(1);
    assert(!sal_rt_str_eq(string("a"), sal_rt_str_from_utf8((intptr_t)"a\0", 2)));
    int64_t emoji = string("\xf0\x9f\x98\x80");
    int64_t joined = sal_rt_str_concat(string("abc"), emoji);
    assert(joined == string("abc\xf0\x9f\x98\x80"));
    assert(sal_rt_str_slice(joined, 3, 7) == emoji);
    assert(!sal_rt_str_slice(joined, 4, 7));
    fault(5);
    assert(sal_rt_str_slice(joined, 7, 7) == string(""));
    assert(!sal_rt_live_strings() && !sal_rt_live_allocations());
    int64_t large = sal_rt_str_concat(joined, string("!"));
    assert(large > 0 && sal_rt_str_len(large) == 8);
    assert(sal_rt_str_slice(large, 0, 7) == joined && sal_rt_str_lt(joined, large));
    release(large);
}

static void short_borrows(void) {
    const char *pointers[32];
    for (int index = 0; index < 32; ++index) {
        char bytes[] = {(char)('A' + index), 0};
        pointers[index] = (const char *)(intptr_t)sal_rt_str_data(string(bytes));
    }
    for (int index = 0; index < 32; ++index) {
        assert(sal_rt_str_eq(string("abc"), string("abc")));
        assert(pointers[index][0] == 'A' + index && !pointers[index][1]);
    }
    assert(!sal_rt_live_allocations());
}

static void mixed_keys(void) {
    int64_t literal = (int64_t)(uintptr_t)&descriptors[1] | INT64_MIN;
    int64_t heap = sal_rt_str_from_utf8_owned((intptr_t)"abc", 3);
    int64_t small = string("abc");
    assert(sal_rt_str_eq(literal, small) && sal_rt_str_eq(small, literal));
    assert(sal_rt_str_concat(literal, small) == string("abcabc"));
    assert(sal_rt_str_byte_at(literal, 2) == 'c');
    assert(!sal_rt_str_byte_at(literal, 3));
    fault(5);
    int64_t keys[] = {small, literal, heap};
    for (int index = 0; index < 3; ++index) {
        int64_t map = sal_rt_map_new();
        assert(sal_rt_map_set(map, keys[index], 42));
        assert(sal_rt_map_get(map, small) == 42 && sal_rt_map_get(map, heap) == 42);
        for (int key = -20; key < 0; ++key) assert(sal_rt_map_set(map, key, key));
        assert(sal_rt_map_set(map, literal, 7));
        assert(sal_rt_map_len(map) == 21 && sal_rt_map_get(map, heap) == 7);
        assert(sal_rt_map_get(map, small) == 7 && sal_rt_map_get(map, -1) == -1);
        int64_t snapshot = sal_rt_map_clone(map);
        assert(sal_rt_map_remove(map, small) && !sal_rt_map_has(map, literal));
        assert(sal_rt_map_get(snapshot, small) == 7);
        release(snapshot);
        release(map);
    }
    release(heap);
    assert(!sal_rt_live_allocations());
}
