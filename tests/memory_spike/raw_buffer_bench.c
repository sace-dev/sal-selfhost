#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int64_t *memory;
    int64_t capacity;
    int64_t count;
} RawBuffer;

static int buffer_grow(RawBuffer *buf) {
    int64_t next_cap = buf->capacity == 0 ? 8 : buf->capacity * 2;
    int64_t *next_mem = (int64_t *)malloc((size_t)next_cap * sizeof(int64_t));
    if (!next_mem) return 0;
    if (buf->count > 0) {
        memmove(next_mem, buf->memory, (size_t)buf->count * sizeof(int64_t));
    }
    free(buf->memory);
    buf->memory = next_mem;
    buf->capacity = next_cap;
    return 1;
}

static int buffer_push(RawBuffer *buf, int64_t value) {
    if (buf->count == buf->capacity) {
        if (!buffer_grow(buf)) return 0;
    }
    buf->memory[buf->count] = value;
    buf->count += 1;
    return 1;
}

static int64_t buffer_get(const RawBuffer *buf, int64_t index) {
    return buf->memory[index];
}

static __attribute__((noinline)) int64_t run_one_round(int64_t target_count, int64_t seed) {
    RawBuffer buf;
    buf.memory = (int64_t *)malloc(8 * sizeof(int64_t));
    if (!buf.memory) return -1;
    buf.capacity = 8;
    buf.count = 0;
    for (int64_t idx = 0; idx < target_count; idx++) {
        if (!buffer_push(&buf, idx ^ seed)) {
            free(buf.memory);
            return -2;
        }
    }
    int64_t total = 0;
    for (int64_t idx = 0; idx < buf.count; idx++) {
        total += buffer_get(&buf, idx);
    }
    free(buf.memory);
    return total;
}

int main(void) {
    int64_t checksum = 0;
    for (int64_t round = 0; round < 50; round++) {
        checksum += run_one_round(1000000, round);
    }
    return checksum == 0 ? 1 : 0;
}
