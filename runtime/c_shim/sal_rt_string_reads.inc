// Literal descriptors and checked slots require validation before a read.
// A failed lookup sets trap 1 before the bounds check can set trap 5.
static int64_t SAL_COLD str_byte_at_slow(int64_t handle, int64_t index) {
    if (inline_string(handle)) {
        if ((uint64_t)index < inline_length(handle))
            return (uint8_t)((uint64_t)handle >> (index * 8));
        return sal_rt_set_trap(5);
    }
    Block *block = require_block(handle, STRING);
    return in_bounds(block, index) ? ((uint8_t *)block->data)[index] : 0;
}

int64_t SAL_HOT sal_rt_str_byte_at(int64_t handle, int64_t index) {
#ifndef SAL_RT_CHECKED_SLOTS
    int64_t fast = sal_containers_str_byte_at((uint64_t)handle, (uint64_t)index);
    if (SAL_LIKELY(fast >= 0)) return fast;
#endif
    return str_byte_at_slow(handle, index);
}

static int64_t SAL_COLD str_eq_slow(int64_t left, int64_t right) {
    if (left == right && inline_string(left)) return 1;
    if (inline_string(left) && inline_string(right)) return 0;
    StringView first, second;
    if (!view_string(&first, left) || !view_string(&second, right)) return 0;
    return first.length == second.length && !memcmp(first.data, second.data, first.length);
}

int64_t SAL_HOT sal_rt_str_eq(int64_t left, int64_t right) {
#ifndef SAL_RT_CHECKED_SLOTS
    int64_t fast = sal_containers_str_eq_fast((uint64_t)left, (uint64_t)right);
    if (SAL_LIKELY(fast >= 0)) return fast;
#endif
    return str_eq_slow(left, right);
}
