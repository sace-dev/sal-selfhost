static bool continuation(uint8_t byte) { return (byte & 0xc0) == 0x80; }

static bool valid_utf8(const uint8_t *data, size_t size) {
    for (size_t index = 0; index < size;) {
        if (size - index >= sizeof(uint64_t)) {
            uint64_t word;
            memcpy(&word, data + index, sizeof(word));
            if (!(word & UINT64_C(0x8080808080808080))) {
                index += sizeof(word);
                continue;
            }
        }
        uint8_t lead = data[index++];
        if (lead < 0x80) continue;
        if (lead < 0xc2 || lead > 0xf4) return false;
        size_t count = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
        if (size - index < count) return false;
        uint8_t next = data[index];
        if ((lead == 0xe0 && next < 0xa0) || (lead == 0xed && next > 0x9f) ||
            (lead == 0xf0 && next < 0x90) || (lead == 0xf4 && next > 0x8f))
            return false;
        while (count--) if (!continuation(data[index++])) return false;
    }
    return true;
}

int64_t sal_rt_str_from_utf8(int64_t pointer, int64_t length) {
    const void *source = (const void *)(intptr_t)pointer;
    if (length < 0 || (length && !source)) return sal_rt_set_trap(5);
    if (!valid_utf8(source, length)) return sal_rt_set_trap(4);
    return copy_buffer(STRING, source, length);
}

int64_t sal_rt_str_from_utf8_owned(int64_t pointer, int64_t length) {
    return sal_rt_str_from_utf8(pointer, length);
}

int64_t sal_rt_str_clone(int64_t handle) {
#ifndef SAL_RT_CHECKED_SLOTS
    if (handle <= 0) return handle;
#else
    if (handle < 0) return handle;
#endif
    return retain_alias(handle, STRING);
}

int64_t sal_rt_str_len(int64_t handle) {
    Block *block = require_block(handle, STRING);
    return block ? (int64_t)block->length : 0;
}

int64_t sal_rt_str_data(int64_t handle) {
    Block *block = require_block(handle, STRING);
    return block ? (intptr_t)block->data : 0;
}

int64_t sal_rt_str_byte_at(int64_t handle, int64_t index) {
    Block *block = require_block(handle, STRING);
    return in_bounds(block, index) ? ((uint8_t *)block->data)[index] : 0;
}

int64_t sal_rt_str_slice(int64_t handle, int64_t start, int64_t end) {
    Block *block = require_block(handle, STRING);
    if (!valid_range(block, start, end)) return 0;
    uint8_t *data = block->data;
    if (continuation(data[start]) || continuation(data[end])) return sal_rt_set_trap(5);
    return copy_buffer(STRING, data + start, end - start);
}

int64_t sal_rt_str_concat(int64_t left, int64_t right) {
    Block *first = require_block(left, STRING);
    Block *second = require_block(right, STRING);
    if (!first || !second) return 0;
    Block *result = new_buffer(STRING, first->length + second->length);
    if (!result) return 0;
    memcpy(result->data, first->data, first->length);
    memcpy((char *)result->data + first->length, second->data, second->length);
    return bind_new(result);
}

int64_t sal_rt_str_eq(int64_t left, int64_t right) {
#ifdef SAL_RT_CHECKED_SLOTS
    if (left == right) return require_block(left, STRING) != NULL;
#else
    if (left == right && left != 0) return 1;
#endif
    Block *first = require_block(left, STRING);
    Block *second = require_block(right, STRING);
    if (!first || !second) return 0;
    if (first == second) return 1;
    size_t size = first->length;
    if (size != second->length) return 0;
    if (!size) return 1;
    const uint8_t *left_bytes = first->data, *right_bytes = second->data;
    return *left_bytes == *right_bytes && (size == 1 || !memcmp(left_bytes, right_bytes, size));
}

int64_t sal_rt_str_equals(int64_t left, int64_t right) {
    return sal_rt_str_eq(left, right);
}

int64_t sal_rt_str_lt(int64_t left, int64_t right) {
    Block *first = require_block(left, STRING);
    Block *second = require_block(right, STRING);
    if (!first || !second) return 0;
    bool shorter = first->length < second->length;
    int order = memcmp(first->data, second->data, shorter ? first->length : second->length);
    return order < 0 || (!order && shorter);
}
