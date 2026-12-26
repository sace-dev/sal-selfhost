extern uint64_t sal_values_dec_combine(uint64_t left, uint64_t right, uint64_t subtract, uint64_t out);
extern uint64_t sal_values_dec_mul(uint64_t left, uint64_t right, uint64_t out);

static int64_t combine(int64_t left, int64_t right, bool subtract) {
    Decimal *first = decimal(left), *second = decimal(right);
    if (!first || !second) return 0;
    Decimal result = {0, 0};
    if (!sal_values_dec_combine((uint64_t)(uintptr_t)first, (uint64_t)(uintptr_t)second,
                                subtract ? 1 : 0, (uint64_t)(uintptr_t)&result))
        return sal_rt_set_trap(1);
    return copy_buffer(DECIMAL, &result, sizeof(result));
}

int64_t sal_rt_dec_add(int64_t left, int64_t right) { return combine(left, right, false); }
int64_t sal_rt_dec_sub(int64_t left, int64_t right) { return combine(left, right, true); }

int64_t sal_rt_dec_mul(int64_t left, int64_t right) {
    Decimal *first = decimal(left), *second = decimal(right);
    if (!first || !second) return 0;
    Decimal result = {0, 0};
    if (!sal_values_dec_mul((uint64_t)(uintptr_t)first, (uint64_t)(uintptr_t)second,
                            (uint64_t)(uintptr_t)&result))
        return sal_rt_set_trap(1);
    return copy_buffer(DECIMAL, &result, sizeof(result));
}
