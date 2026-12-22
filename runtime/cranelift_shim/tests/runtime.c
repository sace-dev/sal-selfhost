#include "test.h"
int main(void) {
    Word m = sal_clif_module_new();
    assert(sal_clif_declare_runtime(m, NAME("sal_rt_list_get"), 1, 1) < 0);
    OK(sal_clif_declare_runtime(m, NAME("sal_rt_list_get"), 2, 1));
    OK(sal_clif_declare_runtime(m, NAME("sal_rt_own_scrub"), 1, SAL_CLIF_VOID));
    OK(sal_clif_declare_runtime(m, NAME("sal_rt_dec_to_f64"), 1, SAL_CLIF_F64));

    Word f = BEGIN(m, "list", 0);
    Word zero = CONST(f, 0), one = CONST(f, 1), answer = CONST(f, 42);
    Word list = NEW(f, "sal_rt_list_new");
    OK(CALL(f, "sal_rt_list_push_unique", list, answer));
    Word copy = CALL(f, "sal_rt_list_clone", list);
    OK(CALL(f, "sal_rt_list_set", copy, zero, one));
    Word value = CALL(f, "sal_rt_list_get", list, zero);
    OK(CALL(f, "sal_rt_list_drop_direct", list));
    OK(CALL(f, "sal_rt_list_drop", copy));
    Word own = CALL(f, "sal_rt_own_new", one);
    OK(CALL(f, "sal_rt_own_set_word", own, zero, value));
    Word alias = CALL(f, "sal_rt_own_clone", own);
    OK(CALL(f, "sal_rt_own_scrub", own));
    OK(CALL(f, "sal_rt_own_drop", own));
    value = CALL(f, "sal_rt_own_get_word", alias, zero);
    OK(CALL(f, "sal_rt_own_drop", alias));
    Word map = NEW(f, "sal_rt_map_new");
    OK(CALL(f, "sal_rt_map_set", map, one, value));
    value = CALL(f, "sal_rt_map_get", map, one);
    OK(CALL(f, "sal_rt_map_drop", map));
    finish(f, value);

    f = BEGIN(m, "text", 1);
    Word ptr = sal_clif_fn_param(f, 0);
    Word str = CALL(f, "sal_rt_str_from_utf8", ptr, CONST(f, 3));
    Word buf = CALL(f, "sal_rt_bytes_from_str", str);
    zero = CONST(f, 0);
    Word same = CALL(f, "sal_rt_bytes_from_str", str);
    value = CALL(f, "sal_rt_bytes_eq", buf, same);
    OK(sal_clif_trap_if(f, BIN(f, EQ, value, zero), SAL_CLIF_ASSERT));
    OK(CALL(f, "sal_rt_bytes_set", same, CONST(f, 2), zero));
    value = CALL(f, "sal_rt_bytes_eq", buf, same);
    OK(sal_clif_trap_if(f, BIN(f, NE, value, zero), SAL_CLIF_ASSERT));
    OK(CALL(f, "sal_rt_bytes_drop", same));
    value = CALL(f, "sal_rt_bytes_get", buf, CONST(f, 1));
    OK(CALL(f, "sal_rt_secret_scrub_bytes", buf));
    OK(CALL(f, "sal_rt_bytes_drop", buf));
    OK(CALL(f, "sal_rt_secret_scrub_str", str));
    OK(CALL(f, "sal_rt_str_drop", str));
    finish(f, value);

    f = BEGIN(m, "dec", 1);
    Word x = CALL(f, "sal_rt_dec_from_str", sal_clif_fn_param(f, 0), CONST(f, 4));
    Word y = CALL(f, "sal_rt_dec_from_f64", sal_clif_const_f64(f, 1.5));
    Word sum = CALL(f, "sal_rt_dec_add", x, y);
    Word dbl = CALL(f, "sal_rt_dec_to_f64", sum);
    OK(CALL(f, "sal_rt_dec_drop", x));
    OK(CALL(f, "sal_rt_dec_drop", y));
    OK(CALL(f, "sal_rt_dec_drop", sum));
    finish(f, sal_clif_float_op(f, SAL_CLIF_FLOAT_TO_I64, 1, dbl, 0));

    f = BEGIN(m, "ordered", 0);
    one = CONST(f, 1), answer = CONST(f, 42);
    Word set = NEW(f, "sal_rt_set_new"), queue = NEW(f, "sal_rt_queue_new");
    value = CALL(f, "sal_rt_set_insert", set, answer);
    value = CALL(f, "sal_rt_queue_push", queue, value);
    copy = CALL(f, "sal_rt_queue_clone", queue);
    OK(CALL(f, "sal_rt_queue_push", queue, CALL(f, "sal_rt_set_insert", set, answer)));
    OK(CALL(f, "sal_rt_queue_pop", queue));
    value = BIN(f, ADD, CALL(f, "sal_rt_queue_peek", queue), CALL(f, "sal_rt_queue_pop", copy));
    value = BIN(f, ADD, value, CALL(f, "sal_rt_set_get_at", set, CONST(f, 0)));
    OK(CALL(f, "sal_rt_set_drop", set));
    OK(CALL(f, "sal_rt_queue_drop", queue));
    OK(CALL(f, "sal_rt_queue_drop", copy));
    finish(f, value);

    f = BEGIN(m, "empty", 0);
    finish(f, CALL(f, "sal_rt_queue_pop", NEW(f, "sal_rt_queue_new")));

    f = BEGIN(m, "live", 0);
    finish(f, NEW(f, "sal_rt_live_allocations"));
    f = BEGIN(m, "bad", 0);
    Word bad = CALL(f, "sal_rt_list_get", CONST(f, 9999), CONST(f, 0));
    OK(sal_clif_trap_if(f, sal_clif_const_bool(f, 1), SAL_CLIF_ASSERT));
    finish(f, bad);
    OK(sal_clif_finalize(m));
    check(m, "list", NULL, 0, 42, 0);
    check(m, "text", (Word[]){(intptr_t)"abc"}, 1, 'b', 0);
    check(m, "dec", (Word[]){(intptr_t)"40.5"}, 1, 42, 0);
    check(m, "ordered", NULL, 0, 43, 0);
    check(m, "bad", NULL, 0, 0, SAL_CLIF_OVERFLOW);
    check(m, "live", NULL, 0, 0, 0);
    check(m, "empty", NULL, 0, 0, SAL_CLIF_OVERFLOW);
    OK(sal_clif_module_free(m));
}
