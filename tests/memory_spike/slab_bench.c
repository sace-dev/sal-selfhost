#include <stdint.h>
#include <stdlib.h>

typedef struct {
    int64_t next_free;
    int64_t payload;
} SlabSlot;

typedef struct {
    SlabSlot *memory;
    int64_t capacity;
    int64_t free_head;
    int64_t live_count;
} Slab;

static int slab_allocate(Slab *slab, int64_t *out_index) {
    int64_t head = slab->free_head;
    if (head < 0) return 0;
    int64_t next_head = slab->memory[head].next_free;
    slab->free_head = next_head;
    slab->live_count += 1;
    *out_index = head;
    return 1;
}

static void slab_write(Slab *slab, int64_t index, int64_t value) {
    slab->memory[index].next_free = -1;
    slab->memory[index].payload = value;
}

static int64_t slab_read(const Slab *slab, int64_t index) {
    return slab->memory[index].payload;
}

static void slab_free(Slab *slab, int64_t freed_index) {
    slab->memory[freed_index].next_free = slab->free_head;
    slab->memory[freed_index].payload = 0;
    slab->free_head = freed_index;
    slab->live_count -= 1;
}

int main(void) {
    Slab slab;
    slab.capacity = 64;
    slab.memory = (SlabSlot *)malloc((size_t)slab.capacity * sizeof(SlabSlot));
    if (!slab.memory) return 1;
    for (int64_t pos = 0; pos < slab.capacity; pos++) {
        slab.memory[pos].next_free = (pos + 1 < slab.capacity) ? (pos + 1) : -1;
        slab.memory[pos].payload = 0;
    }
    slab.free_head = 0;
    slab.live_count = 0;

    int64_t checksum = 0;
    for (int64_t round = 0; round < 20000000; round++) {
        int64_t first = 0, second = 0;
        if (!slab_allocate(&slab, &first)) {
            free(slab.memory);
            return 2;
        }
        if (!slab_allocate(&slab, &second)) {
            slab_free(&slab, first);
            free(slab.memory);
            return 3;
        }
        slab_write(&slab, first, round * 3);
        slab_write(&slab, second, round);
        checksum += slab_read(&slab, first) + slab_read(&slab, second);
        if ((round & 1) == 0) {
            slab_free(&slab, second);
            slab_free(&slab, first);
        } else {
            slab_free(&slab, first);
            slab_free(&slab, second);
        }
    }
    int64_t final_live = slab.live_count;
    free(slab.memory);
    return (final_live == 0 && checksum != 0) ? 0 : 4;
}
