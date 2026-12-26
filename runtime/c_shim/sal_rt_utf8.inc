#define continuation(byte) (((uint8_t)(byte) & 0xc0) == 0x80)
#define valid_utf8(data, size) (sal_glue_utf8_validate((uint64_t)(uintptr_t)(data), (uint64_t)(size)) != 0)
