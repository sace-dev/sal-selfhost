#include "sal_clif.h"
#include <assert.h>
#include <stddef.h>
#include <string.h>
typedef int64_t Word;
#define NAME(s) (const uint8_t *)(s), (Word)strlen(s)
#define OK(cmd) assert((cmd) > 0)
#define BEGIN(m, s, n) sal_clif_fn_begin(m, NAME(s), n, SAL_CLIF_I64)
#define CONST(f, x) sal_clif_const_i64(f, x)
#define BIN(f, op, a, b) sal_clif_int_binop(f, SAL_CLIF_##op, 64, 1, a, b)
#define CALL(f, s, ...) sal_clif_call(f, NAME(s), (Word[]){__VA_ARGS__}, \
    (Word)(sizeof((Word[]){__VA_ARGS__}) / sizeof(Word)))
#define NEW(f, s) sal_clif_call(f, NAME(s), NULL, 0)

static void finish(Word f, Word result) {
    OK(sal_clif_return(f, 1, result));
    OK(sal_clif_fn_end(f));
}
static void check(Word m, const char *s, Word *args, Word n, Word value, Word code) {
    Word out = -1, trap = -1;
    assert(sal_clif_run_i64(m, NAME(s), args, n, &out, &trap) == code);
    assert(out == value && trap == code);
}
