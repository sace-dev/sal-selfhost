#ifndef SAL_RT_FREEZE_H
#define SAL_RT_FREEZE_H
#include <stdint.h>

// The owner makes no runtime calls until all readers join. Fresh threads
// borrow its snapshot until their own reset. Never export worker handles.
// The result is NULL if the owner called sal_rt_share_promote or cloned a
// shared value since its last reset: others may change those counts meanwhile.
typedef struct SalSnapshot SalSnapshot;
const SalSnapshot *sal_rt_freeze_immortal(void);
void sal_rt_attach_immortal(const SalSnapshot *snapshot);
void sal_rt_thaw_immortal(void);

// For tables that many threads write, each its own part. The owner extends a
// list by elements it leaves unset. A thread that borrows the list copies those
// of its own list from `first` on over them, from `start` on.
int64_t sal_rt_list_extend(int64_t handle, int64_t count);
int64_t sal_rt_list_fill(int64_t handle, int64_t start, int64_t source, int64_t first);

#ifndef SAL_RT_CHECKED_SLOTS
// Begin only on a fresh reader. Reset after copying and dropping all outputs.
void sal_rt_worker_arena_begin(void);
void sal_rt_worker_arena_reset(void);

// A header parser transfers exclusive ownership of its pointer-based
// allocations to the coordinator. Checked slots instead stay on the owner.
typedef struct SalTransfer SalTransfer;
// After all readers join, retain borrowed inputs until this isolated
// compilation arena resets. Adopted outputs may reference these inputs.
void sal_rt_pin_immortal(void);
SalTransfer *sal_rt_detach_arenas(void);
void sal_rt_adopt_arenas(SalTransfer *transfer);
#else
static inline void sal_rt_worker_arena_begin(void) {}
static inline void sal_rt_worker_arena_reset(void) {}
#endif
#endif
