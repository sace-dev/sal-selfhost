int64_t sal_rt_dec_from_int(int64_t value) { return make_decimal(value, 0); }

int64_t sal_rt_dec_from_scaled(int64_t mantissa, int64_t scale) {
    if (scale < 0 || scale > 28) return sal_rt_set_trap(3);
    return make_decimal(mantissa, (int)scale);
}

int64_t sal_rt_dec_from_str(const char *text, int64_t length) {
    if (!text || length <= 0) return sal_rt_set_trap(3);
    bool negative = text[0] == '-';
    int64_t start = negative || text[0] == '+';
    int64_t dot = -1, digits_end = start;
    for (; digits_end < length; ++digits_end) {
        char byte = text[digits_end];
        if (byte == '.' && dot < 0) {
            dot = digits_end;
            continue;
        }
        if (byte < '0' || byte > '9') break;
    }
    if (digits_end - start <= (dot >= 0)) return sal_rt_set_trap(3);
    int64_t frac_end = digits_end;
    if (dot >= 0) {
        while (frac_end > dot + 1 && text[frac_end - 1] == '0') --frac_end;
    }
    Wide value = 0;
    int64_t scale = 0;
    for (int64_t cursor = start; cursor < frac_end; ++cursor) {
        if (cursor == dot) continue;
        value = value * 10 + (text[cursor] - '0');
        if (value >= limit || (dot >= 0 && cursor > dot && ++scale > INT32_MAX))
            return sal_rt_set_trap(3);
    }
    int64_t index = digits_end;
    if (index < length && (text[index] == 'e' || text[index] == 'E')) {
        if (++index == length) return sal_rt_set_trap(3);
        bool down = text[index] == '-';
        if (down || text[index] == '+') ++index;
        if (index == length) return sal_rt_set_trap(3);
        int64_t exponent = 0;
        for (; index < length; ++index) {
            if (text[index] < '0' || text[index] > '9') return sal_rt_set_trap(3);
            exponent = exponent * 10 + text[index] - '0';
            if (exponent > INT32_MAX) return sal_rt_set_trap(3);
        }
        scale += down ? exponent : -exponent;
    }
    if (index != length) return sal_rt_set_trap(3);
    if (value == 0) return make_decimal(0, 0);
    while (scale > 0 && value % 10 == 0) {
        value /= 10;
        --scale;
    }
    if (scale > 28 || scale < -38) return sal_rt_set_trap(3);
    while (scale < 0) {
        value *= 10;
        if (value >= limit) return sal_rt_set_trap(3);
        ++scale;
    }
    return make_decimal(negative ? -value : value, (int)scale);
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
    char *cursor = text + 38;
    snprintf(cursor, 10, "e-%u", (unsigned)value->scale);
    Wide magnitude = value->mantissa < 0 ? -value->mantissa : value->mantissa;
    do {
        *--cursor = (char)('0' + magnitude % 10);
        magnitude /= 10;
    } while (magnitude);
    if (value->mantissa < 0) *--cursor = '-';
    return strtod(cursor, NULL);
}
