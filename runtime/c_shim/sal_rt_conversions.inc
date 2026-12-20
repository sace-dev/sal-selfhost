int64_t sal_rt_dec_from_int(int64_t value) { return make_decimal(value, 0); }

int64_t sal_rt_dec_from_scaled(int64_t mantissa, int64_t scale) {
    if (scale < 0 || scale > 28) return sal_rt_set_trap(3);
    return make_decimal(mantissa, (int)scale);
}

int64_t sal_rt_dec_from_str(const char *text, int64_t length) {
    if (!text || length <= 0) return sal_rt_set_trap(3);
    bool negative = text[0] == '-';
    int64_t index = negative || text[0] == '+';
    Wide value = 0;
    int scale = 0;
    bool point = false, digit = false;
    for (; index < length; ++index) {
        char byte = text[index];
        if (byte == '.' && !point) {
            point = true;
            continue;
        }
        if (byte < '0' || byte > '9') break;
        digit = true;
        value = value * 10 + (byte - '0');
        if (value >= limit || (point && ++scale > 28)) return sal_rt_set_trap(3);
    }
    if (!digit) return sal_rt_set_trap(3);
    if (index < length && (text[index] == 'e' || text[index] == 'E')) {
        if (++index == length) return sal_rt_set_trap(3);
        bool down = text[index] == '-';
        if (down || text[index] == '+') ++index;
        if (index == length) return sal_rt_set_trap(3);
        int exponent = 0;
        for (; index < length; ++index) {
            if (text[index] < '0' || text[index] > '9') return sal_rt_set_trap(3);
            exponent = exponent * 10 + text[index] - '0';
            if (exponent > 56) return sal_rt_set_trap(3);
        }
        scale += down ? exponent : -exponent;
    }
    if (index != length || scale > 28) return sal_rt_set_trap(3);
    while (scale < 0) {
        value *= 10;
        if (value >= limit) return sal_rt_set_trap(3);
        ++scale;
    }
    return make_decimal(negative ? -value : value, scale);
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
    char text[40];
    char *cursor = text + 30;
    snprintf(cursor, 10, "e-%u", (unsigned)value->scale);
    Wide magnitude = value->mantissa < 0 ? -value->mantissa : value->mantissa;
    do {
        *--cursor = (char)('0' + magnitude % 10);
        magnitude /= 10;
    } while (magnitude);
    if (value->mantissa < 0) *--cursor = '-';
    return strtod(cursor, NULL);
}
