// The C11 runtime owns Decimal's coefficient, scale and bounds. Compile this
// translation unit in place of sal_rt_values.c to reuse its private helpers.
#include "../c_shim/sal_rt_values.c"

typedef unsigned __int128 UnsignedWide;

int64_t sal_dev_decimal_signed(Wide value) { return make_decimal(value, 0); }

int64_t sal_dev_decimal_unsigned(UnsignedWide value) {
    if (value >= (UnsignedWide)limit) return sal_rt_set_trap(1);
    return make_decimal((Wide)value, 0);
}

Wide sal_dev_decimal_wide(int64_t handle) {
    Decimal *number = decimal(handle);
    if (!number) return 0;
    Wide integer = number->mantissa;
    for (int scale = number->scale; scale > 0; --scale) integer /= 10;
    return integer;
}

// Payloads are immutable and traced as handles. Copy via bytes so the
// alignment of the runtime's byte buffer is irrelevant.
int64_t sal_dev_pack_wide(UnsignedWide value) {
    return sal_rt_own_new_bytes((intptr_t)&value, sizeof(value));
}

UnsignedWide sal_dev_unpack_wide(int64_t handle) {
    UnsignedWide value = 0;
    if (handle) {
        const void *data = (const void *)(intptr_t)sal_rt_own_data(handle);
        if (data) memcpy(&value, data, sizeof(value));
    }
    return value;
}

// Negative tags denote signed operands. All wrapping operations use unsigned
// bits. Test the only overflowing signed quotient before evaluating / or %.
UnsignedWide sal_dev_wide_binary(int64_t tag, UnsignedWide left, UnsignedWide right) {
    UnsignedWide result;
    Wide checked;
    switch (tag) {
        case -1: if (!__builtin_add_overflow((Wide)left, (Wide)right, &checked)) return checked; break;
        case -2: if (!__builtin_sub_overflow((Wide)left, (Wide)right, &checked)) return checked; break;
        case -3: if (!__builtin_mul_overflow((Wide)left, (Wide)right, &checked)) return checked; break;
        case 1: if (!__builtin_add_overflow(left, right, &result)) return result; break;
        case 2: if (!__builtin_sub_overflow(left, right, &result)) return result; break;
        case 3: if (!__builtin_mul_overflow(left, right, &result)) return result; break;
        case -4: case -5:
            if (!right) return sal_rt_set_trap(2);
            if (left == (UnsignedWide)1 << 127 && right == ~(UnsignedWide)0) break;
            return tag == -4 ? (Wide)left / (Wide)right : (Wide)left % (Wide)right;
        case 4: case 5:
            if (!right) return sal_rt_set_trap(2);
            return tag == 4 ? left / right : left % right;
        case 6: case -6: return left + right;
        case 7: case -7: return left - right;
        case 8: case -8: return left * right;
        case 9: case -9: return left & right;
        case 10: case -10: return left | right;
        case 11: case -11: return left ^ right;
        default:
            if (right >= 128) break;
            switch (tag) {
                case 12: case -12: return left << right;
                case -13: return (Wide)left >> right;
                case 13: return left >> right;
                case 14: case -14: return right ? (left << right) | (left >> (128 - right)) : left;
                case 15: case -15: return right ? (left >> right) | (left << (128 - right)) : left;
            }
    }
    return sal_rt_set_trap(1);
}

UnsignedWide sal_dev_wide_unary(int64_t tag, UnsignedWide value) {
    uint64_t upper = value >> 64, lower = value;
    switch (tag) {
        case 1: case -1: return sal_dev_wide_binary(tag * 2, 0, value);
        case 2: case -2: return ~value;
        case 3: case -3: return __builtin_popcountll(upper) + __builtin_popcountll(lower);
        case 4: case -4:
            if (upper) return __builtin_clzll(upper);
            return lower ? 64 + __builtin_clzll(lower) : 128;
        case 5: case -5:
            if (lower) return __builtin_ctzll(lower);
            return upper ? 64 + __builtin_ctzll(upper) : 128;
        default: return sal_rt_set_trap(3);
    }
}

UnsignedWide sal_dev_wide_cast(int64_t source, int64_t target, UnsignedWide value) {
    if (source < 0 && (Wide)value < 0) {
        if (target > 0 || (target != -128 && (Wide)value < -((Wide)1 << (-target - 1))))
            return sal_rt_set_trap(3);
    } else {
        int64_t bits = target < 0 ? -target - 1 : target;
        if (bits < 128 && value >= (UnsignedWide)1 << bits) return sal_rt_set_trap(3);
    }
    return value;
}

UnsignedWide sal_dev_wide_from_float(int64_t target, double input) {
    double value = trunc(input);
    if (target < 0 && value >= -0x1p127 && value < 0x1p127) return (Wide)value;
    if (target > 0 && value >= 0 && value < 0x1p128) return (UnsignedWide)value;
    return sal_rt_set_trap(3);
}

double sal_dev_wide_to_double(int64_t source, UnsignedWide value) {
    return source < 0 ? (double)(Wide)value : (double)value;
}

float sal_dev_wide_to_float(int64_t source, UnsignedWide value) {
    return source < 0 ? (float)(Wide)value : (float)value;
}
