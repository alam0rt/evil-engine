/* crc32.h  --  as in PNG and ZIP. */
#ifndef EVIL_CRC32_H
#define EVIL_CRC32_H
#include <stddef.h>

/* before: 0, or that of what comes before this */
static inline unsigned crc32_more(unsigned before, const unsigned char *p, size_t n) {
    static unsigned table[256];
    unsigned c = ~before;
    int i, k;
    if (!table[1]) for (i = 0; i < 256; i++) {
        unsigned v = (unsigned)i;
        for (k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320u ^ v >> 1 : v >> 1;
        table[i] = v;
    }
    while (n--) c = table[(c ^ *p++) & 255] ^ c >> 8;
    return ~c;
}
static inline unsigned crc32_of(const unsigned char *p, size_t n) { return crc32_more(0, p, n); }

#endif
