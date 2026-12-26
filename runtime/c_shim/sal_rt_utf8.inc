static bool continuation(uint8_t byte) { return (byte & 0xc0) == 0x80; }

static bool valid_utf8(const uint8_t *data, size_t size) {
    return sal_glue_utf8_validate((uint64_t)(uintptr_t)data, (uint64_t)size) != 0;
}
