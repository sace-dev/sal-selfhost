int64_t sal_rt_bytes_new(void) { return copy_buffer(BYTES, NULL, 0); }
int64_t sal_rt_bytes_drop(int64_t handle) { return drop_block(handle, BYTES); }
int64_t sal_rt_bytes_len(int64_t handle) {
    if (handle <= 0) return 0;
    Block *block = lookup(handle);
    return block && block->kind == BYTES ? (int64_t)block->length : 0;
}

int64_t sal_rt_bytes_data(int64_t handle) {
    static const uint8_t empty = 0;
    if (handle <= 0) return 0;
    Block *block = lookup(handle);
    if (!block || block->kind != BYTES) return 0;
    return (intptr_t)(block->data ? block->data : &empty);
}

int64_t sal_rt_bytes_from_slice(const char *source, int64_t size) {
    return copy_buffer(BYTES, source, size);
}

int64_t sal_rt_bytes_from_str(int64_t handle) {
    StringView source;
    return view_string(&source, handle) ? copy_buffer(BYTES, source.data, source.length) : 0;
}

// Bytes that are not UTF-8 are a failed conversion: trap 3, as on the VM and
// Stage 0. Text from a foreign pointer keeps trap 4.
int64_t sal_rt_bytes_to_str(int64_t handle) {
    Block *block = require_block(handle, BYTES);
    if (!block) return 0;
    int64_t earlier = sal_rt_has_arith_error();
    int64_t result = sal_rt_str_from_utf8((intptr_t)block->data, block->length);
    if (result || earlier || sal_rt_has_arith_error() != 4) return result;
    sal_rt_take_arith_error();
    return sal_rt_set_trap(3);
}

int64_t sal_rt_bytes_get(int64_t handle, int64_t index) {
    Block *block = require_block(handle, BYTES);
    return in_bounds(block, index) ? ((uint8_t *)block->data)[index] : 0;
}

int64_t sal_rt_bytes_set(int64_t handle, int64_t index, int64_t byte) {
    Block *block = detach(handle, BYTES);
    if (!in_bounds(block, index)) return 0;
    if ((uint64_t)byte > UINT8_MAX) return sal_rt_set_trap(3);
    ((uint8_t *)block->data)[index] = (uint8_t)byte;
    return 1;
}

int64_t sal_rt_bytes_push(int64_t handle, int64_t byte) {
    Block *block = detach(handle, BYTES);
    if ((uint64_t)byte > UINT8_MAX) return sal_rt_set_trap(3);
    if (!block || !reserve(block, block->length + 1)) return 0;
    ((uint8_t *)block->data)[block->length++] = (uint8_t)byte;
    return (int64_t)block->length;
}

int64_t sal_rt_bytes_slice(int64_t handle, int64_t start, int64_t end) {
    if (SAL_UNLIKELY(promotion)) return enlist_secret();
    Block *block = require_block(handle, BYTES);
    if (!valid_range(block, start, end)) return 0;
    // An empty buffer may have no data pointer to add to.
    return copy_buffer(BYTES, end > start ? (char *)block->data + start : NULL, end - start);
}

int64_t sal_rt_bytes_append(int64_t destination, int64_t source) {
    Block *first = detach(destination, BYTES);
    Block *second = require_block(source, BYTES);
    if (!first || !second || !reserve(first, first->length + second->length)) return 0;
    if (second->length) memcpy((char *)first->data + first->length, second->data, second->length);
    first->length += second->length;
    return (int64_t)first->length;
}

// Compare contents. Distinct buffers with the same bytes are equal, and an
// empty buffer may have no data pointer to pass to memcmp.
int64_t sal_rt_bytes_eq(int64_t left, int64_t right) {
    if (left == right) return 1;
    Block *first = require_block(left, BYTES);
    Block *second = require_block(right, BYTES);
    if (!first || !second || first->length != second->length) return 0;
    return !first->length || !memcmp(first->data, second->data, first->length);
}
