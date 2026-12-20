static void buffers(void) {
    int64_t text = string("\xf0\x9f\x93\x80");
    int64_t bytes = sal_rt_bytes_from_str(text);
    int64_t result = sal_rt_bytes_to_str(bytes);
    assert(sal_rt_str_eq(text, result));
    assert(sal_rt_bytes_len(bytes) == 4);
    assert(!sal_rt_bytes_get(bytes, 4));
    fault(5);
    assert(!sal_rt_bytes_set(bytes, -1, 2));
    fault(5);
    int64_t part = sal_rt_bytes_slice(bytes, 0, 3);
    assert(!sal_rt_bytes_to_str(part));
    fault(4);
    int64_t invalid = sal_rt_bytes_from_slice("\xed\xa0\x80", 3);
    assert(!sal_rt_bytes_to_str(invalid));
    fault(4);
    int64_t buffer = sal_rt_bytes_new();
    assert(sal_rt_bytes_push(buffer, 1) == 1);
    assert(sal_rt_bytes_set(buffer, 0, 2));
    assert(sal_rt_bytes_append(buffer, buffer) == 2);
    assert(sal_rt_bytes_get(buffer, 1) == 2);
    assert(sal_rt_bytes_append(buffer, bytes) == 6);
    sal_rt_secret_scrub_bytes(buffer);
    assert(!memcmp((void *)(intptr_t)sal_rt_bytes_data(buffer), "\0\0\0\0\0", 6));
    release(text);
    release(result);
    assert(sal_rt_bytes_drop(buffer) && sal_rt_bytes_drop(invalid));
    assert(sal_rt_bytes_drop(part) && sal_rt_bytes_drop(bytes));

    char data[] = "secret";
    int64_t box = sal_rt_own_new_bytes((intptr_t)data, sizeof(data));
    int64_t clone = sal_rt_own_clone(box);
    assert(sal_rt_own_data(box) == sal_rt_own_data(clone));
    assert(sal_rt_own_make_unique(box) == box);
    assert(sal_rt_own_data(box) != sal_rt_own_data(clone));
    sal_rt_own_scrub(box);
    assert(!*(char *)(intptr_t)sal_rt_own_data(box));
    assert(!strcmp((char *)(intptr_t)sal_rt_own_data(clone), data));
    sal_rt_zeroize_mem((intptr_t)data, sizeof(data));
    assert(!data[0] && !data[5]);
    assert(sal_rt_own_drop(box) && sal_rt_own_drop(clone));
}

static void decimals(void) {
    int64_t one = sal_rt_dec_from_int(1);
    int64_t half = sal_rt_dec_from_scaled(50, 2);
    int64_t parsed = sal_rt_dec_from_str("-0.5", 4);
    int64_t sum = sal_rt_dec_add(one, parsed);
    int64_t difference = sal_rt_dec_sub(one, half);
    int64_t product = sal_rt_dec_mul(half, half);
    assert(sal_rt_dec_equals(sum, half) && sal_rt_dec_eq(sum, difference));
    assert(sal_rt_dec_mantissa(product) == 2500 && sal_rt_dec_scale(product) == 4);
    assert(sal_rt_dec_less_than(parsed, product) && sal_rt_dec_lt(product, sum));
    int64_t seed = sal_rt_hash_init();
    assert(sal_rt_hash_mix(seed, 1) != sal_rt_hash_mix(seed, 2));
    assert(sal_rt_dec_hash(seed, half) == sal_rt_dec_hash(seed, sum));
    int64_t floating = sal_rt_dec_from_f64(0.1);
    assert(sal_rt_dec_to_f64(floating) == 0.1 && sal_rt_dec_scale(floating) == 1);
    assert(!sal_rt_dec_from_f64(NAN));
    fault(3);
    assert(!sal_rt_dec_from_scaled(1, 29));
    fault(3);
    int64_t large = sal_rt_dec_from_str("9999999999999999999999999999", 28);
    int64_t small = sal_rt_dec_from_scaled(1, 28);
    assert(large && small && sal_rt_dec_less_than(small, large));
    assert(!sal_rt_dec_mul(large, large));
    fault(1);
    assert(!sal_rt_dec_add(large, one));
    fault(1);
    assert(!sal_rt_dec_sub(large, small));
    fault(1);
    assert(!sal_rt_dec_mantissa(large));
    fault(1);
    int64_t handles[] = {one, half, parsed, sum, difference, product, floating, large, small};
    for (size_t index = 0; index < sizeof(handles) / sizeof(*handles); ++index)
        assert(sal_rt_dec_drop(handles[index]));
}
