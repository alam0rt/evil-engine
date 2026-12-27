/* =============================================================================
 * spu_sdl.c  --  PC-port SPU replacement: PSX SPU -> SDL audio (TARGET_PC)
 * =============================================================================
 * Replaces the PlayStation SPU with a software implementation:
 *
 *   - 512 KB of "SPU RAM" that SpuSetTransferStartAddr / SpuWrite fill with
 *     the level's ADPCM sample banks (UploadAudioToSPU drives this);
 *   - the voice-control surface the game programs (SpuSetKey, SpuSetVoiceAttr,
 *     SpuSetVoicePitch/Volume, SpuGetKeyStatus, ...);
 *   - a 24-voice PSX-ADPCM decoder + mixer feeding an SDL audio device.
 *
 * PSX audio facts this relies on:
 *   - Samples are 16-byte ADPCM blocks: byte 0 = shift (low nibble) / filter
 *     (high nibble), byte 1 = flags, bytes 2..15 = 28 signed 4-bit samples.
 *     Flag bit0 = block is the end of the sample, bit1 = loop rather than stop,
 *     bit2 = this block is the loop point.
 *   - Decoding is a 2-tap IIR: out = nibble<<12>>shift + (f0*prev1 + f1*prev2)/64.
 *   - Voice pitch 0x1000 == 44100 Hz, so the sample step is pitch/4096 and the
 *     device runs at 44100 Hz to make that exact.
 *   - Voice volumes are s16 with 0x3FFF as unity.
 *
 * The mixer runs on SDL's audio thread; every entry point that mutates voice
 * state takes the device lock, so a key-on cannot be observed half-programmed.
 *
 * The matched PSY-Q libvoice.c is excluded from the port build.
 * ========================================================================== */
#include "psyq_pc.h"
#include "host_options.h"
#include "port_hooks.h"
#include "port_runtime.h"
#include "port_hal.h"
#include "disc.h"
#include "spu_curve.h"

#include <math.h>
#include <string.h>
#include <stdlib.h>

#include <SDL2/SDL.h>

#define SPU_NUM_VOICES 24
#define SPU_RAM_SIZE   0x80000      /* 512 KB, as on hardware */
#define SPU_RATE       44100        /* makes pitch 0x1000 exactly 1.0 */
#define SPU_BLOCK      16           /* bytes per ADPCM block */
#define SPU_BLOCK_SAMPLES 28

/* ADPCM predictor coefficients, scaled by 64. */
static const int s_adpcm_f0[5] = { 0, 60, 115, 98, 122 };
static const int s_adpcm_f1[5] = { 0,  0, -52, -55, -60 };

enum { EAR = 32 };                  /* a power of two; sound needs 0.6 ms, 28 samples, round a head */
enum { TAPS = 8 };                  /* samples that are looked at for one that is heard; see sample_at */

typedef struct {
    const unsigned char *data;
    unsigned int   bytes;
    unsigned int   start_addr;      /* SPU RAM address programmed by attr.addr */
    unsigned int   cur_addr;        /* next block to decode                    */
    unsigned int   repeat_addr;     /* loop point (flag bit2)                  */
    short          buf[TAPS - 1 + SPU_BLOCK_SAMPLES];  /* the last ones of the block before, and this one */
    int            pos;             /* sample index within the block           */
    unsigned int   frac;            /* 1/4096ths of a sample                   */
    int            prev1, prev2;    /* ADPCM history                           */
    unsigned short pitch;
    short          vol_l, vol_r;
    unsigned char  loops;           /* its sample never ends                   */
    float          share[2];        /* of it, left and right: see share_loops() */
    unsigned char  keyed;           /* voice is producing output               */
    unsigned char  jumps;           /* it goes on otherwise than it was: see jump() */
    int            out_l, out_r;    /* what was heard of it last               */
    int            side;            /* > 0: the right ear hears it so many samples later, < 0 the left */
    short          heard[EAR];      /* the last ones, for that ear             */
    int            heardAt;
    float          shade;           /* what is left of the high tones there    */
    float          dull, dulled;    /* 0, or how much of each sample gets through; what did */
} PortVoice;

