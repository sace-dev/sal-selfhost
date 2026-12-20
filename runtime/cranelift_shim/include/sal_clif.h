#ifndef SAL_CLIF_H
#define SAL_CLIF_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Frozen word ABI. Handles are thread-affine, positive and scoped to their
 * owner. Non-run commands return a positive handle/success or a negative
 * error. Read last_error_code(0) or last_error() for the last thread error.
 * Names are borrowed, nonempty UTF-8 without NUL; lengths count bytes.
 * Arrays are borrowed and may be NULL only at length zero. Trusted code only:
 * pointers passed to runtime hooks must remain valid for the entire call. */
enum sal_clif_error { SAL_CLIF_INVALID=-1, SAL_CLIF_STATE=-2, SAL_CLIF_JIT=-3 };
enum sal_clif_kind {
    SAL_CLIF_VOID=0, SAL_CLIF_I64=1, SAL_CLIF_F64=2, SAL_CLIF_I32=3,
    SAL_CLIF_F32=4, SAL_CLIF_I8=5, SAL_CLIF_I16=6, SAL_CLIF_I1=7
};
enum sal_clif_binop {
    SAL_CLIF_ADD=1, SAL_CLIF_SUB=2, SAL_CLIF_MUL=3, SAL_CLIF_DIV=4, SAL_CLIF_REM=5,
    SAL_CLIF_WRAPPING_ADD=6, SAL_CLIF_WRAPPING_SUB=7, SAL_CLIF_WRAPPING_MUL=8,
    SAL_CLIF_BIT_AND=9, SAL_CLIF_BIT_OR=10, SAL_CLIF_BIT_XOR=11,
    SAL_CLIF_SHL=12, SAL_CLIF_SHR=13, SAL_CLIF_ROTL=14, SAL_CLIF_ROTR=15,
    SAL_CLIF_EQ=16, SAL_CLIF_NE=17, SAL_CLIF_LT=18, SAL_CLIF_LE=19,
    SAL_CLIF_GT=20, SAL_CLIF_GE=21
};
enum sal_clif_unop {
    SAL_CLIF_CHECKED_NEG=1, SAL_CLIF_BIT_NOT=2, SAL_CLIF_POP_COUNT=3,
    SAL_CLIF_CLZ=4, SAL_CLIF_CTZ=5, SAL_CLIF_BOOL_NOT=6
};
enum sal_clif_float {
    SAL_CLIF_FADD=1, SAL_CLIF_FSUB=2, SAL_CLIF_FMUL=3, SAL_CLIF_FDIV=4,
    SAL_CLIF_FNEG=5, SAL_CLIF_FEQ=6, SAL_CLIF_FNE=7, SAL_CLIF_FLT=8,
    SAL_CLIF_FLE=9, SAL_CLIF_FGT=10, SAL_CLIF_FGE=11, SAL_CLIF_SQRT=12,
    SAL_CLIF_ABS=13, SAL_CLIF_FLOOR=14, SAL_CLIF_CEIL=15, SAL_CLIF_TRUNC=16,
    SAL_CLIF_MIN=17, SAL_CLIF_MAX=18,
    SAL_CLIF_I64_TO_FLOAT=19, SAL_CLIF_U64_TO_FLOAT=20,
    SAL_CLIF_FLOAT_TO_I64=21, SAL_CLIF_FLOAT_TO_U64=22,
    SAL_CLIF_FLOAT_BITS=23, SAL_CLIF_FLOAT_FROM_BITS=24
};
enum sal_clif_trap {
    SAL_CLIF_OVERFLOW=1, SAL_CLIF_DIV_ZERO=2, SAL_CLIF_CAST=3,
    SAL_CLIF_CONTRACT=4, SAL_CLIF_BOUNDS=5, SAL_CLIF_ASSERT=6
};

int64_t sal_clif_module_new(void);
int64_t sal_clif_module_free(int64_t module_id);
int64_t sal_clif_last_error(void);
int64_t sal_clif_last_error_code(int64_t module_id);
/* All parameters use i64 words. Only registered runtime signatures accepted.
 * Begin selects an implicit entry. A first switch also supports a named entry.
 * Parameter indices are zero-based. Seal after the last incoming edge. */
int64_t sal_clif_declare_runtime(int64_t module_id, const uint8_t *name,
    int64_t name_len, int64_t arg_count, int64_t ret_kind);
int64_t sal_clif_fn_begin(int64_t module_id, const uint8_t *name,
    int64_t name_len, int64_t param_count, int64_t ret_kind);
/* Optional typed form. run_i64 uses IEEE bits for float arguments (f32 in low bits).
 * Begin typed callees before emitting calls to them. */
int64_t sal_clif_fn_begin_typed(int64_t module_id, const uint8_t *name, int64_t name_len,
    const int64_t *param_kinds, int64_t param_count, int64_t ret_kind);
int64_t sal_clif_fn_param(int64_t fn_id, int64_t index);
int64_t sal_clif_fn_end(int64_t fn_id);
int64_t sal_clif_finalize(int64_t module_id);
/* 0 success, 1..6 sticky trap (result zero), negative internal error.
 * Outputs must be distinct writable words. Float results carry IEEE bits. */
int64_t sal_clif_run_i64(int64_t module_id, const uint8_t *name, int64_t name_len,
    const int64_t *args, int64_t arg_count, int64_t *out_result, int64_t *out_trap_code);

int64_t sal_clif_block_new(int64_t fn_id);
int64_t sal_clif_block_switch(int64_t fn_id, int64_t block_id);
int64_t sal_clif_block_seal(int64_t fn_id, int64_t block_id);
int64_t sal_clif_slot_new(int64_t fn_id, int64_t type_kind);
int64_t sal_clif_slot_load(int64_t fn_id, int64_t slot_id);
int64_t sal_clif_slot_store(int64_t fn_id, int64_t slot_id, int64_t val_id);
int64_t sal_clif_jump(int64_t fn_id, int64_t target_block);
int64_t sal_clif_brif(int64_t fn_id, int64_t cond_val, int64_t then_block, int64_t else_block);
int64_t sal_clif_return(int64_t fn_id, int64_t has_val, int64_t val_id);
int64_t sal_clif_trap_if(int64_t fn_id, int64_t cond_val, int64_t trap_code);

int64_t sal_clif_const_i64(int64_t fn_id, int64_t value);
int64_t sal_clif_const_f64(int64_t fn_id, double value);
int64_t sal_clif_const_bool(int64_t fn_id, int64_t value);
/* Widths: 1/8/16/32/64; flags: 0/1. Unary float operations ignore rhs. */
int64_t sal_clif_int_binop(int64_t fn_id, int64_t op_tag, int64_t width_bits,
    int64_t is_signed, int64_t lhs, int64_t rhs);
int64_t sal_clif_int_unop(int64_t fn_id, int64_t op_tag, int64_t width_bits,
    int64_t is_signed, int64_t operand);
/* For mixed casts only, -32 and -64 denote f32 and f64; ignore their sign flags. */
int64_t sal_clif_int_cast(int64_t fn_id, int64_t from_bits, int64_t from_signed,
    int64_t to_bits, int64_t to_signed, int64_t val_id);
int64_t sal_clif_float_op(int64_t fn_id, int64_t op_tag, int64_t is_f64,
    int64_t lhs, int64_t rhs);
int64_t sal_clif_call(int64_t fn_id, const uint8_t *callee, int64_t callee_len,
    const int64_t *arg_vals, int64_t arg_count);
#ifdef __cplusplus
}
#endif
#endif
