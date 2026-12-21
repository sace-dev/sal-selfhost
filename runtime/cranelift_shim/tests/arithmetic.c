#include "test.h"
#include <stdio.h>

int main(void) {
    Word m = sal_clif_module_new();
    char name[16];
    for (int i = 1; i <= 21; ++i) {
        snprintf(name, sizeof name, "op%d", i);
        Word f = BEGIN(m, name, 2);
        Word a = sal_clif_fn_param(f, 0), b = sal_clif_fn_param(f, 1);
        finish(f, sal_clif_int_binop(f, i, 64, 1, a, b));
    }
    for (int i = 4; i <= 6; ++i) {
        snprintf(name, sizeof name, "trap%d", i);
        Word f = BEGIN(m, name, 1);
        OK(sal_clif_trap_if(f, sal_clif_fn_param(f, 0), i));
        finish(f, CONST(f, 123));
    }
    Word f = BEGIN(m, "cast", 1);
    finish(f, sal_clif_int_cast(f, 64, 1, 8, 0, sal_clif_fn_param(f, 0)));
    f = BEGIN(m, "neg", 1);
    finish(f, sal_clif_int_unop(f, SAL_CLIF_CHECKED_NEG, 8, 1, sal_clif_fn_param(f, 0)));
    f = BEGIN(m, "rot", 1);
    finish(f, sal_clif_int_binop(f, SAL_CLIF_ROTL, 8, 0, sal_clif_fn_param(f, 0), CONST(f, 1)));
    f = BEGIN(m, "unsigned", 2);
    finish(f, sal_clif_int_binop(f, SAL_CLIF_MUL, 64, 0, sal_clif_fn_param(f, 0), sal_clif_fn_param(f, 1)));
    OK(sal_clif_finalize(m));
    Word expected[] = {0, 14, 10, 24, 6, 0, 14, 10, 24, 0, 14, 14, 48, 3, 48, 3, 0, 1, 0, 0, 1, 1};
    for (int i = 1; i <= 21; ++i) {
        snprintf(name, sizeof name, "op%d", i);
        check(m, name, (Word[]){12, 2}, 2, expected[i], 0);
    }
    check(m, "op1", (Word[]){INT64_MAX, 1}, 2, 0, 1);
    check(m, "op2", (Word[]){INT64_MIN, 1}, 2, 0, 1);
    check(m, "op3", (Word[]){INT64_MIN, -1}, 2, 0, 1);
    check(m, "op4", (Word[]){INT64_MIN, -1}, 2, 0, 1);
    check(m, "op5", (Word[]){INT64_MIN, -1}, 2, 0, 1);
    check(m, "op4", (Word[]){42, 0}, 2, 0, 2);
    check(m, "op5", (Word[]){42, 0}, 2, 0, 2);
    check(m, "op6", (Word[]){INT64_MAX, 1}, 2, INT64_MIN, 0);
    check(m, "op12", (Word[]){1, -1}, 2, 0, 1);
    check(m, "op15", (Word[]){1, 64}, 2, 0, 1);
    check(m, "unsigned", (Word[]){-1, 2}, 2, 0, 1);
    check(m, "cast", (Word[]){-1}, 1, 0, 3);
    check(m, "cast", (Word[]){256}, 1, 0, 3);
    check(m, "cast", (Word[]){255}, 1, 255, 0);
    check(m, "neg", (Word[]){-128}, 1, 0, 1);
    check(m, "rot", (Word[]){129}, 1, 3, 0);
    for (int i = 4; i <= 6; ++i) {
        snprintf(name, sizeof name, "trap%d", i);
        check(m, name, (Word[]){1}, 1, 0, i);
        check(m, name, (Word[]){0}, 1, 123, 0);
    }
    OK(sal_clif_module_free(m));
}