static PortVoice     s_voice[SPU_NUM_VOICES + 1];  /* the last is for the port's own UI */
static unsigned char s_spu_ram[SPU_RAM_SIZE] __attribute__((aligned(4)));
static int           s_spu_changed = 1;         /* since port_spu_memory_sum */
static unsigned int  s_xfer_addr;
static short         s_cd_vol_l = 0x7FFF, s_cd_vol_r = 0x7FFF;
static int           s_master_vol = 0x3FFF;
static int           s_host_vol = 100;      /* the player's volume, 0..100 */

/* PORT_AUDIO_DUMP=path.wav records the mixed output, so the audio path can be
 * verified without a speaker (and the result listened to later). With PORT_NO_AUDIO each step of the game gets
 * just its own part of the sound, however fast it runs: for a film with PORT_CAPTURE. */
#include <stdio.h>
static FILE *s_dump;
static unsigned int s_dump_bytes;

static void spu_dump_open(void) {
    const char *p = getenv("PORT_AUDIO_DUMP");
    unsigned char hdr[44];
    if (!p) return;
    s_dump = fopen(p, "wb");
    if (!s_dump) return;
    memset(hdr, 0, sizeof(hdr));       /* patched with real sizes on close */
    memcpy(hdr, "RIFF", 4);
    memcpy(hdr + 8, "WAVEfmt ", 8);
    hdr[16] = 16; hdr[20] = 1; hdr[22] = 2;
    hdr[24] = (unsigned char)(SPU_RATE & 0xFF);
    hdr[25] = (unsigned char)((SPU_RATE >> 8) & 0xFF);
    hdr[28] = (unsigned char)((SPU_RATE * 4) & 0xFF);
    hdr[29] = (unsigned char)(((SPU_RATE * 4) >> 8) & 0xFF);
    hdr[30] = (unsigned char)(((SPU_RATE * 4) >> 16) & 0xFF);
    hdr[32] = 4; hdr[34] = 16;
    memcpy(hdr + 36, "data", 4);
    fwrite(hdr, 1, sizeof(hdr), s_dump);
}

static void spu_dump_close(void) {
    unsigned int riff;
    if (!s_dump) return;
    riff = s_dump_bytes + 36;
    fseek(s_dump, 4, SEEK_SET);  fwrite(&riff, 4, 1, s_dump);
    fseek(s_dump, 40, SEEK_SET); fwrite(&s_dump_bytes, 4, 1, s_dump);
    fclose(s_dump);
    s_dump = NULL;
    port_log("spu: wrote %u bytes of audio to PORT_AUDIO_DUMP", s_dump_bytes);
}

static SDL_AudioDeviceID s_dev;
static int s_steps;                     /* nobody listens, and the file gets its sound step by step */
#define SPU_LOCK()   do { if (s_dev) SDL_LockAudioDevice(s_dev); } while (0)
#define SPU_UNLOCK() do { if (s_dev) SDL_UnlockAudioDevice(s_dev); } while (0)

/* ---- ADPCM ---------------------------------------------------------------
 * Decode the 16-byte block at v->cur_addr into v->buf and advance cur_addr,
 * honouring the loop-point / end / repeat flags. Returns 0 when the voice ran
 * off the end of a non-looping sample (caller keys it off). */
static int spu_decode_block(PortVoice *v) {
    const unsigned char *b;
    int shift, filter, i, f0, f1;

    if (v->cur_addr + SPU_BLOCK > v->bytes) {
        return 0;
    }
    b = v->data + v->cur_addr;

    shift  = b[0] & 0x0F;
    filter = (b[0] >> 4) & 0x0F;
    if (filter > 4) filter = 4;         /* hardware clamps unknown filters */
    if (shift > 12) shift = 9;          /* and treats oversized shifts as 9 */
    f0 = s_adpcm_f0[filter];
    f1 = s_adpcm_f1[filter];

    if (b[1] & 0x04) {                  /* loop point */
        v->repeat_addr = v->cur_addr;
    }

    memmove(v->buf, v->buf + SPU_BLOCK_SAMPLES, (TAPS - 1) * sizeof(v->buf[0]));
    for (i = 0; i < SPU_BLOCK_SAMPLES; i++) {
        int nib = (b[2 + (i >> 1)] >> ((i & 1) ? 4 : 0)) & 0x0F;
        int s   = (int)(short)(nib << 12) >> shift;
        int out = s + ((f0 * v->prev1 + f1 * v->prev2) >> 6);
        if (out >  32767) out =  32767;
        if (out < -32768) out = -32768;
        v->buf[TAPS - 1 + i] = (short)out;
        v->prev2 = v->prev1;
        v->prev1 = out;
    }

    if (b[1] & 0x01) {                  /* end of sample */
        if (b[1] & 0x02) {
            v->cur_addr = v->repeat_addr;   /* loop back */
        } else {
            v->cur_addr = v->bytes;         /* stop after this block, even across mixer callbacks */
        }
    } else {
        v->cur_addr += SPU_BLOCK;
    }
    return 1;
}

