/* =============================================================================
 * port_trace.c  --  optional per-frame RAM dump for the PC port.
 *
 * Emits a PSX-addressed RAM region once per frame in the SAME "FRM1" wire
 * format that scripts/ram_dumper.lua streams from PCSX-Redux, so the PS1
 * reference consumer (tools/pcsx_stream.py) can ingest a port capture into an
 * identical SQLite and `diffdb` the two.
 *
 * Since the PSX-mirror arena (port_heap.c, docs/plans/psx-mirror-arena.md),
 * the port's heap + level data + sub-heap live at their PSX offsets inside one
 * arena, so any slice of PSX RAM can be dumped byte-comparably. The GameState
 * object itself lives outside the arena (decomp/boot/static_game_state.c), so
 * it is overlaid into the dump at its PSX address 0x8009DC40.
 *
 * No-op unless PORT_TRACE_FIFO or PORT_TRACE_OUT is set -> zero cost normally.
 *   PORT_TRACE_FIFO=<path>    stream FRM1 records to a pipe (pair with `consume`)
 *   PORT_TRACE_OUT=<dir>      write frame_%08u.bin + manifest.json (pcsx_trace.py)
 *   PORT_TRACE_REGION=<spec>  what to dump; mirrors RAMDUMP_REGION:
 *                               full            0x80000000:0x200000 (whole RAM)
 *                               gamestate       0x8009DC40:0x13000
 *                               0xADDR:SIZE     any slice of PSX RAM
 *                             default: 0x8009DC40:0x1A0 (bare GameState object,
 *                             the pre-arena behavior; `make port-trace` always
 *                             sets the env from its REGION var, default full).
 *   PORT_TRACE_MAP=<path>     of tools/trace_map.py for this very program: pointers
 *                             to its functions and variables are written as the
 *                             PlayStation's, to compare with a dump from there
 *   PORT_TRACE_SUMS=<path>    check sums instead: a line for each step, the same in
 *                             every build that plays the same game (sums_frame below).
 *                             Start it with `setarch -R`: the game's memory has addresses in it,
 *                             and the system places a program elsewhere every time
 *   PORT_TRACE_SUMS_AT=<n>    in that step, also the memory itself, to <path>.ram
 * ========================================================================== */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_ptr.h"
#include "port_hal.h"
#include "port_runtime.h"

/* Same 0x1A0 layout as PS1 0x8009DC40. */
extern unsigned char g_GameStateBase[];

#define PSX_RAM_BASE 0x80000000u
#define PSX_RAM_SIZE 0x00200000u
#define GS_ADDR      0x8009DC40u
#define GS_SIZE      0x1A0u

static FILE          *g_tf   = NULL;   /* fifo/stream handle */
static const char    *g_dir  = NULL;   /* per-frame-file dir */
static int            g_mode = 0;      /* 0=off 1=stream 2=files */
static int            g_init = 0;
static unsigned       g_frame = 0;
static unsigned       g_base  = GS_ADDR;  /* region base (PSX address) */
static unsigned       g_size  = GS_SIZE;  /* region size in bytes      */
static unsigned char *g_buf   = NULL;     /* staging copy of the region */
static FILE          *g_sums  = NULL;     /* PORT_TRACE_SUMS */
static unsigned       g_sums_at;

/* ---- host->PSX pointer translation (arena plan Tier 3, generalized) -------
 * PORT_TRACE_MAP has a line for each symbol of symbol_addrs.txt that this
 * program has: PSX address, size there, and how far it is from g_GameStateBase
 * here. At init we sort them by host address; at dump time every aligned
 * 4-byte word equal to such a host address is rewritten to its PSX value.
 * With the arena mirrored at 0x80000000, data pointers into the arena are
 * already PSX-true, so after this pass the only host-address residue is stale
 * bytes in freed blocks. Without a map nothing is rewritten. */
typedef struct { uintptr_t host; unsigned int size; unsigned int psx; } PortAddrMapEntry;

static PortAddrMapEntry *g_xlat     = NULL;
static unsigned          g_xlat_len = 0;

