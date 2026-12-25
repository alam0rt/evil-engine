/* formats.c  --  see formats.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crc32.h"
#include "formats.h"

static U32 le16(const U8 *p) { return p[0] | (U32)p[1] << 8; }
static U32 le32(const U8 *p) { return le16(p) | le16(p + 2) << 16; }
static U32 be32(const U8 *p) { return (U32)p[0] << 24 | (U32)p[1] << 16 | (U32)p[2] << 8 | p[3]; }
static void put_le(U8 *p, U32 v, int n) { while (n--) { *p++ = (U8)v; v >>= 8; } }
static void put_be32(U8 *p, U32 v) { p[0] = (U8)(v >> 24); p[1] = (U8)(v >> 16); p[2] = (U8)(v >> 8); p[3] = (U8)v; }

U8 *file_read(const char *path, size_t most, size_t *size) {
    FILE *f = fopen(path, "rb");
    U8 *data = NULL;
    long n;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) >= 0 && (size_t)n <= most && fseek(f, 0, SEEK_SET) == 0
        && (data = malloc((size_t)n + 1))) {
        if (fread(data, 1, (size_t)n, f) == (size_t)n) {
            data[n] = 0;
            *size = (size_t)n;
        } else {
            free(data);
            data = NULL;
        }
    }
    fclose(f);
    return data;
}
int file_write(const char *path, const void *data, size_t size) {
    FILE *f = fopen(path, "wb");
    int ok = f && fwrite(data, 1, size, f) == size;
    if (f && fclose(f) != 0) ok = 0;
    return ok;
}

/* ---- inflate (RFC 1951) ----------------------------------------------------- */

typedef struct Bits { const U8 *in; size_t size, at; U32 hold; int count, bad; } Bits;
typedef struct Codes { U16 count[16], symbol[288]; } Codes;

static U32 bits(Bits *b, int n) {
    U32 v;
    while (b->count < n) {
        if (b->at == b->size) { b->bad = 1; return 0; }
        b->hold |= (U32)b->in[b->at++] << b->count;
        b->count += 8;
    }
    v = b->hold & ((1u << n) - 1);
    b->hold >>= n;
    b->count -= n;
    return v;
}
/* 0 = no set of codes that can be read */
static int codes(Codes *c, const U8 *length, int n) {
    U16 at[16];
    int i, left = 1;
    memset(c->count, 0, sizeof(c->count));
    for (i = 0; i < n; i++) c->count[length[i]]++;
    c->count[0] = 0;
    for (i = 1; i < 16; i++) {
        left = left * 2 - c->count[i];
        if (left < 0) return 0;
    }
    at[1] = 0;
    for (i = 1; i < 15; i++) at[i + 1] = (U16)(at[i] + c->count[i]);
    for (i = 0; i < n; i++) if (length[i]) c->symbol[at[length[i]]++] = (U16)i;
    return 1;
}
static int symbol(Bits *b, const Codes *c) {
    int code = 0, first = 0, index = 0, i;
    for (i = 1; i < 16; i++) {
        code |= (int)bits(b, 1);
        if (b->bad) return -1;
        if (code - c->count[i] < first) return c->symbol[index + code - first];
        index += c->count[i];
        first = (first + c->count[i]) << 1;
        code <<= 1;
    }
    return -1;
}

