static int64_t literal(const char *text) {
    int64_t handle = sal_rt_dec_from_str(text, strlen(text));
    assert(handle);
    return handle;
}

static void truncates(const char *text, int64_t (*convert)(int64_t), int64_t expected) {
    int64_t handle = literal(text);
    assert(convert(handle) == expected && !sal_rt_has_arith_error());
    release(handle);
}

static void rejects(const char *text, int64_t (*convert)(int64_t)) {
    int64_t handle = literal(text);
    assert(!convert(handle));
    fault(3);
    release(handle);
}

static void decimal_integers(void) {
    truncates("12.99", sal_rt_dec_to_int, 12);
    truncates("-12.99", sal_rt_dec_to_int, -12);
    truncates("9223372036854775807.9", sal_rt_dec_to_int, INT64_MAX);
    truncates("-9223372036854775808.9", sal_rt_dec_to_int, INT64_MIN);
    rejects("9223372036854775808", sal_rt_dec_to_int);
    rejects("-9223372036854775809", sal_rt_dec_to_int);
    truncates("18446744073709551615.9", sal_rt_dec_to_u64, -1);
    truncates("-0.9", sal_rt_dec_to_u64, 0);
    rejects("18446744073709551616", sal_rt_dec_to_u64);
    rejects("-1", sal_rt_dec_to_u64);
    assert(!sal_rt_dec_to_int(0));
    fault(1);
    int64_t largest = sal_rt_dec_from_u64(-1), same = literal("18446744073709551615.0");
    int64_t negated = sal_rt_dec_neg(largest);
    assert(!sal_rt_dec_cmp(largest, same) && sal_rt_dec_cmp(negated, same) == -1);
    assert(sal_rt_dec_cmp(same, negated) == 1);
    release(largest);
    release(same);
    release(negated);
}
