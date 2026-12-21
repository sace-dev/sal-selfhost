// Each static temporary and managed local has one root per invocation.
// Re-executing the same command in a loop replaces its previous root.
#include "../c_shim/sal_rt.h"
#include <stdlib.h>

enum { TEMPORARY, LOCAL, PRIVATE_TEXT, PRIVATE_BYTES, PRIVATE_BOX, PRIVATE_SCALAR, PRIVATE_WIDE };
typedef struct {
    int64_t handle;
    int64_t address;
    int64_t policy;
} Root;

typedef struct {
    int64_t length;
    Root roots[];
} Frame;

int64_t sal_dev_enter(int64_t count) {
    if (count < 0 || (uint64_t)count > (SIZE_MAX - sizeof(Frame)) / sizeof(Root))
        return sal_rt_set_trap(1);
    Frame *frame = calloc(1, sizeof(Frame) + count * sizeof(Root));
    if (!frame) return sal_rt_set_trap(1);
    frame->length = count;
    return (intptr_t)frame;
}

#ifdef SAL_TEST_SCRUB
_Thread_local int sal_dev_test_scrubbed;
#endif

static void clear_root(Root *root) {
    if (root->address) sal_rt_zeroize_mem(root->address, root->policy == PRIVATE_WIDE ? 16 : 8);
#ifdef SAL_TEST_SCRUB
    if (root->address && root->policy >= PRIVATE_SCALAR) sal_dev_test_scrubbed = 1;
#endif
    if (root->handle <= 0) return;
    if (root->policy == PRIVATE_TEXT) sal_rt_secret_scrub_str(root->handle);
    if (root->policy == PRIVATE_BYTES) sal_rt_secret_scrub_bytes(root->handle);
    if (root->policy == PRIVATE_BOX) sal_rt_own_scrub(root->handle);
#ifdef SAL_TEST_SCRUB
    if (root->policy >= PRIVATE_TEXT) sal_dev_test_scrubbed = 1;
#endif
    sal_rt_handle_release(root->handle, 0);
    root->handle = 0;
}

void sal_dev_leave(int64_t pointer) {
    Frame *frame = (Frame *)(intptr_t)pointer;
    for (int64_t index = frame->length; index > 0; --index)
        clear_root(&frame->roots[index - 1]);
    free(frame);
}

// Release the roots in [start, end) when their lexical scope closes.
int64_t sal_dev_release(int64_t pointer, int64_t start, int64_t end) {
    Frame *frame = (Frame *)(intptr_t)pointer;
    if (start < 0 || end > frame->length) return sal_rt_set_trap(1);
    for (int64_t index = end; index > start; --index)
        clear_root(&frame->roots[index - 1]);
    return 1;
}

int64_t sal_dev_copy(int64_t value) {
    sal_rt_retain_value(&value);
    return value;
}

static Root *lookup_root(int64_t pointer, int64_t key) {
    Frame *frame = (Frame *)(intptr_t)pointer;
    if (key < 0 || key / 8 >= frame->length) return NULL;
    return &frame->roots[key / 8];
}

int64_t sal_dev_secret_address(int64_t pointer, int64_t key, int64_t address) {
    Root *root = lookup_root(pointer, key);
    if (!root) return sal_rt_set_trap(1);
    root->address = address;
    root->policy = key % 8;
    return 1;
}

int64_t sal_dev_assign(int64_t pointer, int64_t key, int64_t value) {
    Root *root = lookup_root(pointer, key);
    if (!root) return sal_rt_set_trap(1);
    int64_t policy = key % 8;
    // Retain before replacing so the source may borrow from the destination.
    if (value && policy == PRIVATE_TEXT)
        value = sal_rt_str_from_utf8_owned(sal_rt_str_data(value), sal_rt_str_len(value));
    else if (value && policy == PRIVATE_BYTES)
        value = sal_rt_bytes_slice(value, 0, sal_rt_bytes_len(value));
    else if (value && policy == PRIVATE_BOX)
        value = sal_rt_own_make_unique(sal_rt_own_clone(value));
    else if (policy == LOCAL)
        value = sal_dev_copy(value);
    clear_root(root);
    root->handle = value;
    root->policy = policy;
    return value;
}

int64_t sal_dev_private_text(int64_t bytes) {
    return sal_rt_str_from_utf8_owned(sal_rt_bytes_data(bytes), sal_rt_bytes_len(bytes));
}

int64_t sal_dev_private_slice(int64_t handle, int64_t start, int64_t end) {
    int64_t length = sal_rt_str_len(handle);
    if (start < 0 || end < start || end > length) return sal_rt_set_trap(5);
    const char *data = (const char *)(intptr_t)sal_rt_str_data(handle);
    if (!data) return 0;
    if ((start < length && (data[start] & 0xc0) == 0x80) ||
        (end < length && (data[end] & 0xc0) == 0x80)) return sal_rt_set_trap(5);
    return sal_rt_str_from_utf8_owned((intptr_t)(data + start), end - start);
}

// MIR drops clear the rooted slot with a following zero store. Explicitly
// destroying a shared cell here would invalidate all of its other aliases.
int64_t sal_dev_drop(int64_t handle) { return handle != 0; }
