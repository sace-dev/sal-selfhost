#ifndef SAL_RT_H
#define SAL_RT_H
#include <stdint.h>
#include "sal_rt_hooks.h"
#include "sal_rt_own.h"
#include "sal_rt_ordered.h"
#include "sal_rt_cow.h"
#include "sal_rt_host.h"
#include "sal_rt_share.h"
#include "sal_rt_fiber.h"
#include "sal_rt_reactor.h"

// 64-bit native bootstrap ABI. Address words are intptr_t round trips;
// callers pass live handles and valid spans of the stated lengths. Data views
// last until mutation or release, except inline string data (32 borrows at once per fiber).
_Static_assert(sizeof(intptr_t) == sizeof(int64_t), "64-bit runtime required");

int64_t sal_rt_set_trap(int64_t code);
int64_t sal_rt_has_arith_error(void);
int64_t sal_rt_set_arith_error(void);
int64_t sal_rt_take_arith_error(void);
void sal_rt_abort_on_trap(void);
int64_t sal_rt_live_allocations(void);
int64_t sal_rt_live_strings(void);
int64_t sal_rt_handle_release(int64_t handle, int64_t keep);
void sal_rt_reset_runtime(void);
int64_t sal_rt_str_from_utf8(int64_t pointer, int64_t length);
int64_t sal_rt_str_from_utf8_owned(int64_t pointer, int64_t length);
int64_t sal_rt_str_clone(int64_t handle);
int64_t sal_rt_str_len(int64_t handle);
int64_t sal_rt_str_data(int64_t handle);
int64_t sal_rt_str_byte_at(int64_t handle, int64_t index);
int64_t sal_rt_str_slice(int64_t handle, int64_t start, int64_t end);
int64_t sal_rt_str_concat(int64_t left, int64_t right);
int64_t sal_rt_str_eq(int64_t left, int64_t right);
int64_t sal_rt_str_equals(int64_t left, int64_t right);
int64_t sal_rt_str_lt(int64_t left, int64_t right);
int64_t sal_rt_hash_init(void);
int64_t sal_rt_hash_mix(int64_t accumulator, int64_t word);
int64_t sal_rt_io_print_i64(int64_t value);
int64_t sal_rt_io_print_str(int64_t handle);
void sal_rt_zeroize_mem(int64_t pointer, int64_t length);
void sal_rt_secret_scrub_str(int64_t handle);
void sal_rt_secret_scrub_bytes(int64_t handle);

int64_t sal_rt_list_new_words(int64_t count);
int64_t sal_rt_list_new(void);
int64_t sal_rt_list_clone(int64_t handle);
int64_t sal_rt_list_retain(int64_t handle);
int64_t sal_rt_list_drop(int64_t handle);
int64_t sal_rt_list_len(int64_t handle);
int64_t sal_rt_list_ref_count(int64_t handle);
int64_t sal_rt_list_rc(int64_t handle);
int64_t sal_rt_list_drop_direct(int64_t handle);
int64_t sal_rt_list_push_words(int64_t handle, const int64_t *words, const uint8_t *kinds);
int64_t sal_rt_list_get_words(int64_t handle, int64_t index, int64_t *output);
int64_t sal_rt_list_push(int64_t handle, int64_t value);
int64_t sal_rt_list_push_unique(int64_t handle, int64_t value);
int64_t sal_rt_list_get(int64_t handle, int64_t index);
int64_t sal_rt_list_slot(int64_t handle, int64_t index, int64_t width);
int64_t sal_rt_list_edit_slot(int64_t handle, int64_t index, int64_t width);
int64_t sal_rt_list_append_slot(int64_t handle, int64_t width);
int64_t sal_rt_list_set(int64_t handle, int64_t index, int64_t value);
int64_t sal_rt_map_new(void);
int64_t sal_rt_map_clone(int64_t handle);
int64_t sal_rt_map_retain(int64_t handle);
int64_t sal_rt_map_drop(int64_t handle);
int64_t sal_rt_map_len(int64_t handle);
int64_t sal_rt_map_ref_count(int64_t handle);
int64_t sal_rt_map_rc(int64_t handle);
int64_t sal_rt_map_set(int64_t handle, int64_t key, int64_t value);
int64_t sal_rt_map_get(int64_t handle, int64_t key);
int64_t sal_rt_map_has(int64_t handle, int64_t key);
int64_t sal_rt_map_remove(int64_t handle, int64_t key);
int64_t sal_rt_map_key_at(int64_t handle, int64_t index);
int64_t sal_rt_map_val_at(int64_t handle, int64_t index);
int64_t sal_rt_bytes_new(void);
int64_t sal_rt_bytes_drop(int64_t handle);
int64_t sal_rt_bytes_len(int64_t handle);
int64_t sal_rt_bytes_data(int64_t handle);
int64_t sal_rt_bytes_from_slice(const char *source, int64_t size);
int64_t sal_rt_bytes_from_str(int64_t handle);
int64_t sal_rt_bytes_to_str(int64_t handle);
int64_t sal_rt_bytes_get(int64_t handle, int64_t index);
int64_t sal_rt_bytes_set(int64_t handle, int64_t index, int64_t byte);
int64_t sal_rt_bytes_push(int64_t handle, int64_t byte);
int64_t sal_rt_bytes_slice(int64_t handle, int64_t start, int64_t end);
int64_t sal_rt_bytes_append(int64_t destination, int64_t source);
int64_t sal_rt_bytes_eq(int64_t left, int64_t right);
int64_t sal_rt_dec_from_int(int64_t value);
int64_t sal_rt_dec_from_scaled(int64_t mantissa, int64_t scale);
int64_t sal_rt_dec_from_str(const char *text, int64_t length);
int64_t sal_rt_dec_from_f64(double value);
double sal_rt_dec_to_f64(int64_t handle);
int64_t sal_rt_dec_from_u64(int64_t bits);
int64_t sal_rt_dec_to_int(int64_t handle);
int64_t sal_rt_dec_to_u64(int64_t handle);
int64_t sal_rt_dec_add(int64_t left, int64_t right);
int64_t sal_rt_dec_sub(int64_t left, int64_t right);
int64_t sal_rt_dec_mul(int64_t left, int64_t right);
int64_t sal_rt_dec_equals(int64_t left, int64_t right);
int64_t sal_rt_dec_less_than(int64_t left, int64_t right);
int64_t sal_rt_dec_eq(int64_t left, int64_t right);
int64_t sal_rt_dec_lt(int64_t left, int64_t right);
int64_t sal_rt_dec_cmp(int64_t left, int64_t right);
int64_t sal_rt_dec_neg(int64_t handle);
int64_t sal_rt_dec_drop(int64_t handle);
int64_t sal_rt_dec_mantissa(int64_t handle);
int64_t sal_rt_dec_scale(int64_t handle);
int64_t sal_rt_dec_hash(int64_t accumulator, int64_t handle);
int64_t sal_rt_pool_new_bounded(int64_t capacity);
int64_t sal_rt_pool_drop(int64_t handle);
int64_t sal_rt_pool_get(int64_t handle, int64_t key);

void sal_rt_cli_init(int argc, char **argv);
int64_t sal_rt_cli_argc(void);
int64_t sal_rt_cli_argv(int64_t index);
void sal_rt_stderr_print_str(int64_t handle);
void sal_rt_exit(int64_t code);
#endif
