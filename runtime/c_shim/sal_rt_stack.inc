// Stacks for fibers. The page below each one is never mapped in, so a stack
// that overflows faults instead of writing over other memory.
#include <sys/mman.h>

// Lies at the top of its stack.
typedef struct FiberStack {
    struct FiberStack *next;
    BorrowRing borrows;
} FiberStack;

// Sanitizers make frames larger.
#if defined(SAL_ADDRESS_SANITIZER) || defined(SAL_THREAD_SANITIZER)
enum { DEFAULT_STACK_BYTES = 256 * 1024 };
#else
enum { DEFAULT_STACK_BYTES = 64 * 1024 };
#endif
enum { LEAST_STACK_BYTES = 16 * 1024, MOST_STACK_BYTES = 1024 * 1024 * 1024, MOST_CACHED_STACKS = 64, KEPT_STACKS = 4 };
static size_t stack_bytes, guard_bytes; // Fixed while workers run.

typedef struct {
    FiberStack *first;
    int count;
    bool used; // Some fiber gave back its stack since the last trim.
} StackCache;

static int64_t number_from_environment(const char *name, int64_t least, int64_t most, int64_t otherwise) {
    const char *text = getenv(name);
    char *end;
    long long number = text ? strtoll(text, &end, 10) : 0;
    return text && end != text && !*end && number >= least && number <= most ? number : otherwise;
}

static void size_stacks(void) {
    guard_bytes = (size_t)sysconf(_SC_PAGESIZE);
    size_t bytes = (size_t)number_from_environment("SAL_FIBER_STACK_BYTES", LEAST_STACK_BYTES,
                                                   MOST_STACK_BYTES, DEFAULT_STACK_BYTES);
    stack_bytes = (bytes + guard_bytes - 1) / guard_bytes * guard_bytes;
}

static char *stack_bottom(FiberStack *stack) { return (char *)(stack + 1) - stack_bytes; }

static FiberStack *map_stack(void) {
    char *memory = mmap(NULL, stack_bytes + guard_bytes, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (memory == MAP_FAILED) return NULL;
    if (mprotect(memory + guard_bytes, stack_bytes, PROT_READ | PROT_WRITE)) {
        munmap(memory, stack_bytes + guard_bytes);
        return NULL;
    }
    return (FiberStack *)(void *)(memory + guard_bytes + stack_bytes) - 1;
}

static void unmap_stack(FiberStack *stack) {
    munmap(stack_bottom(stack) - guard_bytes, stack_bytes + guard_bytes);
}

static FiberStack *take_stack(StackCache *cache) {
    FiberStack *stack = cache->first;
    if (!stack) return map_stack();
    cache->first = stack->next;
    --cache->count;
    return stack;
}

static void give_stack(StackCache *cache, FiberStack *stack) {
    if (cache->count == MOST_CACHED_STACKS) {
        unmap_stack(stack);
        return;
    }
    stack->next = cache->first;
    cache->first = stack;
    ++cache->count;
    cache->used = true;
}

// For a worker that ran out of work, as it would cost too much after each fiber.
// Those that stay keep their top page, which holds the links and is used first.
static void trim_stacks(StackCache *cache) {
#ifdef __APPLE__
    const int unused = MADV_FREE; // Still counts as resident until memory runs low.
#else
    const int unused = MADV_DONTNEED;
#endif
    cache->used = false;
    while (cache->count > KEPT_STACKS) unmap_stack(take_stack(cache));
    if (stack_bytes == guard_bytes) return;
    for (FiberStack *stack = cache->first; stack; stack = stack->next)
        madvise(stack_bottom(stack), stack_bytes - guard_bytes, unused);
}

static void clear_stacks(StackCache *cache) {
    while (cache->first) unmap_stack(take_stack(cache));
}
