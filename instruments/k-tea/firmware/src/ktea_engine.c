/* SPDX-License-Identifier: GPL-3.0-only */
/* K-Tea: a granular planet instrument for the M-VAVE FM-1. For Katie.
 *
 * One engine for the FM-1 (built on Dinghy) and for the browser (WebAssembly): integers only, no float,
 * no 64-bit division, no heap. Two owners:
 *   - the AUDIO side: kt_audio() (the FM-1's audio interrupt). It owns the grains, the filter, the reverb.
 *   - the MAIN side: everything else (keys, knobs, evolution, autoplay, the planet generator, the picture).
 * They share only volatile words with one writer each (ap_* main -> audio, ao_* and the event ring audio -> main).
 *
 * Memory: the grain source 128 KB, the reverb 23 KB, the picture layers ~90 KB: all in KT_POOL.
 *
 * Round 2: the lead synth (PolyBLEP oscillators into a zero-delay-feedback state-variable filter, Zavalishin's TPT
 * form, with drive), bodies that are morphing polyhedra (a lit, perspective 80-facet mesh), a 4D tesseract, fields
 * (floating neon roads, grids, a dithered 90s floor), our own chattering saucer aliens, an envoy of light, a maths
 * game, and an evolution that unlocks more of the picture the longer you play. */
#include <stdint.h>
#include "ktea_tables.h"
#include "ktea_planets.h"

#ifndef KT_POOL
#define KT_POOL
#endif
#ifndef KT_API
#define KT_API
#endif
#ifndef KT_HAVE_FONT
typedef struct {
    uint8_t h, pad, first, last;
    const uint8_t *adv, *bw;
    const uint16_t *off;
    const uint8_t *data;
} felucca_font_t;
#include "felucca_font.h"
#endif

#define KT_FS 44100
#define SRC_BITS 16
#define SRC_LEN (1u << SRC_BITS)
#define LW 120
#define LH 120
#define LN (LW * LH)
#define NSEED 10
#define MAXG 28
#define NPART 140
#define SUB 32

typedef struct { uint8_t ver, planet, p[6]; int8_t octave; uint8_t autoplay, shimmer, lens, pal, pulse, swell, hold, synth, pad; uint16_t evo; } kt_settings_t;
#define KT_SET_VER 2
enum { P_SIZE, P_DENS, P_SCAT, P_DRIFT, P_SPACE, P_TONE };
static const char *const P_NAME[6] = {"SIZE", "DENSITY", "SCATTER", "DRIFT", "SPACE", "TONE"};

/* ------------------------------------------------------------------ shared memory */
static int16_t kt_src[SRC_LEN + 1] KT_POOL;
/* the reverb: eight delay lines in a Hadamard feedback network, two of them read through a slow chorus */
#define RV_N 8
#define RV_TOT (1597 + 1993 + 2371 + 2803 + 3217 + 3659 + 4111 + 4561)
static int16_t kt_rv[RV_TOT] KT_POOL;
/* what the picture hears: the last 512 output samples (the oscilloscope), written by the audio side */
static int16_t kt_scl[512], kt_scr[512];
static volatile uint32_t ao_sc, ao_wpos;
static volatile int32_t ao_rev, ao_syn_env;
static uint8_t kt_tex[64 * 32] KT_POOL;
static uint16_t kt_glut[16 * 32];         /* glow colour x intensity */
static uint16_t kt_plut[64];              /* planet ramp */

/* main -> audio */
static volatile uint32_t ap_len = 8820, ap_spawn, ap_center, ap_pulse;
static volatile int32_t ap_scatter, ap_tone = 20000, ap_fb = 26000, ap_wet = 8000, ap_damp = 18000;
static volatile int32_t ap_ggain = 20000, ap_level = 0, ap_shimmer = 0;
static volatile uint32_t ap_kill, ap_bloom;
static volatile int32_t ap_imprint;              /* your playing written back into the planet's sound, Q15 */
/* the lead synth: main -> audio */
static volatile uint32_t ap_syn_inc = 10000000u, ap_syn_trig, ap_syn_gate;
static volatile int32_t ap_syn_cut = 40, ap_syn_k = 3000, ap_syn_envd = 36, ap_syn_dec = 40, ap_syn_glide = 5, ap_syn_vol, ap_syn_drive = 20000;
static volatile int32_t ao_syn;
typedef struct {
    volatile uint32_t rate;               /* playback rate Q16 */
    volatile int32_t gate;                /* target level Q15, 0 = release */
    volatile int32_t att, rel;            /* level step per SUB frames */
} seedshare_t;
static seedshare_t sd[NSEED];
/* audio -> main */
static volatile int32_t ao_amp[NSEED], ao_level, ao_peak;
typedef struct { uint8_t seed, pan, len8, amp; int8_t iv; } gev_t;
static gev_t kt_ev[64];
static volatile uint32_t ev_head;
static uint32_t ev_tail;
static volatile uint32_t ao_visual_event_drops;

/* ------------------------------------------------------------------ small helpers */
static int32_t kt_sine(uint32_t ph)       /* full cycle over 2^32 -> -32767..32767 (Dinghy's parabola) */
{
    int32_t x = (int32_t)ph >> 16, ax = x < 0 ? -x : x, y, ay;
    y = (x * (32768 - ax)) >> 13;
    ay = y < 0 ? -y : y;
    y += ((((y * ay) >> 15) - y) * 7373) >> 15;
    return y > 32767 ? 32767 : y < -32767 ? -32767 : y;
}
static uint32_t kt_hash(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static int32_t clamp16(int32_t v) { return v > 32767 ? 32767 : v < -32767 ? -32767 : v; }
static int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static uint32_t kt_isqrt(uint32_t v)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1;
        b >>= 2;
    }
    return r;
}
static uint32_t vnoise_w(uint32_t x, uint32_t y, uint32_t sh, uint32_t seed, uint32_t wrapx)   /* smooth value noise 0..255, cells of 2^sh; x wraps at wrapx */
{
    uint32_t cx = x >> sh, cy = y >> sh, cx1 = wrapx ? ((cx + 1u) % (wrapx >> sh)) : cx + 1u, fx = (x & ((1u << sh) - 1u)) << (8u - sh), fy = (y & ((1u << sh) - 1u)) << (8u - sh);
    uint32_t a = kt_hash(cx * 73856093u ^ cy * 19349663u ^ seed) & 255u, b = kt_hash(cx1 * 73856093u ^ cy * 19349663u ^ seed) & 255u;
    uint32_t c = kt_hash(cx * 73856093u ^ (cy + 1u) * 19349663u ^ seed) & 255u, d = kt_hash(cx1 * 73856093u ^ (cy + 1u) * 19349663u ^ seed) & 255u;
    uint32_t sx = fx * fx * (768u - 2u * fx) >> 16, sy = fy * fy * (768u - 2u * fy) >> 16;   /* smoothstep */
    uint32_t top = a * (256u - sx) + b * sx, bot = c * (256u - sx) + d * sx;
    return (top * (256u - sy) + bot * sy) >> 16;
}
static uint32_t vnoise(uint32_t x, uint32_t y, uint32_t sh, uint32_t seed) { return vnoise_w(x, y, sh, seed, 0); }
#define RGB565(r, g, b) ((uint16_t)((((uint32_t)(r) >> 3) << 11) | (((uint32_t)(g) >> 2) << 5) | ((uint32_t)(b) >> 3)))
static uint16_t add565(uint16_t a, uint16_t b)
{
    uint32_t r = (a >> 11) + (b >> 11), g = ((a >> 5) & 63u) + ((b >> 5) & 63u), bl = (a & 31u) + (b & 31u);
    if (r > 31u) r = 31u;
    if (g > 63u) g = 63u;
    if (bl > 31u) bl = 31u;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}
static uint16_t mix565(uint16_t a, uint16_t b, uint32_t t) /* t 0..256 */
{
    int32_t ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31, br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
    ar += ((br - ar) * (int32_t)t) >> 8;
    ag += ((bg - ag) * (int32_t)t) >> 8;
    ab += ((bb - ab) * (int32_t)t) >> 8;
    return (uint16_t)((ar << 11) | (ag << 5) | ab);
}
static uint16_t scale565(uint16_t a, uint32_t t) /* t 0..256 */
{
    uint32_t r = ((a >> 11) * t) >> 8, g = (((a >> 5) & 63u) * t) >> 8, b = ((a & 31u) * t) >> 8;
    return (uint16_t)((r << 11) | (g << 5) | b);
}
static void lerp3(const uint8_t *a, const uint8_t *b, uint32_t t, uint8_t *o) /* t 0..256 */
{
    int i;
    for (i = 0; i < 3; i++) o[i] = (uint8_t)(a[i] + (((int32_t)b[i] - a[i]) * (int32_t)t >> 8));
}

/* ================================================================== AUDIO SIDE */
typedef struct { uint32_t pos, rate, wph, winc; int32_t gl, gr; } grain_t;
static grain_t gr[MAXG];
static uint8_t gr_on[MAXG];
static int32_t sd_amp[NSEED];
static uint32_t a_rng = 0x1234567u, a_acc, a_beat, a_kill_seen, a_bloom_seen, a_rr;
static int32_t a_bloom, a_level, a_lpL, a_lpR, rv_z[RV_N], a_rev;
static uint32_t rv_pos[RV_N], rv_lfo, a_wpos;
static const uint32_t rv_len[RV_N] = {1597, 1993, 2371, 2803, 3217, 3659, 4111, 4561};
#define RVO1 1597
#define RVO2 (RVO1 + 1993)
#define RVO3 (RVO2 + 2371)
#define RVO4 (RVO3 + 2803)
#define RVO5 (RVO4 + 3217)
#define RVO6 (RVO5 + 3659)
#define RVO7 (RVO6 + 4111)
static int16_t *const rv_line[RV_N] = {kt_rv, kt_rv + RVO1, kt_rv + RVO2, kt_rv + RVO3, kt_rv + RVO4, kt_rv + RVO5, kt_rv + RVO6, kt_rv + RVO7};

static uint32_t a_rand(void) { a_rng ^= a_rng << 13; a_rng ^= a_rng >> 17; a_rng ^= a_rng << 5; return a_rng; }

static void a_spawn(int burst_seed)
{
    uint32_t i, r, k, nact = 0, pick = 0, best;
    int32_t scat = ap_scatter, amp, pan, iv = 0;
    grain_t *g;
    if (burst_seed >= 0) pick = (uint32_t)burst_seed;
    else {                                      /* a sounding seed, weighted by its level */
        int32_t tot = 0, x;
        for (i = 0; i < NSEED; i++) if (sd_amp[i] > 300) { tot += sd_amp[i] >> 4; nact++; }
        if (!nact) return;
        x = (int32_t)(a_rand() % (uint32_t)tot);
        for (i = 0; i < NSEED; i++) if (sd_amp[i] > 300) { x -= sd_amp[i] >> 4; if (x < 0) { pick = i; break; } }
    }
    if (sd_amp[pick] < 200) return;
    for (i = 0, k = 0, best = 0; i < MAXG; i++) {   /* a free grain, else the one most nearly done */
        if (!gr_on[i]) { k = i; break; }
        if (gr[i].wph > best) { best = gr[i].wph; k = i; }
    }
    g = &gr[k];
    r = a_rand();
    {   /* pitch: the seed's, sometimes an octave or a fifth away (scatter, shimmer), a little detuned */
        uint32_t rate = sd[pick].rate;
        if ((int32_t)(r & 32767u) < ap_shimmer) { rate <<= 1; iv = 12; }
        else if ((int32_t)((r >> 15) & 32767u) < scat >> 2) {
            uint32_t c = (r >> 3) % 3u;
            if (c == 0) { rate = (uint32_t)(((uint64_t)rate * 98304u) >> 16); iv = 7; }
            else if (c == 1) { rate <<= 1; iv = 12; }
            else { rate >>= 1; iv = -12; }
        }
        r = a_rand();
        {
            int32_t det = ((int32_t)(r & 2047u) - 1024) * (scat >> 7);     /* up to ~+-1.7 % */
            rate = (uint32_t)((int64_t)rate + (((int64_t)rate * det) >> 22));
        }
        g->rate = rate;
    }
    {   /* where in the planet's sound: around the scan point, scattered */
        int32_t off = ((int32_t)((r >> 11) & 65535u) - 32768) * (scat >> 7) >> 8;
        g->pos = ap_center + ((uint32_t)off << 16) + (a_rand() & 0xFFFFu);
    }
    {
        uint32_t len = ap_len, rr = a_rand();
        len = len * (96u + (rr & 63u)) >> 7;                  /* 0.75 .. 1.25 */
        if (len < 400u) len = 400u;
        g->wph = 0;
        g->winc = (512u << 16) / len;
        amp = (int32_t)((((int64_t)sd_amp[pick] * ap_ggain) >> 15) * (int32_t)(180u + ((rr >> 6) & 75u)) >> 8);
        pan = 128 + ((((int32_t)((rr >> 13) & 255u) - 128) * (9000 + (scat * 23 >> 5))) >> 15);
        pan = clampi(pan, 0, 255);
        g->gl = (amp * kt_sine(((uint32_t)(255 - pan)) << 22)) >> 15;   /* equal power over a quarter cycle */
        g->gr = (amp * kt_sine(((uint32_t)pan) << 22)) >> 15;
        gr_on[k] = 1;
        {   /* tell the picture */
            uint32_t h = ev_head;
            gev_t *e = &kt_ev[h & 63u];
            e->seed = (uint8_t)pick;
            e->pan = (uint8_t)pan;
            e->len8 = (uint8_t)clampi((int32_t)(len >> 8), 1, 255);
            e->amp = (uint8_t)clampi(amp >> 7, 1, 255);
            e->iv = (int8_t)iv;
            ev_head = h + 1u;
        }
    }
}

/* ---- the lead synth: three PolyBLEP saws and a sub, a ZDF (TPT) state-variable low-pass with drive */
static uint32_t s_ph[3], s_sub, s_vib, s_inc, s_trig_seen;
static int32_t s_env, s_amp, s_ic1, s_ic2;
static int32_t polyblep_saw(uint32_t ph, uint32_t inc)   /* Q15 saw, band-limited at the wrap */
{
    int32_t t = (int32_t)(ph >> 17), dt = (int32_t)(inc >> 17), s = t * 2 - 32768;   /* t 0..32767 */
    if (dt < 1) dt = 1;
    if (t < dt) { int32_t u = (t << 15) / dt; s -= u + u - ((u * u) >> 15) - 32768; }
    else if (t > 32768 - dt) { int32_t u = ((t - 32768) * 32768) / dt; s -= ((u * u) >> 15) + u + u + 32768; }
    return s;
}
static int32_t tan_q12(int32_t x)                 /* tan(x), x Q15 radians up to ~0.9 -> Q12 */
{
    int32_t x2 = (x * x) >> 15, x3 = (x2 * x) >> 15, x5 = (x3 * x2) >> 15, x7 = (x5 * x2) >> 15;
    return (x + x3 / 3 + (x5 * 2) / 15 + (x7 * 17) / 315) >> 3;
}
static void syn_block(int32_t *L, int32_t *R, uint32_t m)
{
    uint32_t tinc = ap_syn_inc, i, inc;
    int32_t st, g, k = ap_syn_k, a1, a2, a3, den, x, vibd, target, drive = ap_syn_drive;
    if (ap_syn_trig != s_trig_seen) { s_trig_seen = ap_syn_trig; s_env = 32767; if (s_amp < 1500) s_inc = tinc; }
    if (s_inc < tinc) { uint32_t d = tinc - s_inc; s_inc += (d >> ap_syn_glide) + 1u; }
    else if (s_inc > tinc) { uint32_t d = s_inc - tinc; s_inc -= (d >> ap_syn_glide) + 1u; }
    s_env -= (s_env * ap_syn_dec) >> 15;
    target = ap_syn_gate ? ap_syn_vol : 0;
    if (s_amp < target) { s_amp += 900; if (s_amp > target) s_amp = target; }
    else if (s_amp > target) { s_amp -= (s_amp >> 5) + 6; if (s_amp < target) s_amp = target; }
    ao_syn = s_amp;
    /* the cutoff in semitones over 55 Hz, opened by the envelope */
    st = clampi(ap_syn_cut + ((s_env * ap_syn_envd) >> 15), 0, 96);
    {
        uint32_t fc = st <= 60 ? (55u * KT_SEMI_Q16[60 + st]) >> 16 : (55u * 32u * KT_SEMI_Q16[st]) >> 16;   /* Hz */
        int32_t w = (int32_t)(fc * 2390u >> 10);         /* pi * fc / 44100, Q15: 32768 * pi / 44100 = 2.3343 */
        if (w > 27000) w = 27000;
        g = tan_q12(w);
    }
    den = 4096 + ((g * (g + k)) >> 12);
    a1 = (int32_t)((4096u << 15) / (uint32_t)den);
    a2 = (g * a1) >> 12;
    a3 = (g * a2) >> 12;
    s_vib += 486958u * m;                               /* vibrato ~5 Hz */
    vibd = ((int32_t)(s_inc >> 8) * (kt_sine(s_vib) >> 8)) >> 9;
    inc = s_inc + (uint32_t)vibd;
    for (i = 0; i < m; i++) {
        int32_t v0, v1, v2, v3, y;
        s_ph[0] += inc; s_ph[1] += inc + (inc >> 8); s_ph[2] += inc - (inc >> 8); s_sub += inc >> 1;
        x = polyblep_saw(s_ph[0], inc) + polyblep_saw(s_ph[1], inc) + polyblep_saw(s_ph[2], inc);
        x = (x >> 2) + ((s_sub & 0x80000000u) ? 7000 : -7000);
        x = (x * drive) >> 15;                          /* drive into a soft saturation */
        x = clampi(x, -32767, 32767);
        x = x - (int32_t)(((int64_t)x * x >> 15) * x >> 15) / 3;
        v0 = x >> 1;
        v3 = v0 - s_ic2;
        v1 = ((a1 * s_ic1) >> 15) + ((a2 * v3) >> 15);
        v2 = s_ic2 + ((a2 * s_ic1) >> 15) + ((a3 * v3) >> 15);
        s_ic1 = clampi(2 * v1 - s_ic1, -40000, 40000);
        s_ic2 = clampi(2 * v2 - s_ic2, -40000, 40000);
        y = (clampi(v2, -32767, 32767) * s_amp) >> 15;
        L[i] += y; R[i] += y;
    }
}

/* ---- the voice: "Katie ... for my love", sung soft at power-on and whenever you come home to K-TEA */
typedef struct { uint16_t ms, f1, f2, f3; uint8_t a1, a2, a3, voiced, noise; int8_t st; } kv_seg_t;
static const kv_seg_t KV[] = {
    /*  ms   F1    F2    F3   a1  a2  a3  vox noi  st */
    {  45,  400, 1800, 2600,  60,140,170,   0,210,  7 },    /* k: a breathy burst */
    { 170,  560, 1850, 2550, 255,200,120, 255,  0,  7 },    /* ay */
    { 100,  330, 2250, 2900, 255,200,140, 235,  0,  7 },    /*  -ee: the glide of "Kay" */
    {  45,  300, 1800, 2700,  40, 40, 40,   0,  0, 12 },    /* t: closure */
    {  22,  400, 1900, 3000,  60,150,220,   0,190, 12 },    /* t: release */
    { 420,  290, 2300, 3000, 255,190,150, 255,  0, 12 },    /* ee: long and sweet, a fourth above */
    { 300,  300, 2300, 3000,   0,  0,  0,   0,  0, 12 },    /* a breath */
    {  90,  400, 1300, 2600,  40, 80,120,   0,150, 12 },    /* f */
    { 170,  500,  900, 2400, 255,190, 80, 255,  0, 12 },    /* o */
    {  60,  430, 1180, 1650, 230,160, 70, 200,  0, 12 },    /* r */
    {  80,  280, 1100, 2300, 255, 60, 40, 110,  0,  9 },    /* m */
    { 150,  760, 1250, 2600, 255,210,110, 255,  0,  9 },    /* ah */
    { 100,  320, 2200, 2900, 255,190,120, 240,  0,  9 },    /*  -ee: "my" */
    {  70,  360, 1000, 2500, 240,120, 60, 190,  0,  7 },    /* l */
    { 520,  600, 1170, 2400, 255,190, 90, 255,  0,  7 },    /* uh: "love", long, with vibrato */
    {  90,  300, 1100, 2300, 200, 80, 40, 110, 50,  4 },    /* v: settling down to the third */
    { 300,  300, 1100, 2300,   0,  0,  0,   0,  0,  4 },    /* release */
};
#define KV_N ((int)(sizeof(KV) / sizeof(KV[0])))
static const int32_t KV_Q[3] = {5600, 3600, 2800};
static volatile uint32_t ap_kv_say, ap_kv_root = 60;
static volatile int32_t ao_kv_seg = -1, ao_kv_env;
static uint32_t kv_seen, kv_t, kv_end, kv_ph0, kv_ph1, kv_inc, kv_incv, kv_vib, kv_nz = 0x2545F491u;
static int kv_seg = -1;
static int32_t kv_f[3], kv_fa[3], kv_bf[3], kv_lo[3], kv_bp[3], kv_amp, kv_noi, kv_pk;
static uint32_t kv_inc_for(int st)
{
    int n = clampi((int)(ap_kv_root % 12u) + 55 + st, 36, 96) - 60;   /* "Kay" G4-ish, "tee" a fourth up */
    return (uint32_t)(((uint64_t)25480013u * KT_SEMI_Q16[60 + n]) >> 16);
}
static void kv_block(uint32_t m)
{
    const kv_seg_t *s;
    int k;
    if (ap_kv_say != kv_seen) {
        kv_seen = ap_kv_say;
        kv_seg = 0; kv_t = 0; kv_end = (uint32_t)KV[0].ms * 441u / 10u;
        kv_inc = kv_inc_for(KV[0].st);
        for (k = 0; k < 3; k++) { kv_f[k] = (&KV[0].f1)[k] * 11 / 10; kv_fa[k] = 0; kv_lo[k] = kv_bp[k] = 0; }
        kv_amp = kv_noi = 0;
    }
    if (kv_seg < 0) { ao_kv_seg = -1; ao_kv_env = 0; return; }
    kv_t += m;
    while (kv_seg >= 0 && kv_t >= kv_end) {
        if (++kv_seg >= KV_N) { kv_seg = -1; break; }
        kv_end += (uint32_t)KV[kv_seg].ms * 441u / 10u;
    }
    if (kv_seg < 0) { ao_kv_seg = -1; ao_kv_env = 0; return; }
    s = &KV[kv_seg];
    for (k = 0; k < 3; k++) {                         /* a woman's voice: formants x 1.1, gliding */
        int32_t tf = (int32_t)(&s->f1)[k] * 11 / 10, ta = (int32_t)(&s->a1)[k] << 7;
        kv_f[k] += (tf - kv_f[k]) >> 3;
        kv_fa[k] += (ta - kv_fa[k]) >> 3;
        kv_bf[k] = 2 * kt_sine((uint32_t)clampi(kv_f[k], 80, 4200) * 97391u);   /* it runs at 22 kHz */
    }
    kv_amp += (((int32_t)s->voiced << 7) - kv_amp) >> 3;
    kv_noi += (((int32_t)s->noise << 7) - kv_noi) >> 2;
    {
        uint32_t tgt = kv_inc_for(s->st);
        kv_inc = (uint32_t)((int32_t)kv_inc + (((int32_t)tgt - (int32_t)kv_inc) >> 3));
    }
    kv_vib += 554000u * m;                          /* 5.7 Hz, deeper on the held vowels */
    kv_incv = (kv_inc + (uint32_t)(((int32_t)(kv_inc >> 10) * kt_sine(kv_vib)) >> (KV[kv_seg].ms > 300 ? 11 : 13))) << 1;
    ao_kv_seg = kv_seg;
    ao_kv_env = kv_pk;
    kv_pk -= kv_pk >> 3;
}
static int32_t kv_sample(int32_t *right)            /* soft, breathy, two voices a hair apart; at half rate */
{
    int32_t inc = (int32_t)kv_incv, car, nz, sl = 0, k, mid;
    kv_ph0 += (uint32_t)inc;
    kv_ph1 += (uint32_t)inc + ((uint32_t)inc >> 9);  /* +3 cents: the chorus */
    car = ((int32_t)(kv_ph0 >> 17) - 16384) + ((int32_t)(kv_ph1 >> 17) - 16384);   /* two saws */
    car = (car * kv_amp) >> 16;
    kv_nz ^= kv_nz << 13; kv_nz ^= kv_nz >> 17; kv_nz ^= kv_nz << 5;
    nz = ((int32_t)(kv_nz >> 17) - 16384);
    mid = car + ((nz * kv_noi) >> 15) + ((nz * kv_amp) >> 19);   /* consonants, and a breath under the vowels */
    for (k = 0; k < 3; k++) {
        int32_t hi, b, f = kv_bf[k];
        kv_lo[k] = clampi(kv_lo[k] + ((f * kv_bp[k]) >> 15), -60000, 60000);
        hi = mid - kv_lo[k] - ((KV_Q[k] * kv_bp[k]) >> 15);
        kv_bp[k] = clampi(kv_bp[k] + ((f * hi) >> 15), -60000, 60000);
        b = (kv_bp[k] * kv_fa[k]) >> 15;
        sl += (b * KV_Q[k]) >> 15;
    }
    sl = clamp16(sl * 9 / 4);
    k = sl < 0 ? -sl : sl;
    if (k > kv_pk) kv_pk = k;
    *right = sl;
    return sl;
}

