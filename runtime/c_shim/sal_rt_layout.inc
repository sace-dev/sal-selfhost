// What generated code knows about lists and boxes. backends/llvm/element_reads.sal
// has the same numbers, and tests/native/list_reads.py compares the two.
#include <stddef.h>
_Static_assert(sizeof(Block) == 6 * 8, "blockWords");
_Static_assert(offsetof(Block, data) == 16 && sizeof(((Block *)0)->data) == 8, "data");
_Static_assert(offsetof(Block, length) == 24 && sizeof(((Block *)0)->length) == 8, "length");
_Static_assert(offsetof(Block, width) == 32 && sizeof(((Block *)0)->width) == 8, "width");
_Static_assert(offsetof(Block, references) == 40 && sizeof(((Block *)0)->references) == 4, "references");
_Static_assert(offsetof(Block, kind) == 44 && sizeof(((Block *)0)->kind) == 1, "kind");
_Static_assert(offsetof(Block, flags) == 46 && sizeof(((Block *)0)->flags) == 1, "flags");
_Static_assert(SAL_FLAG_SHARED == 4, "sharedFlag");
_Static_assert(sizeof(Buffer) == 16 && offsetof(Buffer, capacity) == 0, "bufferBack");
_Static_assert(STRING == 0 && LIST == 1 && OWN == 4, "listKind and ownKind");

// A handle names a cell if this mask leaves only its low bit. Checked slots have
// no cells, so there the mask leaves nothing and each read asks the runtime.
extern const uint64_t sal_rt_cell_mask;
#ifdef SAL_RT_CHECKED_SLOTS
const uint64_t sal_rt_cell_mask = 0;
#else
_Static_assert(offsetof(Cell, block) == 0 && _Alignof(Cell) == 8, "cellTag");
_Static_assert(offsetof(Cell, aliases) == 8 && sizeof(((Cell *)0)->aliases) == 4, "aliases");
const uint64_t sal_rt_cell_mask = UINT64_C(1) << 63 | 1;
#endif

// The address of an element, or NULL where sal_rt_list_get would set a trap. It
// writes nothing, not even the trap: generated code declares it memory(read).
const void *sal_rt_list_peek(int64_t handle, int64_t index, int64_t width);
const void *SAL_NOINLINE sal_rt_list_peek(int64_t handle, int64_t index, int64_t width) {
    Block *block = handle > 0 ? lookup(handle) : NULL;
    if (!block || block->kind != LIST || !holds_element(block, index, width)) return NULL;
    return (const char *)block->data + (size_t)index * (size_t)width;
}
