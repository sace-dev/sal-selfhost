int64_t sal_rt_dec_from_u64(int64_t bits) { return make_decimal((uint64_t)bits, 0); }

int64_t sal_rt_dec_neg(int64_t handle) {
    Decimal *value = decimal(handle);
    return value ? make_decimal(-value->mantissa, value->scale) : 0;
}

// Discard the fraction toward zero. A result outside the bounds traps as a cast.
static int64_t truncated(int64_t handle, Wide lowest, Wide highest) {
    Decimal *value = decimal(handle);
    if (!value) return 0;
    Wide integer = value->mantissa;
    for (int scale = value->scale; scale > 0; --scale) integer /= 10;
    return integer < lowest || integer > highest ? sal_rt_set_trap(3) : (int64_t)integer;
}

int64_t sal_rt_dec_to_int(int64_t handle) { return truncated(handle, INT64_MIN, INT64_MAX); }
int64_t sal_rt_dec_to_u64(int64_t handle) { return truncated(handle, 0, UINT64_MAX); }