/* ---- PETITE VANILLA SCONE: five stuffed animals, each with a voice of its own */
#define NPL 5
static volatile uint32_t ap_pl_trig[NPL], ap_pl_inc[NPL];
static volatile int32_t ao_pl_env[NPL];
static uint32_t pl_seen[NPL], pl_t[NPL] = {~0u, ~0u, ~0u, ~0u, ~0u}, pl_ph[NPL], pl_ph2[NPL], pl_base[NPL], pl_cur[NPL];
static int32_t pl_env[NPL], pl_lo[NPL], pl_bp[NPL], pl_fc[NPL], pl_idx[NPL], pl_pk[NPL];
static const uint32_t PL_DUR[NPL] = {72000u, 28000u, 16000u, 31000u, 36000u};
static int pl_any;
static int32_t hv_x, hv_y;
static void pl_block(uint32_t m)                     /* per 32 samples: envelopes, glides, filter sweeps */
{
    int i;
    pl_any = 0;
    for (i = 0; i < NPL; i++) {
        uint32_t t;
        int32_t e = 0, g = 65536;
        if (ap_pl_trig[i] != pl_seen[i]) { pl_seen[i] = ap_pl_trig[i]; pl_base[i] = ap_pl_inc[i]; pl_t[i] = 0; pl_ph[i] = pl_ph2[i] = 0; pl_lo[i] = pl_bp[i] = 0; }
        t = pl_t[i];
        if (t >= PL_DUR[i]) { pl_env[i] = 0; ao_pl_env[i] = 0; continue; }
        switch (i) {
        case 0:                                         /* MANTA: a slow glide, up a little and down, like a whale far off */
            e = t < 8820u ? (int32_t)(t * 32767u / 8820u) : (int32_t)(32767u - (t - 8820u) * 32767u / (PL_DUR[0] - 8820u));
            g = t < 17640u ? 65536 + (int32_t)(t * 4000u / 17640u) : 69536 - (int32_t)((t - 17640u) * 9000u / (PL_DUR[0] - 17640u));
            break;
        case 1: {                                       /* OSTRICH: "hon-HONK", the second higher */
            uint32_t u = t < 13000u ? t : t - 13000u;
            e = u < 10500u ? (u < 600u ? (int32_t)(u * 54u) : 32000) : 0;
            g = (t < 13000u ? 62000 : 70000) - (int32_t)(u * 10000u / 13000u);
            pl_fc[i] = 2 * kt_sine(1150u * 97391u);
            break; }
        case 2: {                                       /* TOADSTOOL: three bubbly boops, up the chord */
            uint32_t u = t % 5300u, n = t / 5300u;
            static const int32_t UP[3] = {65536, 82570, 98193};   /* root, third, fifth */
            e = (int32_t)(32767u - u * 6u); if (e < 0) e = 0;
            g = (int32_t)(((int64_t)UP[n > 2u ? 2u : n] * (65536 + (int32_t)(65536u * 900u / (900u + u * 4u)))) >> 16);
            break; }
        case 3: {                                       /* CAT: "mi-aow", the mouth opening as the pitch rises and falls */
            e = t < 1800u ? (int32_t)(t * 18u) : t > 24000u ? (int32_t)((PL_DUR[3] - t) * 32767u / 7000u) : 32400;
            g = t < 11000u ? 65536 + (int32_t)(t * 9000u / 11000u) : 74536 - (int32_t)((t - 11000u) * 16000u / 20000u);
            pl_fc[i] = 2 * kt_sine((2700u - t * 1900u / PL_DUR[3]) * 97391u);
            break; }
        default: {                                      /* VANILLA MUSHROOM: a music box, three notes */
            uint32_t u = t % 5800u, n = t / 5800u;
            static const int32_t UP[3] = {65536, 98193, 131072};
            if (n > 2u) { n = 2u; u = t - 11600u; }
            e = (int32_t)(32767u - (u > 24000u ? 24000u : u) * 32767u / 25000u);
            g = UP[n];
            pl_idx[i] = (int32_t)(14000u - (u > 6000u ? 6000u : u) * 2u);
            break; }
        }
        pl_env[i] = e < 0 ? 0 : e;
        if (e > 0) pl_any = 1;
        pl_cur[i] = (uint32_t)(((uint64_t)pl_base[i] * (uint32_t)g) >> 15);   /* x 2: they run at 22 kHz */
        pl_t[i] = t + m;
        ao_pl_env[i] = pl_pk[i];
        pl_pk[i] -= pl_pk[i] >> 3;
    }
}
static void pl_sample(int32_t *x, int32_t *y)
{
    int i;
    if (!pl_any) return;
    for (i = 0; i < NPL; i++) {
        int32_t e = pl_env[i], s, r;
        uint32_t inc = pl_cur[i];
        if (!e) continue;
        switch (i) {
        case 0:                                         /* two sines a breath apart, left and right, and the octave */
            pl_ph[i] += inc; pl_ph2[i] += inc + (inc >> 8);
            s = (kt_sine(pl_ph[i]) + (kt_sine(pl_ph[i] << 1) >> 2)) >> 1;
            r = (kt_sine(pl_ph2[i]) + (kt_sine(pl_ph2[i] << 1) >> 2)) >> 1;
            s = (s * e) >> 16; r = (r * e) >> 16;
            break;
        case 1: case 3: {                               /* a reedy pulse (ostrich) or a saw (cat), through a band-pass */
            int32_t c, hi, f = pl_fc[i];
            pl_ph[i] += inc;
            c = i == 1 ? (pl_ph[i] < 0x38000000u ? 20000 : -2800) : ((int32_t)(pl_ph[i] >> 17) - 16384);
            pl_lo[i] = clampi(pl_lo[i] + ((f * pl_bp[i]) >> 15), -60000, 60000);
            hi = c - pl_lo[i] - ((i == 1 ? 7000 : 4500) * pl_bp[i] >> 15);
            pl_bp[i] = clampi(pl_bp[i] + ((f * hi) >> 15), -60000, 60000);
            s = ((pl_bp[i] * (i == 1 ? 5 : 3) / 10 + (c >> 3)) * e) >> 15;
            r = s;
            break; }
        case 2:                                         /* a plain sine, its pitch dropping fast: a bubble */
            pl_ph[i] += inc;
            s = r = (kt_sine(pl_ph[i]) * e * 3 / 4) >> 16;
            break;
        default:                                        /* FM bell, ratio 4: a tiny music box */
            pl_ph[i] += inc; pl_ph2[i] += (inc << 2) + (inc >> 6);
            s = kt_sine(pl_ph[i] + (uint32_t)(kt_sine(pl_ph2[i]) * pl_idx[i] >> 2) * 8u);
            s = (s * e) >> 17; r = s;
            break;
        }
        *x += s; *y += r;
        if (s < 0) s = -s;
        if (s > pl_pk[i]) pl_pk[i] = s;
    }
}

#define DETAIL_VOICE TX_ORBIT
#define DETAIL_X 149
#define DETAIL_Y 199
#include "fm1_native_detail.h"

KT_API void kt_audio(int32_t *out, uint32_t n)
{
    int32_t L[SUB], R[SUB];
    uint32_t base, i, j;
    if (ap_kill != a_kill_seen) { a_kill_seen = ap_kill; for (i = 0; i < MAXG; i++) gr_on[i] = 0; }
    if (ap_bloom != a_bloom_seen) { a_bloom_seen = ap_bloom; a_bloom = 14; }
    for (base = 0; base < n; base += SUB) {
        uint32_t m = n - base < SUB ? n - base : SUB;
        int32_t lvl_t = ap_level, peak = 0;
        for (i = 0; i < m; i++) L[i] = R[i] = 0;
        kv_block(m);
        pl_block(m);
        for (i = 0; i < NSEED; i++) {                 /* seed levels glide (slow swells, no clicks) */
            int32_t a = sd_amp[i], gt = sd[i].gate;
            if (a < gt) { a += sd[i].att; if (a > gt) a = gt; }
            else if (a > gt) { a -= sd[i].rel; if (a < gt) a = gt; }
            sd_amp[i] = a;
            ao_amp[i] = a;
        }
        {   /* new grains */
            uint32_t sp = ap_spawn * m;
            if (ap_pulse) {                             /* pulse: bursts on a slow beat, round the seeds */
                uint32_t ob = a_beat;
                a_beat += ap_pulse * m;
                if (a_beat < ob) {
                    for (j = 0; j < NSEED; j++) { a_rr = (a_rr + 1u) % NSEED; if (sd_amp[a_rr] > 300) break; }
                    if (sd_amp[a_rr] > 300) for (j = 0; j < 4u; j++) a_spawn((int)a_rr);
                }
                sp >>= 2;
            }
            a_acc += sp;
            while (a_acc >= (1u << 24)) { a_acc -= 1u << 24; a_spawn(-1); }
            if (a_bloom > 0) { a_bloom--; a_spawn(-1); a_spawn(-1); }
        }
        for (j = 0; j < MAXG; j++) {                  /* the grains */
            grain_t *g = &gr[j];
            uint32_t pos, rate, wph, winc;
            int32_t gl, grr;
            if (!gr_on[j]) continue;
            pos = g->pos; rate = g->rate; wph = g->wph; winc = g->winc; gl = g->gl; grr = g->gr;
            for (i = 0; i < m; i++) {
                uint32_t idx = pos >> 16;
                int32_t s0 = kt_src[idx], s1 = kt_src[idx + 1u], s, w;
                s = s0 + (((s1 - s0) * (int32_t)((pos >> 2) & 0x3FFFu)) >> 14);
                w = KT_HANN[wph >> 16];
                s = (s * w) >> 15;
                L[i] += (s * gl) >> 15;
                R[i] += (s * grr) >> 15;
                pos += rate;
                wph += winc;
                if (wph >= (512u << 16)) { gr_on[j] = 0; break; }
            }
            g->pos = pos; g->wph = wph;
        }
        if (ap_syn_vol || s_amp) syn_block(L, R, m);
        {   /* level (planet travel), tone, reverb */
            int32_t lv = a_level, step = (lvl_t > lv ? 48 : 64) * (int32_t)m / SUB;
            int32_t tone = ap_tone, fb = ap_fb, wet = ap_wet, dry = 32767 - (ap_wet >> 1), damp = ap_damp;
            if (lv < lvl_t) { lv += step; if (lv > lvl_t) lv = lvl_t; }
            else if (lv > lvl_t) { lv -= step; if (lv < lvl_t) lv = lvl_t; }
            a_level = lv;
            ao_level = lv;
            {
                int32_t fbn = (fb * 11585) >> 15;           /* the Hadamard's 1/sqrt(8), folded into the feedback */
                uint32_t ml;
                rv_lfo += 2913u * m;                        /* the chorus in the tail: ~0.03 Hz.. */
                ml = (uint32_t)(kt_sine(rv_lfo << 8) + 32768) >> 4;   /* 0..4096: up to 16 samples, Q8 */
                for (i = 0; i < m; i++) {
                    int32_t x = (L[i] * lv) >> 15, y = (R[i] * lv) >> 15, d[RV_N], t0, t1, t2, t3, k;
                    a_lpL += ((x - a_lpL) * tone) >> 15;
                    a_lpR += ((y - a_lpR) * tone) >> 15;
                    x = clamp16(a_lpL);
                    y = clamp16(a_lpR);
                    if (!(i & 1u)) {                       /* the voice and the plush toys: computed at 22 kHz, interpolated */
                        int32_t vx = 0, vy = 0;
                        if (kv_seg >= 0) vx = kv_sample(&vy);
                        pl_sample(&vx, &vy);
                        x += (hv_x + vx) >> 1; y += (hv_y + vy) >> 1;
                        hv_x = vx; hv_y = vy;
                    } else { x += hv_x; y += hv_y; }
                    if (x > 24000) x = 24000 + ((x - 24000) >> 2); else if (x < -24000) x = -24000 + ((x + 24000) >> 2);   /* a soft knee */
                    if (y > 24000) y = 24000 + ((y - 24000) >> 2); else if (y < -24000) y = -24000 + ((y + 24000) >> 2);
                    x = clamp16(x); y = clamp16(y);
                    if (ap_imprint) {                       /* imprint: the planet's sound takes in what you play */
                        uint32_t w = a_wpos;
                        int32_t mono = (x + y) >> 1, sv = kt_src[w], mix = ap_imprint;
                        kt_src[w] = (int16_t)clamp16((sv * (32768 - mix) + mono * mix * 2) >> 15);
                        if (w == 0u) kt_src[SRC_LEN] = kt_src[0];
                        a_wpos = (w + 1u) & (SRC_LEN - 1u);
                    }
                    for (k = 0; k < RV_N; k++) {
                        uint32_t p = rv_pos[k];
                        int32_t v;
                        if (k == 1 || k == 6) {             /* two lines read through the chorus: linear interpolation */
                            uint32_t off = ((k == 1 ? ml : 4096u - ml) >> 8) + 1u, fr = (k == 1 ? ml : 4096u - ml) & 255u;
                            uint32_t q0 = p + off, q1 = q0 + 1u;
                            if (q0 >= rv_len[k]) q0 -= rv_len[k];
                            if (q1 >= rv_len[k]) q1 -= rv_len[k];
                            v = rv_line[k][q0] + (((rv_line[k][q1] - rv_line[k][q0]) * (int32_t)fr) >> 8);
                        } else v = rv_line[k][p];
                        rv_z[k] += ((v - rv_z[k]) * damp) >> 15;
                        d[k] = rv_z[k];
                    }
                    /* 8-point Hadamard: three rounds of butterflies */
                    for (k = 0; k < 8; k += 2) { t0 = d[k]; t1 = d[k + 1]; d[k] = t0 + t1; d[k + 1] = t0 - t1; }
                    for (k = 0; k < 8; k += 4) { t0 = d[k]; t1 = d[k + 1]; t2 = d[k + 2]; t3 = d[k + 3]; d[k] = t0 + t2; d[k + 1] = t1 + t3; d[k + 2] = t0 - t2; d[k + 3] = t1 - t3; }
                    for (k = 0; k < 4; k++) { t0 = d[k]; t1 = d[k + 4]; d[k] = t0 + t1; d[k + 4] = t0 - t1; }
                    for (k = 0; k < RV_N; k++) {
                        rv_line[k][rv_pos[k]] = (int16_t)clamp16(((((k & 1) ? y : x) * 10923) >> 15) + ((d[k] * fbn) >> 15));
                        if (++rv_pos[k] >= rv_len[k]) rv_pos[k] = 0;
                    }
                    t0 = rv_z[0] + rv_z[2] + rv_z[4] + rv_z[6];
                    t1 = rv_z[1] + rv_z[3] + rv_z[5] + rv_z[7];
                    x = ((x * dry) >> 15) + ((t0 * wet) >> 15);
                    y = ((y * dry) >> 15) + ((t1 * wet) >> 15);
                    if (x > 26000) x = 26000 + ((x - 26000) >> 2); else if (x < -26000) x = -26000 + ((x + 26000) >> 2);   /* a soft knee before the wall */
                    if (y > 26000) y = 26000 + ((y - 26000) >> 2); else if (y < -26000) y = -26000 + ((y + 26000) >> 2);
                    x = clamp16(x); y = clamp16(y);
                    detail_mix(&x,&y);
                    out[2u * (base + i)] += x;
                    out[2u * (base + i) + 1u] += y;
                    {   /* the oscilloscope's ring */
                        uint32_t sc = ao_sc;
                        kt_scl[sc & 511u] = (int16_t)x; kt_scr[sc & 511u] = (int16_t)y;
                        ao_sc = sc + 1u;
                    }
                    if (x < 0) x = -x;
                    if (x > peak) peak = x;
                    t0 = t0 < 0 ? -t0 : t0;
                    if (t0 > a_rev) a_rev = t0; else a_rev -= a_rev >> 12;
                }
                ao_rev = a_rev;
                ao_wpos = a_wpos;
                ao_syn_env = s_env;
            }
            ao_peak = peak;
        }
    }
}

/* ================================================================== MAIN SIDE */
static uint32_t m_rng = 0xC0FFEEu;
static uint32_t m_rand(void) { m_rng ^= m_rng << 13; m_rng ^= m_rng >> 17; m_rng ^= m_rng << 5; return m_rng; }

static kt_settings_t S;
/* Internal note keys cover the panel and MIDI 100..227. The wider key uses existing alignment padding. */
typedef struct { int16_t key; uint8_t on, deg, note, autos, latched; uint32_t until, born; uint16_t theta; int16_t speed; } seedm_t;
static seedm_t sm[NSEED];
static int cur_planet = -1, next_planet;
static uint32_t now_ms, last_ms, next_auto, popup_until, title_until, splash_until, flash_until;
static int popup_p = -1, help_on;
static uint32_t center_q16;                    /* scan position */
static int32_t walk[6], walk_t[6];
static uint32_t walk_next[6];
static int warp;                               /* 0 still, 1 fading out, 2 generating, 3 fading in */
static uint32_t gen_pos, gen_phase;

static int src_note;
static int save_req;

/* ---- the planet generator: fills kt_src with a seamless loop (integer cycles over the buffer) */
typedef struct { uint32_t inc, am_inc; int32_t amp, am_depth; } partial_t;
static partial_t gp[40];
static int gp_n;
typedef struct { uint32_t pos; uint32_t inc[4]; int32_t amp[4]; uint8_t sh[4]; } strike_t;
static strike_t gs[16];
static int gs_n;
static uint32_t g_seed, g_fund_c;
static int32_t g_noise, g_noise_f, g_noise_q, g_noise_am, g_crackle, g_fm, g_clip, g_strike_amp, g_air;
static int32_t gn_low, gn_band, gn_low2, gn_band2, g_prescale, g_peak, g_chirp, g_fm_lfo = 1, g_fm_sh = 4;
static uint32_t gch_pos[6], gch_c0[6], gch_c1[6];
static uint32_t g_fm_ph[2], g_fm_inc[2], g_noise_am_inc;

