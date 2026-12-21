#include "../../c_shim/sal_rt.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

extern _Thread_local int sal_test_scrubbed, sal_dev_test_scrubbed;
#if ARITY == 0
extern int64_t SAL_ENTRY(void);
#define INVOKE() SAL_ENTRY()
#elif ARITY == 1
extern int64_t SAL_ENTRY(int64_t);
#define INVOKE() SAL_ENTRY(arguments[0])
#elif ARITY == 2
extern int64_t SAL_ENTRY(int64_t, int64_t);
#define INVOKE() SAL_ENTRY(arguments[0], arguments[1])
#elif ARITY == 3
extern int64_t SAL_ENTRY(int64_t, int64_t, int64_t);
#define INVOKE() SAL_ENTRY(arguments[0], arguments[1], arguments[2])
#else
#error "expected up to three arguments"
#endif

// Exercise the same sticky invalid-handle fault a native bridge can return.
int64_t nativeInvalidHandle(void) { return sal_rt_own_data(0); }

int main(int count, char **values) {
    if (count != ARITY + 1) return 2;
#if ARITY > 0
    int64_t arguments[ARITY];
    for (int index = 0; index < ARITY; ++index) {
        char *end = NULL;
        errno = 0;
        arguments[index] = strtoll(values[index + 1], &end, 10);
        if (errno || *end || end == values[index + 1]) return 2;
    }
#else
    (void)values;
#endif
    int64_t result = INVOKE();
    int64_t trap = sal_rt_take_arith_error();
    int64_t live = sal_rt_live_allocations();
    int64_t strings = sal_rt_live_strings();
    fprintf(stderr, "result=%" PRId64 " trap=%" PRId64 " scrubbed=%d "
            "live_allocations=%" PRId64 " live_strings=%" PRId64 "\n",
            result, trap, sal_test_scrubbed && sal_dev_test_scrubbed, live, strings);
    sal_rt_reset_runtime();
    return live || strings;
}
