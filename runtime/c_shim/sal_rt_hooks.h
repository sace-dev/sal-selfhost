#ifndef SAL_RT_HOOKS_H
#define SAL_RT_HOOKS_H
#include <stdint.h>

typedef void (*SalValueHook)(void *address);
// Install on a fresh box or empty collection. Boxes and lists take ownership,
// maps retain borrowed values. Detach retains the copy, final release drops it.
void sal_rt_set_hooks(int64_t handle, SalValueHook retain, SalValueHook drop);
void sal_rt_retain_value(void *address);
void sal_rt_drop_value(void *address);
#endif