static uint32_t cycles_for(int midi)            /* integer cycles over the 65536-sample loop */
{
    /* f = 440 * 2^((midi-69)/12); cycles = f * 65536 / 44100. 440 * 65536 / 44100 = 653.88 */
    int st = midi - 69;
    uint32_t c = 653880u;                       /* x1000 */
    while (st >= 12) { c <<= 1; st -= 12; }
    while (st < 0) { c >>= 1; st += 12; }
    c = (uint32_t)(((uint64_t)c * KT_SEMI_Q16[60 + st]) >> 16);
    return (c + 500u) / 1000u;
}
static void gadd(uint32_t cycles, int32_t amp, uint32_t am_c, int32_t am_depth)
{
    if (gp_n >= 40 || cycles == 0 || cycles >= 29000u) return;
    gp[gp_n].inc = cycles << 16;
    gp[gp_n].am_inc = am_c << 16;
    gp[gp_n].amp = amp;
    gp[gp_n].am_depth = am_depth;
    gp_n++;
}
static int32_t formant_amp(uint32_t cyc)        /* an 'ah' choir: peaks near 700, 1150, 2800 Hz */
{
    static const int32_t F[3] = {1040, 1710, 4160}, W[3] = {420, 520, 900}, A[3] = {32767, 20000, 9000};
    int32_t a = 900, k;
    for (k = 0; k < 3; k++) {
        int32_t d = (int32_t)cyc - F[k];
        if (d < 0) d = -d;
        if (d < W[k]) a += A[k] * (W[k] - d) / W[k];
    }
    return a;
}
static void gen_setup(int pl)
{
    const kt_planet_t *P = &KT_PLANETS[pl];
    uint32_t f, h, k;
    int i;
    src_note = P->root + 12;
    f = cycles_for(src_note);
    g_fund_c = f;
    g_seed = 0x9E3779B9u * (uint32_t)(pl + 1);
    gp_n = gs_n = 0;
    g_noise = g_crackle = g_fm = g_clip = g_strike_amp = g_air = g_chirp = 0;
    g_fm_lfo = 1; g_fm_sh = 4;
    g_noise_f = 8000; g_noise_q = 20000; g_noise_am = 0; g_noise_am_inc = 2u << 16;
    gn_low = gn_band = gn_low2 = gn_band2 = 0;
    switch (P->kind) {
    case KIND_KTEA:                              /* warm pad and little tea-cup chimes */
        for (h = 1; h <= 6; h++) { gadd(f * h, 9000 / (int32_t)h, h, 6000); gadd(f * h + 1u, 6000 / (int32_t)h, h + 1u, 8000); }
        gadd(f * 2u - 1u, 3000, 3, 12000);
        g_strike_amp = 1;
        g_noise = 1200; g_noise_f = 22000; g_noise_q = 9000; g_noise_am = 26000; g_noise_am_inc = 3u << 16;
        break;
    case KIND_CRYSTAL: {                          /* glass: inharmonic bell partials, slow shimmer */
        static const uint32_t R[6] = {1000, 2756, 5404, 8933, 13340, 2000};
        for (i = 0; i < 6; i++) gadd((f * 2u * R[i] + 500u) / 1000u, 7000 - i * 800, (uint32_t)(1 + i), 16000);
        for (i = 0; i < 3; i++) gadd((f * 4u * R[i] + 500u) / 1000u + 1u, 2400, (uint32_t)(2 + i), 22000);
        g_strike_amp = 1;
        break; }
    case KIND_AMBER:                              /* a warm saw choir, three slightly apart */
        for (h = 1; h <= 16; h++) {
            int32_t a = 16000 / (int32_t)h;
            if (h > 8) a = a * (int32_t)(20 - h) / 12;
            gadd(f * h, a, h & 3u, 4000);
            gadd(f * h + h, a * 3 / 4, 1, 6000);
            gadd(f * h - h, a / 2, 2, 6000);
        }
        break;
    case KIND_MOSS:                               /* breath through a flute, wind in leaves */
        gadd(f, 14000, 2, 10000); gadd(f * 2u, 4500, 3, 14000); gadd(f * 3u, 2000, 5, 18000);
        gadd(f * 2u + 2u, 3000, 1, 12000);
        g_noise = 9000; g_noise_f = 5200; g_noise_q = 6000; g_noise_am = 22000; g_noise_am_inc = 3u << 16;
        g_air = 1;
        break;
    case KIND_TIDE:                               /* whale song gliding over a slow surf */
        g_fm = 1;
        g_fm_inc[0] = f << 16; g_fm_inc[1] = (f * 3u / 2u) << 16;
        g_fm_ph[0] = g_fm_ph[1] = 0;
        gadd(f / 2u, 5000, 1, 20000);
        g_noise = 10000; g_noise_f = 1600; g_noise_q = 30000; g_noise_am = 30000; g_noise_am_inc = 2u << 16;
        break;
    case KIND_EMBER:                              /* a low drone, crackling */
        gadd(f / 2u, 9000, 1, 8000); gadd(f, 12000, 2, 6000); gadd(f * 2u, 7000, 3, 9000); gadd(f * 3u, 4000, 1, 12000);
        gadd(f + 1u, 6000, 4, 8000); gadd(f * 5u, 1800, 5, 20000);
        g_crackle = 12000; g_clip = 1;
        g_noise = 2500; g_noise_f = 2600; g_noise_q = 14000; g_noise_am = 16000;
        break;
    case KIND_AURORA:                             /* a choir: harmonics shaped by vowel formants */
        for (h = 1; h <= 30; h++) {
            int32_t a = formant_amp(f * h) * 3 / (int32_t)(h + 4);
            gadd(f * h, a, h % 4u + 1u, 7000);
            gadd(f * h + 1u + (h >> 3), a * 2 / 3, h % 3u + 1u, 9000);
        }
        g_noise = 1400; g_noise_f = 14000; g_noise_q = 12000; g_noise_am = 20000;
        break;
    case KIND_XENO:                               /* theremin warbles over a whole-tone shimmer, ring-mod bleeps */
        g_fm = 1; g_fm_lfo = 5; g_fm_sh = 5;
        g_fm_inc[0] = (f * 2u) << 16; g_fm_inc[1] = (f * 3u) << 16;
        g_fm_ph[0] = g_fm_ph[1] = 0;
        gadd(f, 9000, 12, 26000); gadd(f * 2u + 1u, 5000, 9, 30000); gadd(f * 4u + 3u, 2200, 16, 30000);
        gadd(f / 2u, 7000, 1, 6000); gadd((f * 1414u + 500u) / 1000u, 3000, 7, 28000);
        g_strike_amp = 2;
        g_noise = 1500; g_noise_f = 18000; g_noise_q = 6000; g_noise_am = 30000; g_noise_am_inc = 6u << 16;
        break;
    case KIND_RAID:                               /* a soft detuned choir drifting, sonar pings far off */
        for (h = 1; h <= 8; h++) {
            int32_t a = 13000 / (int32_t)(h * h > 4 ? h * h / 2 : h);
            gadd(f * h, a, (h & 1u) + 1u, 9000);
            gadd(f * h + h, a * 2 / 3, 1, 12000);
            gadd(f * h - h, a * 2 / 3, 2, 12000);
        }
        gadd(f / 2u, 9000, 1, 2000);
        g_chirp = 5;
        for (i = 0; i < g_chirp; i++) {
            uint32_t r = kt_hash(g_seed + (uint32_t)i * 131u), c0 = 600u + (r & 511u);   /* Hz */
            gch_pos[i] = (uint32_t)i * (SRC_LEN / 5u) + ((r >> 12) & 4095u);
            gch_c0[i] = c0 * 97391u;                  /* 2^32 / 44100 = 97391.5 */
            gch_c1[i] = (gch_c0[i] / 4u) / 16384u;   /* a gentle fall, a quarter of the pitch */
        }
        break;
    case KIND_NUMERIA:                            /* a square-wave organ and marimba: a 90s sound card */
        for (h = 1; h <= 9; h += 2) gadd(f * h, 12000 / (int32_t)h, 2, 4000);
        gadd(f * 2u, 5000, 4, 9000); gadd(f * 2u + 2u, 3000, 3, 9000);
        g_strike_amp = 3;
        break;
    case KIND_SKYWAY:                             /* a gated saw pad over a sub: night driving */
        for (h = 1; h <= 10; h++) {
            int32_t a = 13000 / (int32_t)h;
            gadd(f * h, a, 8, 26000);
            gadd(f * h + h, a * 2 / 3, 8, 26000);
        }
        gadd(f / 2u, 12000, 4, 8000);
        g_noise = 1600; g_noise_f = 26000; g_noise_q = 8000; g_noise_am = 30000; g_noise_am_inc = 32u << 16;
        break;
    case KIND_SCONE:                              /* a music box over a soft, warm pad: tea time with the plush toys */
        gadd(f, 10000, 1, 5000); gadd(f + 1u, 7000, 2, 6000);
        gadd(f * 2u, 5000, 2, 8000); gadd(f * 3u + 1u, 2400, 3, 9000); gadd(f * 4u, 1500, 4, 12000);
        g_strike_amp = 1;
        g_noise = 700; g_noise_f = 20000; g_noise_q = 12000; g_noise_am = 20000; g_noise_am_inc = 2u << 16;
        break;
    default:                                      /* NEBULA: a sub drone, far stars of high partials */
        gadd(f / 2u, 12000, 1, 6000); gadd(f, 9000, 2, 9000); gadd(f + 1u, 6000, 1, 9000);
        { static const uint8_t H[6] = {8, 11, 13, 17, 19, 23};
          for (i = 0; i < 6; i++) gadd(f * H[i], 2600, (uint32_t)(3 + i), 30000); }
        g_noise = 3000; g_noise_f = 3000; g_noise_q = 16000; g_noise_am = 26000;
        break;
    }
    if (g_strike_amp) {                           /* chimes: struck at fixed places, decaying, wrapping around */
        gs_n = 12;
        for (i = 0; i < gs_n; i++) {
            uint32_t r = kt_hash(g_seed + (uint32_t)i * 77u), deg = r % 5u;
            static const uint8_t PENT[5] = {0, 2, 4, 7, 9};
            int st = PENT[deg] + 12 * (int)((r >> 8) & 1u) + (P->kind == KIND_CRYSTAL ? 12 : 12);
            uint32_t c = cycles_for(src_note + st);
            static const uint32_t BRS[4][4] = {{1000, 2000, 3011, 4166}, {1000, 2000, 3011, 4166}, {1000, 1414, 2828, 3990}, {1000, 3932, 9238, 2000}};
            const uint32_t *BR = BRS[g_strike_amp & 3];
            gs[i].pos = (uint32_t)i * (SRC_LEN / 12u) + ((r >> 12) & 2047u);
            for (k = 0; k < 4; k++) {
                gs[i].inc[k] = ((c * BR[k] + 500u) / 1000u) << 16;
                gs[i].amp[k] = (int32_t)(9000u >> k) * (P->kind == KIND_CRYSTAL ? 2 : 1);
                gs[i].sh[k] = (uint8_t)(g_strike_amp == 3 ? 6 - (k > 0) : 7 - (k > 1));
            }
        }
    }
    {   /* prescale: the sum of all amplitudes fits in int16 */
        int32_t tot = g_noise + g_crackle + (g_fm ? 18000 : 0) + (g_strike_amp ? 30000 : 0) + g_chirp * 4000;
        for (i = 0; i < gp_n; i++) tot += gp[i].amp;
        if (tot < 1) tot = 1;
        g_prescale = (int32_t)(((int64_t)30000 << 15) / tot);
        if (g_prescale > 4 * 32767) g_prescale = 4 * 32767;
    }
    /* noise filter pre-roll over the loop's last 4096 samples: the loop closes without a seam */
    for (h = SRC_LEN - 4096u; h < SRC_LEN; h++) {
        int32_t x = ((int32_t)(kt_hash(h ^ g_seed) >> 16) - 32768) >> 1;
        gn_low += (g_noise_f * gn_band) >> 15;
        gn_band += (g_noise_f * (x - gn_low - ((g_noise_q * gn_band) >> 15))) >> 15;
        gn_band = clampi(gn_band, -60000, 60000);
    }
}
static int32_t gen_sample(uint32_t p)
{
    int32_t s = 0, i, k;
    for (i = 0; i < gp_n; i++) {
        partial_t *q = &gp[i];
        int32_t am = 32768 - q->am_depth + ((q->am_depth * ((kt_sine(q->am_inc * p) + 32768) >> 1)) >> 15);
        s += (int32_t)(((int64_t)kt_sine(q->inc * p) * ((q->amp * am) >> 15)) >> 15);
    }
    if (g_noise) {
        int32_t x = ((int32_t)(kt_hash(p ^ g_seed) >> 16) - 32768) >> 1, am;
        gn_low += (g_noise_f * gn_band) >> 15;
        gn_band += (g_noise_f * (x - gn_low - ((g_noise_q * gn_band) >> 15))) >> 15;
        gn_band = clampi(gn_band, -60000, 60000);
        am = 32768 - g_noise_am + ((g_noise_am * ((kt_sine(g_noise_am_inc * p) + 32768) >> 1)) >> 15);
        if (g_air) am = (am * (24000 + (kt_sine((5u << 16) * p + 0x40000000u) >> 2))) >> 15;
        s += (((gn_band * g_noise) >> 15) * am) >> 15;
    }
    if (g_crackle) {                              /* sparse cracks: random-access, one per block maybe */
        uint32_t b = p >> 9, hsh = kt_hash(b * 2654435761u ^ g_seed), st = (hsh >> 8) & 511u, t = p & 511u;
        if ((hsh & 255u) < 70u && t >= st) {
            uint32_t dt = t - st;
            if (dt < 255u) {
                int32_t x = ((int32_t)(kt_hash(p * 7u) >> 16) - 32768);
                s += (((x * KT_EXPDEC[dt]) >> 15) * g_crackle) >> 15;
            }
        }
    }
    if (g_fm) {                                   /* two whale voices: slow pitch glides, integer LFO cycles */
        for (k = 0; k < 2; k++) {
            int32_t lfo = kt_sine(((uint32_t)(g_fm_lfo * (1 + k)) << 16) * p + (uint32_t)k * 0x5000000u);
            uint32_t inc = g_fm_inc[k] + (uint32_t)(((int64_t)(int32_t)(g_fm_inc[k] >> g_fm_sh) * lfo) >> 15);
            int32_t sw = 32768 - 22000 + ((22000 * ((kt_sine((uint32_t)(3 - k) << 16 * 1 * 1 ? ((uint32_t)(3 - k) << 16) * p : 0) + 32768) >> 1)) >> 15);
            g_fm_ph[k] += inc;
            s += (((kt_sine(g_fm_ph[k]) + (kt_sine(g_fm_ph[k] * 2u) >> 2)) * 9000 >> 15) * sw) >> 15;
        }
    }
    if (g_strike_amp) {
        for (i = 0; i < gs_n; i++) {
            uint32_t dt = (p - gs[i].pos) & (SRC_LEN - 1u);
            if (dt < (255u << 7)) {
                for (k = 0; k < 4; k++) {
                    uint32_t e = dt >> gs[i].sh[k];
                    if (e < 255u) s += (((kt_sine(gs[i].inc[k] * dt) * gs[i].amp[k]) >> 15) * KT_EXPDEC[e]) >> 15;
                }
            }
        }
    }
    for (i = 0; i < g_chirp; i++) {                 /* sonar pings: the pitch sinks a little; modular phase stays exact */
        uint32_t dt = (p - gch_pos[i]) & (SRC_LEN - 1u);
        if (dt < 8192u) {
            uint32_t ph = gch_c0[i] * dt - gch_c1[i] * dt * dt;
            int32_t v = (kt_sine(ph) * 4000) >> 15;
            s += (v * KT_EXPDEC[dt >> 5]) >> 15;
        }
    }
    s = (int32_t)(((int64_t)s * g_prescale) >> 15);
    if (g_clip) {                                 /* a soft clip: warmth */
        int32_t x = clampi(s, -32767, 32767), x3 = (int32_t)(((int64_t)x * x >> 15) * x >> 15);
        s = x * 3 / 2 - x3 / 2;
    }
    return clamp16(s);
}

/* ================================================================== THE PICTURE
 * One world, two speeds. Underneath: a fluid field (domain-warped noise that flows and zooms past you, so you are
 * always travelling) carrying dye that every grain drops in and the currents carry away. On top: the body, a glass
 * polyhedron that morphs and that the actual waveform shakes; an oscilloscope halo; swarms riding the field's
 * currents; glowing creatures whose bells beat with their grains.
 * The same modulators move the sound and the picture: two slow LFOs, the envelope follower, the synth's filter
 * envelope and the reverb's tail. */
#define PCX 60                                  /* (half-resolution centre: the screen's is 120, 132) */
#define PCY 66
#define PR 25
#define CX 120
#define CY 132
#define FW 60                                   /* the field: 60 x 60 cells of 4 x 4 pixels */
#define FH 60
#define HZ 168                                  /* where the floor plane meets the sky (lens ROADS) */

static int32_t eff(int p);
static uint32_t lfo1_ph, lfo2_ph;
static int32_t m_lfo1, m_lfo2, m_env, m_rev, m_syn;
static int16_t wave[128], wave_r[128];          /* this frame's oscillation, triggered like a scope */

/* ---- evolution: the longer you play, the more of the picture opens */
static const uint16_t EVO_AT[9] = {0, 300, 1200, 3000, 6000, 10000, 15000, 22000, 30000};
static const char *const EVO_NAME[9] = {"", "CONSTELLATIONS", "ORBIT RINGS", "TESSERACT", "COLOUR DRIFT", "ECHOES", "AURORA", "INNER CORE", "HYPERSPACE"};
static uint32_t evo;
static int evo_lvl, evo_grain;
static int evo_level(void) { int l = 0; while (l < 8 && evo >= EVO_AT[l + 1]) l++; return l; }
static void evo_add(uint32_t n);

/* ---- the body: an icosahedron split once (42 vertices, 80 facets), its radius following a shape */
#define NV 42
#define NF 80
#define NE 120
static int16_t mv[NV][3];                       /* unit directions, Q14 */
static uint8_t mf[NF][3], me[NE][2], mef[NE][2], mv_orig[NV];
static int32_t bz[NV];                          /* depth this frame, Q12 */
static int32_t psx[NV], psy[NV];                /* projected, full-res Q4 */
static int32_t cpx[NV], cpy[NV];                /* the inner core, projected */
static int32_t vbump[NV];                       /* grains push vertices out, Q12 */
static uint8_t vtex[NV], f_front[NF], f_light[NF], f_order[NF];
static int32_t f_z[NF];
static int f_nvis;
static uint32_t morph_t, rot_y, body_ph, jit_t, flow;
static int morph_i, body_rad = 50;              /* full-res radius, for what hides behind it */
static const char *const SH_NAME[SH_N] = {"ORB", "CUBE", "OCTAHEDRON", "STAR", "GEM", "WOBBLE", "TETRA", "TWIST"};

static void mesh_init(void)
{
    static const int8_t IV[12][3] = {{-1, 2, 0}, {1, 2, 0}, {-1, -2, 0}, {1, -2, 0}, {0, -1, 2}, {0, 1, 2},
                                     {0, -1, -2}, {0, 1, -2}, {2, 0, -1}, {2, 0, 1}, {-2, 0, -1}, {-2, 0, 1}};
    static const uint8_t IF[20][3] = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4},
                                      {11, 10, 2}, {10, 7, 6}, {7, 1, 8}, {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8},
                                      {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
    uint8_t ma[30], mb[30], mi[30];
    int nm = 0, nv = 12, nf = 0, ne = 0, i, j, k;
    for (i = 0; i < 12; i++) {
        for (k = 0; k < 3; k++) { int c = IV[i][k]; mv[i][k] = (int16_t)(c == 0 ? 0 : c == 1 ? 8613 : c == -1 ? -8613 : c == 2 ? 13937 : -13937); }
        mv_orig[i] = 1;
    }
    for (i = 0; i < 20; i++) {
        uint8_t a = IF[i][0], b = IF[i][1], c = IF[i][2], m[3];
        int32_t e1[3], e2[3], n[3];
        int64_t d;
        for (k = 0; k < 3; k++) { e1[k] = (mv[b][k] - mv[a][k]) >> 4; e2[k] = (mv[c][k] - mv[a][k]) >> 4; }
        n[0] = e1[1] * e2[2] - e1[2] * e2[1]; n[1] = e1[2] * e2[0] - e1[0] * e2[2]; n[2] = e1[0] * e2[1] - e1[1] * e2[0];
        d = (int64_t)n[0] * (mv[a][0] + mv[b][0] + mv[c][0]) + (int64_t)n[1] * (mv[a][1] + mv[b][1] + mv[c][1]) + (int64_t)n[2] * (mv[a][2] + mv[b][2] + mv[c][2]);
        if (d < 0) { uint8_t t = b; b = c; c = t; }   /* outward */
        {
            uint8_t ends[3][2] = {{a, b}, {b, c}, {c, a}};
            for (j = 0; j < 3; j++) {
                uint8_t lo = ends[j][0] < ends[j][1] ? ends[j][0] : ends[j][1], hi = ends[j][0] ^ ends[j][1] ^ lo;
                int f = -1;
                for (k = 0; k < nm; k++) if (ma[k] == lo && mb[k] == hi) { f = mi[k]; break; }
                if (f < 0) {
                    int32_t s[3];
                    uint32_t len;
                    for (k = 0; k < 3; k++) s[k] = mv[lo][k] + mv[hi][k];
                    len = kt_isqrt((uint32_t)(s[0] * s[0]) + (uint32_t)(s[1] * s[1]) + (uint32_t)(s[2] * s[2]));
                    for (k = 0; k < 3; k++) mv[nv][k] = (int16_t)(s[k] * 16384 / (int32_t)len);
                    mv_orig[nv] = 0;
                    ma[nm] = lo; mb[nm] = hi; mi[nm] = (uint8_t)nv; nm++;
                    f = nv++;
                }
                m[j] = (uint8_t)f;
            }
        }
        mf[nf][0] = a; mf[nf][1] = m[0]; mf[nf][2] = m[2]; nf++;
        mf[nf][0] = b; mf[nf][1] = m[1]; mf[nf][2] = m[0]; nf++;
        mf[nf][0] = c; mf[nf][1] = m[2]; mf[nf][2] = m[1]; nf++;
        mf[nf][0] = m[0]; mf[nf][1] = m[1]; mf[nf][2] = m[2]; nf++;
    }
    for (i = 0; i < NF; i++)
        for (j = 0; j < 3; j++) {
            uint8_t a = mf[i][j], b = mf[i][(j + 1) % 3], lo = a < b ? a : b, hi = a ^ b ^ lo;
            for (k = 0; k < ne; k++) if (me[k][0] == lo && me[k][1] == hi) break;
            if (k < ne) mef[k][1] = (uint8_t)i;
            else if (ne < NE) { me[ne][0] = lo; me[ne][1] = hi; mef[ne][0] = (uint8_t)i; mef[ne][1] = 255; ne++; }
        }
}
static int32_t shape_r(int sh, int v)           /* the radius of a shape toward vertex v, Q12 */
{
    int32_t x = mv[v][0], y = mv[v][1], z = mv[v][2], ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, az = z < 0 ? -z : z, m;
    switch (sh) {
    case SH_CUBE: m = ax > ay ? ax : ay; if (az > m) m = az; return 2540 * 16384 / (m > 4000 ? m : 4000);
    case SH_OCTA: return 4710 * 16384 / (ax + ay + az);
    case SH_TETRA: {
        int32_t s0 = x + y + z, s1 = x - y - z, s2 = -x + y - z, s3 = -x - y + z;
        m = s0 > s1 ? s0 : s1; if (s2 > m) m = s2; if (s3 > m) m = s3;
        return 2980 * 16384 / (m > 6000 ? m : 6000); }
    case SH_STAR: return mv_orig[v] ? 5900 : 3300;
    case SH_GEM: { int32_t rho = (int32_t)kt_isqrt((uint32_t)(x * x + z * z)); return 4096 * 16384 / (ay * 3 / 4 + rho * 95 / 100); }
    case SH_WOBBLE: {
        int32_t x3 = (((x * x) >> 14) * x) >> 14, xz2 = (((x * z) >> 14) * z) >> 14, w = x3 - 3 * xz2;
        return 3900 + ((w * 1150) >> 14) + ((((y * 750) >> 14) * kt_sine(body_ph)) >> 15); }
    case SH_TWIST: return 3700 + ((kt_sine(((uint32_t)y << 18) + body_ph * 2u + ((uint32_t)x << 16)) * 900) >> 15);
    default: return 4096;
    }
}


/* ---- the fluid field */
static uint8_t kt_noise[64 * 64] KT_POOL;
static uint8_t fld[FW * FH] KT_POOL, dye_a[FW * FH] KT_POOL, dye_b[FW * FH] KT_POOL, dyh_a[FW * FH] KT_POOL, dyh_b[FW * FH] KT_POOL;
static int8_t fvx[FW * FH] KT_POOL, fvy[FW * FH] KT_POOL;
static uint8_t *dye = dye_a, *dyh = dyh_a;
static uint16_t kt_pal[256];
static uint8_t pal_stop[6][3];
static uint32_t fl_t, zoom_ph, pal_off, floor_scroll;
static int hyper(void);
#define NSW 300
typedef struct { int32_t x, y, vx, vy; uint16_t age, life; uint8_t hue, on; } sw_t;   /* full-res Q8 */
static sw_t swm[NSW];

