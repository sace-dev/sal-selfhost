#include "../../runtime/c_shim/sal_rt.h"
#include <inttypes.h>
#include <stdio.h>

#if SAL_RUNG == 1
extern int64_t sal_fn_kernels_3a_3aarith_3a_3acheckedAddI64(int64_t left, int64_t right);
#elif SAL_RUNG == 2
#define probe sal_fn_probe_3a_3aparseProbe
extern int64_t probe(int64_t source);
#else
#define probe sal_fn_probe_3a_3acheckProbe
extern int64_t probe(int64_t source);
#endif

int main(int count, char **arguments) {
    sal_rt_cli_init(count, arguments);
#if SAL_RUNG == 1
    int64_t diagnostics = sal_fn_kernels_3a_3aarith_3a_3acheckedAddI64(17, 25) != 42;
#else
    int64_t source = sal_rt_fs_read_file(sal_rt_cli_argv(1));
    int64_t diagnostics = source && sal_rt_str_len(source) ? probe(source) : -1;
#endif
    int64_t trap = sal_rt_take_arith_error();
    sal_rt_reset_runtime();
    printf("rung %d: diagnostics=%" PRId64 " trap=%" PRId64 "\n", SAL_RUNG, diagnostics, trap);
    return diagnostics != 0 || trap != 0;
}
