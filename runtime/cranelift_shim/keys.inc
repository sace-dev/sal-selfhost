// The C map compares boxed keys by bytes. A record here is a box of child
// handles, so equal records differ. Encode the value behind the handle
// instead, depth first. Key types are finite and never hold a String.
enum { EMPTY, FIELDS, ELEMENTS, WIDE };
typedef struct {
    unsigned char *bytes;
    size_t length;
} Encoder;

static void put(Encoder *encoder, const void *source, size_t size) {
    if (encoder->bytes) memcpy(encoder->bytes + encoder->length, source, size);
    encoder->length += size;
}

static void encode(Encoder *encoder, int64_t handle);

static void encode_word(Encoder *encoder, int64_t word, unsigned char managed) {
    put(encoder, &managed, 1);
    if (managed) encode(encoder, word);
    else put(encoder, &word, sizeof(word));
}

static void encode(Encoder *encoder, int64_t handle) {
    Block *block = handle > 0 ? lookup(handle) : NULL;
    unsigned char shape = EMPTY;
    if (block && block->kind == LIST) shape = ELEMENTS;
    if (block && block->kind == OWN) shape = block->retain == retain_fields ? FIELDS : WIDE;
    if (handle && !shape) sal_rt_set_trap(4);
    put(encoder, &shape, 1);
    if (!shape) return;
    int64_t count = shape == FIELDS ? ((Payload *)block->data)->length : (int64_t)block->length;
    put(encoder, &count, sizeof(count));
    if (shape == WIDE) put(encoder, block->data, block->length);
    for (int64_t index = 0; shape == FIELDS && index < count; ++index)
        encode_word(encoder, ((Payload *)block->data)->words[index], tags(block->data)[index]);
    for (int64_t index = 0; shape == ELEMENTS && index < count; ++index)
        encode_word(encoder, ((int64_t *)block->data)[index], block->retain != NULL);
}

int64_t sal_dev_key_pack(int64_t handle) {
    Encoder encoder = {0};
    encode(&encoder, handle);
    encoder.bytes = malloc(encoder.length);
    if (!encoder.bytes) return sal_rt_set_trap(1);
    encoder.length = 0;
    encode(&encoder, handle);
    int64_t key = sal_rt_own_new_bytes((intptr_t)encoder.bytes, (int64_t)encoder.length);
    sal_rt_zeroize_mem((intptr_t)encoder.bytes, (int64_t)encoder.length);
    free(encoder.bytes);
    return key;
}

static void take(const unsigned char **cursor, void *target, size_t size) {
    memcpy(target, *cursor, size);
    *cursor += size;
}

static int64_t decode(const unsigned char **cursor) {
    unsigned char shape;
    int64_t count;
    take(cursor, &shape, 1);
    if (!shape) return 0;
    take(cursor, &count, sizeof(count));
    if (shape == WIDE) {
        *cursor += count;
        return sal_rt_own_new_bytes((intptr_t)(*cursor - count), count);
    }
    int64_t handle = shape == FIELDS ? sal_dev_own_new(count) : sal_rt_list_new();
    for (int64_t index = 0; handle && index < count; ++index) {
        unsigned char managed;
        int64_t word;
        take(cursor, &managed, 1);
        if (managed) word = decode(cursor);
        else take(cursor, &word, sizeof(word));
        if (shape == FIELDS) {
            Payload *payload = (Payload *)(intptr_t)sal_rt_own_data(handle);
            tags(payload)[index] = managed;
            payload->words[index] = word;
        } else {
            if (managed && !index) sal_dev_trace(handle, -1);
            sal_rt_list_push(handle, word);
        }
    }
    return handle;
}

// Build a fresh value. The map keeps the encoded key.
int64_t sal_dev_key_unpack(int64_t key) {
    const unsigned char *cursor = (const unsigned char *)(intptr_t)sal_rt_own_data(key);
    return cursor ? decode(&cursor) : 0;
}
