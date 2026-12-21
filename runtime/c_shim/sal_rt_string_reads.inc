// Literal descriptors and checked slots require validation before a read.
// A failed lookup sets trap 1 before the bounds check can set trap 5.
static int64_t SAL_COLD str_byte_at_slow(int64_t handle, int64_t index) {
    if (inline_string(handle)) return sal_rt_set_trap(5);
    Block *block = require_block(handle, STRING);
    return in_bounds(block, index) ? ((uint8_t *)block->data)[index] : 0;
}

int64_t SAL_HOT sal_rt_str_byte_at(int64_t handle, int64_t index) {
#ifndef SAL_RT_CHECKED_SLOTS
    if (SAL_LIKELY(handle > 0 && !(handle & 1))) {
        const Block *block = (const Block *)(uintptr_t)handle;
        if (SAL_LIKELY(block->kind == STRING && (uint64_t)index < block->length))
            return ((const uint8_t *)block->data)[index];
    }
#endif
    if (inline_string(handle) && (uint64_t)index < inline_length(handle))
        return (uint8_t)((uint64_t)handle >> (index * 8));
    return str_byte_at_slow(handle, index);
}

static int64_t SAL_COLD str_eq_slow(int64_t left, int64_t right) {
    StringView first, second;
    if (!view_string(&first, left) || !view_string(&second, right)) return 0;
    return first.length == second.length && !memcmp(first.data, second.data, first.length);
}

int64_t SAL_HOT sal_rt_str_eq(int64_t left, int64_t right) {
#ifndef SAL_RT_CHECKED_SLOTS
    if (left == right && left) return 1;
#else
    // Identical stale slots must still trap.
    if (left == right && inline_string(left)) return 1;
#endif
    if (SAL_LIKELY(inline_string(left) && inline_string(right))) return 0;
    return str_eq_slow(left, right);
}