static uint32_t vnoise_t(uint32_t x, uint32_t y, uint32_t sh, uint32_t seed)   /* value noise that tiles over 64 x 64 */
{
    uint32_t n = 64u >> sh, cx = x >> sh, cy = y >> sh, cx1 = (cx + 1u) % n, cy1 = (cy + 1u) % n;
    uint32_t fx = (x & ((1u << sh) - 1u)) << (8u - sh), fy = (y & ((1u << sh) - 1u)) << (8u - sh);
    uint32_t a = kt_hash(cx * 73856093u ^ cy * 19349663u ^ seed) & 255u, b = kt_hash(cx1 * 73856093u ^ cy * 19349663u ^ seed) & 255u;
    uint32_t c = kt_hash(cx * 73856093u ^ cy1 * 19349663u ^ seed) & 255u, d = kt_hash(cx1 * 73856093u ^ cy1 * 19349663u ^ seed) & 255u;
    uint32_t sx = fx * fx * (768u - 2u * fx) >> 16, sy = fy * fy * (768u - 2u * fy) >> 16;
    uint32_t top = a * (256u - sx) + b * sx, bot = c * (256u - sx) + d * sx;
    return (top * (256u - sy) + bot * sy) >> 16;
}
static void noise_build(uint32_t seed)
{
    uint32_t x, y;
    for (y = 0; y < 64u; y++)
        for (x = 0; x < 64u; x++) {
            uint32_t v = (vnoise_t(x, y, 4, seed) * 9u + vnoise_t(x, y, 3, seed ^ 0x51u) * 5u + vnoise_t(x, y, 2, seed ^ 0xA7u) * 2u) >> 4;
            kt_noise[y * 64u + x] = (uint8_t)v;
        }
}
static int32_t nsamp(uint32_t u, uint32_t v)    /* the noise, bilinear, at texel coordinates Q8; wraps */
{
    uint32_t x = (u >> 8) & 63u, y = (v >> 8) & 63u, x1 = (x + 1u) & 63u, y1 = (y + 1u) & 63u;
    int32_t fx = (int32_t)(u & 255u), fy = (int32_t)(v & 255u);
    int32_t a = kt_noise[y * 64u + x], b = kt_noise[y * 64u + x1], c = kt_noise[y1 * 64u + x], d = kt_noise[y1 * 64u + x1];
    int32_t top = a * 256 + (b - a) * fx, bot = c * 256 + (d - c) * fx;
    return (top * 256 + (bot - top) * fy) >> 16;
}
static void field_frame(uint32_t dt)
{
    int32_t i, j, warpk = 24 + eff(P_SPACE) / 2 + (m_rev >> 9) + (m_lfo2 >> 11), z, wa, wb, sa, sb;
    uint32_t t1, t2, t3;
    fl_t += dt * (uint32_t)(8 + eff(P_DRIFT) / 3 + ((m_lfo1 + 32768) >> 12));
    zoom_ph += dt * (uint32_t)(10 + eff(P_DRIFT) / 3 + (m_env >> 10) + (warp ? 400 : 0) + (hyper() ? 260 : 0));
    z = (int32_t)((zoom_ph >> 5) & 65535u);
    sa = 300 * (65536 - z / 2) >> 16;           /* texels per cell, Q8: the near layer, growing as we fly in */
    sb = sa * 2;
    wb = z >> 8; wa = 256 - wb;
    t1 = fl_t >> 3; t2 = fl_t >> 4; t3 = fl_t / 24u;
    for (j = 0; j < FH; j++)
        for (i = 0; i < FW; i++) {
            int32_t di = i - FW / 2, dj = j - FH * 11 / 20, q, ra, rb;
            uint32_t ua = 8192u + (uint32_t)(di * sa), va = 8192u + (uint32_t)(dj * sa), ub = 8192u + (uint32_t)(di * sb), vb = 8192u + (uint32_t)(dj * sb);
            q = nsamp(ua + t1, va);
            ra = nsamp(ua + (uint32_t)((q * warpk) >> 2) + t2, va - (uint32_t)((q * warpk) >> 3) - t3);
            q = nsamp(ub + t1, vb);
            rb = nsamp(ub + (uint32_t)((q * warpk) >> 2) + t2, vb - (uint32_t)((q * warpk) >> 3) - t3);
            fld[j * FW + i] = (uint8_t)((ra * wa + rb * wb) >> 8);
        }
    for (j = 1; j < FH - 1; j++)                /* the currents: the field's curl, along its contours */
        for (i = 1; i < FW - 1; i++) {
            int32_t c = j * FW + i;
            fvx[c] = (int8_t)clampi((fld[c + FW] - fld[c - FW]), -127, 127);
            fvy[c] = (int8_t)clampi(-(fld[c + 1] - fld[c - 1]), -127, 127);
        }
}
static void dye_frame(uint32_t dt)               /* the dye flows with the currents; SPACE and the reverb's tail keep it longer */
{
    uint8_t *nd = dye == dye_a ? dye_b : dye_a, *nh = dyh == dyh_a ? dyh_b : dyh_a;
    int32_t i, j, k = (int32_t)dt * 2 / 5, decay = clampi(228 + eff(P_SPACE) / 6 + (m_rev >> 11), 200, 252);
    if (dt > 50u) decay = decay * decay >> 8;
    for (j = 0; j < FH; j++)
        for (i = 0; i < FW; i++) {
            int32_t c = j * FW + i, bx = (i << 8) - fvx[c] * k, by = (j << 8) - fvy[c] * k, x0, y0, fx, fy, a, b, cc, d, v;
            bx = clampi(bx, 0, (FW - 1) << 8); by = clampi(by, 0, (FH - 1) << 8);
            x0 = bx >> 8; y0 = by >> 8; fx = bx & 255; fy = by & 255;
            if (x0 >= FW - 1) { x0 = FW - 2; fx = 255; }
            if (y0 >= FH - 1) { y0 = FH - 2; fy = 255; }
            a = dye[y0 * FW + x0]; b = dye[y0 * FW + x0 + 1]; cc = dye[(y0 + 1) * FW + x0]; d = dye[(y0 + 1) * FW + x0 + 1];
            v = ((a * (256 - fx) + b * fx) * (256 - fy) + (cc * (256 - fx) + d * fx) * fy) >> 16;
            nd[c] = (uint8_t)((v * decay) >> 8);
            nh[c] = dyh[(y0 + (fy > 127)) * FW + x0 + (fx > 127)];
        }
    dye = nd; dyh = nh;
}
static void dye_splat(int32_t x, int32_t y, int32_t amp, int hue, int r)   /* full-res position */
{
    int32_t cx = x >> 2, cy = y >> 2, i, j;
    for (j = -r; j <= r; j++)
        for (i = -r; i <= r; i++) {
            int32_t xx = cx + i, yy = cy + j, d2 = i * i + j * j, v;
            if ((uint32_t)xx >= FW || (uint32_t)yy >= FH || d2 > r * r) continue;
            v = dye[yy * FW + xx] + amp * (r * r + 1 - d2) / (r * r + 1);
            dye[yy * FW + xx] = (uint8_t)(v > 255 ? 255 : v);
            dyh[yy * FW + xx] = (uint8_t)hue;
        }
}
static void pal_frame(void)                      /* the gradient map: deep water, luminous veins; brightness breathes */
{
    static const uint8_t AT[6] = {0, 46, 84, 104, 118, 127};
    uint32_t b = (uint32_t)clampi(230 + (m_env >> 7) + (m_syn >> 9) + (now_ms < flash_until ? 70 : 0), 0, 400), i;
    uint8_t c[3];
    for (i = 0; i < 128u; i++) {
        int s = 0;
        while (s < 4 && i >= AT[s + 1]) s++;
        lerp3(pal_stop[s], pal_stop[s + 1], (i - AT[s]) * 256u / (uint32_t)(AT[s + 1] - AT[s]), c);
        kt_pal[i] = kt_pal[255u - i] = RGB565((c[0] * b) >> 8 > 255 ? 255 : (c[0] * b) >> 8, (c[1] * b) >> 8 > 255 ? 255 : (c[1] * b) >> 8, (c[2] * b) >> 8 > 255 ? 255 : (c[2] * b) >> 8);
    }
}

/* ---- modulation: one set of slow movers for the sound and the picture */
static void mod_frame(uint32_t dt)
{
    int32_t pk = ao_peak, rv = ao_rev;
    lfo1_ph += dt * (110000u + (uint32_t)eff(P_DRIFT) * 1600u);
    lfo2_ph += dt * (43000u + (uint32_t)eff(P_DRIFT) * 600u);
    m_lfo1 = kt_sine(lfo1_ph);
    m_lfo2 = kt_sine(lfo2_ph);
    m_env += (pk - m_env) * (pk > m_env ? 1 : 1) / (pk > m_env ? 3 : 24);   /* an envelope follower: quick up, slow down */
    m_rev += (rv - m_rev) / 8;
    m_syn = ao_syn_env;
    pal_off = (uint32_t)(eff(P_TONE) * 2 + (m_lfo2 >> 10) + (int32_t)(evo_lvl >= 4 ? (now_ms >> 7) : 0)) & 255u;
}
static void wave_frame(void)                     /* the oscillation, triggered on a rising zero crossing */
{
    uint32_t sc = ao_sc, st = sc - 400u, k, i;
    for (k = 0; k < 200u; k++) {
        int16_t a = kt_scl[(st - k - 1u) & 511u], b = kt_scl[(st - k) & 511u];
        if (a < 0 && b >= 0) { st -= k; break; }
    }
    for (i = 0; i < 128u; i++) {
        wave[i] = (int16_t)((wave[i] + kt_scl[(st + i * 3u) & 511u]) >> 1);
        wave_r[i] = (int16_t)((wave_r[i] + kt_scr[(st + i * 3u) & 511u]) >> 1);
    }
}

static uint8_t f_rim[NF];
static void body_frame(uint32_t dt)
{
    const kt_planet_t *P = &KT_PLANETS[cur_planet];
    int sa = P->shapes[morph_i & 3], sb = P->shapes[(morph_i + 1) & 3], v, f;
    uint32_t tm, bl, ep, jf;
    int32_t scat = eff(P_SCAT), sc = 3300 + eff(P_SIZE) * 10, cy, sy, cx, sx, rsum = 0, wg = 20 + eff(P_SIZE) / 2;
    morph_t += dt * (uint32_t)(1 + eff(P_DRIFT) / 16 + ((m_lfo1 + 32768) >> 14));
    if (morph_t >= 65536u) { morph_t -= 65536u; morph_i++; }
    tm = morph_t >> 8;
    bl = tm < 128u ? 0u : (tm - 128u) * 2u;
    bl = bl * bl * (768u - 2u * bl) >> 16;
    body_ph += dt * 90000u;
    jit_t += dt * (uint32_t)(20 + scat);
    ep = jit_t >> 12; jf = jit_t & 4095u;
    flow += dt * (uint32_t)(2 + evo_lvl * 3);
    rot_y += dt * P->spin * (uint32_t)(40 + eff(P_DENS)) * 900u;
    cy = kt_sine(rot_y); sy = kt_sine(rot_y + 0x40000000u);
    {
        uint32_t tilt = 0x3800000u + (uint32_t)(m_lfo2 >> 4) * 4096u;
        cx = kt_sine(tilt + 0x40000000u); sx = kt_sine(tilt);
    }
    for (v = 0; v < NV; v++) {
        int32_t r, ra = shape_r(sa, v), rb = shape_r(sb, v), j0, j1, x, y, z, x1, z1, y2, z2, s;
        r = ra + (((rb - ra) * (int32_t)bl) >> 8);
        j0 = (int32_t)(kt_hash((uint32_t)v * 977u + ep * 7919u) & 255u) - 128;
        j1 = (int32_t)(kt_hash((uint32_t)v * 977u + (ep + 1u) * 7919u) & 255u) - 128;
        r += ((j0 + (((j1 - j0) * (int32_t)jf) >> 12)) * scat * 6) >> 7;       /* SCATTER: shards */
        vbump[v] -= (vbump[v] * (int32_t)dt) >> 8;
        r += vbump[v];
        r += (wave[(v * 3) & 127] * wg) >> 12;                                 /* the waveform shakes it */
        r += (r * (m_env >> 3)) >> 15;                                         /* the envelope breathes it */
        r = clampi((r * sc) >> 12, 1200, 6400);
        rsum += r;
        x = (mv[v][0] * r) >> 14; y = (mv[v][1] * r) >> 14; z = (mv[v][2] * r) >> 14;
        x1 = (x * cy - z * sy) >> 15; z1 = (x * sy + z * cy) >> 15;
        y2 = (y * cx - z1 * sx) >> 15; z2 = (y * sx + z1 * cx) >> 15;
        s = 100663296 / (24576 - z2);
        bz[v] = z2;
        psx[v] = (CX << 4) + ((((x1 * s) >> 12) * (PR * 2)) >> 8);
        psy[v] = (CY << 4) + ((((y2 * s) >> 12) * (PR * 2)) >> 8);
        {
            uint32_t u = ((uint32_t)(mv[v][0] + 16384) >> 10) & 31u, vv = ((uint32_t)(mv[v][1] + 16384) >> 10) & 31u;
            int32_t t;
            if (mv[v][2] < 0) u += 32u;
            t = kt_tex[vv * 64u + u] + (vbump[v] >> 4);
            if (evo_lvl >= 4) t += (int32_t)(flow >> 6);
            vtex[v] = (uint8_t)(evo_lvl >= 4 ? (t & 255) : clampi(t, 0, 255));
        }
        if (evo_lvl >= 7 || S.lens == 2) {
            int32_t xi = (mv[v][0] * 1700) >> 14, yi = (mv[v][1] * 1700) >> 14, zi = (mv[v][2] * 1700) >> 14;
            int32_t c2 = kt_sine((body_ph >> 2) + 0x40000000u), s2 = kt_sine(body_ph >> 2);
            int32_t xq = (xi * cy + zi * sy) >> 15, zq = (zi * cy - xi * sy) >> 15;
            int32_t yq = (yi * c2 - zq * s2) >> 15;
            cpx[v] = (CX << 4) + ((xq * (PR * 2)) >> 8);
            cpy[v] = (CY << 4) + ((yq * (PR * 2)) >> 8);
        }
    }
    body_rad = (rsum / NV * (PR * 2)) >> 12;
    f_nvis = 0;
    for (f = 0; f < NF; f++) {
        int a = mf[f][0], b = mf[f][1], c = mf[f][2];
        int32_t ax_ = psx[b] - psx[a], ay_ = psy[b] - psy[a], az_ = (bz[b] - bz[a]) >> 2;
        int32_t bx_ = psx[c] - psx[a], by_ = psy[c] - psy[a], bzz = (bz[c] - bz[a]) >> 2;
        int32_t nx = (ay_ * bzz - az_ * by_) >> 6, ny = (az_ * bx_ - ax_ * bzz) >> 6, nz = (ax_ * by_ - ay_ * bx_) >> 6, len, lit;
        f_front[f] = nz < 0;
        if (!f_front[f]) continue;
        nx = -nx; ny = -ny; nz = -nz;
        len = (int32_t)kt_isqrt((uint32_t)(nx * nx + ny * ny + nz * nz));
        if (len < 1) len = 1;
        lit = (nx * -102 + ny * -128 + nz * 197) / len;
        lit = 70 + (lit > 0 ? lit * 170 / 256 : 0);
        if (lit > 236) lit += 24;
        f_light[f] = (uint8_t)clampi(lit, 40, 255);
        f_rim[f] = (uint8_t)clampi(256 - nz * 256 / len, 0, 255);   /* edge-on facets: the glass's fresnel */
        f_z[f] = bz[a] + bz[b] + bz[c];
        {
            int i = f_nvis++;
            while (i > 0 && f_z[f_order[i - 1]] > f_z[f]) { f_order[i] = f_order[i - 1]; i--; }
            f_order[i] = (uint8_t)f;
        }
    }
}

static int field_floor(void) { return S.lens == 3 || KT_PLANETS[cur_planet].field == FIELD_ROAD || KT_PLANETS[cur_planet].field == FIELD_GRID; }
static void visual_setup(int pl)
{
    const kt_planet_t *P = &KT_PLANETS[pl];
    uint32_t i, x, y;
    uint8_t c[3];
    for (y = 0; y < 32u; y++)
        for (x = 0; x < 64u; x++) {
            int32_t v, n1 = (int32_t)vnoise_w(x, y, 3, g_seed, 64), n2 = (int32_t)vnoise_w(x, y, 1, g_seed ^ 0x77u, 64);
            uint32_t bf = 2048u + (uint32_t)(n1 >> 5) * 64u;
            int32_t band = kt_sine((y * bf) << 16) >> 8;
            switch (P->tex) {
            case TEX_BANDS: v = 128 + band + ((n1 - 128) >> 2); break;
            case TEX_OCEAN: v = 90 + (n1 >> 1) + (n2 >> 3) + (band >> 2); break;
            case TEX_LAVA: v = n1 > 150 ? 150 + (n1 - 150) * 2 : 50 + (n2 >> 2); break;
            case TEX_MOSS: v = 60 + (n1 >> 1) + (n2 >> 2); break;
            case TEX_FACET: v = 110 + (n1 >> 1) + ((n2 > 200) ? 60 : 0); break;
            case TEX_ICE: v = 170 + (n1 >> 2) - (int32_t)(y > 26u || y < 5u ? 0 : 40); break;
            case TEX_SWIRL: v = 128 + (kt_sine((x * 4u + y * 9u + (uint32_t)(n1 >> 4)) << 25) >> 8); break;
            case TEX_CELLS: v = n1 > 140 ? 230 - (n1 - 140) : 40 + (n2 >> 1); break;
            case TEX_CRATER: v = 120 + (n1 >> 2) - (n2 > 190 ? 70 : 0) + (n2 > 175 && n2 <= 190 ? 50 : 0); break;
            case TEX_CHECK: v = (((x >> 2) ^ (y >> 2)) & 1u) ? 200 : 70; break;
            case TEX_CIRCUIT: v = ((x & 7u) == 0u || (y & 7u) == 0u) ? 230 : 50 + (n1 >> 2); break;
            default: v = 130 + ((n1 - 128) >> 1) + (band >> 2); break;
            }
            kt_tex[y * 64u + x] = (uint8_t)clampi(v, 0, 255);
        }
    for (i = 0; i < 64u; i++) {
        if (i < 32u) lerp3(P->pl0, P->pl1, i * 8u, c); else lerp3(P->pl1, P->pl2, (i - 32u) * 8u, c);
        kt_plut[i] = RGB565(c[0], c[1], c[2]);
    }
    /* the field's gradient: the sky's depths, the nebula, the body's dark, then veins in the glow colours */
    for (i = 0; i < 3u; i++) {
        pal_stop[0][i] = P->sky0[i];
        pal_stop[1][i] = P->sky1[i];
        pal_stop[2][i] = (uint8_t)((P->sky1[i] + P->neb[i] * 3u) >> 2);
        pal_stop[3][i] = (uint8_t)((P->neb[i] + P->pl1[i]) >> 1);
        pal_stop[4][i] = P->gl1[i];
        pal_stop[5][i] = (uint8_t)((P->gl2[i] + 255u) >> 1);
    }
    noise_build(g_seed);
}

static uint32_t hue_dp;
#define NSTAR 48
static int16_t st_x[NSTAR], st_y[NSTAR];
static int32_t st_z[NSTAR], st_v;
static void stars_fly(uint32_t dt)               /* the POV starfield: DRIFT is the speed, hyperspace surges on bloom */
{
    int k;
    int32_t v = (int32_t)dt * (3 + eff(P_DRIFT) / 10);
    if (warp) v *= 12;
    else if (evo_lvl >= 8 && now_ms < flash_until + 1500u) v *= 6;
    st_v = v * 3;
    for (k = 0; k < NSTAR; k++) {
        st_z[k] -= v;
        if (st_z[k] < 300 || st_x[k] == 0) {
            uint32_t r = m_rand();
            st_x[k] = (int16_t)((int32_t)(r & 2047u) - 1024); st_y[k] = (int16_t)((int32_t)((r >> 11) & 2047u) - 1024);
            if (st_x[k] == 0) st_x[k] = 1;
            st_z[k] = 3000 + (int32_t)((r >> 22) & 1023u);
            if (st_x[k] > -100 && st_x[k] < 100 && st_y[k] > -100 && st_y[k] < 100) st_z[k] = 0;   /* not dead centre */
        }
    }
}
static void glut_build(int pl)
{
    const kt_planet_t *P = &KT_PLANETS[pl];
    const uint8_t *a = P->gl0, *b = P->gl1, *cc = P->gl2;
    static const uint8_t AL0[3] = {40, 255, 60}, AL1[3] = {180, 255, 40}, AL2[3] = {60, 255, 220};
    uint8_t c[3], tmp[3];
    uint32_t h, j;
    if (S.pal == 1) { a = P->gl2; cc = P->gl0; }
    if (S.pal == 4) { a = AL0; b = AL1; cc = AL2; }
    for (h = 0; h < 16u; h++) {
        if (h < 8u) lerp3(a, b, h * 32u, c); else lerp3(b, cc, (h - 8u) * 32u, c);
        if (S.pal == 2) { tmp[0] = c[0]; c[0] = c[2]; c[2] = c[1]; c[1] = tmp[0]; }
        if (S.pal == 3) { uint32_t l = (c[0] * 3u + c[1] * 5u + c[2] * 2u) / 10u; c[0] = c[1] = c[2] = (uint8_t)l; }
        if (hue_dp) {                           /* colour drift: the channels turn into each other */
            uint32_t seg = (hue_dp >> 8) % 3u, fr = hue_dp & 255u, s;
            for (s = 0; s < seg; s++) { tmp[0] = c[0]; c[0] = c[2]; c[2] = c[1]; c[1] = tmp[0]; }
            tmp[0] = c[2]; tmp[1] = c[0]; tmp[2] = c[1];
            lerp3(c, tmp, fr, c);
        }
        for (j = 0; j < 32u; j++) {
            uint32_t t = j * j / 4u + j * 2u;
            if (t > 256u) t = 256u;
            kt_glut[h * 32u + j] = RGB565(c[0] * t >> 8, c[1] * t >> 8, c[2] * t >> 8);
        }
    }
}


/* ---- seeds (what sounds), keys, the lead synth, autoplay */
static int key_note(int k)
{
    const kt_scale_t *sc = &KT_SCALES[KT_PLANETS[cur_planet < 0 ? 0 : cur_planet].scale];
    int base = KT_PLANETS[cur_planet < 0 ? 0 : cur_planet].root + 12 * S.octave;
    return base + sc->st[k % sc->len] + 12 * (k / sc->len);
}
static uint32_t rate_for(int note)
{
    int st = clampi(note - src_note, -60, 60);
    return KT_SEMI_Q16[60 + st];
}
static uint32_t inc_for(int note)                /* the synth's phase increment */
{
    int st = clampi(note, 12, 108) - 69;
    uint32_t c = 42852281u;                     /* 440 Hz: 2^32 * 440 / 44100 */
    while (st >= 12) { c <<= 1; st -= 12; }
    while (st < 0) { c >>= 1; st += 12; }
    return (uint32_t)(((uint64_t)c * KT_SEMI_Q16[60 + st]) >> 16);
}
static uint8_t syn_keys[8];
static int syn_n;
static uint32_t syn_auto_until;
static void syn_on(int note, int retrig) { ap_syn_inc = inc_for(note); if (retrig) ap_syn_trig++; ap_syn_gate = 1; }
/* A shared last-note stack lets the lead follow either the panel or MIDI. */
static int syn_forget(int key) {
    int i;
    for (i=0; i<syn_n; i++) if (syn_keys[i] == key) {
        for (int j=i; j+1<syn_n; j++) syn_keys[j]=syn_keys[j+1];
        syn_n--;
        return 1;
    }
    return 0;
}
static void syn_hold(int key, int note) {
    syn_forget(key);
    if (syn_n == (int)sizeof(syn_keys)) syn_forget(syn_keys[0]);
    syn_keys[syn_n++]=(uint8_t)key;
    syn_on(note,1);
}
static void syn_release(int key) {
    if (!S.synth || !syn_forget(key)) return;
    if (syn_n) {
        int last=syn_keys[syn_n-1];
        syn_on(last>=100 ? last-100 : key_note(last),0);
    } else if (!S.hold) ap_syn_gate=0;
}
/* ---- PETITE VANILLA SCONE: who sings when you play */
static uint32_t pl_hit_ms[NPL], pl_label_until, pl_rot;
static int pl_label = -1, pl_ever[NPL];
static const char *const PL_NAME[NPL] = {"BLUE MANTA RAY", "OSTRICH", "RED TOADSTOOL", "HEART-EYED CAT", "VANILLA MUSHROOM"};
static const int8_t PL_OCT[NPL] = {0, -12, 12, 12, 12};
static int scone(void) { return cur_planet >= 0 && KT_PLANETS[cur_planet].kind == KIND_SCONE; }
static void plush_hit(int i, int note)
{
    ap_pl_inc[i] = inc_for(note + PL_OCT[i]);
    ap_pl_trig[i]++;
    pl_hit_ms[i] = now_ms; pl_ever[i] = 1;
    pl_label = i; pl_label_until = now_ms + 1500u;
}
/* the voice, on the main side: when it started, and how far it has got */
static uint32_t kv_said, kv_words_until;
static int kv_far = -1;
static void kv_sing(void) { ap_kv_root = KT_PLANETS[0].root; ap_kv_say++; kv_far = -1; kv_words_until = now_ms + 4300u; }
static int seed_start(int note, int key, int autos, uint32_t dur, int deg)
{
    int i, pick = -1;
    uint32_t oldest = 0xFFFFFFFFu;
    for (i = 0; i < NSEED; i++) if (!sm[i].on && ao_amp[i] < 100) { pick = i; break; }
    if (pick < 0) for (i = 0; i < NSEED; i++) if (sm[i].autos && sm[i].born < oldest) { oldest = sm[i].born; pick = i; }
    if (pick < 0) for (i = 0; i < NSEED; i++) if (sm[i].born < oldest) { oldest = sm[i].born; pick = i; }
    sd[pick].gate = 0;
    sd[pick].rate = rate_for(note);
    if (autos) { sd[pick].att = 30; sd[pick].rel = 14; }
    else if (S.swell) { sd[pick].att = 22; sd[pick].rel = 10; }
    else { sd[pick].att = 600; sd[pick].rel = 26; }
    sd[pick].gate = autos ? 21000 : 26000;
    sm[pick].on = 1; sm[pick].key = (int16_t)key; sm[pick].autos = (uint8_t)autos; sm[pick].latched = 0;
    sm[pick].note = (uint8_t)note; sm[pick].deg = (uint8_t)deg; sm[pick].born = now_ms; sm[pick].until = now_ms + dur;
    sm[pick].theta = (uint16_t)(m_rand());
    sm[pick].speed = (int16_t)(60 + (int)(m_rand() & 63u) + (note & 15) * 6);
    if (m_rand() & 1u) sm[pick].speed = (int16_t)-sm[pick].speed;
    if (scone() && !warp) plush_hit(deg % NPL, note);
    return pick;
}
static void seed_stop(int i) { sm[i].on = 0; sd[i].gate = 0; }
static void all_stop(void) { int i; for (i = 0; i < NSEED; i++) seed_stop(i); syn_n = 0; ap_syn_gate = 0; }

