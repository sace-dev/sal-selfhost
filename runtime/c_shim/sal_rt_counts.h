// Owner counts of blocks and handles. A local block keeps plain counters. The
// shared flag of the block picks atomic ones, for its handles as well. The flag
// changes only while one thread owns the block, so owners may test it freely.
#include <stdatomic.h>

#ifdef __SANITIZE_THREAD__
#define SAL_THREAD_SANITIZER 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define SAL_THREAD_SANITIZER 1
#endif
#endif

typedef _Atomic uint32_t SharedCount;
typedef _Atomic uint8_t SharedFlags;
_Static_assert(sizeof(SharedCount) == sizeof(uint32_t) && sizeof(SharedFlags) == 1, "counter layout");

// Out of line, so that the local paths stay as short as they were.
bool share_count(uint32_t *count);
bool last_shared_owner(uint32_t *count, uint32_t last);

// Set while sal_rt_share_promote runs the retain hooks of a value. They then
// report what they find instead of retaining or copying it.
extern _Thread_local struct Promotion *promotion;
void enlist_value(int64_t handle);
int64_t enlist_secret(void);

// These compile to plain loads. Other threads may update what they read.
static inline uint32_t load_count(uint32_t *count) {
    return atomic_load_explicit((SharedCount *)count, memory_order_relaxed);
}

static inline uint8_t load_flags(const Block *block) {
    return atomic_load_explicit((SharedFlags *)(uintptr_t)&block->flags, memory_order_relaxed);
}

// The home thread of a block may test its flags at a reset, even while another
// thread is its only owner. So changes are atomic, whether it is shared or not.
static inline void add_flags(Block *block, uint8_t flags) {
    atomic_fetch_or_explicit((SharedFlags *)&block->flags, flags, memory_order_relaxed);
}

static inline void remove_flags(Block *block, uint8_t flags) {
    atomic_fetch_and_explicit((SharedFlags *)&block->flags, (uint8_t)~flags, memory_order_relaxed);
}

static inline bool is_shared(const Block *block) {
    return block && (load_flags(block) & SAL_FLAG_SHARED);
}

// Whether a write may go straight to the block.
static inline bool writable(const Block *block) {
    return !(load_flags(block) & SAL_FLAG_SHARED) && block->references == 1;
}

// UINT32_MAX marks a frozen count, which never changes.
static inline bool increment(uint32_t *count, bool shared) {
    if (SAL_UNLIKELY(shared)) return share_count(count);
    if (*count == UINT32_MAX) return true;
    if (*count == UINT32_MAX - 1) return sal_rt_set_trap(1);
    ++*count;
    return true;
}

// Give up one owner. True means it was the last, and the caller must free.
static inline bool last_reference(Block *block) {
    if (SAL_UNLIKELY(is_shared(block))) return last_shared_owner(&block->references, 1);
    return block->references != UINT32_MAX && !--block->references;
}

// Aliases count the owners of a handle beyond the first.
static inline bool last_alias(uint32_t *aliases, bool shared) {
    if (SAL_UNLIKELY(shared)) return last_shared_owner(aliases, 0);
    if (!*aliases) return true;
    if (*aliases != UINT32_MAX) --*aliases;
    return false;
}
