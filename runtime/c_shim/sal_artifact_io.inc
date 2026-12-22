// Binary artifacts cross the UTF-8 String ABI as lowercase hex.
static int hex_value(char letter) {
    if (letter >= '0' && letter <= '9') return letter - '0';
    return letter >= 'a' && letter <= 'f' ? letter - 'a' + 10 : -1;
}

static int write_hex(FILE *file, const char *data, int64_t size) {
    for (int64_t index = 0; index < size; index += 2) {
        int high = hex_value(data[index]), low = hex_value(data[index + 1]);
        if (high < 0 || low < 0 || fputc(high * 16 + low, file) == EOF) return 0;
    }
    return 1;
}

int64_t nativeWriteHex(const char *path, int64_t length, const char *data, int64_t size) {
    if (size < 0 || size % 2 || (size && !data)) return 0;
    char *name = cache_path(path, length);
    FILE *file = name ? fopen(name, "wb") : NULL;
    free(name);
    if (!file) return 0;
    int complete = write_hex(file, data, size);
    return !fclose(file) && complete;
}
