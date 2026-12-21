// The SAL prefix contains layouts, literals and ownership hooks. Once it
// has selected the part order, stream the bodies in bounded chunks.
typedef struct { int64_t index; _Bool marked; int64_t output; } Shard;
extern int64_t CHECK_ENTRY(nativeEmitShard)(int64_t, int64_t, Shard *);

static int copy_definition(FILE *output, int descriptor, const EmitItem *item) {
    char block[65536];
    int64_t copied = 0;
    while (copied < item->size) {
        size_t length = (size_t)(item->size - copied);
        if (length > sizeof(block)) length = sizeof(block);
        ssize_t count = pread(descriptor, block, length, item->offset + copied);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0 || fwrite(block, 1, (size_t)count, output) != (size_t)count) return 0;
        copied += count;
    }
    return 1;
}

static int stream_shard(FILE *output, EmitBatch *batch, const Shard *shard, int64_t parts) {
    size_t prefix = sal_rt_bytes_len(shard->output);
    const void *data = (void *)(intptr_t)sal_rt_bytes_data(shard->output);
    if (!prefix || !data || fwrite(data, 1, prefix, output) != prefix) return 0;
    int64_t count = sal_rt_list_len(parts);
    for (int64_t index = 0; index < count; ++index) {
        int64_t part = sal_rt_list_get(parts, index);
        if (!part || part > (int64_t)batch->count || part < -(int64_t)batch->count) return 0;
        if (part > 0) {
            if (!copy_definition(output, fileno(batch->spool), batch->sorted[part - 1])) return 0;
        } else {
            EmitText prototype = batch->sorted[-part - 1]->prototype;
            if (prototype.size && fwrite(prototype.bytes, 1, prototype.size, output) != (size_t)prototype.size)
                return 0;
        }
    }
    EmitText wrapper = batch->wrapper;
    if (!shard->index && wrapper.size && fwrite(wrapper.bytes, 1, wrapper.size, output) != (size_t)wrapper.size)
        return 0;
    return !sal_rt_has_arith_error();
}

// Publish only complete files. A failed read or write leaves any previous
// shard intact, and the temporary lives beside the destination for rename.
static int publish_shard(const char *directory, EmitBatch *batch, const Shard *shard, int64_t parts) {
    size_t capacity = strlen(directory) + 52;
    char *path = malloc(2 * capacity);
    if (!path) return 0;
    char *temporary = path + capacity;
    int length = snprintf(path, capacity, "%s/shard_%04lld.ll", directory, (long long)shard->index);
    int success = 0;
    if (length > 0 && (size_t)length + sizeof(".tmp.XXXXXX") <= capacity && cache_parents(path)) {
        memcpy(temporary, path, length);
        memcpy(temporary + length, ".tmp.XXXXXX", sizeof(".tmp.XXXXXX"));
        int descriptor = mkstemp(temporary);
        if (descriptor >= 0) {
            FILE *output = fdopen(descriptor, "wb");
            if (output) {
                int complete = stream_shard(output, batch, shard, parts);
                success = !fclose(output) && complete && !rename(temporary, path);
            } else {
                close(descriptor);
            }
            if (!success) unlink(temporary);
        }
    }
    free(path);
    return success;
}
