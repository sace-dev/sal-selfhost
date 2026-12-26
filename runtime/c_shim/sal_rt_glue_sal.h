#ifndef SAL_RT_GLUE_SAL_H
#define SAL_RT_GLUE_SAL_H
#include <stddef.h>
#include <stdint.h>
#ifdef SAL_RT_GLUE_SAL
// Pure-SAL glue ABI (compiled from runtime/sal/glue_abi.sal).
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueHandleEncode(uint64_t generation, uint64_t slot_index);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueHandleSlot(uint64_t handle);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueHandleGeneration(uint64_t handle);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueHandleIsValid(
    uint64_t handle, uint64_t expected_generation, int64_t capacity);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueHandleNextGeneration(uint64_t generation);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueStatusFromErrno(uint64_t errno_value);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueUtf8ValidateBytes(
    uint64_t pointer_address, uint64_t byte_length);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueCStringLength(
    uint64_t pointer_address, uint64_t maximum_length);
extern uint64_t sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueEpochSecondsToCivilPacked(int64_t epoch_seconds);
#define sal_glue_handle_encode sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueHandleEncode
#define sal_glue_handle_slot sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueHandleSlot
#define sal_glue_handle_generation sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueHandleGeneration
#define sal_glue_handle_is_valid sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueHandleIsValid
#define sal_glue_handle_next_generation sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueHandleNextGeneration
#define sal_glue_status_from_errno sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueStatusFromErrno
#define sal_glue_utf8_validate sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueUtf8ValidateBytes
#define sal_glue_c_string_length sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueCStringLength
#define sal_glue_epoch_seconds_to_civil_packed sal_fn_runtime_3a_3asal_3a_3aglue_5fabi_3a_3aglueEpochSecondsToCivilPacked
#else
// Stage-0 seed-only fallback (used only when an older sal3 seed compiles C without sal_rt_glue_sal.o).
static inline uint64_t sal_glue_handle_encode(uint64_t generation, uint64_t slot_index) {
    return ((generation & UINT64_C(0xffffffff)) << 32) | (slot_index & UINT64_C(0xffffffff));
}
static inline uint64_t sal_glue_handle_slot(uint64_t handle) { return handle & UINT64_C(0xffffffff); }
static inline uint64_t sal_glue_handle_generation(uint64_t handle) { return handle >> 32; }
static inline uint64_t sal_glue_c_string_length(uint64_t pointer_address, uint64_t maximum_length) {
    if (!pointer_address) return 0;
    const uint8_t *bytes = (const uint8_t *)(uintptr_t)pointer_address;
    uint64_t index = 0;
    while (index < maximum_length && bytes[index] != 0) ++index;
    return index;
}
#endif
#endif
