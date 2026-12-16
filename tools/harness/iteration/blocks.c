// Transfer newly linked bytes without copying an entire EE ELF across the bind mount.
// Both sides retain exactly the previous successful image. The host verifies SHA-256.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { Block = 16384, Limit = 64 * 1024 * 1024 };

/// <summary>Emit a little-endian length and offset/payload records to a private file.</summary>
int main(void) {
    FILE *previous = fopen("previous.elf", "rb");
    FILE *next = fopen("build/helengine_ps2.elf", "rb");
    FILE *out = fopen("/slot/blocks", "wb");
    if (!previous || !next || !out || fseek(next, 0, SEEK_END)) {
        return 2;
    }
    long length = ftell(next);
    if (length <= 0 || length > Limit || fseek(next, 0, SEEK_SET)) {
        return 3;
    }
    uint32_t size = (uint32_t)length;
    // A size change normally moves whole sections. Signal a direct copy instead.
    if (fseek(previous, 0, SEEK_END)) {
        return 3;
    }
    long oldLength = ftell(previous);
    if (oldLength < 0 || fseek(previous, 0, SEEK_SET)) {
        return 3;
    }
    if (oldLength != length) {
        return fclose(previous) || fclose(next) || fclose(out);
    }
    if (fwrite(&size, sizeof(size), 1, out) != 1) {
        return 4;
    }
    unsigned char old[Block], data[Block];
    for (uint32_t pos = 0; pos < size; pos += Block) {
        size_t n = size - pos < Block ? size - pos : Block;
        if (fread(data, 1, n, next) != n) {
            return 5;
        }
        if (fread(old, 1, n, previous) == n && !memcmp(data, old, n)) {
            continue;
        }
        if (fwrite(&pos, sizeof(pos), 1, out) != 1 || fwrite(data, 1, n, out) != n) {
            return 6;
        }
    }
    if (ferror(previous) || fclose(previous) || fclose(next) || fclose(out)) {
        return 7;
    }
    return 0;
}
