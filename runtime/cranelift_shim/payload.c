// The JIT's Own ABI is a counted word array. Store it in a C11 runtime
// byte box with a tag per field so the standard iterative hooks can visit it.
#include "../c_shim/sal_rt_internal.h"

typedef struct {
    int64_t length;
    int64_t words[];
} Payload;

static unsigned char *tags(Payload *payload) {
    return (unsigned char *)(payload->words + payload->length);
}

static void visit(Payload *payload, SalValueHook visitor) {
    for (int64_t index = 0; index < payload->length; ++index)
        if (tags(payload)[index]) visitor(&payload->words[index]);
}

static void retain_fields(void *address) { visit(address, sal_rt_retain_value); }
static void drop_fields(void *address) { visit(address, sal_rt_drop_value); }

int64_t sal_dev_own_new(int64_t count) {
    if (count < 0 || count > (INT64_MAX - (int64_t)sizeof(Payload)) / 9)
        return sal_rt_set_trap(1);
    size_t size = sizeof(Payload) + count * (sizeof(int64_t) + 1);
    Payload *payload = calloc(1, size);
    if (!payload) return sal_rt_set_trap(1);
    payload->length = count;
    int64_t handle = sal_rt_own_new_bytes((intptr_t)payload, (int64_t)size);
    free(payload);
    if (handle) sal_rt_set_hooks(handle, retain_fields, drop_fields);
    return handle;
}

static Payload *checked_payload(int64_t handle, int64_t index) {
    Payload *payload = (Payload *)(intptr_t)sal_rt_own_data(handle);
    if (!payload || index < 0 || index >= payload->length) {
        sal_rt_set_trap(1);
        return NULL;
    }
    return payload;
}

int64_t sal_dev_trace(int64_t handle, int64_t index) {
    if (index == -1) {
        sal_rt_set_hooks(handle, sal_rt_retain_value, sal_rt_drop_value);
        return 1;
    }
    Payload *payload = checked_payload(handle, index);
    if (!payload) return 0;
    tags(payload)[index] = 1;
    return 1;
}

int64_t sal_dev_own_get(int64_t handle, int64_t index) {
    Payload *payload = checked_payload(handle, index);
    return payload ? payload->words[index] : 0;
}

int64_t sal_dev_own_set(int64_t handle, int64_t index, int64_t value) {
    Payload *payload = checked_payload(handle, index);
    if (!payload) return 0;
    if (tags(payload)[index]) {
        sal_rt_retain_value(&value);
        sal_rt_drop_value(&payload->words[index]);
    }
    payload->words[index] = value;
    return 1;
}

int64_t sal_dev_own_same(int64_t left, int64_t right) {
    return sal_rt_own_data(left) == sal_rt_own_data(right);
}

// C11 list mutations consume their element. Map mutations retain it themselves.
static int64_t list_element(int64_t handle, int64_t value) {
    Block *block = require_block(handle, LIST);
    if (block && block->retain) block->retain(&value);
    return value;
}

int64_t sal_dev_push(int64_t handle, int64_t value) {
    return sal_rt_list_push(handle, list_element(handle, value));
}

int64_t sal_dev_set(int64_t handle, int64_t index, int64_t value) {
    return sal_rt_list_set(handle, index, list_element(handle, value));
}

int64_t sal_dev_compare(int64_t left, int64_t right) {
    return sal_rt_dec_lt(right, left) - sal_rt_dec_lt(left, right);
}

int64_t sal_dev_negate(int64_t handle) {
    int64_t zero = sal_rt_dec_from_int(0);
    int64_t result = sal_rt_dec_sub(zero, handle);
    sal_rt_dec_drop(zero);
    return result;
}

extern __int128 sal_dev_decimal_wide(int64_t handle);

int64_t sal_dev_integer(int64_t handle) {
    __int128 value = sal_dev_decimal_wide(handle);
    if (value < INT64_MIN || value > INT64_MAX) return sal_rt_set_trap(3);
    return (int64_t)value;
}