static int xlat_cmp(const void *a, const void *b) {
    uintptr_t ha = ((const PortAddrMapEntry *)a)->host;
    uintptr_t hb = ((const PortAddrMapEntry *)b)->host;
    return ha < hb ? -1 : ha > hb ? 1 : 0;
}

static void xlat_init(void) {
    const char *path = getenv("PORT_TRACE_MAP");
    unsigned i, n = 0, room = 0, psx, size;
    int from;
    FILE *f;
    if (!path || !*path) return;
    f = fopen(path, "r");
    if (!f) port_panic("trace: cannot read PORT_TRACE_MAP=%s", path);
    while (fscanf(f, "%x %x %d", &psx, &size, &from) == 3) {
        if (n == room) {
            room = room ? room * 2 : 4096;
            g_xlat = (PortAddrMapEntry *)realloc(g_xlat, room * sizeof *g_xlat);
            if (!g_xlat) port_panic("trace: no memory for PORT_TRACE_MAP");
        }
        g_xlat[n].host = (uintptr_t)g_GameStateBase + from;
        g_xlat[n].size = size;
        g_xlat[n++].psx = psx;
    }
    if (!n || !feof(f)) port_panic("trace: %s is not of tools/trace_map.py", path);
    fclose(f);
    g_xlat_len = n;
    qsort(g_xlat, n, sizeof *g_xlat, xlat_cmp);
    /* Symbol sizes come from symbol_addrs.txt PSX-gap heuristics; in HOST
     * layout neighbours differ, so clip every extent at the next symbol's
     * host start. Interior pointers (symbol+offset) then translate to
     * psx+offset without one symbol's range swallowing another's base. */
    for (i = 0; i + 1 < n; i++) {
        uintptr_t next = g_xlat[i + 1].host;
        uintptr_t here = g_xlat[i].host;
        if (here + g_xlat[i].size > next) {
            g_xlat[i].size = (unsigned)(next - here);
        }
    }
    port_log("trace: host->PSX pointer map: %u symbols", n);
}

static void xlat_apply(unsigned char *buf, unsigned size) {
    unsigned *w = (unsigned *)buf;
    unsigned n = size / 4, i;
    if (g_xlat_len == 0) return;
    for (i = 0; i < n; i++) {
        unsigned v = w[i];
        unsigned lo = 0, hi = g_xlat_len, e;
        /* only 4-aligned values can be stored object pointers here; unaligned
         * hits are junk words that happen to fall in a host range under this
         * run's ASLR (observed as asymmetric false translations) */
        if (v & 3) {
            continue;
        }
        /* cheap reject: outside the whole mapped host span */
        if (v < g_xlat[0].host ||
            v >= g_xlat[g_xlat_len - 1].host +
                 g_xlat[g_xlat_len - 1].size) {
            continue;
        }
        /* greatest entry with host <= v */
        while (lo < hi) {
            unsigned mid = (lo + hi) / 2;
            if (g_xlat[mid].host <= v) lo = mid + 1; else hi = mid;
        }
        if (lo == 0) continue;
        e = lo - 1;
        if (v - g_xlat[e].host < g_xlat[e].size) {
            w[i] = g_xlat[e].psx + (unsigned)(v - g_xlat[e].host);
        }
    }
}

static void put_u32le(FILE *f, unsigned v) {
    unsigned char b[4];
    b[0] = (unsigned char)(v & 0xFF);
    b[1] = (unsigned char)((v >> 8) & 0xFF);
    b[2] = (unsigned char)((v >> 16) & 0xFF);
    b[3] = (unsigned char)((v >> 24) & 0xFF);
    fwrite(b, 1, 4, f);
}

/* PORT_TRACE_REGION spec -> g_base/g_size. Must stay in sync with
 * parse_region() in scripts/ram_dumper.lua / resolve_region() in
 * tools/pcsx_stream.py (plus the bare-GameState default). */