/* ---- NUMERIA: a sum floats up; play the key that answers it (the leftmost key is 1) */
static int q_a, q_b, q_op, q_ans, q_score, q_state;      /* q_state: 0 asking, 1 right, 2 wrong */
static uint32_t q_since, q_state_until;
static int numeria(void) { return KT_PLANETS[cur_planet].kind == KIND_NUMERIA; }
static void quiz_new(void)
{
    uint32_t r = m_rand();
    q_op = (int)(r % 3u);
    if (q_op == 0) { q_a = 1 + (int)((r >> 4) % 14u); q_b = 1 + (int)((r >> 9) % (uint32_t)(27 - q_a)); q_ans = q_a + q_b; }
    else if (q_op == 1) { q_a = 3 + (int)((r >> 4) % 25u); q_b = 1 + (int)((r >> 9) % (uint32_t)(q_a - 1)); q_ans = q_a - q_b; }
    else { q_a = 2 + (int)((r >> 4) % 5u); q_b = 1 + (int)((r >> 9) % (uint32_t)(27 / q_a)); q_ans = q_a * q_b; }
    q_state = 0; q_since = now_ms;
}

KT_API void kt_key(int k, int down)
{
    int i;
    if (k < 0 || k > 26 || (warp && down)) return;
    if (down) {
        const kt_scale_t *sc = &KT_SCALES[KT_PLANETS[cur_planet].scale];
        seed_start(key_note(k), k, 0, 0, k % sc->len);
        evo_add(12);
        if (S.synth) syn_hold(k,key_note(k));
        if (numeria() && q_state != 1 && now_ms >= title_until) {
            if (k + 1 == q_ans) { q_state = 1; q_score++; q_state_until = now_ms + 1600u; ap_bloom++; flash_until = now_ms + 700u; evo_add(120); }
            else { q_state = 2; q_state_until = now_ms + 900u; }
        }
    } else {
        for (i = 0; i < NSEED; i++)
            if (sm[i].on && sm[i].key == k && !sm[i].autos) {
                if (S.hold) sm[i].latched = 1; else seed_stop(i);
            }
        syn_release(k);
    }
}
KT_API void kt_midi_note(int note, int vel, int on)
{
    int i;
    if ((unsigned)note > 127u || (warp && on && vel)) return;
    vel=clampi(vel,0,127);
    if (on && vel) {
        i = seed_start(note, 100 + note, 0, 0, (uint32_t)note % 12u); sd[i].gate = 9000 + vel * 140;
        if (S.synth) syn_hold(100+note,note);
        evo_add(12);
    } else {
        for (i = 0; i < NSEED; i++) if (sm[i].on && sm[i].key == 100 + note) { if (S.hold) sm[i].latched = 1; else seed_stop(i); }
        syn_release(100+note);
    }
}

static void popup(int p) { popup_p = p; popup_until = now_ms + 1600u; }
static void evo_add(uint32_t n)
{
    int l;
    evo += n;
    if (evo > 60000u) evo = 60000u;
    l = evo_level();
    if (l > evo_lvl) { evo_lvl = l; popup(30 + l); popup_until = now_ms + 2600u; ap_bloom++; }
}
static void travel(int dir)
{
    int n = cur_planet + dir;
    while (n < 0) n += KT_NPLANETS;
    n %= KT_NPLANETS;
    next_planet = n;
    if (!warp) { warp = 1; ap_level = 0; }
    title_until = now_ms + 4200u;
    evo_add(30);
}
KT_API void kt_encoder(int e, int steps)
{
    static const int MAP[7] = {P_SPACE, P_TONE, P_SIZE, P_DENS, P_SCAT, P_DRIFT, -1};
    int p;
    if (e < 0 || e > 6 || !steps) return;
    if (e == 6) { travel(steps > 0 ? 1 : -1); return; }
    p = MAP[e];
    S.p[p] = (uint8_t)clampi(S.p[p] + steps * 3, 0, 127);
    popup(p);
}
KT_API void kt_button(int b)
{
    int i;
    switch (b) {
    case 0: if (S.octave > -2) S.octave--; popup(10); break;               /* OCT- */
    case 1: if (S.octave < 2) S.octave++; popup(10); break;                /* OCT+ */
    case 2: S.shimmer ^= 1u; popup(11); break;                             /* FX: shimmer */
    case 3:                                                                /* SCL: mutate, and the body morphs on */
        for (i = 0; i < 4; i++) S.p[i] = (uint8_t)clampi(S.p[i] + (int)(m_rand() % 41u) - 20, 4, 123);
        morph_i++; morph_t = 32768u; evo_add(20);
        popup(12); break;
    case 4: S.swell ^= 1u; popup(13); break;                               /* ENV: swell */
    case 5: S.pal = (uint8_t)((S.pal + 1u) % 5u); glut_build(cur_planet); popup(14); break;   /* LFO: colours */
    case 6: S.lens = (uint8_t)((S.lens + 1u) % 4u); popup(15); break;      /* EDIT: lens */
    case 7: ap_bloom++; flash_until = now_ms + 700u; evo_add(15); break;   /* GLO: bloom */
    case 8: help_on ^= 1; break;                                           /* HOME: help */
    case 9: save_req = 1; popup(16); break;                                /* SAVE */
    case 10: S.pulse ^= 1u; popup(17); break;                              /* ARP: pulse */
    case 11: S.synth ^= 1u; popup(20); if (!S.synth) { ap_syn_gate = 0; syn_n = 0; } break;   /* SEQ: the lead synth */
    case 12: S.autoplay ^= 1u; popup(18); if (!S.autoplay) for (i = 0; i < NSEED; i++) if (sm[i].autos) seed_stop(i); break;
    case 13: S.hold ^= 1u; popup(19);                                      /* REC: hold (and freeze the scan) */
        if (!S.hold) { for (i = 0; i < NSEED; i++) if (sm[i].latched) seed_stop(i); if (!syn_n) ap_syn_gate = 0; }
        break;
    }
}

/* ---- the planet changes, and the slow weather */
static void planet_apply(int pl)
{
    int i;
    cur_planet = pl;
    S.planet = (uint8_t)pl;
    for (i = 0; i < 6; i++) { S.p[i] = KT_PLANETS[pl].def[i]; walk[i] = walk_t[i] = 0; }
    S.synth = KT_PLANETS[pl].synth;
    glut_build(pl);
    for (i = 0; i < FW * FH; i++) dye_a[i] = dye_b[i] = 0;
    for (i = 0; i < NSW; i++) swm[i].on = 0;
    for (i = 0; i < NV; i++) vbump[i] = 0;
    center_q16 = 0;
    morph_i = 0; morph_t = 0;
    if (KT_PLANETS[pl].kind == KIND_NUMERIA) quiz_new();
}
static int gen_step(uint32_t budget)            /* returns 1 when the planet is ready */
{
    uint32_t i, end;
    if (gen_phase == 0) { gen_setup(next_planet); gen_pos = 0; gen_phase = 1; g_peak = 1; return 0; }
    if (gen_phase == 1) {
        end = gen_pos + budget; if (end > SRC_LEN) end = SRC_LEN;
        for (i = gen_pos; i < end; i++) {
            int32_t s = gen_sample(i);
            kt_src[i] = (int16_t)s;
            if (s < 0) s = -s;
            if (s > g_peak) g_peak = s;
        }
        gen_pos = end;
        if (gen_pos >= SRC_LEN) { gen_phase = 2; gen_pos = 0; }
        return 0;
    }
    if (gen_phase == 2) {
        int32_t sc = (int32_t)((29000u << 12) / (uint32_t)g_peak);
        end = gen_pos + budget * 4u; if (end > SRC_LEN) end = SRC_LEN;
        for (i = gen_pos; i < end; i++) kt_src[i] = (int16_t)clamp16((kt_src[i] * sc) >> 12);
        gen_pos = end;
        if (gen_pos >= SRC_LEN) { kt_src[SRC_LEN] = kt_src[0]; gen_phase = 3; }
        return 0;
    }
    visual_setup(next_planet);
    gen_phase = 0;
    return 1;
}

static int32_t eff(int p)
{
    int32_t depth = S.p[P_DRIFT];
    int32_t v = S.p[p] + ((walk[p] * depth) >> 7);
    return clampi(v, 0, 127);
}
static void weather(uint32_t dt)
{
    int i;
    for (i = 0; i < 6; i++) {
        if (i == P_DRIFT) continue;
        if (now_ms >= walk_next[i]) {
            walk_t[i] = (int32_t)(m_rand() % 61u) - 30;
            walk_next[i] = now_ms + 6000u + (m_rand() % 18000u) * (128u - S.p[P_DRIFT]) / 128u;
        }
        walk[i] += ((walk_t[i] - walk[i]) * (int32_t)dt) / 3000;
        if (walk[i] == 0 && walk_t[i]) walk[i] += walk_t[i] > 0 ? 1 : -1;
    }
    if (!S.hold) center_q16 += (uint32_t)((2u + S.p[P_DRIFT] / 6u) * dt) << 8;
}
static void autoplay(void)
{
    const kt_scale_t *sc = &KT_SCALES[KT_PLANETS[cur_planet].scale];
    int i, n = 0, deg;
    for (i = 0; i < NSEED; i++) {
        if (sm[i].on && sm[i].autos) { n++; if (now_ms >= sm[i].until) seed_stop(i); }
    }
    if (syn_auto_until && now_ms >= syn_auto_until) { syn_auto_until = 0; if (!syn_n && !S.hold) ap_syn_gate = 0; }
    if (!S.autoplay || warp || now_ms < next_auto) return;
    if (n < 3) {
        static const uint8_t CH[8] = {0, 2, 4, 7, 9, 11, 14, 4};
        int note;
        deg = CH[m_rand() & 7u];
        if (sc->len == 5) deg = deg * 5 / 7;
        if (sc->len == 6) deg = deg * 6 / 7;
        note = key_note(deg + (m_rand() % 3u == 0 ? sc->len : 0));
        seed_start(note, -1, 1, 9000u + m_rand() % 16000u - S.p[P_DRIFT] * 30u, deg % sc->len);
        if (S.synth && !syn_n) { syn_on(note + 12, 1); syn_auto_until = now_ms + 500u + m_rand() % 1400u; }   /* a phrase */
    }
    next_auto = now_ms + 2500u + m_rand() % 7000u - S.p[P_DRIFT] * 12u;
}

static void params_out(void)
{
    int32_t sz = clampi(eff(P_SIZE) + (m_lfo2 >> 12), 0, 127), dn = eff(P_DENS);
    uint32_t len = KT_SIZE_LEN[sz], gps16 = KT_DENS_GPS_Q4[dn], ov;
    ap_len = len;
    ap_spawn = KT_DENS_Q24[dn];
    ap_scatter = clampi(eff(P_SCAT) * 258 + (m_lfo2 >> 3), 0, 32767);
    ap_tone = KT_TONE[clampi(eff(P_TONE) + (m_env >> 11), 0, 127)];          /* louder opens it a little */
    ap_fb = KT_SPACE_FB[eff(P_SPACE)];
    ap_wet = KT_SPACE_WET[eff(P_SPACE)];
    ap_damp = clampi(6000 + eff(P_TONE) * 150 + (m_lfo1 >> 4), 3000, 30000);
    if (S.hold) {                               /* imprint: the grains read just behind what you are playing */
        uint32_t d = 4410u + (uint32_t)eff(P_SIZE) * 160u;
        ap_center = ((ao_wpos - d) & (SRC_LEN - 1u)) << 16;
        ap_imprint = 9000;
    } else {
        ap_center = center_q16 + (uint32_t)(((m_lfo1 >> 3) * (8 + eff(P_DRIFT) / 4)) << 4);   /* the scan sways */
        ap_imprint = 0;
    }
    ap_shimmer = S.shimmer ? 9000 : 0;
    ap_pulse = S.pulse ? (uint32_t)(((uint64_t)(70u + S.p[P_DENS] / 2u) << 32) / (60u * KT_FS) ) : 0u;
    ov = gps16 * len / KT_FS;
    ap_ggain = (int32_t)(((int64_t)KT_INVSQRT[ov > 1023u ? 1023u : ov] * 60000) >> 15);
    /* the synth: TONE opens it, SCATTER is its resonance, SIZE its decay, SPACE the envelope, DRIFT the glide, LFO 1 sweeps it */
    ap_syn_vol = S.synth ? 5200 : 0;
    ap_syn_cut = clampi(6 + eff(P_TONE) * 56 / 127 + (m_lfo1 >> 12), 0, 90);
    ap_syn_k = 8000 - eff(P_SCAT) * 50;
    ap_syn_dec = 160 - eff(P_SIZE) * 150 / 127;
    ap_syn_envd = 14 + eff(P_SPACE) / 3;
    ap_syn_glide = 3 + eff(P_DRIFT) / 22;
    ap_syn_drive = 18000 + eff(P_DENS) * 160;
}

/* ---- creatures, swarms */
static uint32_t sw_next;
static uint8_t chat[NSEED];                     /* how hard a creature is singing: its grains, as an envelope */
static void seed_xy(int i, int32_t *x, int32_t *y, int32_t *front)
{
    int32_t r = 40 + (sm[i].note & 63) * 3 / 2, c = kt_sine((uint32_t)sm[i].theta << 16), s = kt_sine(((uint32_t)sm[i].theta << 16) + 0x40000000u);
    r = clampi(r, 44, 112);
    if (r < body_rad + 18) r = body_rad + 18;
    *x = CX + ((r * c) >> 15);
    *y = CY + ((r * 40 / 100 * s) >> 15) - (sm[i].note % 24) * 2 + 10 + (kt_sine(body_ph + (uint32_t)i * 0x19000000u) >> 13);
    if (KT_PLANETS[cur_planet].sides == SEED_SAUCER) *y -= 30;
    *front = s > 0;
}
static void sw_emit(int32_t x, int32_t y, int hue, int amp)
{
    sw_t *p = &swm[sw_next++ % NSW];
    uint32_t r = m_rand();
    p->x = x << 8; p->y = y << 8;
    p->vx = ((int32_t)(r & 511u) - 256) * (2 + eff(P_SCAT) / 24);
    p->vy = ((int32_t)((r >> 9) & 511u) - 256) * (2 + eff(P_SCAT) / 24);
    p->age = 0; p->life = (uint16_t)(2500u + ((r >> 18) & 2047u) + (uint32_t)amp * 8u);
    p->hue = (uint8_t)hue; p->on = 1;
}
static void particles(uint32_t dt)               /* grain events: dye, swarm, a pushed vertex, a creature's beat */
{
    const kt_planet_t *P = &KT_PLANETS[cur_planet];
    uint32_t h = ev_head;
    int k;
    if (h - ev_tail > 64u) { ao_visual_event_drops += h - ev_tail - 64u; ev_tail = h - 64u; }
    while (ev_tail != h) {
        gev_t e = kt_ev[ev_tail & 63u];
        int32_t sx, sy, fr, hue;
        ev_tail++;
        if (e.seed >= NSEED) continue;
        if (++evo_grain >= 4) { evo_grain = 0; evo_add(1); }
        seed_xy(e.seed, &sx, &sy, &fr);
        hue = clampi((int32_t)(sm[e.seed].deg * 16 / KT_SCALES[P->scale].len) + e.iv / 3, 0, 15);
        dye_splat(sx + ((int32_t)e.pan - 128) / 6, sy, 70 + e.amp / 2, hue, 1 + (e.len8 > 60) + (e.len8 > 150));
        sw_emit(sx, sy, hue, e.amp);
        if (e.amp > 80) sw_emit(sx, sy, hue, e.amp);
        vbump[(e.pan * 7u + ev_tail * 13u) % NV] += (int32_t)e.amp * (2 + S.p[P_SCAT] / 32);
        { int32_t c = chat[e.seed] + 50 + e.amp / 3; chat[e.seed] = (uint8_t)(c > 255 ? 255 : c); }
    }
    for (k = 0; k < NSEED; k++) chat[k] = (uint8_t)(chat[k] > dt ? chat[k] - dt : 0);
    for (k = 0; k < NSEED; k++) {               /* creatures drift on their orbits and leave a faint wake */
        int32_t sx, sy, fr, a = ao_amp[k];
        if (a < 200) continue;
        sm[k].theta = (uint16_t)(sm[k].theta + sm[k].speed * (int32_t)dt / 24);
        seed_xy(k, &sx, &sy, &fr);
        if ((m_rand() & 3u) == 0u) dye_splat(sx, sy + 8, a >> 9, sm[k].deg * 16 / KT_SCALES[P->scale].len, 1);
    }
    {   /* the swarm rides the currents, held loosely in orbit; SCATTER loosens it, DENSITY spins it */
        int32_t hold = 140 - eff(P_SCAT), spin = 20 + eff(P_DENS) / 2, R0b = (body_rad + 34) << 8;
        for (k = 0; k < NSW; k++) {
            sw_t *p = &swm[k];
            int32_t px_ = p->x >> 8, py_ = p->y >> 8, c, dx, dy, d, pull;
            if (!p->on) continue;
            p->age = (uint16_t)(p->age + dt);
            if (p->age >= p->life || (uint32_t)px_ >= 240u || (uint32_t)py_ >= 240u) { p->on = 0; continue; }
            c = (py_ >> 2) * FW + (px_ >> 2);
            p->vx += fvx[c] * (int32_t)dt / 16;
            p->vy += fvy[c] * (int32_t)dt / 16;
            dx = p->x - (CX << 8); dy = p->y - (CY << 8);
            d = (int32_t)kt_isqrt((uint32_t)((dx >> 8) * (dx >> 8) + (dy >> 8) * (dy >> 8))) + 1;
            pull = ((R0b + (p->hue << 10)) - (d << 8)) >> 6;
            p->vx += (dx / d) * pull * hold >> 16;
            p->vy += (dy / d) * pull * hold >> 16;
            p->vx += (-dy / d) * spin >> 8;
            p->vy += (dx / d) * spin >> 8;
            p->vx -= p->vx * (int32_t)dt >> 6;
            p->vy -= p->vy * (int32_t)dt >> 6;
            p->x += p->vx * (int32_t)dt >> 5;
            p->y += p->vy * (int32_t)dt >> 5;
        }
    }
    if (evo_lvl >= 6) {                         /* aurora: ribbons of dye across the upper sky */
        int x;
        for (x = 0; x < 240; x += 8) {
            int32_t y1 = 34 + (kt_sine((uint32_t)x * 0x1800000u + body_ph * 3u) >> 11);
            dye_splat(x, y1, 22, x >> 4, 1);
        }
    }
    if (warp) for (k = 0; k < 4; k++) { uint32_t r = m_rand(); dye_splat((int32_t)(r % 240u), (int32_t)((r >> 8) % 240u), 120, (int)(r >> 28), 1); }
    if (numeria() && q_state == 1) for (k = 0; k < 3; k++) { uint32_t r = m_rand(); sw_emit(120 + (int32_t)(r & 63u) - 32, 40, (int)(r >> 28), 200); }
}

/* ---- public: start, update */
KT_API void kt_init(uint32_t seed)
{
    detail_reset();
    int i;
    m_rng = seed | 1u;
    a_rng = (seed * 2654435761u) | 1u;
    S.ver = KT_SET_VER; S.planet = 0; S.octave = 0; S.autoplay = 1; S.shimmer = 0; S.lens = 0; S.pal = 0; S.pulse = 0; S.swell = 0; S.hold = 0; S.synth = 0; S.evo = 0;
    for (i = 0; i < (int)sizeof(kt_rv) / 2; i++) kt_rv[i] = 0;
    mesh_init();
#ifdef KT_EVO_START
    evo = KT_EVO_START; evo_lvl = evo_level();
#endif
    next_planet = 0;
    gen_phase = 0;
    while (!gen_step(65536u)) {}
    planet_apply(0);
    ap_level = 32767;
    splash_until = 6200u;
    title_until = 0;
    next_auto = 600u;
    params_out();
}
KT_API uint32_t kt_visual_event_drops(void) { return ao_visual_event_drops; }
KT_API void kt_get_settings(kt_settings_t *o) { *o = S; o->planet = (uint8_t)cur_planet; o->evo = (uint16_t)evo; o->hold = 0; }
KT_API void kt_set_settings(const kt_settings_t *in)
{
    int pl;
    if (in->ver != KT_SET_VER) return;
    pl = in->planet % KT_NPLANETS;
    if (pl != cur_planet) {
        next_planet = pl; gen_phase = 0;
        while (!gen_step(65536u)) {}
        planet_apply(pl);
    }
    S = *in;
    S.planet = (uint8_t)pl;
    S.hold = 0;
    S.lens %= 4u; S.pal %= 5u;
    evo = in->evo; evo_lvl = evo_level();
    glut_build(pl);
    params_out();
}
KT_API int kt_take_save(void) { int r = save_req; save_req = 0; return r; }
KT_API int kt_quiet(void) { return ao_peak < 40 && ao_syn == 0; }
static int hyper(void) { return evo_lvl >= 8 && now_ms < flash_until + 1500u; }

