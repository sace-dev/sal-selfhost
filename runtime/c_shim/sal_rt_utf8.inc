static bool continuation(uint8_t byte) { return (byte & 0xc0) == 0x80; }

#ifdef SAL_RT_GLUE_SAL
static bool valid_utf8(const uint8_t *data, size_t size) {
    return sal_glue_utf8_validate((uint64_t)(uintptr_t)data, (uint64_t)size) != 0;
}
#else
static bool valid_utf8(const uint8_t *data, size_t size) {
    for (size_t index = 0; index < size;) {
        if (size - index >= sizeof(uint64_t)) {
            uint64_t word;
            memcpy(&word, data + index, sizeof(word));
            if (!(word & UINT64_C(0x8080808080808080))) {
                index += sizeof(word);
                continue;
            }
        }
        uint8_t lead = data[index++];
        if (lead < 0x80) continue;
        if (lead < 0xc2 || lead > 0xf4) return false;
        size_t count = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
        if (size - index < count) return false;
        uint8_t next = data[index];
        if ((lead == 0xe0 && next < 0xa0) || (lead == 0xed && next > 0x9f) ||
            (lead == 0xf0 && next < 0x90) || (lead == 0xf4 && next > 0x8f))
            return false;
        while (count--) if (!continuation(data[index++])) return false;
    }
    return true;
}
#endif