static void parse_region(const char *spec) {
    if (!spec || !*spec) return;                    /* keep GS default */
    if (strcmp(spec, "full") == 0) {
        g_base = PSX_RAM_BASE; g_size = PSX_RAM_SIZE;
    } else if (strcmp(spec, "gamestate") == 0) {
        g_base = GS_ADDR; g_size = 0x13000;
    } else {
        const char *colon = strchr(spec, ':');
        if (colon) {
            g_base = (unsigned)strtoul(spec, NULL, 0);
            g_size = (unsigned)strtoul(colon + 1, NULL, 0);
        }
    }
    /* clamp to the mirrored 2 MB image */
    if (g_base < PSX_RAM_BASE) g_base = PSX_RAM_BASE;
    if (g_base + g_size > PSX_RAM_BASE + PSX_RAM_SIZE) {
        g_size = PSX_RAM_BASE + PSX_RAM_SIZE - g_base;
    }
}

/* Fill g_buf with the region bytes: arena slice + non-arena object overlays. */
static const unsigned char *region_bytes(void) {
    unsigned lo, hi, dlo, dhi;

    /* Bare-GameState region needs no arena at all (pre-arena fast path) --
     * but only when no pointer translation runs (xlat must not touch the
     * LIVE object, only a staged copy). */
    if (g_base == GS_ADDR && g_size == GS_SIZE && g_xlat_len == 0) {
        return g_GameStateBase;
    }

    if (g_base == GS_ADDR && g_size == GS_SIZE) {
        memcpy(g_buf, g_GameStateBase, g_size);
    } else {
        memcpy(g_buf, port_psx2host(g_base), g_size);

        /* Overlay the GameState object at its PSX address (it lives outside
         * the arena until globals move in — Tier 2 of the arena plan). */
        lo = g_base; hi = g_base + g_size;
        dlo = GS_ADDR < lo ? lo : GS_ADDR;
        dhi = GS_ADDR + GS_SIZE > hi ? hi : GS_ADDR + GS_SIZE;
        if (dlo < dhi) {
            memcpy(g_buf + (dlo - lo), g_GameStateBase + (dlo - GS_ADDR),
                   dhi - dlo);
        }
    }
    xlat_apply(g_buf, g_size);
    return g_buf;
}

static void port_trace_init(void) {
    const char *fifo = getenv("PORT_TRACE_FIFO");
    const char *dir  = getenv("PORT_TRACE_OUT");
    const char *sums = getenv("PORT_TRACE_SUMS"), *at = getenv("PORT_TRACE_SUMS_AT");
    g_init = 1;
    if (sums && *sums) g_sums = fopen(sums, "w");
    if (at) g_sums_at = (unsigned)strtoul(at, NULL, 10);
    if (g_sums || (!fifo && !dir)) return;

    parse_region(getenv("PORT_TRACE_REGION"));
    xlat_init();
    if (!(g_base == GS_ADDR && g_size == GS_SIZE) || g_xlat_len != 0) {
        g_buf = (unsigned char *)malloc(g_size);
        if (!g_buf) return;                        /* leave tracing off */
    }

    if (fifo && *fifo) {
        g_tf = fopen(fifo, "wb");   /* blocks until the consumer opens read end */
        g_mode = g_tf ? 1 : 0;
    } else if (dir && *dir) {
        FILE *m;
        char path[600];
        g_dir = dir;
        g_mode = 2;
        /* one-shot manifest so tools/pcsx_trace.py can decode the .bin frames */
        snprintf(path, sizeof path, "%s/manifest.json", dir);
        m = fopen(path, "w");
        if (m) {
            fprintf(m, "{\n  \"region_base\": %u,\n  \"region_size\": %u,\n"
                       "  \"gamestate_addr\": %u,\n  \"source\": \"port\"\n}\n",
                    g_base, g_size, GS_ADDR);
            fclose(m);
        }
    }
}

/* ---- check sums, for tools/check_mods.py ----------------------------------
 * Two builds of the port have their functions in different places. Whatever may be the address of
 * something in the program counts as the same, so that the rest of the game's memory can be compared;
 * run it without random addresses (personality ADDR_NO_RANDOMIZE). */