KT_API void kt_update(uint32_t ms)
{
    static uint32_t hue_next;
    uint32_t dt;
    now_ms = ms;
    dt = last_ms ? ms - last_ms : 16u;
    if (dt > 120u) dt = 120u;
    last_ms = ms;
    if (warp == 1 && ao_level == 0) { ap_kill++; all_stop(); warp = 2; gen_phase = 0; }
    if (warp == 2) {
        if (gen_step(6144u)) {
            planet_apply(next_planet); warp = 3; ap_level = 32767; next_auto = now_ms + 300u;
            if (KT_PLANETS[next_planet].kind == KIND_KTEA) kv_sing();   /* home again: she hears her name */
        }
    } else if (warp == 3 && ao_level > 30000) warp = 0;
    if (!kv_said && now_ms >= 700u) { kv_said = 1; kv_sing(); }   /* the intro: "Katie ... for my love" */
    if (ao_kv_seg > kv_far) kv_far = ao_kv_seg;
    pl_rot += dt * 71583u;                       /* the plush carousel: once a minute */
    mod_frame(dt);
    if (warp != 2) {
        weather(dt);
        autoplay();
        params_out();
    }
    if (evo_lvl >= 4 && now_ms >= hue_next) { hue_dp = (hue_dp + 9u) % 768u; glut_build(cur_planet); hue_next = now_ms + 400u; }
    if (numeria() && q_state && now_ms >= q_state_until) { if (q_state == 1) quiz_new(); else q_state = 0; }
    floor_scroll += dt * (uint32_t)(30 + eff(P_DRIFT));
    wave_frame();
    body_frame(dt);
    stars_fly(dt);
    field_frame(dt);
    dye_frame(dt);
    particles(dt);
    pal_frame();
}

KT_API void kt_leds(uint32_t *btn, uint32_t *keys, uint32_t *glow)
{
    const kt_scale_t *sc = &KT_SCALES[KT_PLANETS[cur_planet].scale];
    uint32_t b = 0, k = 0, g = 0;
    int i;
    if (S.shimmer) b |= 1u << 2;
    if (S.swell) b |= 1u << 4;
    if (S.pulse) b |= 1u << 10;
    if (S.synth) b |= 1u << 11;
    if (S.autoplay) b |= 1u << 12;
    if (S.hold) b |= 1u << 13;
    if (now_ms < flash_until) b |= 1u << 7;
    for (i = 0; i < NSEED; i++) if (sm[i].on && sm[i].key >= 0 && sm[i].key < 27) k |= 1u << sm[i].key;
    if (numeria() && q_state == 0 && now_ms - q_since > 9000u && q_ans >= 1 && q_ans <= 27) g = ((now_ms >> 8) & 1u) ? 1u << (q_ans - 1) : 0u;
    else for (i = 0; i < 27; i += sc->len) g |= 1u << i;
    *btn = b; *keys = k; *glow = g;
}

/* ---- drawing into a strip of rows (240 wide), RGB565; swap = the panel's byte order */
static uint16_t *rb;
static int ry0, rh;
static void px(int32_t x, int32_t y, uint16_t c)
{
    y -= ry0;
    if ((uint32_t)x < 240u && (uint32_t)y < (uint32_t)rh) rb[y * 240 + x] = c;
}
static void pxadd(int32_t x, int32_t y, uint16_t c)
{
    y -= ry0;
    if ((uint32_t)x < 240u && (uint32_t)y < (uint32_t)rh) rb[y * 240 + x] = add565(rb[y * 240 + x], c);
}
static void pxmix(int32_t x, int32_t y, uint16_t c, uint32_t a)
{
    y -= ry0;
    if ((uint32_t)x < 240u && (uint32_t)y < (uint32_t)rh) rb[y * 240 + x] = mix565(rb[y * 240 + x], c, a);
}
static void line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1, dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1, err = dx + dy, n = 600;
    if ((y0 < ry0 - 2 && y1 < ry0 - 2) || (y0 >= ry0 + rh + 2 && y1 >= ry0 + rh + 2)) return;
    while (n--) {
        int32_t e2 = 2 * err;
        pxadd(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
static void neon(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c, int wide)   /* a line with a soft glow */
{
    line(x0, y0, x1, y1, c);
    if (wide) {
        uint16_t d = scale565(c, 70);
        int32_t adx = x1 > x0 ? x1 - x0 : x0 - x1, ady = y1 > y0 ? y1 - y0 : y0 - y1;
        if (adx > ady) { line(x0, y0 + 1, x1, y1 + 1, d); line(x0, y0 - 1, x1, y1 - 1, d); }
        else { line(x0 + 1, y0, x1 + 1, y1, d); line(x0 - 1, y0, x1 - 1, y1, d); }
    }
}
static void fill_ell(int32_t cx, int32_t cy, int32_t rx, int32_t ry, uint16_t c, uint32_t a)
{
    int32_t dy, x;
    if (cy + ry < ry0 || cy - ry >= ry0 + rh || ry < 1) return;
    for (dy = -ry; dy <= ry; dy++) {
        int32_t w = rx * (int32_t)kt_isqrt((uint32_t)(ry * ry - dy * dy) << 8) / (ry << 4);
        for (x = cx - w; x <= cx + w; x++) pxmix(x, cy + dy, c, a);
    }
}
static uint8_t heart_span[64][4];                 /* the heart, worked out once at 64 x 64, as one or two runs per row */
static int heart_ready;
static void heart_build(void)                      /* (x^2 + y^2 - 1)^3 <= x^2 y^3, over x in [-1.25, 1.25] s, y in [-1, 1] s */
{
    int ix, iy;
    for (iy = 0; iy < 64; iy++) {
        int n = 0, in = 0;
        heart_span[iy][0] = heart_span[iy][2] = 1; heart_span[iy][1] = heart_span[iy][3] = 0;   /* empty */
        for (ix = 0; ix <= 64; ix++) {
            int on = 0;
            if (ix < 64) {
                int64_t xo = (int64_t)(2 * ix + 1) * 1250 / 64 - 1250, yo = (int64_t)(2 * iy + 1) * 1000 / 64 - 1000;
                int64_t u = xo * 72 / 1000, v = -yo * 80 / 1000 + 14, q = u * u + v * v - 4096;
                on = q * q * q <= u * u * v * v * v * 64;
            }
            if (on && !in && n < 2) { heart_span[iy][n * 2] = (uint8_t)ix; in = 1; }
            if (!on && in) { heart_span[iy][n * 2 + 1] = (uint8_t)(ix - 1); in = 0; n++; }
        }
    }
    heart_ready = 1;
}
static void heart(int32_t cx, int32_t cy, int32_t s, uint16_t c, uint32_t a)
{
    int32_t y, hw, w, sty, ay, k;
    if (cy + s < ry0 || cy - s >= ry0 + rh || s < 2 || !a) return;
    if (!heart_ready) heart_build();
    hw = (s * 5) >> 2; w = 2 * hw + 1;
    sty = (64 << 16) / (2 * s + 1);
    for (y = cy - s, ay = 0; y <= cy + s; y++, ay += sty) {
        const uint8_t *sp = heart_span[(ay >> 16) & 63];
        uint16_t *row;
        if ((uint32_t)(y - ry0) >= (uint32_t)rh) continue;
        row = rb + (y - ry0) * 240;
        for (k = 0; k < 4; k += 2) {
            int32_t x0, x1, x;
            if (sp[k + 1] < sp[k]) continue;
            x0 = cx - hw + ((int32_t)sp[k] * w >> 6); x1 = cx - hw + (((int32_t)sp[k + 1] + 1) * w >> 6) - 1;
            if (x0 < 0) x0 = 0;
            if (x1 > 239) x1 = 239;
            if (a >= 256u) for (x = x0; x <= x1; x++) row[x] = c;
            else for (x = x0; x <= x1; x++) row[x] = mix565(row[x], c, a);
        }
    }
}
/* ---- soft shapes for the plush room, and the hearts of the intro */
static void fill_ell_part(int32_t cx, int32_t cy, int32_t rx, int32_t ry, uint16_t c, uint32_t a, int32_t lo, int32_t hi)
{
    int32_t dy, x;
    if (ry < 1 || cy + ry < ry0 || cy - ry >= ry0 + rh) return;
    if (lo < -ry) lo = -ry;
    if (hi > ry) hi = ry;
    for (dy = lo; dy <= hi; dy++) {
        int32_t w = rx * (int32_t)kt_isqrt((uint32_t)(ry * ry - dy * dy) << 8) / (ry << 4);
        for (x = cx - w; x <= cx + w; x++) pxmix(x, cy + dy, c, a);
    }
}
static void blob(int32_t cx, int32_t cy, int32_t rx, int32_t ry, uint16_t c, uint16_t edge)   /* a plush panel: outlined */
{
    fill_ell(cx, cy, rx + 1, ry + 1, edge, 256);
    fill_ell(cx, cy, rx, ry, c, 256);
}
static void fill_tri(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint16_t c, uint32_t a)
{
    int32_t xa = x0 < x1 ? x0 : x1, xb = x0 > x1 ? x0 : x1, ya = y0 < y1 ? y0 : y1, yb = y0 > y1 ? y0 : y1, x, y, d;
    if (x2 < xa) xa = x2;
    if (x2 > xb) xb = x2;
    if (y2 < ya) ya = y2;
    if (y2 > yb) yb = y2;
    if (yb < ry0 || ya >= ry0 + rh) return;
    d = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
    if (!d) return;
    for (y = ya; y <= yb; y++)
        for (x = xa; x <= xb; x++) {
            int32_t e0 = (x1 - x0) * (y - y0) - (y1 - y0) * (x - x0);
            int32_t e1 = (x2 - x1) * (y - y1) - (y2 - y1) * (x - x1);
            int32_t e2 = (x0 - x2) * (y - y2) - (y0 - y2) * (x - x2);
            if (d > 0 ? (e0 >= 0 && e1 >= 0 && e2 >= 0) : (e0 <= 0 && e1 <= 0 && e2 <= 0)) pxmix(x, y, c, a);
        }
}
static void eye(int32_t x, int32_t y, int32_t r)  /* a shiny button eye */
{
    fill_ell(x, y, r, r + (r > 1), RGB565(30, 20, 30), 256);
    if (r >= 2) { px(x - r / 2, y - r / 2, RGB565(255, 255, 255)); px(x - r / 2 + 1, y - r / 2, RGB565(255, 255, 255)); }
    else px(x, y - 1, RGB565(255, 255, 255));
}
static void blush(int32_t x, int32_t y, int32_t r) { fill_ell(x, y, r + 1, r * 2 / 3 + 1, RGB565(255, 120, 150), 120); }
static void smile(int32_t x, int32_t y, int32_t w, uint16_t c)
{
    int32_t i;
    for (i = -w; i <= w; i++) px(x + i, y + (i * i) / (w + 1) / 2 - (w > 3), c);
}
static void floaty_hearts(uint32_t alpha, int n, uint32_t t)   /* lush hearts drifting up the screen */
{
    static const uint16_t HC[5] = {RGB565(255, 90, 130), RGB565(255, 150, 180), RGB565(255, 60, 110), RGB565(255, 190, 200), RGB565(240, 110, 200)};
    int i;
    for (i = 0; i < n; i++) {
        uint32_t h = kt_hash((uint32_t)i * 7919u + 3u), sp = 18u + ((h >> 8) & 31u);
        int32_t s = 4 + (int32_t)((h >> 13) % 9u), y = 252 - (int32_t)(((t * sp) / 1000u + (h >> 16)) % 300u);
        int32_t x = 8 + (int32_t)(h % 224u) + (kt_sine(t * 300000u + h) >> 12);
        uint32_t a = alpha * (150u + ((h >> 4) & 63u)) >> 8;
        if (y < -12) continue;
        if (y < 40) a = a * (uint32_t)(y + 12) / 52u;
        if (s > 10) heart(x, y, s + 3, scale565(HC[i % 5], 140), a / 3u);
        heart(x, y, s, HC[i % 5], a);
        px(x - s / 3, y - s / 3, RGB565(255, 240, 245));
    }
}
#define SZ(n) (((n) * s) >> 8)
static void plush_draw(int i, int32_t cx, int32_t cy, int32_t s, uint32_t age, int32_t env)
{
    int32_t k, sing = env > 400, wob = (age < 1600u) ? (kt_sine(age * 3200000u) * (int32_t)(1600u - age)) >> 22 : 0;
    switch (i) {
    case 0: {   /* BLUE MANTA RAY: wide soft wings that flap while it sings */
        uint16_t bl = RGB565(70, 130, 235), dk = RGB565(25, 55, 140), be = RGB565(225, 240, 255);
        int32_t W = SZ(30), flap = (SZ(8) * kt_sine(now_ms * 1300000u + (sing ? now_ms * 2600000u : 0u))) >> 15, dx;
        for (dx = -W; dx <= W; dx++) {
            int32_t q = dx * 256 / W, aq = q < 0 ? -q : q, f = 65536 - aq * aq, ht = SZ(9) * f / 65536 + 1, hb = SZ(6) * f / 65536 + 1;
            int32_t off = -(flap * aq * aq / 65536), y;
            for (y = cy + off - ht; y <= cy + off + hb; y++) pxmix(cx + dx, y, bl, 256);
            px(cx + dx, cy + off - ht - 1, dk); px(cx + dx, cy + off + hb + 1, dk);
        }
        fill_ell(cx, cy + SZ(2), SZ(9), SZ(5), be, 230);
        blob(cx - SZ(6), cy - SZ(9), SZ(2) + 1, SZ(4), bl, dk);
        blob(cx + SZ(6), cy - SZ(9), SZ(2) + 1, SZ(4), bl, dk);
        for (k = 0; k < SZ(18); k++) { int32_t tx = cx + (kt_sine(now_ms * 900000u + (uint32_t)k * 90000000u) * k >> 18); px(tx, cy + SZ(6) + k, dk); px(tx + 1, cy + SZ(6) + k, bl); }
        eye(cx - SZ(5), cy - SZ(2), SZ(2) + 1); eye(cx + SZ(5), cy - SZ(2), SZ(2) + 1);
        blush(cx - SZ(10), cy + SZ(1), SZ(2)); blush(cx + SZ(10), cy + SZ(1), SZ(2));
        if (sing) fill_ell(cx, cy + SZ(3), SZ(2), SZ(2), RGB565(40, 30, 60), 256); else smile(cx, cy + SZ(3), SZ(3), dk);
        break; }
    case 1: {   /* OSTRICH: fluffy black body, long pink neck, eyelashes; honks with its beak wide */
        uint16_t fe = RGB565(70, 62, 80), fl = RGB565(120, 110, 135), nk = RGB565(250, 200, 190), nd = RGB565(190, 120, 120), bk = RGB565(255, 160, 60);
        int32_t hx = cx - SZ(12), hy = cy - SZ(24) - (sing ? SZ(4) : 0) + (wob >> 2), open = sing ? SZ(3) + 1 : 0;
        line(cx - SZ(5), cy + SZ(12), cx - SZ(6), cy + SZ(24), nd); line(cx - SZ(4), cy + SZ(12), cx - SZ(5), cy + SZ(24), nd);
        line(cx + SZ(5), cy + SZ(12), cx + SZ(6), cy + SZ(24), nd); line(cx + SZ(6), cy + SZ(12), cx + SZ(7), cy + SZ(24), nd);
        fill_ell(cx - SZ(7), cy + SZ(25), SZ(3), SZ(1) + 1, nd, 256); fill_ell(cx + SZ(8), cy + SZ(25), SZ(3), SZ(1) + 1, nd, 256);
        blob(cx, cy + SZ(4), SZ(15), SZ(10), fe, RGB565(30, 25, 35));
        for (k = 0; k < 6; k++) fill_ell(cx - SZ(12) + k * SZ(5), cy - SZ(5) + ((k & 1) ? SZ(1) : 0), SZ(3) + 1, SZ(3), fe, 256);
        for (k = 0; k < 5; k++) fill_ell(cx - SZ(9) + k * SZ(5), cy + SZ(1) + ((k & 1) ? SZ(2) : 0), SZ(2), SZ(1) + 1, fl, 200);
        blob(cx + SZ(15), cy + SZ(1), SZ(5), SZ(5), RGB565(255, 250, 250), RGB565(200, 190, 200));
        for (k = 0; k <= 8; k++) {
            int32_t nx = cx - SZ(7) + (hx - (cx - SZ(7))) * k / 8, ny = cy - SZ(2) + (hy - (cy - SZ(2))) * k / 8;
            fill_ell(nx, ny, SZ(3) + 1, SZ(3) + 1, nd, 256);
        }
        for (k = 0; k <= 8; k++) {
            int32_t nx = cx - SZ(7) + (hx - (cx - SZ(7))) * k / 8, ny = cy - SZ(2) + (hy - (cy - SZ(2))) * k / 8;
            fill_ell(nx, ny, SZ(3), SZ(3), nk, 256);
        }
        blob(hx, hy, SZ(6), SZ(5), nk, nd);
        for (k = -1; k <= 1; k++) fill_ell(hx + k * SZ(3), hy - SZ(6), SZ(2), SZ(2) + 1, fe, 256);
        fill_ell(hx - SZ(7), hy - open / 2 + SZ(1), SZ(4), SZ(1) + 1, bk, 256);
        fill_ell(hx - SZ(7), hy + open / 2 + SZ(2), SZ(4), SZ(1) + 1, bk, 256);
        if (open) fill_ell(hx - SZ(6), hy + SZ(1) + SZ(1), SZ(2), open / 2, RGB565(150, 40, 60), 256);
        eye(hx - SZ(1), hy - SZ(1), SZ(2) + 1);
        line(hx - SZ(1), hy - SZ(4), hx - SZ(2), hy - SZ(5) - 1, RGB565(30, 20, 30)); line(hx + SZ(1), hy - SZ(4), hx + SZ(2), hy - SZ(5) - 1, RGB565(30, 20, 30));
        blush(hx + SZ(3), hy + SZ(2), SZ(1) + 1);
        break; }
    case 2: {   /* RED TOADSTOOL: a round red cap with white spots, a happy face on the stem; it boops */
        uint16_t rd = RGB565(230, 50, 60), dr = RGB565(140, 20, 40), st = RGB565(255, 240, 220), se = RGB565(200, 170, 150);
        int32_t sq = sing ? SZ(2) : 0;
        blob(cx, cy + SZ(9), SZ(9), SZ(10) - sq, st, se);
        fill_ell_part(cx, cy + sq, SZ(18) + 1, SZ(15) + 1, dr, 256, -SZ(15) - 1, SZ(2));
        fill_ell_part(cx, cy + sq, SZ(18), SZ(15), rd, 256, -SZ(15), SZ(1));
        fill_ell(cx, cy + sq + SZ(2), SZ(15), SZ(2) + 1, RGB565(255, 215, 200), 256);
        {   static const int8_t SP[5][3] = {{-10, -6, 3}, {1, -11, 4}, {10, -5, 3}, {-3, -3, 2}, {5, -1, 2}};
            for (k = 0; k < 5; k++) fill_ell(cx + SZ(SP[k][0]), cy + sq + SZ(SP[k][1]), SZ(SP[k][2]) + 1, SZ(SP[k][2]), RGB565(255, 255, 255), 256); }
        if (sing) { eye(cx - SZ(4), cy + SZ(9), SZ(1) + 1); eye(cx + SZ(4), cy + SZ(9), SZ(1) + 1); fill_ell(cx, cy + SZ(13), SZ(2), SZ(2), dr, 256); }
        else { smile(cx - SZ(4), cy + SZ(9), SZ(2), RGB565(60, 30, 40)); smile(cx + SZ(4), cy + SZ(9), SZ(2), RGB565(60, 30, 40)); smile(cx, cy + SZ(13), SZ(2), dr); }
        blush(cx - SZ(7), cy + SZ(12), SZ(1) + 1); blush(cx + SZ(7), cy + SZ(12), SZ(1) + 1);
        break; }
    case 3: {   /* HEART-EYED CAT: pink-white plush, the hearts in its eyes beat when it mews */
        uint16_t fu = RGB565(255, 236, 242), ed = RGB565(205, 150, 175), pk = RGB565(255, 160, 190), hr = RGB565(255, 40, 90);
        int32_t tail = kt_sine(now_ms * 1500000u) >> 13, hs = SZ(3) + 1 + (sing ? (int32_t)((now_ms / 120u) & 1u) : 0);
        for (k = 0; k < 7; k++) fill_ell(cx + SZ(11) + SZ(k * 2), cy + SZ(14) - SZ(k * 2) + ((tail * k * k) >> 4), SZ(3) + 1, SZ(3) + 1, ed, 256);
        for (k = 0; k < 7; k++) fill_ell(cx + SZ(11) + SZ(k * 2), cy + SZ(14) - SZ(k * 2) + ((tail * k * k) >> 4), SZ(2) + 1, SZ(2) + 1, fu, 256);
        blob(cx, cy + SZ(12), SZ(11), SZ(9), fu, ed);
        blob(cx - SZ(5), cy + SZ(20), SZ(4), SZ(2) + 1, fu, ed); blob(cx + SZ(5), cy + SZ(20), SZ(4), SZ(2) + 1, fu, ed);
        fill_tri(cx - SZ(14), cy - SZ(8), cx - SZ(10), cy - SZ(23), cx - SZ(2), cy - SZ(13), ed, 256);
        fill_tri(cx + SZ(14), cy - SZ(8), cx + SZ(10), cy - SZ(23), cx + SZ(2), cy - SZ(13), ed, 256);
        fill_tri(cx - SZ(12), cy - SZ(9), cx - SZ(10), cy - SZ(19), cx - SZ(5), cy - SZ(13), pk, 256);
        fill_tri(cx + SZ(12), cy - SZ(9), cx + SZ(10), cy - SZ(19), cx + SZ(5), cy - SZ(13), pk, 256);
        blob(cx, cy - SZ(3), SZ(14), SZ(11), fu, ed);
        heart(cx - SZ(6), cy - SZ(4), hs, hr, 256); heart(cx + SZ(6), cy - SZ(4), hs, hr, 256);
        px(cx - SZ(6) - hs / 3, cy - SZ(4) - hs / 3, RGB565(255, 230, 235)); px(cx + SZ(6) - hs / 3, cy - SZ(4) - hs / 3, RGB565(255, 230, 235));
        fill_tri(cx - SZ(2), cy + SZ(2), cx + SZ(2), cy + SZ(2), cx, cy + SZ(4), pk, 256);
        if (sing) fill_ell(cx, cy + SZ(6), SZ(2), SZ(2) + 1, RGB565(200, 60, 100), 256);
        else { smile(cx - SZ(2), cy + SZ(5), SZ(2), ed); smile(cx + SZ(2), cy + SZ(5), SZ(2), ed); }
        for (k = -1; k <= 1; k++) {
            line(cx - SZ(9), cy + SZ(3) + k * SZ(2), cx - SZ(19), cy + SZ(2) + k * SZ(4), ed);
            line(cx + SZ(9), cy + SZ(3) + k * SZ(2), cx + SZ(19), cy + SZ(2) + k * SZ(4), ed);
        }
        blush(cx - SZ(10), cy + SZ(2), SZ(2)); blush(cx + SZ(10), cy + SZ(2), SZ(2));
        break; }
    default: {  /* VANILLA MUSHROOM: a vanilla-cream dome with bean speckles and a lilac flower; it plays a music box */
        uint16_t ca = RGB565(252, 234, 190), ce = RGB565(190, 150, 100), stc = RGB565(225, 205, 245), ste = RGB565(160, 130, 190);
        blob(cx, cy + SZ(10), SZ(8), SZ(9), stc, ste);
        fill_ell_part(cx, cy, SZ(16) + 1, SZ(14) + 1, ce, 256, -SZ(14) - 1, SZ(3));
        fill_ell_part(cx, cy, SZ(16), SZ(14), ca, 256, -SZ(14), SZ(2));
        for (k = 0; k < 12; k++) { uint32_t h = kt_hash((uint32_t)k * 31u + 7u); px(cx + SZ((int32_t)(h % 25u) - 12), cy - SZ((int32_t)((h >> 8) % 11u)) - 1, RGB565(110, 70, 40)); }
        for (k = 0; k < 5; k++) {
            int32_t fx = cx + SZ(3) + ((kt_sine((uint32_t)k * 858993459u + now_ms * 200000u) * SZ(3)) >> 15);
            int32_t fy = cy - SZ(15) + ((kt_sine((uint32_t)k * 858993459u + now_ms * 200000u + 0x40000000u) * SZ(3)) >> 15);
            fill_ell(fx, fy, SZ(2) + 1, SZ(2) + 1, RGB565(200, 160, 255), 256);
        }
        fill_ell(cx + SZ(3), cy - SZ(15), SZ(1) + 1, SZ(1) + 1, RGB565(255, 220, 80), 256);
        if (sing) { eye(cx - SZ(3), cy + SZ(9), SZ(1) + 1); eye(cx + SZ(3), cy + SZ(9), SZ(1) + 1); }
        else { line(cx - SZ(5), cy + SZ(9), cx - SZ(2), cy + SZ(9), ste); line(cx + SZ(2), cy + SZ(9), cx + SZ(5), cy + SZ(9), ste); }
        smile(cx, cy + SZ(13), SZ(2), ste);
        blush(cx - SZ(6), cy + SZ(12), SZ(1) + 1); blush(cx + SZ(6), cy + SZ(12), SZ(1) + 1);
        if (age < 1500u) for (k = 0; k < 4; k++) {   /* twinkles */
            int32_t tx = cx + SZ(-14 + k * 9), ty = cy - SZ(22) - (int32_t)(age / 60u) + ((k & 1) ? SZ(4) : 0);
            uint16_t tc = scale565(RGB565(255, 250, 200), 256u - age * 256u / 1500u);
            pxadd(tx, ty, tc); pxadd(tx - 1, ty, tc); pxadd(tx + 1, ty, tc); pxadd(tx, ty - 1, tc); pxadd(tx, ty + 1, tc);
        }
        break; }
    }
}
static void plush_ring(int behind)                /* the five sit round the scone like a carousel */
{
    static const uint16_t GLOW[NPL] = {RGB565(80, 150, 255), RGB565(255, 170, 150), RGB565(255, 70, 80), RGB565(255, 110, 170), RGB565(200, 160, 255)};
    int order[NPL], i, j;
    int32_t ys[NPL];
    for (i = 0; i < NPL; i++) { order[i] = i; ys[i] = kt_sine(pl_rot + (uint32_t)i * 858993459u); }
    for (i = 1; i < NPL; i++) for (j = i; j > 0 && ys[order[j]] < ys[order[j - 1]]; j--) { int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t; }
    for (j = 0; j < NPL; j++) {
        uint32_t ang, age;
        int32_t sn, cs, x, y, s, bounce = 0, env;
        i = order[j];
        ang = pl_rot + (uint32_t)i * 858993459u;
        sn = kt_sine(ang); cs = kt_sine(ang + 0x40000000u);
        if ((sn < 0) != behind) continue;
        x = CX + ((94 * cs) >> 15); y = CY + 2 + ((62 * sn) >> 15);
        s = 215 + (int32_t)(((uint32_t)(sn + 32767) * 120u) >> 16);
        age = now_ms - pl_hit_ms[i];
        env = ao_pl_env[i];
        if (pl_ever[i] && age < 900u) {
            int32_t b = kt_sine(age * 14316558u);        /* |sin|: three hops in 900 ms */
            bounce = (((b < 0 ? -b : b) * SZ(10)) >> 15) * (int32_t)(900u - age) / 900;
        }
        if (env > 300) fill_ell(x, y - bounce, SZ(24), SZ(20), GLOW[i], (uint32_t)clampi(env >> 7, 0, 90));
        plush_draw(i, x, y - bounce, s, pl_ever[i] ? age : 9999u, env);
        if (pl_ever[i] && age < 1800u) { int q; for (q = 0; q < 3; q++) {   /* little hearts float off whoever sang */
            int32_t hy = y - SZ(26) - (int32_t)(age / 30u) - q * 8, hx = x - SZ(10) + q * SZ(10) + (kt_sine(age * 2000000u + (uint32_t)q * 1400000000u) >> 13);
            heart(hx, hy, 3 + (q & 1), GLOW[i], 256u - age * 256u / 1800u);
        } }
    }
}
#undef SZ
static void shade_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t t)
{
    int32_t i, j;
    for (j = y; j < y + h; j++) {
        int32_t yy = j - ry0;
        if ((uint32_t)yy >= (uint32_t)rh) continue;
        for (i = x; i < x + w; i++) if ((uint32_t)i < 240u) rb[yy * 240 + i] = scale565(rb[yy * 240 + i], t);
    }
}
static void rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    int32_t i, j;
    for (j = y; j < y + h; j++) for (i = x; i < x + w; i++) px(i, j, c);
}
static void bevel(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t face)   /* a 90s button */
{
    if (y + h < ry0 || y >= ry0 + rh) return;
    rect(x, y, w, h, face);
    rect(x, y, w, 2, RGB565(255, 255, 255)); rect(x, y, 2, h, RGB565(255, 255, 255));
    rect(x, y + h - 2, w, 2, RGB565(0, 0, 0)); rect(x + w - 2, y, 2, h, RGB565(0, 0, 0));
}
static int32_t text(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c, uint32_t alpha)
{
    if (y >= ry0 + rh || y + f->h <= ry0) {
        for (; *s; s++) { uint32_t ch = (uint8_t)*s; if (ch >= 'a' && ch <= 'z' && f->last < 'a') ch -= 32u; if (ch < f->first || ch > f->last) ch = '?'; x += f->adv[ch - f->first]; }
        return x;
    }
    for (; *s; s++) {
        uint32_t ch = (uint8_t)*s, gi, gx, gy, w, bpr;
        const uint8_t *gd;
        if (ch >= 'a' && ch <= 'z' && f->last < 'a') ch -= 32u;
        if (ch < f->first || ch > f->last) ch = '?';
        gi = ch - f->first;
        w = f->bw[gi]; bpr = (w + 1u) / 2u; gd = f->data + f->off[gi];
        for (gy = 0; gy < f->h; gy++) {
            int32_t yy = y + (int32_t)gy - ry0;
            if ((uint32_t)yy >= (uint32_t)rh) continue;
            for (gx = 0; gx < w; gx++) {
                uint32_t v = gd[gy * bpr + gx / 2u];
                int32_t xx = x - f->pad + (int32_t)gx;
                v = (gx & 1u) ? (v & 15u) : (v >> 4);
                if (v && (uint32_t)xx < 240u) rb[yy * 240 + xx] = mix565(rb[yy * 240 + xx], c, v * 17u * alpha >> 8);
            }
        }
        x += f->adv[gi];
    }
    return x;
}
static int32_t tw(const felucca_font_t *f, const char *s) { int32_t ry = ry0; int32_t w; ry0 = -10000; w = text(0, 0, f, s, 0, 0); ry0 = ry; return w; }
static void text_c(int32_t y, const felucca_font_t *f, const char *s, uint16_t c, uint32_t a) { text((240 - tw(f, s)) / 2, y, f, s, c, a); }
static void text_shadow(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    text(x + 2, y + 2, f, s, RGB565(0, 0, 0), 256);
    text(x, y, f, s, c, 256);
}
static char *itoa2(char *b, int v) { if (v >= 10) *b++ = (char)('0' + v / 10); *b++ = (char)('0' + v % 10); *b = 0; return b; }
static void polygon(int32_t cx, int32_t cy, int32_t r, int sides, uint32_t ph, uint16_t c)
{
    int i, n = sides < 3 ? 12 : sides, step = sides == 7 ? 3 : 1;
    int32_t x0 = 0, y0 = 0, x1, y1;
    for (i = 0; i <= n; i++) {
        uint32_t a = ph + (uint32_t)((i * step) % n) * (0xFFFFFFFFu / (uint32_t)n);
        x1 = cx + ((r * kt_sine(a)) >> 15);
        y1 = cy + ((r * kt_sine(a + 0x40000000u)) >> 15);
        if (i) line(x0, y0, x1, y1, c);
        x0 = x1; y0 = y1;
    }
}
static void ellipse_ring(int32_t cx, int32_t cy, int32_t rx, int32_t ry, uint32_t tilt, uint32_t ph, uint16_t c)   /* a dotted orbit */
{
    int k;
    int32_t ct = kt_sine(tilt + 0x40000000u), st = kt_sine(tilt);
    for (k = 0; k < 90; k++) {
        uint32_t a = ph + (uint32_t)k * 47721858u;
        int32_t x = (rx * kt_sine(a)) >> 15, y = (ry * kt_sine(a + 0x40000000u)) >> 15;
        int32_t X = cx + ((x * ct - y * st) >> 15), Y = cy + ((x * st + y * ct) >> 15);
        if ((k & 1) || (k % 9) == 0) pxadd(X, Y, (k % 9) == 0 ? c : scale565(c, 110));
    }
}

