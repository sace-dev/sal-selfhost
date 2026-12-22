#include "sal_rt_internal.h"
#include <math.h>
#include <stdio.h>

typedef __int128 Wide;
typedef struct {
    Wide mantissa;
    uint8_t scale;
} Decimal;

static const Wide limit = (Wide)100000000000000000LL * 100000000000000000LL;

static Decimal *decimal(int64_t handle) {
    Block *block = require_block(handle, DECIMAL);
    return block ? block->data : NULL;
}

static int64_t make_decimal(Wide mantissa, int scale) {
    if (mantissa <= -limit || mantissa >= limit || scale > 28)
        return sal_rt_set_trap(1);
    Decimal result = {mantissa, (uint8_t)scale};
    return copy_buffer(DECIMAL, &result, sizeof(result));
}

#include "sal_rt_conversions.inc"
#include "sal_rt_wide.inc"
#include "sal_rt_integers.inc"

// Compare without multiplying a 34-digit coefficient by up to 10^28.
static int compare(Decimal coarse, Decimal fine) {
    if (coarse.scale > fine.scale) return -compare(fine, coarse);
    Wide divisor = 1;
    while (coarse.scale++ < fine.scale) divisor *= 10;
    Wide difference = coarse.mantissa - fine.mantissa / divisor;
    if (!difference) difference = -(fine.mantissa % divisor);
    return (difference > 0) - (difference < 0);
}

int64_t sal_rt_dec_equals(int64_t left, int64_t right) {
    Decimal *first = decimal(left), *second = decimal(right);
    return first && second && compare(*first, *second) == 0;
}

int64_t sal_rt_dec_less_than(int64_t left, int64_t right) {
    Decimal *first = decimal(left), *second = decimal(right);
    return first && second && compare(*first, *second) < 0;
}

int64_t sal_rt_dec_cmp(int64_t left, int64_t right) {
    Decimal *first = decimal(left), *second = decimal(right);
    return first && second ? compare(*first, *second) : -2;
}

int64_t sal_rt_dec_eq(int64_t left, int64_t right) { return sal_rt_dec_equals(left, right); }
int64_t sal_rt_dec_lt(int64_t left, int64_t right) { return sal_rt_dec_less_than(left, right); }
int64_t sal_rt_dec_drop(int64_t handle) { return drop_block(handle, DECIMAL); }

int64_t sal_rt_dec_mantissa(int64_t handle) {
    Decimal *value = decimal(handle);
    if (!value || value->mantissa < INT64_MIN || value->mantissa > INT64_MAX)
        return sal_rt_set_trap(1);
    return (int64_t)value->mantissa;
}

int64_t sal_rt_dec_scale(int64_t handle) {
    Decimal *value = decimal(handle);
    return value ? value->scale : 0;
}

int64_t sal_rt_dec_hash(int64_t accumulator, int64_t handle) {
    Decimal *value = decimal(handle);
    if (!value) return 0;
    Decimal normalized = *value;
    while (normalized.scale && normalized.mantissa % 10 == 0) {
        normalized.mantissa /= 10;
        --normalized.scale;
    }
    unsigned __int128 bits = (unsigned __int128)normalized.mantissa;
    accumulator = sal_rt_hash_mix(accumulator, (int64_t)bits);
    accumulator = sal_rt_hash_mix(accumulator, (int64_t)(bits >> 64));
    return sal_rt_hash_mix(accumulator, normalized.scale);
}

#include "sal_rt_stubs.inc"
