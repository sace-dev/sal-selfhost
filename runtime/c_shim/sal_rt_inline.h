// Negative 10... handles name literal descriptors. 11... handles carry
// seven little-endian payload bytes, a three-bit length and three zero bits.
#define INLINE_TAG UINT64_C(0xc000000000000000)
#define INLINE_PAYLOAD UINT64_C(0x00ffffffffffffff)

static inline bool inline_string(int64_t handle) {
    return ((uint64_t)handle & UINT64_C(0xf800000000000000)) == INLINE_TAG;
}

static inline size_t inline_length(int64_t handle) {
    return ((uint64_t)handle >> 56) & 7;
}

static inline int64_t pack_string(const uint8_t *bytes, size_t length) {
    uint64_t word = INLINE_TAG | ((uint64_t)length << 56);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    if (length) memcpy(&word, bytes, length);
#else
    for (size_t index = 0; index < length; ++index)
        word |= (uint64_t)bytes[index] << (index * 8);
#endif
    return (int64_t)word;
}

static inline void unpack_string(uint8_t bytes[8], int64_t handle) {
    uint64_t payload = (uint64_t)handle & INLINE_PAYLOAD;
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    memcpy(bytes, &payload, sizeof(payload));
#else
    for (size_t index = 0; index < 8; ++index)
        bytes[index] = (uint8_t)(payload >> (index * 8));
#endif
}

// Internal operations borrow stack storage. Only foreign data views consume
// slots from the ring below.
typedef struct {
    const uint8_t *data;
    size_t length;
    uint8_t bytes[8];
} StringView;

static inline bool view_string(StringView *view, int64_t handle) {
    if (inline_string(handle)) {
        unpack_string(view->bytes, handle);
        view->data = view->bytes;
        view->length = inline_length(handle);
        return true;
    }
    Block *block = require_block(handle, STRING);
    if (!block) return false;
    view->data = block->data;
    view->length = block->length;
    return true;
}

// Where the views of inline strings live, each until 32 more are taken. A fiber
// may hold one while it moves to another thread, so it has a ring of its own.
typedef struct {
    uint8_t bytes[32][8];
    unsigned next;
} BorrowRing;
extern _Thread_local BorrowRing *fiber_borrows;