/* our own star-sailors: a little boat with a lit sail and a glass dome, a round pilot with one big shining eye who
 * sings (the mouth rounds open with its grains), and light trailing below like a jellyfish's */
static void saucer(int32_t sx, int32_t sy, int k, uint16_t lite)
{
    const kt_planet_t *P = &KT_PLANETS[cur_planet];
    uint16_t hull = RGB565(170, 150, 190), dark = RGB565(70, 60, 90), green = RGB565(P->gl0[0], P->gl0[1], P->gl0[2]);
    int32_t i, j, hx = sx, hy = sy - 6, bob = kt_sine(body_ph + (uint32_t)k * 0x30000000u) >> 14;
    uint32_t sing = chat[k];
    sy += bob; hy += bob;
    if (sy + 34 < ry0 || sy - 26 >= ry0 + rh) return;
    for (i = -1; i <= 1; i++) {                                             /* trailing light, swaying */
        int32_t x0 = sx + i * 6, y0 = sy + 6;
        for (j = 1; j <= 8; j++) {
            int32_t x1 = sx + i * 6 + ((kt_sine(body_ph * 3u + (uint32_t)j * 0x18000000u + (uint32_t)(i + k) * 0x2A000000u) * j) >> 16), y1 = sy + 6 + j * 3;
            line(x0, y0, x1, y1, scale565(lite, 150u - (uint32_t)j * 16u));
            x0 = x1; y0 = y1;
        }
    }
    line(sx + 9, sy - 1, sx + 9, sy - 18, RGB565(200, 190, 210));           /* a mast and a glowing sail */
    for (j = 0; j < 14; j++) { int32_t w = (14 - j) * 7 / 14; line(sx + 10, sy - 17 + j, sx + 10 + w, sy - 17 + j, scale565(lite, 120u + sing / 3u)); }
    fill_ell(sx, sy - 3, 8, 8, RGB565(150, 210, 240), 60);                  /* the dome's glass */
    fill_ell(hx, hy, 5, 5, green, 256);                                     /* the pilot */
    fill_ell(hx, hy - 1, 3, 3, RGB565(255, 255, 255), 256);                 /* one big eye */
    {
        int32_t look = (PCX * 2 - sx) > 0 ? 1 : -1;
        fill_ell(hx + look, hy - 1, 1, 2, RGB565(30, 20, 60), 256);
        px(hx + look - 1, hy - 3, RGB565(255, 255, 255));                   /* its shine */
    }
    pxmix(hx - 4, hy + 1, RGB565(255, 120, 150), 160); pxmix(hx + 4, hy + 1, RGB565(255, 120, 150), 160);   /* blush */
    if (sing > 40) fill_ell(hx, hy + 3, 1 + (sing > 150), 1 + (sing > 110), RGB565(60, 10, 40), 256);   /* singing */
    else { px(hx - 1, hy + 3, RGB565(20, 60, 20)); px(hx, hy + 4, RGB565(20, 60, 20)); px(hx + 1, hy + 3, RGB565(20, 60, 20)); }   /* a smile */
    line(hx, hy - 5, hx - 1, hy - 9, green);                                /* an antenna with a soft light */
    fill_ell(hx - 1, hy - 10, 1, 1, scale565(lite, 160u + (uint32_t)(kt_sine(body_ph * 2u) >> 9)), 256);
    fill_ell(sx, sy + 3, 14, 4, hull, 256);                                 /* the little boat */
    for (i = -13; i <= 13; i++) px(sx + i, sy + 1, RGB565(230, 220, 240));
    fill_ell(sx, sy + 5, 12, 2, dark, 200);
    for (i = 0; i < 4; i++) {                                               /* portholes, slowly lit in turn */
        int on = ((now_ms / 700u) + (uint32_t)i + (uint32_t)k) % 4u == 0u;
        fill_ell(sx - 8 + i * 5, sy + 3, 1, 1, on ? RGB565(255, 240, 180) : scale565(lite, 140), 256);
    }
}
/* the envoy: our own figure of light, watching from the edge of XENO; her tresses stream with SPACE */
static void envoy(uint32_t alpha)
{
    const kt_planet_t *P = &KT_PLANETS[cur_planet];
    int32_t hx = 204, hy = 92, i, j, sway = 3 + eff(P_SPACE) / 10 + (ao_peak >> 11);
    uint16_t skin = RGB565(P->pl1[0], P->pl1[1], P->pl1[2]);
    for (i = 0; i < 9; i++) {                                               /* tresses of light */
        int32_t x0 = hx + (i - 4) * 2, y0 = hy - 6, side = i < 4 ? -1 : i > 4 ? 1 : 0;
        uint16_t c = scale565(kt_glut[(uint32_t)((i * 2 + (int)(hue_dp >> 6)) & 15) * 32u + 28u], alpha);
        for (j = 1; j <= 16; j++) {
            int32_t x1 = hx + (i - 4) * 2 + side * (j * j / 12) + ((kt_sine(body_ph * 2u + (uint32_t)j * 0x0C000000u + (uint32_t)i * 0x1A000000u) * sway * j / 16) >> 15);
            int32_t y1 = hy - 6 + j * 7;
            line(x0, y0, x1, y1, c);
            x0 = x1; y0 = y1;
        }
    }
    for (j = hy + 12; j < 214; j++) {                                       /* a gown of light */
        int32_t w = 3 + (j - hy - 12) * 16 / 110;
        for (i = -w; i <= w; i++) pxmix(hx + i, j, skin, alpha * (uint32_t)(60 + ((i + (int32_t)(body_ph >> 26)) & 3) * 20) >> 8);
    }
    fill_ell(hx, hy, 6, 8, skin, alpha);
    fill_ell(hx - 3, hy - 1, 2, 1, RGB565(P->gl2[0], P->gl2[1], P->gl2[2]), alpha);
    fill_ell(hx + 3, hy - 1, 2, 1, RGB565(P->gl2[0], P->gl2[1], P->gl2[2]), alpha);
    if (ao_peak > 6000) { pxadd(hx - 3, hy - 1, RGB565(255, 255, 255)); pxadd(hx + 3, hy - 1, RGB565(255, 255, 255)); }
}
static void tesseract(uint16_t c)               /* a 4D cube turning in two planes at once */
{
    int32_t X[16], Y[16], i, b;
    int32_t c1 = kt_sine(body_ph >> 1), s1 = kt_sine((body_ph >> 1) + 0x40000000u), c2 = kt_sine(body_ph / 3u + 0x40000000u), s2 = kt_sine(body_ph / 3u);
    for (i = 0; i < 16; i++) {
        int32_t x = (i & 1) ? 2200 : -2200, y = (i & 2) ? 2200 : -2200, z = (i & 4) ? 2200 : -2200, w = (i & 8) ? 2200 : -2200, t, s4;
        t = (x * c1 - w * s1) >> 15; w = (x * s1 + w * c1) >> 15; x = t;      /* xw */
        t = (y * c2 - z * s2) >> 15; z = (y * s2 + z * c2) >> 15; y = t;      /* yz */
        s4 = 50331648 / (12288 - w);
        X[i] = PCX * 2 + ((((x * s4) >> 12) * 75) >> 12) + ((z * 12) >> 12);
        Y[i] = PCY * 2 + ((((y * s4) >> 12) * 75) >> 12);
    }
    for (i = 0; i < 16; i++) for (b = 0; b < 4; b++) { int j = i ^ (1 << b); if (j > i) line(X[i], Y[i], X[j], Y[j], c); }
}



/* ---- the new layers: anti-aliased light, glass, the oscillation, creatures */
static void aline(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)   /* Q4 ends; anti-aliased (Wu), additive */
{
    int32_t dx = x1 - x0, dy = y1 - y0, adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy, i, n, acc, step;
    int32_t ya = y0 >> 4, yb = y1 >> 4;
    if ((ya < ry0 - 2 && yb < ry0 - 2) || (ya >= ry0 + rh + 2 && yb >= ry0 + rh + 2)) return;
    if (adx >= ady) {
        if (x1 < x0) { int32_t t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dy = -dy; }
        dx = x1 - x0;
        if (dx < 16) { pxadd(x0 >> 4, y0 >> 4, c); return; }
        step = (dy << 8) / dx;                    /* y (Q4, << 8) per Q4 step of x */
        n = (x1 >> 4) - (x0 >> 4);
        acc = (y0 << 8) + ((((x0 >> 4) << 4) + 8 - x0) * step);
        step <<= 4;
        for (i = 0; i <= n; i++) {
            int32_t yq = (acc >> 8) - 8, row = yq >> 4, f = (yq & 15) << 4, x = (x0 >> 4) + i;
            pxadd(x, row, scale565(c, (uint32_t)(256 - f)));
            pxadd(x, row + 1, scale565(c, (uint32_t)f));
            acc += step;
        }
    } else {
        if (y1 < y0) { int32_t t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dx = -dx; }
        dy = y1 - y0;
        if (dy < 16) { pxadd(x0 >> 4, y0 >> 4, c); return; }
        step = (dx << 8) / dy;
        n = (y1 >> 4) - (y0 >> 4);
        acc = (x0 << 8) + ((((y0 >> 4) << 4) + 8 - y0) * step);
        step <<= 4;
        for (i = 0; i <= n; i++) {
            int32_t xq = (acc >> 8) - 8, col = xq >> 4, f = (xq & 15) << 4, y = (y0 >> 4) + i;
            if (y >= ry0 && y < ry0 + rh) {
                pxadd(col, y, scale565(c, (uint32_t)(256 - f)));
                pxadd(col + 1, y, scale565(c, (uint32_t)f));
            }
            acc += step;
        }
    }
}
static void glass_face(int f, uint16_t edge)    /* a facet at full resolution: texture across it, see-through, rim-lit */
{
    int a = mf[f][0], b = mf[f][1], c = mf[f][2];
    int32_t x0 = psx[a], y0 = psy[a], x1 = psx[b], y1 = psy[b], x2 = psx[c], y2 = psy[c];
    int32_t area, minx, maxx, miny, maxy, px_, py_, t0 = vtex[a], t1 = vtex[b], t2 = vtex[c], lt = f_light[f], bev, alpha;
    area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (area == 0) return;
    if (area < 0) { int32_t t; t = x1; x1 = x2; x2 = t; t = y1; y1 = y2; y2 = t; t = t1; t1 = t2; t2 = t; area = -area; }
    miny = y0 < y1 ? y0 : y1; if (y2 < miny) miny = y2;
    maxy = y0 > y1 ? y0 : y1; if (y2 > maxy) maxy = y2;
    miny >>= 4; maxy = (maxy >> 4) + 1;
    if (maxy < ry0 || miny >= ry0 + rh) return;
    if (miny < ry0) miny = ry0;
    if (maxy > ry0 + rh - 1) maxy = ry0 + rh - 1;
    minx = x0 < x1 ? x0 : x1; if (x2 < minx) minx = x2;
    maxx = x0 > x1 ? x0 : x1; if (x2 > maxx) maxx = x2;
    minx = clampi(minx >> 4, 0, 239); maxx = clampi((maxx >> 4) + 1, 0, 239);
    area >>= 4;
    if (area < 1) area = 1;
    bev = area / 7;
    alpha = clampi(120 + f_rim[f] * 2 / 5 + (m_syn >> 9), 90, 236);
    for (py_ = miny; py_ <= maxy; py_++) {
        int32_t cyq = py_ * 16 + 8;
        uint16_t *row = rb + (py_ - ry0) * 240;
        for (px_ = minx; px_ <= maxx; px_++) {
            int32_t cxq = px_ * 16 + 8;
            int32_t w0 = ((x2 - x1) * (cyq - y1) - (y2 - y1) * (cxq - x1)) >> 4;
            int32_t w1 = ((x0 - x2) * (cyq - y2) - (y0 - y2) * (cxq - x2)) >> 4;
            int32_t w2 = ((x1 - x0) * (cyq - y0) - (y1 - y0) * (cxq - x0)) >> 4, t, l, mn;
            uint16_t col;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            t = (w0 * (t0 - t2) + w1 * (t1 - t2)) / area + t2;
            mn = w0 < w1 ? w0 : w1; if (w2 < mn) mn = w2;
            l = lt + (mn < bev ? 34 : 0);
            col = scale565(kt_plut[(t >> 2) & 63], (uint32_t)clampi(l, 0, 300));
            row[px_] = mix565(row[px_], col, (uint32_t)alpha);
            if (mn < bev) row[px_] = add565(row[px_], scale565(edge, (uint32_t)(40 + (bev - mn) * 80 / (bev + 1))));
        }
    }
}
static void halo(int32_t rad, const int16_t *w, uint16_t c, int32_t gain, uint32_t ph)   /* the waveform, wrapped round */
{
    int i;
    int32_t px0 = 0, py0 = 0;
    for (i = 0; i <= 96; i++) {
        uint32_t a = (uint32_t)i * 44739243u + ph;
        int32_t win = kt_sine((uint32_t)i * 22369621u), s = (w[(i * 4 / 3) & 127] * win) >> 15;
        int32_t r = (rad << 4) + ((s * gain) >> 15);
        int32_t x = (CX << 4) + ((r * kt_sine(a)) >> 15), y = (CY << 4) + ((r * 15 / 16 * kt_sine(a + 0x40000000u)) >> 15);
        if (i) aline(px0, py0, x, y, c);
        px0 = x; py0 = y;
    }
}
static void lissajous(uint16_t c, int32_t size)   /* the stereo image, as a knot of light inside the glass */
{
    uint32_t sc = ao_sc - 260u;
    int i;
    int32_t px0 = 0, py0 = 0;
    for (i = 0; i < 128; i++) {
        int32_t L = kt_scl[(sc + (uint32_t)i * 2u) & 511u], R = kt_scr[(sc + (uint32_t)i * 2u) & 511u];
        int32_t x = (CX << 4) + (((L - R) * size) >> 12), y = (CY << 4) - (((L + R) * size) >> 13);
        if (i) aline(px0, py0, x, y, c);
        px0 = x; py0 = y;
    }
}
/* our creatures: little glowing jellies with soft eyes; the bell beats with its grains, the tentacles stream with SPACE */
static void jelly(int32_t sx, int32_t sy, int k, uint16_t col, uint32_t dim, int heartbell)
{
    int32_t a = ao_amp[k], pulse = chat[k], s = 7 + (a >> 12), bw = s * (256 + pulse / 3) >> 8, bh = s * (256 - pulse / 4) >> 8, t, j;
    int32_t tl = 2 + eff(P_SPACE) / 40;
    uint16_t c = scale565(col, dim);
    if (sy + bh + 8 * tl + 4 < ry0 || sy - bh - 4 >= ry0 + rh) return;
    for (t = 0; t < 5; t++) {                   /* tentacles */
        int32_t x0 = (sx + (t - 2) * bw / 3) << 4, y0 = (sy + 1) << 4;
        for (j = 1; j <= 8; j++) {
            int32_t x1 = ((sx + (t - 2) * bw / 3) << 4) + ((kt_sine(body_ph * 3u + (uint32_t)j * 0x16000000u + (uint32_t)(t * 5 + k) * 0x23000000u) * j * (4 + pulse / 40)) >> 15);
            int32_t y1 = (sy + 1 + j * tl) << 4;
            aline(x0, y0, x1, y1, scale565(c, 170u - (uint32_t)j * 18u));
            x0 = x1; y0 = y1;
        }
    }
    if (heartbell) {
        heart(sx, sy - bh / 2, bh + 3, c, 110u);
        heart(sx, sy - bh / 2, bh, add565(c, scale565(c, 80)), 210u);
    } else {
        int32_t dy;
        for (dy = -bh; dy <= 1; dy++) {          /* the bell: brighter toward its crown, a rim of light */
            int32_t w = bw * (int32_t)kt_isqrt((uint32_t)(bh * bh - (dy > 0 ? 0 : dy * dy)) << 8) / ((bh << 4) + 1), x;
            uint32_t al = (uint32_t)(90 + (-dy) * 110 / (bh + 1));
            for (x = -w; x <= w; x++) pxmix(sx + x, sy + dy, x == -w || x == w ? add565(c, c) : c, x == -w || x == w ? 230u : al);
        }
        for (dy = -bw; dy <= bw; dy++) pxadd(sx + dy, sy + 1, scale565(c, 180));
    }
    fill_ell(sx, sy - bh / 2, 1 + pulse / 90, 1 + pulse / 90, add565(c, RGB565(120, 120, 120)), 200u);   /* its light */
    if (dim > 160u) {                           /* soft eyes, now and then a blink */
        int32_t ey = sy - bh / 2 - 1, ex = bw / 3 + 1;
        if (((now_ms + (uint32_t)k * 977u) % 4200u) < 130u) { px(sx - ex, ey, RGB565(20, 10, 30)); px(sx - ex + 1, ey, RGB565(20, 10, 30)); px(sx + ex, ey, RGB565(20, 10, 30)); px(sx + ex - 1, ey, RGB565(20, 10, 30)); }
        else {
            fill_ell(sx - ex, ey, 1, 1, RGB565(20, 10, 40), 256); fill_ell(sx + ex, ey, 1, 1, RGB565(20, 10, 40), 256);
            px(sx - ex, ey - 1, RGB565(255, 255, 255)); px(sx + ex, ey - 1, RGB565(255, 255, 255));
        }
    }
}
static void seed_draw(int k, int behind)
{
    const kt_planet_t *P = &KT_PLANETS[cur_planet];
    int32_t sx, sy, fr, a = ao_amp[k];
    uint8_t cc[3];
    uint16_t col;
    if (a < 300) return;
    seed_xy(k, &sx, &sy, &fr);
    if (behind == fr) return;
    {
        uint32_t hh = (uint32_t)sm[k].deg * 256u / KT_SCALES[P->scale].len;
        if (hh < 128u) lerp3(P->gl0, P->gl1, hh * 2u, cc); else lerp3(P->gl1, P->gl2, (hh - 128u) * 2u, cc);
    }
    col = RGB565(cc[0], cc[1], cc[2]);
    if (P->sides == SEED_SAUCER) { saucer(sx, sy, k, col); return; }
    if (P->sides == SEED_NUMBER) {
        char b[4];
        int n = sm[k].key >= 0 && sm[k].key < 27 ? sm[k].key + 1 : sm[k].deg + 1;
        itoa2(b, n);
        bevel(sx - 10, sy - 9, 20, 18, scale565(col, 150));
        text(sx - tw(&FONT_S, b) / 2, sy - FONT_S.h / 2, &FONT_S, b, RGB565(255, 255, 255), 256);
        return;
    }
    jelly(sx, sy, k, col, behind ? 130u : 220u + (uint32_t)(a >> 10), P->sides == SEED_HEART);
}

