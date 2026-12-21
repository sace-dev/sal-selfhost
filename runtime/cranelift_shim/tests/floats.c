#include "sal_clif.h"
#include <assert.h>
#include <math.h>
#include <string.h>
int main(void) {
    const uint8_t name[] = "sum";
    int64_t m = sal_clif_module_new(), kinds[] = {SAL_CLIF_F32, SAL_CLIF_F64};
    int64_t f = sal_clif_fn_begin_typed(m, name, 3, kinds, 2, SAL_CLIF_I64);
    assert(f > 0);
    int64_t x = sal_clif_fn_param(f, 0), y = sal_clif_fn_param(f, 1);
    int64_t z = sal_clif_float_op(f, SAL_CLIF_FADD, 1, x, y);
    int64_t v = sal_clif_int_cast(f, -64, 0, 8, 1, z);
    assert(sal_clif_return(f, 1, v) > 0 && sal_clif_fn_end(f) > 0);
    f = sal_clif_fn_begin(m, (const uint8_t *)"w", 1, 1, SAL_CLIF_I64);
    int64_t param = sal_clif_fn_param(f, 0);
    int64_t args[] = {sal_clif_float_op(f, SAL_CLIF_I64_TO_FLOAT, 0, param, 0),
                      sal_clif_const_f64(f, 2.5)};
    v = sal_clif_call(f, name, 3, args, 2);
    assert(sal_clif_return(f, 1, v) > 0 && sal_clif_fn_end(f) > 0);
    assert(sal_clif_finalize(m) > 0);
    int64_t a = 40, result, trap;
    assert(sal_clif_run_i64(m, (const uint8_t *)"w", 1, &a, 1, &result, &trap) == 0);
    assert(result == 42 && !trap);
    float first = 1.0f;
    double second[] = {127.0, NAN, INFINITY, -130.0, 126.8};
    args[0] = 0;
    memcpy(args, &first, sizeof(first));
    for (int i = 0; i < 5; ++i) {
        memcpy(args + 1, &second[i], sizeof(double));
        int64_t expected = i == 4 ? 0 : SAL_CLIF_CAST;
        assert(sal_clif_run_i64(m, name, 3, args, 2, &result, &trap) == expected);
        assert(trap == expected && result == (expected ? 0 : 127));
    }
    assert(sal_clif_module_free(m) > 0);
}
