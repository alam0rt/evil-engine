/* The formats against each other, against files made by others (the arguments), and against nonsense. */
#include "../pc/formats.c"

static int s_bad;
#define CHECK(what) do { if (!(what)) { printf("formats: line %d: %s\n", __LINE__, #what); s_bad = 1; } } while (0)
static U32 s_seed = 1;
static U32 chance(U32 n) { s_seed = s_seed * 1664525u + 1013904223u; return (s_seed >> 8) % n; }
static int count_file(void *with, const char *name, const U8 *data, size_t size) { (void)data; *(size_t *)with += size; return name_is_harmless(name); }

static void read_any(const U8 *f, size_t n) {
    char why[WHY];
    int w, h, a, b;
    size_t all = 0;
    if (png_size(f, n, &w, &h) && w <= 300 && h <= 300) free(png_read(f, n, w, h, why));
    free(wav_read(f, n, &a, &b, why));
    zip_each(f, n, count_file, &all, why);
}

int main(int argc, char **argv) {
    char why[WHY];
    int i, k, w, h, count, rate;
    size_t size;
    U8 *image = malloc(300 * 70 * 4), *file, *back;

    /* A picture there and back; the wrong size is refused and says which is right. */
    for (i = 0; i < 300 * 70 * 4; i++) image[i] = (U8)chance(256);
    file = png_make(image, 300, 70, &size);
    CHECK(png_size(file, size, &w, &h) && w == 300 && h == 70);
    CHECK((back = png_read(file, size, 300, 70, why)) && !memcmp(back, image, 300 * 70 * 4));
    free(back);
    CHECK(!png_read(file, size, 299, 70, why) && !strcmp(why, "is 300 by 70, and has to be 299 by 70"));

    /* Every colour of the console there and back. Black that is not see-through is not one of them. */
    for (i = 0; i < 0x10000; i++) { U8 p[4]; colour_to((U16)i, p); CHECK(colour_from(p) == i); }
    CHECK(colour_from((const U8 *)"\0\0\0\xFF") == 1);

    /* Colours: what has not changed keeps its number, also if a colour is there twice; what is fixed stays. */
    {
        U16 palette[16] = { 0, 10, 20, 10, 40, 50, 60, 70 }, was[16], want[64];
        U8 numbers[64], before[64], fixed[16] = { 0, 1, 0, 1 };
        memcpy(was, palette, sizeof(was));
        for (i = 0; i < 64; i++) { before[i] = (U8)(i % 8); want[i] = palette[before[i]]; }
        CHECK(colours_fit(palette, 16, fixed, want, before, numbers, 64) == 0 && !memcmp(numbers, before, 64) && !memcmp(was, palette, sizeof(was)));
        for (i = 0; i < 64; i++) if (i % 8 > 3) want[i] = (U16)(0x4000 + i % 8);
        CHECK(colours_fit(palette, 16, fixed, want, before, numbers, 64) == 0 && palette[1] == 10 && palette[3] == 10);
        for (i = 0; i < 64; i++) CHECK(palette[numbers[i]] == want[i]);
        for (i = 0; i < 64; i++) want[i] = (U16)(1 + i * 500);
        CHECK(colours_fit(palette, 16, fixed, want, NULL, numbers, 64) > 0 && palette[1] == 10 && palette[3] == 10);
        for (i = 0; i < 64; i++) CHECK(numbers[i] > 0 && numbers[i] < 16);
        memset(fixed, 1, sizeof(fixed));
        memcpy(was, palette, sizeof(was));
        CHECK(colours_fit(palette, 16, fixed, want, NULL, numbers, 64) > 0 && !memcmp(was, palette, sizeof(was)));
    }

    /* A sound there and back: nearly the same, and as long. */
    {
        short tone[2000], *again;
        U8 *packed;
        double noise = 0, loud = 0;
        for (i = 0; i < 2000; i++) tone[i] = (short)((i / 40 % 2 ? 9000 : -9000) + i % 40 * 50);
        file = (free(file), wav_make(tone, 2000, 22050, &size));
        CHECK((again = wav_read(file, size, &count, &rate, why)) && count == 2000 && rate == 22050 && !memcmp(again, tone, 4000));
        free(again);
        packed = adpcm_make(tone, 2000, 0, &size);
        CHECK(size == (size_t)(2000 + 27) / 28 * 16 + 16 && packed[size - 15] == 7 && packed[size - 31] == 1);
        CHECK((again = adpcm_read(packed, size, &count)) && count >= 2000);
        for (i = 0; i < 2000; i++) { noise += (double)(again[i] - tone[i]) * (again[i] - tone[i]); loud += (double)tone[i] * tone[i]; }
        CHECK(noise * 100 < loud);
        free(again);
        free(packed);
        CHECK((again = wav_at_rate(tone, 2000, 44100, 11025, &count)) && count == 500);
        free(again);
    }
    free(file);
    free(image);

    CHECK(name_is_harmless("sprites/0123abcd name/00.png") && !name_is_harmless("../x.png") && !name_is_harmless("a/../b")
          && !name_is_harmless("/etc/x") && !name_is_harmless("a\\b") && !name_is_harmless("C:x") && !name_is_harmless("a/.b") && !name_is_harmless("a/b/c/d/e"));

    /* Files from outside: name, and what is to come of it. The PNGs are 7 by 5: red, but the first pixel clear. */
    for (k = 1; k + 1 < argc; k += 2) {
        U8 *f = file_read(argv[k], 1 << 24, &size);
        const char *what = argv[k + 1];
        size_t all = 0;
        if (!f) { CHECK(!"there"); continue; }
        if (!strcmp(what, "png")) {
            back = png_read(f, size, 7, 5, why);
            if (!back || back[3] || memcmp(back + 4, "\xFF\0\0\xFF", 4) || memcmp(back + 34 * 4, "\xFF\0\0\xFF", 4)) { printf("formats: %s: %s\n", argv[k], back ? "another picture" : why); s_bad = 1; }
            free(back);
        } else if (!strcmp(what, "zip")) CHECK(zip_each(f, size, count_file, &all, why) == 2 && all == 100005);
        else if (!strcmp(what, "bad")) { CHECK(zip_each(f, size, count_file, &all, why) == 0 && why[0] && !all); }
        /* The same file, damaged in thousands of ways. The tools of the compiler look for reads outside. */
        for (i = 0; i < 4000; i++) {
            size_t n = chance(8) ? size : chance((U32)size + 1);
            U8 *g = malloc(n ? n : 1);
            int hits = 1 + (int)chance(4);
            memcpy(g, f, n);
            while (hits-- && n) g[chance(chance(2) && n > 64 ? 64 : (U32)n)] = (U8)(chance(3) ? chance(256) : chance(2) ? 255 : 0);
            read_any(g, n);
            free(g);
        }
        free(f);
    }
    printf("formats: %s\n", s_bad ? "wrong" : "ok");
    return s_bad;
}