static int sample_loops(const PortVoice *v) {
    unsigned int at;
    for (at = v->start_addr; at + SPU_BLOCK <= v->bytes; at += SPU_BLOCK) if (v->data[at + 1] & 0x01) return (v->data[at + 1] & 0x02) != 0;
    return 0;
}
static void spu_key_on(PortVoice *v) {
    v->loops = (unsigned char)sample_loops(v);
    v->share[0] = v->share[1] = 1;
    v->cur_addr    = v->start_addr;
    v->repeat_addr = v->start_addr;
    v->prev1 = v->prev2 = 0;
    v->pos   = 0;
    v->frac  = 0;
    v->jumps = 1;
    v->dulled = v->shade = 0;
    memset(v->heard, 0, sizeof(v->heard));
    memset(v->buf, 0, sizeof(v->buf));
    if (spu_decode_block(v) == 0) {
        v->keyed = 0;
        return;
    }
    v->keyed = 1;
}

/* The tour has the level's sound banks, not the original menu's. Don't
 * overwrite a level sample or take a voice away from the game. */
void port_spu_play_ui(const unsigned char *data, unsigned bytes, int pitch, int volume) {
    PortVoice *v = &s_voice[SPU_NUM_VOICES];
    SPU_LOCK();
    v->data = data;
    v->bytes = bytes;
    v->pitch = pitch;
    v->vol_l = v->vol_r = volume;
    spu_key_on(v);
    SPU_UNLOCK();
}

/* ---- the sound of the disc: music and films ------------------------------- *
 * A queue of stereo samples at XA_RATE. The game's thread fills it. */
enum { STREAM_FRAMES = 1 << 17 };               /* 3.5 seconds */
static short        s_stream[STREAM_FRAMES][2];
static unsigned int s_stream_in, s_stream_out;  /* they only grow; the difference is what is queued */
static unsigned int s_stream_frac;              /* 1/65536ths between two samples */
static int          s_stream_hold;

void port_spu_stream_push(const short *lr, int frames) {
    int i;
    SPU_LOCK();
    for (i = 0; i < frames && s_stream_in - s_stream_out < STREAM_FRAMES; i++, s_stream_in++) {
        s_stream[s_stream_in % STREAM_FRAMES][0] = lr[i * 2];
        s_stream[s_stream_in % STREAM_FRAMES][1] = lr[i * 2 + 1];
    }
    SPU_UNLOCK();
}
int port_spu_stream_queued(void) {
    int n;
    SPU_LOCK();
    n = (int)(s_stream_in - s_stream_out);
    SPU_UNLOCK();
    return n;
}
void port_spu_stream_clear(void) {
    SPU_LOCK();
    s_stream_out = s_stream_in;
    s_stream_frac = 0;
    SPU_UNLOCK();
}
void port_spu_stream_hold(int hold) { s_stream_hold = hold; }

int port_spu_on(void) {
    return s_dev || s_steps;
}

