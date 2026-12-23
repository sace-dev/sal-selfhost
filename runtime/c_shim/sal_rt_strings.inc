#include "sal_rt_utf8.inc"

int64_t sal_rt_str_from_utf8(int64_t pointer, int64_t length) {
    const void *source = (const void *)(intptr_t)pointer;
    if (length < 0 || (length && !source)) return sal_rt_set_trap(5);
    if (!valid_utf8(source, length)) return sal_rt_set_trap(4);
    if (length <= 7) return pack_string(source, length);
    return copy_buffer(STRING, source, length);
}

int64_t sal_rt_str_from_utf8_owned(int64_t pointer, int64_t length) {
    // Explicitly owned FFI copies must remain writable even for one byte.
    const void *source = (const void *)(intptr_t)pointer;
    if (SAL_UNLIKELY(promotion)) return enlist_secret();
    if (length < 0 || (length && !source)) return sal_rt_set_trap(5);
    if (!valid_utf8(source, length)) return sal_rt_set_trap(4);
    Block *block = new_buffer(PRIVATE_STRING, length);
    if (!block) return 0;
    block->kind = STRING;
    block->flags = SAL_FLAG_PRIVATE;
    cells[block->group].has_private = true;
    if (length) memcpy(block->data, source, length);
    return bind_new(block);
}

int64_t sal_rt_str_clone(int64_t handle) {
#ifndef SAL_RT_CHECKED_SLOTS
    if (handle <= 0) return handle;
#else
    if (handle < 0) return handle;
#endif
    return retain_alias(handle, STRING);
}

static int64_t SAL_COLD str_len_slow(int64_t handle) {
    Block *block = lookup(handle);
    return block && block->kind == STRING ? (int64_t)block->length : 0;
}

int64_t SAL_HOT sal_rt_str_len(int64_t handle) {
    if (inline_string(handle)) return (int64_t)inline_length(handle);
#ifndef SAL_RT_CHECKED_SLOTS
    if (SAL_LIKELY(handle > 0 && !(handle & 1))) {
        const Block *block = (const Block *)(uintptr_t)handle;
        if (SAL_LIKELY(block->kind == STRING)) return (int64_t)block->length;
    }
#endif
    return str_len_slow(handle);
}

_Thread_local BorrowRing *fiber_borrows;

int64_t sal_rt_str_data(int64_t handle) {
    if (inline_string(handle)) {
        static _Thread_local BorrowRing own;
        BorrowRing *ring = fiber_borrows ? fiber_borrows : &own;
        uint8_t *bytes = ring->bytes[ring->next++ % 32];
        unpack_string(bytes, handle);
        return (intptr_t)bytes;
    }
    static const uint8_t empty = 0;
    Block *block = lookup(handle);
    if (!block || block->kind != STRING) return 0;
    return (intptr_t)(block->data ? block->data : &empty);
}

#include "sal_rt_string_reads.inc"

int64_t sal_rt_str_slice(int64_t handle, int64_t start, int64_t end) {
    StringView source;
    if (!view_string(&source, handle)) return 0;
    if (start < 0 || start > end || (uint64_t)end > source.length ||
        continuation(source.data[start]) || continuation(source.data[end])) return sal_rt_set_trap(5);
    if (end - start <= 7) return pack_string(source.data + start, end - start);
    return copy_buffer(STRING, source.data + start, end - start);
}

int64_t sal_rt_str_concat(int64_t left, int64_t right) {
    if (inline_string(left) && inline_string(right)) {
        size_t length = inline_length(left) + inline_length(right);
        if (length <= 7) {
            uint64_t suffix = ((uint64_t)right & INLINE_PAYLOAD) << (8 * inline_length(left));
            return (int64_t)(INLINE_TAG | (uint64_t)length << 56 | (left & INLINE_PAYLOAD) | suffix);
        }
    }
    StringView first, second;
    if (!view_string(&first, left) || !view_string(&second, right)) return 0;
    size_t length = first.length + second.length;
    if (length <= 7) {
        uint8_t joined[8];
        memcpy(joined, first.data, first.length);
        memcpy(joined + first.length, second.data, second.length);
        return pack_string(joined, length);
    }
    Block *result = new_buffer(STRING, length);
    if (!result) return 0;
    memcpy(result->data, first.data, first.length);
    memcpy((char *)result->data + first.length, second.data, second.length);
    return bind_new(result);
}

int64_t sal_rt_str_equals(int64_t left, int64_t right) {
    return sal_rt_str_eq(left, right);
}

int64_t sal_rt_str_lt(int64_t left, int64_t right) {
    StringView first, second;
    if (!view_string(&first, left) || !view_string(&second, right)) return 0;
    bool shorter = first.length < second.length;
    int order = memcmp(first.data, second.data, shorter ? first.length : second.length);
    return order < 0 || (!order && shorter);
}
