// Promotion marks a block and then all it reaches. The queue of marks replaces
// recursion, and undoes them if any part can't be shared. Each one names the
// flags that are new on the block, and whether the handle was marked too.
typedef struct { int64_t handle; uint8_t flags; bool roams; } Mark;
typedef struct Promotion {
    Mark *marks, first[16];
    size_t count, capacity;
    SalValueHook retain; // Of the block whose payload is being visited.
    size_t width;
    void *scratch;
    size_t scratch_size;
    bool failed, secret;
} Promotion;
_Thread_local Promotion *promotion;

// Stands in for a copied secret. The retain hook writes it over the handle.
enum { MARK_SIZE = sizeof(int64_t) };
static const int64_t secret_mark = INT64_MIN + INT64_C(0x5ec2e75ec2e7);

static bool has_room(Promotion *work) {
    if (work->count < work->capacity) return true;
    bool grown = work->marks != work->first;
    Mark *marks = realloc(grown ? work->marks : NULL, 2 * work->capacity * sizeof(*marks));
    if (!marks) return false;
    if (!grown) memcpy(marks, work->first, sizeof(work->first));
    work->marks = marks;
    work->capacity *= 2;
    return true;
}

// Handles found in a payload. Frozen values outlive all their readers already.
void enlist_value(int64_t handle) {
    Block *block = handle > 0 && !promotion->failed ? lookup(handle) : NULL;
    if (!block || load_count(&block->references) == UINT32_MAX) return;
    uint8_t flags = load_flags(block);
    if (flags & SAL_FLAG_BUMP || !has_room(promotion)) {
        promotion->failed = true;
        return;
    }
    Mark mark = {handle, (uint8_t)((SAL_FLAG_SHARED | SAL_FLAG_ROAMING) & ~flags), mark_roaming(handle)};
    if (mark.flags || mark.roams) promotion->marks[promotion->count++] = mark;
    if (!mark.flags) return;
    // Readers never build an index, so it has to exist before they come.
    if (block->kind == MAP) prepare_map_index(block);
    add_flags(block, mark.flags);
}

// The hooks of a secret copy its contents instead of retaining the handle.
int64_t enlist_secret(void) {
    promotion->secret = true;
    return secret_mark;
}

// Only the retain hook knows where a payload keeps its handles. Run it on a
// copy, where it reports each one through sal_rt_retain_value.
static void enlist_payload(void *address) {
    Promotion *work = promotion;
    if (work->failed) return;
    work->secret = false;
    memcpy(work->scratch, address, work->width);
    work->retain(work->scratch);
    if (!work->secret) return;
    const char *copy = work->scratch, *original = address;
    for (size_t offset = 0; offset + MARK_SIZE <= work->width; ++offset) {
        if (memcmp(copy + offset, &secret_mark, MARK_SIZE)) continue;
        int64_t handle;
        memcpy(&handle, original + offset, MARK_SIZE);
        enlist_value(handle);
    }
}

static void enlist_children(Promotion *work, Block *block) {
    if (block->kind == MAP) visit_map_keys(block, enlist_value);
    if (!block->retain || !block->length) return;
    work->retain = block->retain;
    work->width = block->kind == MAP ? sizeof(int64_t) : block->kind == OWN ? block->length : block->width;
    if (work->width > work->scratch_size) {
        free(work->scratch);
        work->scratch = malloc(work->width);
        work->scratch_size = work->scratch ? work->width : 0;
        if (!work->scratch) {
            work->failed = true;
            return;
        }
    }
    visit_payload(block, enlist_payload);
}

static void undo_mark(Mark mark) {
    remove_flags(lookup(mark.handle), mark.flags);
    if (mark.roams) atomic_store_explicit(roaming_mark(mark.handle), 0, memory_order_relaxed);
}

int64_t sal_rt_share_promote(int64_t handle) {
    if (handle <= 0) return handle;
    if (!lookup(handle)) return sal_rt_set_trap(1);
    Promotion work = {.capacity = sizeof(work.first) / sizeof(work.first[0])};
    work.marks = work.first;
    local.roaming |= SHARES_VALUES;
    note_sharing();
    promotion = &work;
    enlist_value(handle);
    for (size_t next = 0; next < work.count && !work.failed; ++next)
        if (work.marks[next].flags) enlist_children(&work, lookup(work.marks[next].handle));
    promotion = NULL;
    while (work.failed && work.count) undo_mark(work.marks[--work.count]);
    if (work.marks != work.first) free(work.marks);
    free(work.scratch);
    return work.failed ? sal_rt_set_trap(1) : handle;
}

int64_t sal_rt_share_is_unique(int64_t handle) {
    Block *block = require_block(handle, OWN);
    if (!block) return 0;
    return (writable(block) && !load_count(alias_count(handle))) ? 1 : 0;
}
