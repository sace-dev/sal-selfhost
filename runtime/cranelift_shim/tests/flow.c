#include "test.h"

static void factorial(Word m) {
    Word f = BEGIN(m, "fact", 1);
    Word n = sal_clif_fn_param(f, 0), one = CONST(f, 1);
    Word base = sal_clif_block_new(f), recur = sal_clif_block_new(f);
    OK(sal_clif_brif(f, BIN(f, LE, n, one), base, recur));
    OK(sal_clif_block_switch(f, base));
    OK(sal_clif_return(f, 1, one));
    OK(sal_clif_block_switch(f, recur));
    Word next = BIN(f, SUB, n, one);
    Word smaller = CALL(f, "fact", next);
    finish(f, BIN(f, MUL, n, smaller));
}

static void loop(Word m) {
    Word f = BEGIN(m, "sum", 1);
    Word entry = sal_clif_block_new(f), test = sal_clif_block_new(f);
    Word body = sal_clif_block_new(f), done = sal_clif_block_new(f);
    Word count = sal_clif_slot_new(f, SAL_CLIF_I64), acc = sal_clif_slot_new(f, SAL_CLIF_I64);
    OK(sal_clif_block_switch(f, entry));
    OK(sal_clif_slot_store(f, count, sal_clif_fn_param(f, 0)));
    OK(sal_clif_slot_store(f, acc, CONST(f, 0)));
    OK(sal_clif_jump(f, test));
    OK(sal_clif_block_switch(f, test));
    Word i = sal_clif_slot_load(f, count);
    OK(sal_clif_brif(f, i, body, done));
    OK(sal_clif_block_switch(f, body));
    Word total = BIN(f, ADD, sal_clif_slot_load(f, acc), i);
    OK(sal_clif_slot_store(f, acc, total));
    OK(sal_clif_slot_store(f, count, BIN(f, SUB, i, CONST(f, 1))));
    OK(sal_clif_jump(f, test));
    OK(sal_clif_block_seal(f, test));
    OK(sal_clif_block_switch(f, done));
    finish(f, sal_clif_slot_load(f, acc));
}
int main(void) {
    Word m = sal_clif_module_new();
    Word f = BEGIN(m, "main", 1);
    assert(sal_clif_finalize(f) < 0);
    assert(sal_clif_fn_param(f, 1) == SAL_CLIF_INVALID);
    assert(sal_clif_last_error_code(m) == SAL_CLIF_INVALID);
    Word n = sal_clif_fn_param(f, 0);
    Word result = CALL(f, "sum", n);
    finish(f, CALL(f, "fact", result));
    assert(sal_clif_const_i64(f, 0) < 0);
    assert(sal_clif_finalize(m) == SAL_CLIF_STATE);
    factorial(m);
    loop(m);
    OK(sal_clif_finalize(m));
    Word x = 3;
    check(m, "main", &x, 1, 720, 0);
    x = 10;
    check(m, "sum", &x, 1, 55, 0);
    check(m, "main", &x, 1, 0, SAL_CLIF_OVERFLOW);
    x = 0;
    check(m, "main", &x, 1, 1, 0);
    OK(sal_clif_module_free(m));
    assert(sal_clif_module_free(m) < 0);
}
