#ifndef SAL_INTERNAL_H
#define SAL_INTERNAL_H

#include "sal_rt.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

typedef enum { STRING, LIST, MAP, BYTES, OWN, DECIMAL, POOL } Kind;
typedef struct {
    void *data;
    size_t length, width;
    uint32_t references;
    uint8_t kind, group;
} Block;
_Static_assert(sizeof(Block) == 32, "slab cell header");

typedef struct Buffer {
    struct Buffer *previous, *next;
    size_t capacity;
    void *index;
} Buffer;

void free_data(Block *block);

extern uint64_t key_epoch;
Block *detach_shared(int64_t handle, Block *block);
Block *lookup(int64_t handle);
Block *require_block(int64_t handle, Kind kind);
Block *detach(int64_t handle, Kind kind);
int64_t new_block(Kind kind, size_t width);
int64_t copy_buffer(Kind kind, const void *source, int64_t size);
int64_t retain_alias(int64_t handle, Kind kind);
int64_t clone_block(int64_t handle, Kind kind);
int64_t drop_block(int64_t handle, Kind kind);
bool reserve(Block *block, size_t count);
bool in_bounds(Block *block, int64_t index);
bool valid_range(Block *block, int64_t start, int64_t end);
void release_keys(Block *map);
bool clone_keys(Block *map);

#endif