#include "fm1_detail_dots.h"

KT_API void kt_render(uint16_t *buf, int y0, int h, int swap)
{
    const kt_planet_t *P = &KT_PLANETS[cur_planet];
    int32_t x, y, k;
    uint32_t warpdim = 256, po = pal_off;
    int fl = field_floor(), dither = P->field == FIELD_DITHER;
    static const uint8_t BAY[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    rb = buf; ry0 = y0; rh = h;
    if (warp == 1 || warp == 3) warpdim = 90u + (uint32_t)ao_level * 166u / 32767u;
    else if (warp == 2) warpdim = 90u;
    /* the field and its dye, smoothly up from 60 x 60; below the horizon (ROADS) it becomes a floor you fly over */
    for (y = y0; y < y0 + h; y++) {
        uint16_t *row = buf + (y - y0) * 240;
        int32_t j = y >> 2, fy = y & 3, j1 = j < FH - 1 ? j + 1 : j;
        for (x = 0; x < 240; x++) {
            int32_t i = x >> 2, fx = x & 3, i1 = i < FW - 1 ? i + 1 : i;
            int32_t a = fld[j * FW + i], b = fld[j * FW + i1], c2 = fld[j1 * FW + i], d = fld[j1 * FW + i1];
            int32_t v = ((a * (4 - fx) + b * fx) * (4 - fy) + (c2 * (4 - fx) + d * fx) * fy) >> 4;
            int32_t da = dye[j * FW + i], db = dye[j * FW + i1], dc = dye[j1 * FW + i], dd = dye[j1 * FW + i1];
            int32_t dv = ((da * (4 - fx) + db * fx) * (4 - fy) + (dc * (4 - fx) + dd * fx) * fy) >> 4;
            uint16_t c = kt_pal[(uint32_t)(v + (int32_t)po) & 255u];
            if (dv > 6) c = add565(c, kt_glut[(uint32_t)dyh[j * FW + i] * 32u + (uint32_t)(dv >> 3)]);
            if (warpdim < 256u) c = scale565(c, warpdim);
            if (dither) {                       /* NUMERIA: a 256-colour card, ordered dither */
                uint32_t th = BAY[y & 3][x & 3], r_ = (c >> 11) + (th >> 2), g_ = ((c >> 5) & 63u) + (th >> 1), b_ = (c & 31u) + (th >> 2);
                r_ = (r_ > 31u ? 31u : r_) & 0x1Cu; g_ = (g_ > 63u ? 63u : g_) & 0x38u; b_ = (b_ > 31u ? 31u : b_) & 0x18u;
                c = (uint16_t)((r_ << 11) | (g_ << 5) | b_);
            }
            row[x] = c;
        }
        if (fl && (y >= HZ || (S.lens == 3 && y < 240 - HZ - 40))) {   /* a floor you fly over (and in ROADS a ceiling), fading into the field */
            int32_t dyh_ = y >= HZ ? y - HZ + 1 : (240 - HZ - 40) - y, z = 9000 / dyh_, zs = (int32_t)(floor_scroll >> 4);
            uint32_t fog_ = (uint32_t)clampi(256 - z / 3, 0, 230) * warpdim >> 8;
            for (x = 0; x < 240; x++) {
                int32_t u = ((x - 120) * z) >> 3, v = z * 8 + (y >= HZ ? zs : -zs), val = nsamp((uint32_t)u + 8192u, (uint32_t)v);
                uint16_t c = kt_pal[(uint32_t)(val + (int32_t)po + 64) & 255u];
                if (((u >> 7) & 31) == 0 || ((v >> 7) & 31) == 0) c = add565(c, kt_glut[(uint32_t)((v >> 12) & 15) * 32u + 22u]);
                row[x] = mix565(row[x], c, fog_);
            }
        }
    }
    if (S.lens != 1) {
        uint16_t acc = RGB565(P->gl1[0], P->gl1[1], P->gl1[2]), hi = RGB565(P->gl2[0], P->gl2[1], P->gl2[2]);
        uint32_t pk = (uint32_t)(m_env >> 8), sy_ = (uint32_t)(m_syn >> 8);
        uint8_t ec[3];
        uint16_t edge;
        lerp3(P->gl0, P->gl2, (uint32_t)eff(P_TONE) * 2u, ec);
        edge = RGB565(ec[0], ec[1], ec[2]);
        if (S.pal == 4) edge = RGB565(80, 255, 90);
        for (k = 0; k < NSTAR; k++) {           /* we are travelling: stars stream past */
            int32_t z = st_z[k], z2 = z + st_v, X0, Y0, X1, Y1;
            uint32_t b;
            if (z < 300) continue;
            X0 = 120 + st_x[k] * 96 / z; Y0 = 120 + st_y[k] * 96 / z;
            X1 = 120 + st_x[k] * 96 / z2; Y1 = 120 + st_y[k] * 96 / z2;
            b = (uint32_t)clampi(320 - z / 14, 20, 256);
            aline(X1 << 4, Y1 << 4, X0 << 4, Y0 << 4, scale565(RGB565(200, 215, 255), b));
        }
        if (!warp) {
            if (P->kind == KIND_XENO && S.lens != 2) {
                uint32_t a = 150u + (uint32_t)(kt_sine(body_ph >> 4) >> 9);
                envoy(a > 256u ? 256u : a);
            }
            for (k = 0; k < NSEED; k++) seed_draw(k, 1);
            if (P->kind == KIND_SCONE) plush_ring(1);
            if (evo_lvl >= 2 || eff(P_DENS) > 100) {
                int nr = 1 + (evo_lvl >= 2) + (eff(P_DENS) > 90) + (evo_lvl >= 6);
                for (k = 0; k < nr; k++)
                    ellipse_ring(CX, CY, body_rad + 30 + k * 14, (body_rad + 30 + k * 14) * 30 / 100, (uint32_t)k * 0x16000000u - 0x0A000000u, rot_y * (uint32_t)(k + 1), scale565(acc, 120u + pk / 2u));
            }
            if (evo_lvl >= 3) tesseract(scale565(hi, 60u + pk));
            /* the oscillation, wrapped round the body: left channel inside, right outside */
            halo(body_rad + 12, wave, scale565(hi, 120u + pk), (12 + eff(P_SIZE) / 5) * 16, rot_y >> 1);
            halo(body_rad + 20, wave_r, scale565(acc, 70u + pk / 2u), (8 + eff(P_SIZE) / 6) * 16, ~rot_y >> 1);
            if (evo_lvl >= 5 && eff(P_SPACE) > 30) halo(body_rad + 34, wave, scale565(edge, 30u + (uint32_t)(m_rev >> 9)), 160, rot_y);
            /* the body: glass facets, then neon edges */
            for (k = 0; k < f_nvis; k++) glass_face(f_order[k], edge);
            if (evo_lvl >= 7 || S.lens == 2) {
                lissajous(scale565(hi, 90u + pk), body_rad * 3);
                for (k = 0; k < NE; k++) aline(cpx[me[k][0]], cpy[me[k][0]], cpx[me[k][1]], cpy[me[k][1]], scale565(hi, 40u + pk / 3u));
            }
            for (k = 0; k < NE; k++) {
                int a = me[k][0], b = me[k][1], fa = mef[k][0], fb = mef[k][1], sil;
                if (!f_front[fa] && (fb == 255 || !f_front[fb])) continue;
                sil = fb == 255 || f_front[fa] != f_front[fb];
                aline(psx[a], psy[a], psx[b], psy[b], scale565(edge, (sil ? 200u : 80u) + pk / 2u + sy_ / 2u + (S.lens == 2 ? 80u : 0u)));
            }
            for (k = 0; k < 12; k++) if (bz[k] > 0 && vbump[k] > 200) {
                int32_t vx = psx[k] >> 4, vy = psy[k] >> 4, s = 1 + (vbump[k] >> 7);
                uint16_t c = scale565(RGB565(255, 255, 255), (uint32_t)clampi(vbump[k] >> 2, 0, 256));
                aline((vx - s) << 4, vy << 4, (vx + s) << 4, vy << 4, c); aline(vx << 4, (vy - s) << 4, vx << 4, (vy + s) << 4, c);
            }
            if (P->ring) for (k = 0; k < 96; k++) {
                int32_t c = kt_sine((uint32_t)k * 0x2AAAAAAu), s = kt_sine((uint32_t)k * 0x2AAAAAAu + 0x40000000u), rx = body_rad + 26;
                if (s < 0 && (c * c >> 15) < 20000) continue;
                pxadd(CX + ((rx * c) >> 15), CY + ((rx * 28 / 100 * s) >> 15), scale565(acc, 120));
            }
            if (evo_lvl >= 1) {                 /* constellations */
                int32_t lx = -1, ly = 0, fx = -1, fy = 0, n = 0;
                for (k = 0; k < NSEED; k++) {
                    int32_t sx, sy, fr;
                    if (ao_amp[k] < 300) continue;
                    seed_xy(k, &sx, &sy, &fr);
                    if (lx >= 0) aline(lx << 4, ly << 4, sx << 4, sy << 4, scale565(acc, 50));
                    else { fx = sx; fy = sy; }
                    lx = sx; ly = sy; n++;
                }
                if (n > 2) aline(lx << 4, ly << 4, fx << 4, fy << 4, scale565(acc, 35));
            }
            for (k = 0; k < NSEED; k++) seed_draw(k, 0);
            if (P->kind == KIND_SCONE) plush_ring(0);
        }
        for (k = 0; k < NSW; k++) {             /* the swarm: streaks along their own motion */
            sw_t *p = &swm[k];
            uint32_t b;
            if (!p->on) continue;
            b = (uint32_t)(p->life - p->age) * 256u / p->life;
            aline(p->x >> 4, p->y >> 4, (p->x - p->vx * 6) >> 4, (p->y - p->vy * 6) >> 4, kt_glut[(uint32_t)p->hue * 32u + 8u + (b * 23u >> 8)]);
            if (P->kind == KIND_NUMERIA && (k & 7) == 0 && p->age < 1200u) {
                static const char G[] = "0123456789+-x=";
                char gb[2];
                gb[0] = G[(k + p->hue) % 14]; gb[1] = 0;
                text(p->x >> 8, p->y >> 8, &FONT_S, gb, kt_glut[(uint32_t)p->hue * 32u + 31u], b);
            }
        }
    }

    /* words */
    if (now_ms < splash_until) {
        uint32_t a = splash_until - now_ms > 1500u ? 256u : (splash_until - now_ms) * 256u / 1500u, ph = now_ms % 1000u;
        int32_t s = 11 + (ph < 110u ? 3 : (ph > 220u && ph < 320u) ? 2 : 0), nw = tw(&FONT_L, "Katie"), glow = clampi(ao_kv_env >> 7, 0, 60);
        floaty_hearts(a, 12, now_ms);
        text_c(6, &FONT_S, "K-TEA", RGB565(255, 220, 200), a * 3u / 4u);
        if (kv_far >= 1) {                       /* her name, as it is sung */
            uint32_t na = kv_far >= 5 ? a : a * 2u / 3u;
            heart(120, 46, 24 + glow / 8, RGB565(255, 60, 110), na * (40u + (uint32_t)glow) >> 8);
            text_c(30, &FONT_L, "Katie", RGB565(255, 235, 240), na);
            heart((240 - nw) / 2 - 14, 46, s, RGB565(255, 80, 120), na);
            heart((240 + nw) / 2 + 14, 46, s, RGB565(255, 80, 120), na);
        }
        if (kv_far >= 7) {                       /* ... for my love */
            static const char *const W3[3] = {"for", "for my", "for my love"};
            int wi = kv_far >= 13 ? 2 : kv_far >= 10 ? 1 : 0;
            text_c(200, &FONT_S, W3[wi], RGB565(255, 170, 195), a);
        }
    } else if (now_ms < title_until) {
        const kt_planet_t *T = &KT_PLANETS[warp ? next_planet : cur_planet];
        uint32_t a = title_until - now_ms > 1200u ? 256u : (title_until - now_ms) * 256u / 1200u;
        int32_t my = 42;
        if (T->kind == KIND_KTEA && !warp) floaty_hearts(a * 3u / 4u, 12, now_ms);
        if (tw(&FONT_L, T->name) > 232) {        /* a long name: two lines */
            char b1[24];
            int n = 0, sp = 0;
            while (T->name[n] && n < 23) { b1[n] = T->name[n]; if (T->name[n] == ' ') sp = n; n++; }
            b1[sp] = 0;
            text_c(4, &FONT_L, b1, RGB565(T->gl2[0], T->gl2[1], T->gl2[2]), a);
            text_c(32, &FONT_L, T->name + sp + 1, RGB565(T->gl2[0], T->gl2[1], T->gl2[2]), a);
            my = 66;
        } else
        text_c(8, &FONT_L, T->name, RGB565(T->gl2[0], T->gl2[1], T->gl2[2]), a);
        if (T->kind == KIND_KTEA) {
            uint32_t ph = now_ms % 1000u;
            heart((240 + tw(&FONT_L, T->name)) / 2 + 14, 22, 9 + (ph < 110u ? 2 : 0), RGB565(255, 80, 120), a);
        }
        text_c(my, &FONT_S, T->mood, RGB565(T->pl2[0], T->pl2[1], T->pl2[2]), a * 3u / 4u);
    } else if (numeria() && !help_on) {         /* the sum, on a 90s panel */
        char b[24], *q = b;
        static const char OPS[3] = {'+', '-', 'x'};
        q = itoa2(q, q_a); *q++ = ' '; *q++ = OPS[q_op]; *q++ = ' '; q = itoa2(q, q_b); *q++ = ' '; *q++ = '='; *q++ = ' ';
        if (q_state == 1) q = itoa2(q, q_ans); else *q++ = '?';
        *q = 0;
        bevel(30, 4, 180, 38, RGB565(0, 0, 150));
        text_shadow((240 - tw(&FONT_L, b)) / 2, 8, &FONT_L, b, q_state == 1 ? RGB565(85, 255, 85) : q_state == 2 ? RGB565(255, 85, 85) : RGB565(255, 255, 85));
        if (q_state == 1) text_c(46, &FONT_S, "CORRECT!", RGB565(85, 255, 85), ((now_ms >> 7) & 1u) ? 256u : 160u);
        else if (q_state == 2) text_c(46, &FONT_S, "TRY AGAIN", RGB565(255, 170, 85), 256);
        else if (q_score < 2) text_c(46, &FONT_S, "KEY 1 IS FAR LEFT", RGB565(170, 255, 255), 200);
        {
            char sb[12] = "SCORE ";
            itoa2(sb + 6, q_score > 99 ? 99 : q_score);
            text(232 - tw(&FONT_S, sb), 218, &FONT_S, sb, RGB565(255, 255, 85), 256);
        }
    }
    if (now_ms >= splash_until && now_ms < kv_words_until && kv_far >= 1 && !help_on && !(popup_p >= 0 && now_ms < popup_until)) {
        uint32_t a = kv_words_until - now_ms > 800u ? 256u : (kv_words_until - now_ms) * 256u / 800u;
        text_c(216, &FONT_S, kv_far >= 13 ? "Katie, for my love" : kv_far >= 7 ? "Katie, for ..." : "Katie", RGB565(255, 170, 195), a);
    } else if (scone() && pl_label >= 0 && now_ms < pl_label_until && !help_on && !(popup_p >= 0 && now_ms < popup_until)) {
        uint32_t a = pl_label_until - now_ms > 500u ? 256u : (pl_label_until - now_ms) * 256u / 500u;
        text_c(220, &FONT_S, PL_NAME[pl_label], RGB565(255, 245, 225), a);
    }
    if (popup_p >= 0 && now_ms < popup_until && !help_on) {
        char b[28];
        const char *nm = "";
        int v = -1, n;
        uint16_t col = RGB565(P->gl2[0], P->gl2[1], P->gl2[2]);
        shade_rect(0, 212, 240, 28, 90);
        switch (popup_p) {
        case 10: nm = S.octave < 0 ? (S.octave == -2 ? "OCTAVE -2" : "OCTAVE -1") : S.octave ? (S.octave == 2 ? "OCTAVE +2" : "OCTAVE +1") : "OCTAVE 0"; break;
        case 11: nm = S.shimmer ? "SHIMMER ON" : "SHIMMER OFF"; break;
        case 12: nm = SH_NAME[P->shapes[(morph_i + 1) & 3]]; break;
        case 13: nm = S.swell ? "SLOW SWELL" : "QUICK TOUCH"; break;
        case 14: { static const char *const PN[5] = {"COLOURS: TRUE", "COLOURS: TURNED", "COLOURS: STRANGE", "COLOURS: MOON", "COLOURS: ALIEN"}; nm = PN[S.pal % 5u]; break; }
        case 15: { static const char *const LN_[4] = {"LENS: ORRERY", "LENS: TEXTURE", "LENS: GEOMETRY", "LENS: ROADS"}; nm = LN_[S.lens & 3u]; break; }
        case 16: nm = "SAVED"; break;
        case 17: nm = S.pulse ? "PULSE ON" : "PULSE OFF"; break;
        case 18: nm = S.autoplay ? "PLANET PLAYS" : "YOU PLAY"; break;
        case 19: nm = S.hold ? "IMPRINT: PLAY INTO IT" : "IMPRINT OFF"; break;
        case 20: nm = S.synth ? "SYNTH ON" : "SYNTH OFF"; break;
        default:
            if (popup_p > 30) { nm = EVO_NAME[popup_p - 30]; col = RGB565(255, 255, 255); }
            else { nm = P_NAME[popup_p]; v = S.p[popup_p]; }
            break;
        }
        if (popup_p == 12) { b[0] = 'M'; b[1] = 'O'; b[2] = 'R'; b[3] = 'P'; b[4] = 'H'; b[5] = ' '; for (n = 0; nm[n] && n < 20; n++) b[6 + n] = nm[n]; b[6 + n] = 0; }
        else if (popup_p > 30) { const char *e = "EVOLVED: "; for (n = 0; e[n]; n++) b[n] = e[n]; { int m; for (m = 0; nm[m] && n < 26; m++) b[n++] = nm[m]; } b[n] = 0; }
        else { for (n = 0; nm[n] && n < 26; n++) b[n] = nm[n]; b[n] = 0; }
        text(8, 218, &FONT_S, b, col, 256);
        if (v >= 0) {
            int32_t bx = 110, bw = 120 * v / 127, yy;
            for (yy = 222; yy < 230; yy++) for (x = 0; x < 120; x++) px(bx + x, yy, x < bw ? col : RGB565(30, 30, 40));
        }
    }
    if (help_on) {
        static const char *const H[] = {"K1 SIZE    K2 DENSITY", "K3 SCATTER K4 DRIFT", "SELECT SPACE  ALG TONE", "PRESETS: TRAVEL",
                                        "PLAY auto  REC imprint", "GLO bloom  FX shimmer", "ARP pulse  ENV swell", "EDIT lens  LFO colour",
                                        "SCL morph  SEQ synth", "SAVE keeps evolution"};
        char lv[20] = "EVOLVED ";
        shade_rect(0, 0, 240, 240, 60);
        for (k = 0; k < 10; k++) text(10, 6 + k * 21, &FONT_S, H[k], RGB565(P->gl2[0], P->gl2[1], P->gl2[2]), 256);
        itoa2(lv + 8, evo_lvl);
        text(10, 218, &FONT_S, lv, RGB565(255, 255, 255), 256);
        if (P->kind == KIND_KTEA) heart(200, 224, 7, RGB565(255, 80, 120), 256);
    }
    if (!warp && !help_on && now_ms>=splash_until) detail_dots(buf,y0,h,cur_planet);
    if (swap) {
        uint32_t n = (uint32_t)h * 240u, i;
        for (i = 0; i < n; i++) buf[i] = (uint16_t)((buf[i] >> 8) | (buf[i] << 8));
    }
}