#define PROGRAM_FROM 0x56000000u
#define PROGRAM_TO   0x60000000u
/* The free pieces of the heap: one more if a mod lends the game memory (mods/evil-engine, lend.cc). */
#define PIECES_FROM  0x8009AB10u
#define PIECES_TO    0x8009AE40u
enum { SUM_BLOCKS = 32, BLOCK_WORDS = PSX_RAM_SIZE / 4 / SUM_BLOCKS };

static unsigned g_notes = 2166136261u;      /* all that was played so far */

void port_trace_note(unsigned address, unsigned pitch, int left, int right) {
    unsigned v[4] = { address, pitch, (unsigned)left, (unsigned)right };
    int i;
    for (i = 0; i < 4; i++) g_notes = (g_notes ^ v[i]) * 16777619u;
}

/* Also of what a 64-bit build lends the game, at most the first 64 MB. In every build: some of the game's own data look like that. */
static int is_program(unsigned v) { return (v >= PROGRAM_FROM && v < PROGRAM_TO) || v - LENT_NUMBER < 0x4000000u; }

/* The game takes a block of its heap. What was there before is still in it, and the new owner may write over half of an
 * old pointer, for example beside a field of two bytes that nothing uses. The other half would differ between two builds,
 * so old pointers to the program go, as long as there are sums. */
void port_trace_taken(void *at, unsigned whole) {
    unsigned *w = at, n = whole / 4;
    if (!g_init) port_trace_init();
    if (!g_sums) return;
    for (; n--; w++) if (is_program(*w)) *w = PROGRAM_FROM;
}

/* It reads all of the memory, also what the game has freed (cxx/extra/heap_marks.cc). */
__attribute__((no_sanitize("address")))
static unsigned sum_words(const unsigned *w, unsigned n) {
    const unsigned *from = port_psx2host(PIECES_FROM), *to = port_psx2host(PIECES_TO);
    unsigned sum = 2166136261u;
    for (; n--; w++) {
        unsigned v = *w;
        if (is_program(v) || (w >= from && w < to)) v = PROGRAM_FROM;
        sum = (sum ^ v) * 16777619u;
    }
    return sum;
}

/* Step, GameState, chance, notes, sound memory, then each 64 KB of the memory. */
static void sums_frame(void) {
    const unsigned *ram = (const unsigned *)port_psx2host(PSX_RAM_BASE);
    int i;
    g_frame++;
    fprintf(g_sums, "%u %08x %08x %08x %08x", g_frame, sum_words((const unsigned *)g_GameStateBase, GS_SIZE / 4),
            port_rand_seed(), g_notes, port_spu_memory_sum());
    for (i = 0; i < SUM_BLOCKS; i++) fprintf(g_sums, " %08x", sum_words(ram + i * BLOCK_WORDS, BLOCK_WORDS));
    fputc('\n', g_sums);
    fflush(g_sums);
    if (g_frame == g_sums_at) {
        char path[600];
        FILE *f;
        snprintf(path, sizeof path, "%s.ram", getenv("PORT_TRACE_SUMS"));
        f = fopen(path, "wb");
        if (!f) return;
        fwrite(g_GameStateBase, 1, GS_SIZE, f);
        fwrite(ram, 1, PSX_RAM_SIZE, f);
        fclose(f);
    }
}

/* Call once per port frame. */
void port_trace_frame(void) {
    const unsigned char *bytes;

    if (!g_init) port_trace_init();
    if (g_sums) sums_frame();
    if (g_mode == 0) return;
    g_frame++;
    bytes = region_bytes();

    if (g_mode == 1) {
        fwrite("FRM1", 1, 4, g_tf);
        put_u32le(g_tf, g_frame);
        put_u32le(g_tf, g_size);
        fwrite(bytes, 1, g_size, g_tf);
        fflush(g_tf);
    } else {
        char path[600];
        FILE *f;
        snprintf(path, sizeof path, "%s/frame_%08u.bin", g_dir, g_frame);
        f = fopen(path, "wb");
        if (f) { fwrite(bytes, 1, g_size, f); fclose(f); }
    }
}
