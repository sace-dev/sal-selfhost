extern uint64_t sal_values_dec_parse_str(uint64_t text, uint64_t length, uint64_t out);
extern uint64_t sal_values_dec_format_sci(uint64_t value, uint64_t buffer);

int64_t sal_rt_dec_from_int(int64_t value) { return make_decimal(value, 0); }

int64_t sal_rt_dec_from_scaled(int64_t mantissa, int64_t scale) {
    if (scale < 0 || scale > 28) return sal_rt_set_trap(3);
    return make_decimal(mantissa, (int)scale);
}

int64_t sal_rt_dec_from_str(const char *text, int64_t length) {
    Decimal result = {0, 0};
    if (!sal_values_dec_parse_str((uint64_t)(uintptr_t)text, (uint64_t)length,
                                  (uint64_t)(uintptr_t)&result))
        return sal_rt_set_trap(3);
    return copy_buffer(DECIMAL, &result, sizeof(result));
}

int64_t sal_rt_dec_from_f64(double value) {
    if (!isfinite(value)) return sal_rt_set_trap(3);
    // Select the shortest significant-digit count that round trips.
    char text[48];
    for (int precision = 1; precision <= 17; ++precision) {
        int length = snprintf(text, sizeof(text), "%.*g", precision, value);
        if (length > 0 && (size_t)length < sizeof(text) && strtod(text, NULL) == value)
            return sal_rt_dec_from_str(text, length);
    }
    return sal_rt_set_trap(3);
}

double sal_rt_dec_to_f64(int64_t handle) {
    Decimal *value = decimal(handle);
    if (!value) return 0;
    char text[48];
    uint64_t start = sal_values_dec_format_sci((uint64_t)(uintptr_t)value, (uint64_t)(uintptr_t)text);
    return strtod(text + start, NULL);
}
