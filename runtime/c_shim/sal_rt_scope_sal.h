#ifndef SAL_RT_SCOPE_SAL_H
#define SAL_RT_SCOPE_SAL_H
#include <stdint.h>
#ifdef SAL_RT_SCOPE_SAL
// Pure-SAL structured concurrency scope ABI (compiled from runtime/sal/scope_abi.sal).
extern void sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeSetOwner(uint64_t, uint64_t);
extern void sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeSetOuter(uint64_t, uint64_t);
extern void sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeAttachChild(uint64_t, uint64_t);
extern void sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeDetachChild(uint64_t, uint64_t);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeChildAcquire(uint64_t);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeChildRelease(uint64_t);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeActiveCount(uint64_t);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeShouldWait(uint64_t);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeMarkCancelled(uint64_t);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeIsCancelled(uint64_t);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopePropagateCancel(uint64_t, uint64_t);
extern int64_t sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeRecordTrap(uint64_t, int64_t);
extern int64_t sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeTrap(uint64_t);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeOuter(uint64_t);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeInner(uint64_t);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeLater(uint64_t);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeOwner(uint64_t);
#define sal_scope_set_owner sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeSetOwner
#define sal_scope_set_outer sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeSetOuter
#define sal_scope_attach_child sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeAttachChild
#define sal_scope_detach_child sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeDetachChild
#define sal_scope_child_acquire sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeChildAcquire
#define sal_scope_child_release sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeChildRelease
#define sal_scope_active_count sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeActiveCount
#define sal_scope_should_wait sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeShouldWait
#define sal_scope_mark_cancelled sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeMarkCancelled
#define sal_scope_is_cancelled sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeIsCancelled
#define sal_scope_propagate_cancel sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopePropagateCancel
#define sal_scope_record_trap sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeRecordTrap
#define sal_scope_trap sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeTrap
#define sal_scope_outer sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeOuter
#define sal_scope_inner sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeInner
#define sal_scope_later sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeLater
#define sal_scope_owner sal_fn_runtime_3a_3asal_3a_3ascope_5fabi_3a_3ascopeOwner
#endif
#ifdef SAL_RT_SCOPE_IMPL
#ifdef SAL_RT_SCOPE_SAL
static inline void scope_init(SalScope *s, SalFiber *o, SalScope *p) {
    sal_scope_set_owner((uint64_t)(uintptr_t)s, (uint64_t)(uintptr_t)o);
    sal_scope_set_outer((uint64_t)(uintptr_t)s, (uint64_t)(uintptr_t)p);
}
static inline void scope_attach_child(SalScope *p, SalScope *c) {
    sal_scope_attach_child((uint64_t)(uintptr_t)p, (uint64_t)(uintptr_t)c);
}
static inline void scope_detach_child(SalScope *p, SalScope *c) {
    sal_scope_detach_child((uint64_t)(uintptr_t)p, (uint64_t)(uintptr_t)c);
}
static inline void scope_child_acquire(SalScope *s) { (void)sal_scope_child_acquire((uint64_t)(uintptr_t)s); }
static inline uint64_t scope_child_release(SalScope *s) { return sal_scope_child_release((uint64_t)(uintptr_t)s); }
static inline bool scope_should_wait(SalScope *s) { return sal_scope_should_wait((uint64_t)(uintptr_t)s) != 0; }
static inline void scope_mark_cancelled(SalScope *s) { (void)sal_scope_mark_cancelled((uint64_t)(uintptr_t)s); }
static inline int64_t scope_is_cancelled(SalScope *s) { return (int64_t)sal_scope_is_cancelled((uint64_t)(uintptr_t)s); }
static inline void scope_record_trap(SalScope *s, int64_t t) { (void)sal_scope_record_trap((uint64_t)(uintptr_t)s, t); }
static inline int64_t scope_trap(SalScope *s) { return sal_scope_trap((uint64_t)(uintptr_t)s); }
static inline SalScope *scope_outer(SalScope *s) { return (SalScope *)(uintptr_t)sal_scope_outer((uint64_t)(uintptr_t)s); }
static inline SalScope *scope_inner(SalScope *s) { return (SalScope *)(uintptr_t)sal_scope_inner((uint64_t)(uintptr_t)s); }
static inline SalScope *scope_later(SalScope *s) { return (SalScope *)(uintptr_t)sal_scope_later((uint64_t)(uintptr_t)s); }
static inline SalFiber *scope_owner(SalScope *s) { return (SalFiber *)(uintptr_t)sal_scope_owner((uint64_t)(uintptr_t)s); }
#else
static inline void scope_init(SalScope *s, SalFiber *o, SalScope *p) { s->owner = o; s->outer = p; }
static inline void scope_attach_child(SalScope *p, SalScope *c) {
    c->later = p->inner;
    if (c->later) c->later->earlier = c;
    p->inner = c;
    atomic_store(&c->cancel_flag, atomic_load(&p->cancel_flag));
}
static inline void scope_detach_child(SalScope *p, SalScope *c) {
    if (c->later) c->later->earlier = c->earlier;
    if (c->earlier) c->earlier->later = c->later;
    else p->inner = c->later;
}
static inline void scope_child_acquire(SalScope *s) { ++s->live; }
static inline uint64_t scope_child_release(SalScope *s) { return --s->live; }
static inline bool scope_should_wait(SalScope *s) { return s->live != 0; }
static inline void scope_mark_cancelled(SalScope *s) { atomic_store(&s->cancel_flag, 1); }
static inline int64_t scope_is_cancelled(SalScope *s) { return s && atomic_load(&s->cancel_flag); }
static inline void scope_record_trap(SalScope *s, int64_t t) { if (!s->trap) s->trap = t; }
static inline int64_t scope_trap(SalScope *s) { return s->trap; }
static inline SalScope *scope_outer(SalScope *s) { return s->outer; }
static inline SalScope *scope_inner(SalScope *s) { return s->inner; }
static inline SalScope *scope_later(SalScope *s) { return s->later; }
static inline SalFiber *scope_owner(SalScope *s) { return s->owner; }
#endif
#endif
#endif