static short add_clip(int a, int b) {
    int v = a + b;
    return (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
}
static void mix_stream(short *out, int frames) {
    int i, side;
    if (s_stream_hold) return;
    for (i = 0; i < frames && s_stream_in - s_stream_out >= 2; i++) {
        const short *a = s_stream[s_stream_out % STREAM_FRAMES], *b = s_stream[(s_stream_out + 1) % STREAM_FRAMES];
        int vol[2] = { s_cd_vol_l, s_cd_vol_r };
        for (side = 0; side < 2; side++) {
            int v = a[side] + (int)((b[side] - a[side]) * (int)(s_stream_frac >> 2) / 16384);
            v = ((v * vol[side]) >> 15) * s_master_vol >> 14;
            out[i * 2 + side] = add_clip(out[i * 2 + side], v);
        }
        s_stream_frac += (unsigned)((65536ull * XA_RATE + SPU_RATE / 2) / SPU_RATE);
        s_stream_out += s_stream_frac >> 16;
        s_stream_frac &= 0xFFFF;
    }
}

/* ---- mixer (SDL audio thread) ------------------------------------------- *
 * The effects have 11025 or 22050 samples a second. What is between two of them decides how they sound: the
 * console bends a curve through the last four (spu_curve.h). With g_spuClear it is a longer one that
 * keeps more of the high tones. */
int g_spuClear;
static float s_sharp[256][TAPS];

static void make_sharp(void) {
    int i, k;
    for (i = 0; i < 256; i++) {
        double sum = 0;
        for (k = 0; k < TAPS; k++) {            /* the last sample is TAPS / 2 ahead */
            double x = k - (TAPS / 2 - 1) - i / 256.0, w = cos(x * M_PI / TAPS);
            sum += s_sharp[i][k] = (float)((fabs(x) < 1e-9 ? 1 : sin(x * M_PI) / (x * M_PI)) * w * w);
        }
        for (k = 0; k < TAPS; k++) s_sharp[i][k] /= (float)sum;
    }
}

/* Between the samples, frac 1/4096ths after the one before the last. */
static int sample_at(const PortVoice *v) {
    const short *last = &v->buf[TAPS - 1 + v->pos];
    int i = v->frac >> 4, k;
    if (g_spuClear) {
        float sum = 0;
        for (k = 0; k < TAPS; k++) sum += last[k - (TAPS - 1)] * s_sharp[i][k];
        return (int)sum;
    }
    return (k_curve[255 - i] * last[-3] + k_curve[511 - i] * last[-2] + k_curve[256 + i] * last[-1] + k_curve[i] * last[0]) >> 15;
}

/* Many sounds at once: up to ROUND as it is, above that bent, so that the top is never cut off flat. */
static short limit(int v) {
    enum { ROUND = 26000, ROOM = 32767 - ROUND };
    int over = abs(v) - ROUND;
    if (over <= 0) return (short)v;
    over = ROUND + (int)((long long)over * ROOM / (over + ROOM));
    return (short)(v < 0 ? -over : over);
}

/* A voice that stops, begins anew or gets another volume jumps, and a jump is a click. What is
 * missing at that moment goes on from there to nothing, in about 2 ms: s_jump by frame, s_rest what is left. */
enum { PART = 1024 };
static float s_jump[PART][2], s_rest[2];

static void jump(PortVoice *v, int at, int l, int r) {
    s_jump[at][0] += v->out_l - l;
    s_jump[at][1] += v->out_r - r;
    v->jumps = 0;
}

int g_spuOnce;
/* Some levels have the hum of one thing at several heights, and all of them start at once: four, or twelve in a
 * wide picture, are not a chorus but one hum that is so many times as loud. */
static void share_loops(void) {
    int a, b, side;
    for (a = 0; a < SPU_NUM_VOICES; a++) {
        PortVoice *v = &s_voice[a];
        int sum[2] = { 0, 0 }, most[2] = { 0, 0 };
        if (!v->keyed || !v->loops) continue;
        for (b = 0; b < SPU_NUM_VOICES; b++) {
            const PortVoice *o = &s_voice[b];
            int vol[2] = { abs(o->vol_l), abs(o->vol_r) };
            if (!o->keyed || !o->loops || o->start_addr != v->start_addr || o->data != v->data || o->pitch != v->pitch) continue;
            for (side = 0; side < 2; side++) {
                sum[side] += vol[side];
                if (vol[side] > most[side]) most[side] = vol[side];
            }
        }
        for (side = 0; side < 2; side++) {
            float share = g_spuOnce && sum[side] ? (float)most[side] / sum[side] : 1;
            if (share != v->share[side]) v->jumps = 1;
            v->share[side] = share;
        }
    }
}

static void mix_voice(PortVoice *v, int (*sum)[2], int frames) {
    int i, l = 0, r = 0;
    for (i = 0; i < frames && v->keyed && v->pitch; i++) {
        int s;
        if (v->pos >= SPU_BLOCK_SAMPLES) {
            v->pos -= SPU_BLOCK_SAMPLES;
            if (!spu_decode_block(v)) { v->keyed = 0; break; }
            if (v->pos >= SPU_BLOCK_SAMPLES) v->pos = 0;
        }
        s = sample_at(v);
        if (v->dull) s = (int)(v->dulled += (s - v->dulled) * v->dull);
        l = r = s;
        if (v->side) {
            int late = v->heard[(v->heardAt - abs(v->side)) & (EAR - 1)];
            v->heard[v->heardAt++ & (EAR - 1)] = (short)s;
            v->shade += (late - v->shade) * (1 - 0.6f * abs(v->side) / EAR);
            if (v->side > 0) r = (int)v->shade;
            else l = (int)v->shade;
        }
        l = ((l * v->vol_l) >> 15) * s_master_vol >> 14;
        r = ((r * v->vol_r) >> 15) * s_master_vol >> 14;
        if (v->loops) {
            l = (int)(l * v->share[0]);
            r = (int)(r * v->share[1]);
        }
        if (v->jumps) jump(v, i, l, r);
        v->out_l = l;
        v->out_r = r;
        sum[i][0] += l;
        sum[i][1] += r;
        v->frac += v->pitch;
        v->pos  += (int)(v->frac >> 12);
        v->frac &= 0xFFF;
    }
    if (i < frames && (v->out_l || v->out_r)) {
        jump(v, i, 0, 0);
        v->out_l = v->out_r = 0;
    }
}

static void mix_part(short *out, int frames) {
    static int sum[PART][2];
    static short music[PART * 2];
    int i, side, vi;

    memset(sum, 0, sizeof(sum));
    memset(s_jump, 0, sizeof(s_jump));
    share_loops();
    for (vi = 0; vi <= SPU_NUM_VOICES; vi++) mix_voice(&s_voice[vi], sum, frames);
    for (i = 0; i < frames; i++) for (side = 0; side < 2; side++) {
        s_rest[side] = s_rest[side] * 0.97f + s_jump[i][side];
        out[i * 2 + side] = limit(sum[i][side] + (int)s_rest[side]);
    }
    if (g_portHooks.sound) g_portHooks.sound(out, frames, 0);
    memset(music, 0, (size_t)frames * 4);
    mix_stream(music, frames);
    if (g_portHooks.sound) g_portHooks.sound(music, frames, 1);
    for (i = 0; i < frames * 2; i++) out[i] = (short)(limit(out[i] + music[i]) * s_host_vol / 100);
}

static void SDLCALL spu_mix(void *ud, Uint8 *stream, int len) {
    short *out = (short *)stream;
    int frames = len / (int)(2 * sizeof(short)), from, n;
    (void)ud;
    for (from = 0; from < frames; from += n) {
        n = frames - from < PART ? frames - from : PART;
        mix_part(out + from * 2, n);
    }
    if (s_dump) {
        fwrite(stream, 1, (size_t)len, s_dump);
        s_dump_bytes += (unsigned int)len;
    }
}

int port_spu_init(void) {
    int i;
    memset(s_voice, 0, sizeof(s_voice));
    for (i = 0; i < SPU_NUM_VOICES; i++) {
        s_voice[i].data = s_spu_ram;
        s_voice[i].bytes = SPU_RAM_SIZE;
    }
    memset(s_spu_ram, 0, sizeof(s_spu_ram));
    make_sharp();
    s_xfer_addr = 0;
    s_host_vol = g_host_options.volume;
    spu_dump_open();

    if (getenv("PORT_NO_AUDIO")) {
        port_log("spu: audio disabled (PORT_NO_AUDIO)");
        s_steps = s_dump != 0;
        return 0;
    }
    {
        SDL_AudioSpec want, have;
        SDL_zero(want);
        want.freq     = SPU_RATE;
        want.format   = AUDIO_S16SYS;
        want.channels = 2;
        want.samples  = 1024;
        want.callback = spu_mix;
        s_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (!s_dev) {
            port_log("spu: SDL_OpenAudioDevice failed (%s); running silent",
                     SDL_GetError());
            return 0;
        }
        SDL_PauseAudioDevice(s_dev, 0);
        port_log("spu: SDL audio up (%d Hz, %d ch, %d-frame buffer)",
                 have.freq, have.channels, have.samples);
    }
    return 0;
}

/* After each step of the game. */
void port_spu_step(void) {
    static short part[SPU_RATE * PORT_FRAME_MS / 1000 * 2];
    if (s_steps) spu_mix(NULL, (Uint8 *)part, sizeof part);
}

void port_spu_set_volume(int percent) {
    s_host_vol = percent;
}

void port_spu_set_paused(int paused) {
    if (s_dev) SDL_PauseAudioDevice(s_dev, paused);
}

void port_spu_shutdown(void) {
    if (s_dev) {
        SDL_CloseAudioDevice(s_dev);
        s_dev = 0;
    }
    spu_dump_close();
}

/* ---- PSY-Q voice-control surface (matches src/sound.c externs) ----------- *
 * SpuSetKey(on_off, voice_bits): key voices on (1) or off (0) by bitmask. */
void SpuSetKey(int on_off, int voice_bits) {
    int v;
    SPU_LOCK();
    for (v = 0; v < SPU_NUM_VOICES; v++) {
        if (voice_bits & (1 << v)) {
            if (on_off) {
                port_trace_note(s_voice[v].start_addr, s_voice[v].pitch, s_voice[v].vol_l, s_voice[v].vol_r);
                spu_key_on(&s_voice[v]);
            } else {
                s_voice[v].keyed = 0;
            }
        }
    }
    SPU_UNLOCK();
}

/* SPU_OFF(0) / SPU_ON(1). PlaySoundEffect treats 0 and 3 as "voice is free". */
int SpuGetKeyStatus(unsigned voice_bits) {
    int v;
    int st = 0;
    SPU_LOCK();
    for (v = 0; v < SPU_NUM_VOICES; v++) {
        if ((voice_bits & (1u << v)) && s_voice[v].keyed) {
            st = 1;
            break;
        }
    }
    SPU_UNLOCK();
    return st;
}

/* The game builds a full PSY-Q SpuVoiceAttr and programs one voice at a time.
 * Field offsets are the real libspu ones (pitch @+0x14, addr @+0x1C), not the
 * cut-down SpuVoiceAttr in psyq_pc.h, so read them positionally.
 *
 * attr->mask is ignored: PlaySoundEffect fills volume, pitch and addr on every
 * call, which is the only shape this game uses. */
int SpuSetVoiceAttr(void *attr) {
    const unsigned char *a = (const unsigned char *)attr;
    unsigned int   voices;
    short          vol_l, vol_r;
    unsigned short pitch;
    unsigned int   addr;
    int v;

    if (!a) return 0;
    voices = *(const unsigned int *)(a + 0x00);
    vol_l  = *(const short *)(a + 0x08);
    vol_r  = *(const short *)(a + 0x0A);
    pitch  = *(const unsigned short *)(a + 0x14);
    addr   = *(const unsigned int *)(a + 0x1C);

    SPU_LOCK();
    for (v = 0; v < SPU_NUM_VOICES; v++) {
        if (voices & (1u << v)) {
            s_voice[v].vol_l      = vol_l;
            s_voice[v].vol_r      = vol_r;
            s_voice[v].jumps      = 1;
            s_voice[v].pitch      = pitch;
            s_voice[v].start_addr = addr & (SPU_RAM_SIZE - 1);
        }
    }
    SPU_UNLOCK();
    return 0;
}

void SpuSetVoicePitch(int voice, unsigned short pitch) {
    if (voice >= 0 && voice < SPU_NUM_VOICES) {
        SPU_LOCK();
        s_voice[voice].pitch = pitch;
        SPU_UNLOCK();
    }
}

void SpuGetVoicePitch(int voice, unsigned short *out) {
    if (out && voice >= 0 && voice < SPU_NUM_VOICES) {
        *out = s_voice[voice].pitch;
    }
}

void SpuSetVoiceVolume(int voice, short l, short r) {
    if (voice >= 0 && voice < SPU_NUM_VOICES) {
        SPU_LOCK();
        s_voice[voice].vol_l = l;
        s_voice[voice].vol_r = r;
        s_voice[voice].jumps = 1;
        SPU_UNLOCK();
    }
}

/* For headphones. side: -100 = from the left, 0 = in front, 100 = from the right. */
void port_spu_voice_side(int voice, int side) {
    int late = -side * 28 / 100;
    if (voice >= 0 && voice < SPU_NUM_VOICES) {
        SPU_LOCK();
        if (s_voice[voice].side != late) s_voice[voice].jumps = 1;
        if (!s_voice[voice].side) memset(s_voice[voice].heard, 0, sizeof(s_voice[voice].heard));
        s_voice[voice].side = late;
        SPU_UNLOCK();
    }
}

/* 0 = as it is, to 100: as from behind a wall. */
void port_spu_voice_dull(int voice, int percent) {
    if (voice >= 0 && voice < SPU_NUM_VOICES) {
        SPU_LOCK();
        s_voice[voice].dull = percent ? 1 - 0.88f * sqrtf(percent / 100.0f) : 0;
        SPU_UNLOCK();
    }
}

void SpuSetCommonCDVolume(short l, short r) {
    s_cd_vol_l = l;
    s_cd_vol_r = r;
}

/* SpuSetCommonAttr: only the master volume matters to the mixer. The PSY-Q
 * SpuCommonAttr has mvol at +0x04/+0x06 (left/right); average them. */
int SpuSetCommonAttr(void *attr) {
    const unsigned char *a = (const unsigned char *)attr;
    if (a) {
        int l = *(const short *)(a + 0x04);
        int r = *(const short *)(a + 0x06);
        int m = (l + r) / 2;
        if (m > 0) {
            s_master_vol = m > 0x3FFF ? 0x3FFF : m;
        }
    }
    return 0;
}

/* ---- SPU RAM transfer ---------------------------------------------------- *
 * UploadAudioToSPU programs a start address then pushes the level's ADPCM
 * blob across. (The transfer entry point is named SpuRead in symbol_addrs, but
 * the direction is main RAM -> SPU RAM, i.e. PSY-Q's SpuWrite.) */
int SpuSetTransferMode(int mode) { (void)mode; return 0; }

unsigned SpuSetTransferStartAddr(unsigned addr) {
    s_xfer_addr = (unsigned int)addr & (SPU_RAM_SIZE - 1);
    return addr;
}

unsigned SpuWrite(const unsigned char *src, unsigned size) {
    unsigned n = size;
    if (!src) return 0;
    if (s_xfer_addr + n > SPU_RAM_SIZE) {
        n = SPU_RAM_SIZE - s_xfer_addr;
    }
    SPU_LOCK();
    memcpy(s_spu_ram + s_xfer_addr, src, (size_t)n);
    s_spu_changed = 1;
    SPU_UNLOCK();
    s_xfer_addr += (unsigned int)n;
    return n;
}

/* symbol_addrs names the upload entry SpuRead; same transfer, same direction. */
unsigned SpuRead(const unsigned char *src, unsigned size) {
    return SpuWrite(src, size);
}

unsigned port_spu_memory_sum(void) {            /* for port_trace.c */
    const unsigned *w = (const unsigned *)(const void *)s_spu_ram;
    static unsigned sum;
    unsigned i;
    if (!s_spu_changed) return sum;
    for (i = 0, sum = 2166136261u; i < SPU_RAM_SIZE / 4; i++) sum = (sum ^ w[i]) * 16777619u;
    s_spu_changed = 0;
    return sum;
}

int SpuIsTransferCompleted(int mode) { (void)mode; return 1; }

/* The mixer has no reverb unit, so there is nothing to turn off. */
void SsUtReverbOff(void) { }

void SpuQuit(void) {
    port_spu_shutdown();
}