long inflate_raw(const U8 *in, size_t size, U8 *out, size_t room) {
    static const U16 k_length[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
    static const U8 k_length_more[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
    static const U16 k_far[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
    static const U8 k_far_more[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
    static const U8 k_order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    Bits b = { in, size, 0, 0, 0, 0 };
    size_t n = 0;
    int last;
    do {
        int kind;
        last = (int)bits(&b, 1);
        kind = (int)bits(&b, 2);
        if (b.bad || kind == 3) return -1;
        if (kind == 0) {
            U32 count;
            b.hold = 0;
            b.count = 0;
            if (b.size - b.at < 4) return -1;
            count = le16(in + b.at);
            if (count != (le16(in + b.at + 2) ^ 0xFFFF)) return -1;
            b.at += 4;
            if (count > b.size - b.at || count > room - n) return -1;
            memcpy(out + n, in + b.at, count);
            b.at += count;
            n += count;
        } else {
            Codes text, far;
            U8 length[320] = { 0 };
            int i, many = 288, fars = 30;
            if (kind == 1) {
                for (i = 0; i < 288; i++) length[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
                for (i = 0; i < 30; i++) length[288 + i] = 5;
            } else {
                int few;
                many = (int)bits(&b, 5) + 257;
                fars = (int)bits(&b, 5) + 1;
                few = (int)bits(&b, 4) + 4;
                if (b.bad || many > 286 || fars > 30) return -1;
                for (i = 0; i < few; i++) length[k_order[i]] = (U8)bits(&b, 3);
                if (b.bad || !codes(&text, length, 19)) return -1;
                memset(length, 0, sizeof(length));
                for (i = 0; i < many + fars;) {
                    int s = symbol(&b, &text), again, what = 0;
                    if (s < 0) return -1;
                    if (s < 16) { length[i++] = (U8)s; continue; }
                    if (s == 16) {
                        if (!i) return -1;
                        what = length[i - 1];
                        again = 3 + (int)bits(&b, 2);
                    } else again = s == 17 ? 3 + (int)bits(&b, 3) : 11 + (int)bits(&b, 7);
                    if (b.bad || i + again > many + fars) return -1;
                    while (again--) length[i++] = (U8)what;
                }
            }
            if (!codes(&text, length, many) || !codes(&far, length + many, fars)) return -1;
            for (;;) {
                int s = symbol(&b, &text), d;
                size_t count, back;
                if (s < 0) return -1;
                if (s < 256) {
                    if (n == room) return -1;
                    out[n++] = (U8)s;
                    continue;
                }
                if (s == 256) break;
                if ((s -= 257) >= 29) return -1;
                count = k_length[s] + bits(&b, k_length_more[s]);
                d = symbol(&b, &far);
                if (d < 0 || d >= 30) return -1;
                back = k_far[d] + bits(&b, k_far_more[d]);
                if (b.bad || back > n || count > room - n) return -1;
                for (; count--; n++) out[n] = out[n - back];
            }
        }
    } while (!last);
    return (long)n;
}

/* ---- PNG --------------------------------------------------------------------- */

static const U8 k_png[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };

int png_size(const U8 *file, size_t size, int *w, int *h) {
    U32 a, b;
    if (size < 33 || memcmp(file, k_png, 8) != 0 || memcmp(file + 12, "IHDR", 4) != 0 || be32(file + 8) != 13) return 0;
    a = be32(file + 16);
    b = be32(file + 20);
    if (!a || !b || a > 16384 || b > 16384) return 0;
    *w = (int)a;
    *h = (int)b;
    return 1;
}

static int paeth(int a, int b, int c) {
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

U8 *png_read(const U8 *file, size_t size, int w, int h, char *why) {
    static const U8 k_channels[7] = { 1, 0, 3, 1, 2, 0, 4 };
    U8 palette[256][4], *packed = NULL, *lines = NULL, *image = NULL;
    U32 clear[3] = { 0x10000, 0x10000, 0x10000 };       /* the colour that is not there */
    size_t at = 8, packedSize = 0, line, step, raw;
    int depth, kind, realW, realH, colours = 0, x, y, c;

    if (!png_size(file, size, &realW, &realH)) {
        snprintf(why, WHY, "is not a PNG");
        return NULL;
    }
    if (realW != w || realH != h) {
        snprintf(why, WHY, "is %d by %d, and has to be %d by %d", realW, realH, w, h);
        return NULL;
    }
    depth = file[24];
    kind = file[25];
    if (kind > 6 || !k_channels[kind] || (depth != 8 && depth != 16 && !((kind == 0 || kind == 3) && (depth == 1 || depth == 2 || depth == 4)))
        || (kind == 3 && depth == 16) || file[26] || file[27]) {
        snprintf(why, WHY, "is no kind of PNG that there should be");
        return NULL;
    }
    if (file[28]) {
        snprintf(why, WHY, "is interlaced; save it without that");
        return NULL;
    }
    memset(palette, 0, sizeof(palette));
    for (c = 0; c < 256; c++) palette[c][3] = 255;
    packed = malloc(size);
    line = ((size_t)w * k_channels[kind] * (size_t)depth + 7) / 8;
    step = k_channels[kind] * (size_t)depth / 8;
    if (!step) step = 1;
    raw = (line + 1) * (size_t)h;
    lines = malloc(raw);
    image = malloc((size_t)w * (size_t)h * 4);
    snprintf(why, WHY, "is damaged");
    if (!packed || !lines || !image) goto bad;
    while (size - at >= 12) {
        size_t n = be32(file + at);
        const U8 *name = file + at + 4, *data = file + at + 8;
        if (n > size - at - 12) goto bad;
        if (!memcmp(name, "IDAT", 4)) {
            memcpy(packed + packedSize, data, n);
            packedSize += n;
        } else if (!memcmp(name, "PLTE", 4)) {
            if (n > 768 || n % 3) goto bad;
            colours = (int)(n / 3);
            for (c = 0; c < colours; c++) memcpy(palette[c], data + c * 3, 3);
        } else if (!memcmp(name, "tRNS", 4)) {
            if (kind == 3) {
                if (n > 256) goto bad;
                for (c = 0; c < (int)n; c++) palette[c][3] = data[c];
            } else if (kind == 0 && n >= 2) clear[0] = (U32)data[0] << 8 | data[1];
            else if (kind == 2 && n >= 6) for (c = 0; c < 3; c++) clear[c] = (U32)data[c * 2] << 8 | data[c * 2 + 1];
        } else if (!memcmp(name, "IEND", 4)) break;
        at += n + 12;
    }
    if (packedSize < 6 || (kind == 3 && !colours)) goto bad;
    if (inflate_raw(packed + 2, packedSize - 2, lines, raw) != (long)raw) goto bad;
    for (y = 0; y < h; y++) {
        U8 *now = lines + (size_t)y * (line + 1) + 1, *before = y ? now - line - 1 : NULL;
        int filter = now[-1];
        size_t i;
        if (filter > 4) goto bad;
        for (i = 0; i < line; i++) {
            int a = i >= step ? now[i - step] : 0, b = before ? before[i] : 0, d = before && i >= step ? before[i - step] : 0;
            now[i] = (U8)(now[i] + (filter == 1 ? a : filter == 2 ? b : filter == 3 ? (a + b) / 2 : filter == 4 ? paeth(a, b, d) : 0));
        }
        for (x = 0; x < w; x++) {
            U8 *to = image + ((size_t)y * (size_t)w + (size_t)x) * 4;
            U32 v[4] = { 0, 0, 0, 0 };
            int many = k_channels[kind];
            for (c = 0; c < many; c++) {
                size_t place = (size_t)x * (size_t)many + (size_t)c;
                if (depth == 16) v[c] = (U32)now[place * 2] << 8 | now[place * 2 + 1];
                else if (depth == 8) v[c] = now[place];
                else v[c] = now[place * (size_t)depth / 8] >> (8 - depth - (int)(place * (size_t)depth % 8)) & ((1 << depth) - 1);
            }
            if (kind == 3) {
                memcpy(to, palette[v[0]], 4);
                continue;
            }
            to[3] = 255;
            if ((kind == 0 && v[0] == clear[0]) || (kind == 2 && v[0] == clear[0] && v[1] == clear[1] && v[2] == clear[2])) to[3] = 0;
            for (c = 0; c < many; c++) v[c] = depth == 16 ? v[c] >> 8 : depth == 8 ? v[c] : v[c] * 255 / ((1u << depth) - 1);
            if (kind & 2) for (c = 0; c < 3; c++) to[c] = (U8)v[c];
            else to[0] = to[1] = to[2] = (U8)v[0];
            if (kind & 4) to[3] = (U8)v[many - 1];
        }
    }
    free(packed);
    free(lines);
    why[0] = 0;
    return image;
bad:
    free(packed);
    free(lines);
    free(image);
    return NULL;
}

static U8 *chunk(U8 *p, const char *name, size_t n) {           /* its data are at p + 8 already */
    put_be32(p, (U32)n);
    memcpy(p + 4, name, 4);
    put_be32(p + 8 + n, crc32_of(p + 4, n + 4));
    return p + 12 + n;
}

/* Not packed: these are small, and any program makes them smaller when it saves them. */
U8 *png_make(const U8 *rgba, int w, int h, size_t *size) {
    size_t line = (size_t)w * 4 + 1, raw = line * (size_t)h, blocks = raw / 65535 + 1, n = 2 + raw + blocks * 5 + 4, i;
    U8 *file = malloc(8 + 25 + 12 + n + 12), *p = file, *d;
    U32 a = 1, b = 0;
    size_t left = raw, at = 0;
    if (!file) return NULL;
    memcpy(p, k_png, 8);
    p += 8;
    put_be32(p + 8, (U32)w);
    put_be32(p + 12, (U32)h);
    memcpy(p + 16, "\x08\x06\0\0\0", 5);
    p = chunk(p, "IHDR", 13);
    d = p + 8;
    *d++ = 0x78;
    *d++ = 0x01;
    do {
        size_t now = left > 65535 ? 65535 : left;
        *d++ = now == left;
        put_le(d, (U32)now, 2);
        put_le(d + 2, (U32)now ^ 0xFFFF, 2);
        d += 4;
        for (i = 0; i < now; i++, at++) {
            U8 v = at % line ? rgba[at / line * (size_t)w * 4 + at % line - 1] : 0;
            *d++ = v;
            a = (a + v) % 65521;
            b = (b + a) % 65521;
        }
        left -= now;
    } while (left);
    put_be32(d, b << 16 | a);
    p = chunk(p, "IDAT", (size_t)(d + 4 - (p + 8)));
    p = chunk(p, "IEND", 0);
    *size = (size_t)(p - file);
    return file;
}

/* ---- colours ------------------------------------------------------------------- */

U16 colour_from(const U8 *p) {
    U16 c = (U16)(p[0] >> 3 | p[1] >> 3 << 5 | p[2] >> 3 << 10);
    if (p[3] < 64) return 0;
    if (p[3] < 192) return (U16)(c | 0x8000);
    return c ? c : 1;                       /* 0 would be clear, so black is as dark as it gets */
}
void colour_to(U16 c, U8 *p) {
    int i;
    for (i = 0; i < 3; i++) p[i] = (U8)((c >> i * 5 & 31) << 3 | (c >> i * 5 & 31) >> 2);
    p[3] = !c ? 0 : c & 0x8000 ? 128 : 255;
}

static int far_apart(U16 a, U16 b) {
    int d = ((a ^ b) & 0x8000) ? 4000 : 0, i;
    for (i = 0; i < 3; i++) { int v = (a >> i * 5 & 31) - (b >> i * 5 & 31); d += v * v; }
    return d;
}

typedef struct Seen { U16 c; U32 count; } Seen;
static int s_axis;
static int part_of(U16 c) { return s_axis == 3 ? c >> 15 : c >> s_axis * 5 & 31; }
static int by_axis(const void *a, const void *b) {
    const Seen *p = a, *q = b;
    int d = part_of(p->c) - part_of(q->c);
    return d ? d : (int)p->c - (int)q->c;
}

/* `room` colours for all of these: the most varied group is halved again and again. */
static int choose(Seen *seen, int n, U16 *to, int room) {
    struct { int first, count; } group[256];
    int groups = 1, i, j, c;
    if (!n || !room) return 0;
    group[0].first = 0;
    group[0].count = n;
    while (groups < room) {
        int best = -1, axis = 0;
        double worst = 0;
        U32 sum = 0, half = 0;
        for (i = 0; i < groups; i++) for (c = 0; c < 4; c++) {
            int low = 99, high = -1;
            double bad = 0;
            s_axis = c;
            for (j = 0; j < group[i].count; j++) {
                int v = part_of(seen[group[i].first + j].c);
                if (v < low) low = v;
                if (v > high) high = v;
                bad += seen[group[i].first + j].count;
            }
            if (high <= low) continue;
            bad = (bad + 16) * (c == 3 ? 1024 : (high - low) * (high - low));
            if (bad > worst) { worst = bad; best = i; axis = c; }
        }
        if (best < 0) break;
        s_axis = axis;
        qsort(seen + group[best].first, (size_t)group[best].count, sizeof(Seen), by_axis);
        for (j = 0; j < group[best].count; j++) sum += seen[group[best].first + j].count;
        for (j = 0; j < group[best].count - 1; j++) {
            half += seen[group[best].first + j].count;
            if (half * 2 >= sum) { j++; break; }
        }
        if (j > group[best].count - 1) j = group[best].count - 1;
        group[groups].first = group[best].first + j;
        group[groups].count = group[best].count - j;
        group[best].count = j;
        groups++;
    }
    for (i = 0; i < groups; i++) {
        double sum[4] = { 0, 0, 0, 0 }, all = 0;
        U16 v = 0;
        for (j = 0; j < group[i].count; j++) {
            const Seen *s = &seen[group[i].first + j];
            for (c = 0; c < 3; c++) sum[c] += (double)(s->c >> c * 5 & 31) * s->count;
            sum[3] += (double)(s->c >> 15) * s->count;
            all += s->count;
        }
        for (c = 0; c < 3; c++) v |= (U16)((int)(sum[c] / all + 0.5) << c * 5);
        if (sum[3] * 2 > all) v |= 0x8000;
        to[i] = v ? v : 1;
    }
    return groups;
}

int colours_fit(U16 *palette, int size, const U8 *fixed, const U16 *want, const U8 *was, U8 *numbers, size_t n) {
    U8 used[256], *place = calloc(0x10000, 1);
    U32 *count = calloc(0x10000, sizeof(U32));
    Seen *fresh = NULL;
    U16 chosen[256];
    int i, c, many = 0, room = 0, got, lost = 0;
    size_t k;
    if (!place || !count) { free(place); free(count); memset(numbers, 0, n); return -1; }
    for (i = 0; i < 256; i++) used[i] = i < size && fixed && fixed[i];
    /* What stays as it was, then what is there already. */
    for (k = 0; k < n; k++) {
        if (!want[k]) numbers[k] = 0;
        else if (was && was[k] && was[k] < size && palette[was[k]] == want[k]) used[numbers[k] = was[k]] = 1;
        else count[want[k]]++;
    }
    for (i = size - 1; i > 0; i--) if (palette[i] && (!place[palette[i]] || (fixed && fixed[i]))) place[palette[i]] = (U8)i;
    for (c = 1; c < 0x10000; c++) if (count[c]) { if (place[c]) used[place[c]] = 1; else many++; }
    fresh = malloc(sizeof(Seen) * (size_t)(many + 1));
    if (!fresh) many = 0;
    for (c = 1, i = 0; fresh && c < 0x10000; c++) if (count[c] && !place[c]) fresh[i++] = (Seen){ (U16)c, count[c] };
    for (i = 1; i < size; i++) room += !used[i];
    got = choose(fresh, many, chosen, room);
    for (i = 1, c = 0; i < size && c < got; i++) if (!used[i]) {
        palette[i] = chosen[c++];
        used[i] = 1;
    }
    for (i = 0; i < many; i++) {
        int best = 0, d = 1 << 30, now;
        for (c = 1; c < size; c++) if (used[c] && palette[c] && (now = far_apart(palette[c], fresh[i].c)) < d) { d = now; best = c; }
        place[fresh[i].c] = (U8)best;
        lost += d != 0;
    }
    for (k = 0; k < n; k++) {
        if (want[k] && !(was && was[k] && was[k] < size && numbers[k] == was[k] && palette[was[k]] == want[k])) numbers[k] = place[want[k]];
    }
    free(place);
    free(count);
    free(fresh);
    return lost;
}

/* ---- sound ------------------------------------------------------------------------ */

short *wav_read(const U8 *file, size_t size, int *count, int *rate, char *why) {
    size_t at = 12, dataSize = 0;
    const U8 *data = NULL;
    int kind = 0, channels = 0, bitsEach = 0, i, c, n;
    U32 speed = 0;
    short *out;
    if (size < 12 || memcmp(file, "RIFF", 4) || memcmp(file + 8, "WAVE", 4)) {
        snprintf(why, WHY, "is not a WAV");
        return NULL;
    }
    while (size - at >= 8) {
        size_t n2 = le32(file + at + 4), there = size - at - 8;
        const U8 *p = file + at + 8;
        if (n2 > there) n2 = there;         /* some programs leave the length open */
        if (!memcmp(file + at, "fmt ", 4) && n2 >= 16) {
            kind = (int)le16(p);
            if (kind == 0xFFFE && n2 >= 26) kind = (int)le16(p + 24);
            channels = (int)le16(p + 2);
            speed = le32(p + 4);
            bitsEach = (int)le16(p + 14);
        } else if (!memcmp(file + at, "data", 4)) {
            data = p;
            dataSize = n2;
        }
        n2 += n2 & 1;
        if (n2 > there) break;
        at += 8 + n2;
    }
    if (!data || kind != 1 || channels < 1 || channels > 2 || (bitsEach != 8 && bitsEach != 16) || speed < 4000 || speed > 192000) {
        snprintf(why, WHY, "has to be a plain (PCM) WAV of 8 or 16 bits with one or two channels");
        return NULL;
    }
    n = (int)(dataSize / (size_t)(channels * bitsEach / 8));
    if (n < 1 || (size_t)n > (size_t)speed * 60) {
        snprintf(why, WHY, n < 1 ? "is empty" : "is longer than a minute");
        return NULL;
    }
    out = malloc((size_t)n * 2);
    if (!out) { snprintf(why, WHY, "is too long"); return NULL; }
    for (i = 0; i < n; i++) {
        int v = 0;
        for (c = 0; c < channels; c++) {
            const U8 *p = data + (size_t)(i * channels + c) * (size_t)(bitsEach / 8);
            v += bitsEach == 8 ? (p[0] - 128) * 256 : (short)le16(p);
        }
        out[i] = (short)(v / channels);
    }
    *count = n;
    *rate = (int)speed;
    return out;
}

U8 *wav_make(const short *samples, int count, int rate, size_t *size) {
    U8 *f = malloc(44 + (size_t)count * 2);
    int i;
    if (!f) return NULL;
    memcpy(f, "RIFF....WAVEfmt ", 16);
    put_le(f + 4, 36 + (U32)count * 2, 4);
    put_le(f + 16, 16, 4);
    put_le(f + 20, 1, 2);
    put_le(f + 22, 1, 2);
    put_le(f + 24, (U32)rate, 4);
    put_le(f + 28, (U32)rate * 2, 4);
    put_le(f + 32, 2, 2);
    put_le(f + 34, 16, 2);
    memcpy(f + 36, "data", 4);
    put_le(f + 40, (U32)count * 2, 4);
    for (i = 0; i < count; i++) put_le(f + 44 + i * 2, (U16)samples[i], 2);
    *size = 44 + (size_t)count * 2;
    return f;
}

/* Each new sample is the mean of what it covers, or lies between two. */
short *wav_at_rate(const short *in, int count, int from, int to, int *now) {
    double step = (double)from / to;
    int n = (int)(count / step + 0.5), i;
    short *out;
    if (n < 1) n = 1;
    out = malloc((size_t)n * 2);
    if (!out) return NULL;
    for (i = 0; i < n; i++) {
        double a = i * step, sum = 0;
        if (step <= 1) {
            int k = (int)a;
            double part = a - k;
            if (k > count - 1) k = count - 1;
            sum = in[k] * (1 - part) + in[k + 1 < count ? k + 1 : k] * part;
        } else {
            double b = a + step;
            int k, last = (int)b;
            double all = 0;
            for (k = (int)a; k <= last && k < count; k++) {
                double part = (k + 1 < b ? k + 1 : b) - (k > a ? k : a);
                if (part <= 0) continue;
                sum += in[k] * part;
                all += part;
            }
            sum = all > 0 ? sum / all : 0;
        }
        out[i] = (short)(sum < 0 ? sum - 0.5 : sum + 0.5);
    }
    *now = n;
    return out;
}

static const int k_f0[5] = { 0, 60, 115, 98, 122 }, k_f1[5] = { 0, 0, -52, -55, -60 };
static int clip(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }

U8 *adpcm_make(const short *in, int count, int loops, size_t *size) {
    int blocks = (count + 27) / 28 + (loops ? 0 : 1), b, i, p1 = 0, p2 = 0;
    U8 *out = calloc((size_t)blocks, 16);
    if (!out) return NULL;
    for (b = 0; b < blocks; b++) {
        U8 *to = out + b * 16;
        double least = 1e30;
        int filter, shift, bestP1 = 0, bestP2 = 0;
        for (filter = 0; filter < 5; filter++) for (shift = 0; shift <= 12; shift++) {
            int a = p1, d = p2;
            double bad = 0;
            U8 block[14] = { 0 };
            for (i = 0; i < 28 && bad < least; i++) {
                int want = b * 28 + i < count ? in[b * 28 + i] : 0, guess = (a * k_f0[filter] + d * k_f1[filter] + 32) >> 6;
                int unit = 1 << (12 - shift), left = want - guess, v = left >= 0 ? (left + unit / 2) / unit : -((-left + unit / 2) / unit), is;
                if (v < -8) v = -8;
                if (v > 7) v = 7;
                is = clip(v * unit + guess);
                bad += (double)(is - want) * (is - want);
                block[i / 2] |= (U8)((v & 15) << (i & 1) * 4);
                d = a;
                a = is;
            }
            if (i == 28 && bad < least) {
                least = bad;
                to[0] = (U8)(filter << 4 | shift);
                memcpy(to + 2, block, 14);
                bestP1 = a;
                bestP2 = d;
            }
        }
        p1 = bestP1;
        p2 = bestP2;
        if (loops) to[1] = (U8)((blocks > 1 && b == 1 ? 6 : 2) | (b == blocks - 1));
    }
    if (loops) out[1] = blocks > 1 ? 0 : 7;
    else {
        out[(blocks - 1) * 16 + 1] = 7;     /* as on the disc: the last one is silent, and ends it */
        if (blocks > 1) out[(blocks - 2) * 16 + 1] = 1;
    }
    *size = (size_t)blocks * 16;
    return out;
}

short *adpcm_read(const U8 *data, size_t size, int *count) {
    int blocks = (int)(size / 16), b, i, n = 0, p1 = 0, p2 = 0;
    short *out = malloc((size_t)blocks * 56 + 2);
    if (!out) return NULL;
    for (b = 0; b < blocks; b++) {
        const U8 *p = data + b * 16;
        int shift = p[0] & 15, filter = p[0] >> 4;
        if (shift > 12) shift = 12;
        if (filter > 4) filter = 0;
        if (p[1] == 7) break;
        for (i = 0; i < 28; i++) {
            int v = p[2 + i / 2] >> (i & 1) * 4 & 15;
            v = (v > 7 ? v - 16 : v) * (1 << (12 - shift)) + ((p1 * k_f0[filter] + p2 * k_f1[filter] + 32) >> 6);
            p2 = p1;
            out[n++] = (short)(p1 = clip(v));
        }
    }
    *count = n;
    return out;
}

/* ---- ZIP ---------------------------------------------------------------------------- */

int name_is_harmless(const char *name) {
    int parts = 1;
    const char *p;
    if (!name[0] || strlen(name) > 200) return 0;
    for (p = name; *p; p++) {
        int first = p == name || p[-1] == '/';
        if (*p == '/') {
            if (first || p[-1] == '.' || p[-1] == ' ' || !p[1] || ++parts > 4) return 0;
        } else if (*p == '.' || *p == ' ') {
            if (first || !p[1]) return 0;
        } else if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_' || (*p == '-' && !first))) return 0;
    }
    return 1;
}

int zip_each(const U8 *file, size_t size, int (*got)(void *, const char *, const U8 *, size_t), void *with, char *why) {
    size_t end, list, at, sum = 0;
    int count, files = 0, pass, i;
    snprintf(why, WHY, "is not a ZIP");
    if (size < 22 || size > ZIP_BYTES) return 0;
    for (end = size - 22; le32(file + end) != 0x06054B50; end--) if (!end || size - end > 65557) return 0;
    count = (int)le16(file + end + 10);
    list = le32(file + end + 16);
    if (count > ZIP_FILES) { snprintf(why, WHY, "has more than %d files", ZIP_FILES); return 0; }
    for (pass = 0; pass < 2; pass++) for (i = 0, at = list; i < count; i++) {
        const U8 *e = file + at, *from;
        char name[256];
        size_t nameSize, packed, open, more, body;
        int way;
        U8 *data;
        snprintf(why, WHY, "is a damaged ZIP");
        if (at > size || size - at < 46 || le32(e) != 0x02014B50) return 0;
        way = (int)le16(e + 10);
        packed = le32(e + 20);
        open = le32(e + 24);
        nameSize = le16(e + 28);
        more = 46 + nameSize + le16(e + 30) + le16(e + 32);
        if (more > size - at || !nameSize) return 0;
        at += more;
        if (e[46 + nameSize - 1] == '/') continue;              /* a folder: made when there is something in it */
        if (nameSize >= sizeof(name)) { snprintf(why, WHY, "has a name that is too long"); return 0; }
        memcpy(name, e + 46, nameSize);
        name[nameSize] = 0;
        if (strlen(name) != nameSize || !name_is_harmless(name)) {
            snprintf(why, WHY, "has a file with a name that is not allowed");
            return 0;
        }
        body = le32(e + 42);
        if (body > size || size - body < 30 || le32(file + body) != 0x04034B50) return 0;
        from = file + body + 30;
        body += 30 + le16(file + body + 26) + le16(file + body + 28);
        if (body > size || packed > size - body) return 0;
        from = file + body;
        if ((le16(e + 8) & 1) || (way != 0 && way != 8)) { snprintf(why, WHY, "is packed in a way that cannot be read"); return 0; }
        if (way == 0 && packed != open) return 0;
        if (open > ZIP_BYTES || (!pass && (sum += open) > ZIP_BYTES)) { snprintf(why, WHY, "is larger than %d MB when unpacked", ZIP_BYTES >> 20); return 0; }
        files += !pass;
        /* Unpacked in the first pass as well, so that nothing of a damaged one is kept. */
        data = malloc(open + 1);
        if (!data) return 0;
        if (way == 0) memcpy(data, from, open);
        if ((way == 8 && inflate_raw(from, packed, data, open) != (long)open) || crc32_of(data, open) != le32(e + 16)) { free(data); return 0; }
        data[open] = 0;
        if (pass && !got(with, name, data, open)) { free(data); snprintf(why, WHY, "cannot be written"); return 0; }
        free(data);
    }
    if (!files) { snprintf(why, WHY, "is empty"); return 0; }
    why[0] = 0;
    return files;
}
