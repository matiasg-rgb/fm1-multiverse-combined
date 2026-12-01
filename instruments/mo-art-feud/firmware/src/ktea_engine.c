/* SPDX-License-Identifier: GPL-3.0-only */
/* Maradonna: a pigeon morphing instrument for the M-VAVE FM-1.
 *
 * One engine for the FM-1 (built on Dinghy) and for the browser (WebAssembly): integers only, no float,
 * no 64-bit division, no heap. Two owners:
 *   - the AUDIO side: kt_audio() (the FM-1's audio interrupt). It owns the grains, the filter, the reverb.
 *   - the MAIN side: everything else (keys, knobs, evolution, autoplay, the planet generator, the picture).
 * They share only volatile words with one writer each (ap_* main -> audio, ao_* and the event ring audio -> main).
 *
 * Memory: the grain source 128 KB, the reverb 23 KB, the picture layers ~100 KB: all in KT_POOL. */
#include <stdint.h>
#include "ktea_tables.h"
#include "ktea_planets.h"
#define KT_PROFILE 5
#include "dog_sprites.h"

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

typedef struct { uint8_t ver, planet, p[6]; int8_t octave; uint8_t autoplay, shimmer, lens, pal, pulse, swell, hold, perc; } kt_settings_t;
enum { P_SIZE, P_DENS, P_SCAT, P_DRIFT, P_SPACE, P_TONE };
static const char *const P_NAME[6] = {"HOWL", "DUET", "GRAINS", "MOTION", "SPACE", "WARMTH"};

/* ------------------------------------------------------------------ shared memory */
static int16_t kt_src[SRC_LEN + 1] KT_POOL;
#define RVL0 2203
#define RVL1 2687
#define RVL2 3163
#define RVL3 3593
static int16_t kt_rv[RVL0 + RVL1 + RVL2 + RVL3] KT_POOL;
static uint16_t kt_sky[LN] KT_POOL;      /* sky, stars, nebula: per planet */
static uint16_t kt_frame[LN] KT_POOL;    /* sky + the turning planet: per frame */
static uint8_t kt_glow[LN] KT_POOL;      /* glow intensity: trails */
static uint8_t kt_hue[LN] KT_POOL;       /* glow colour index 0..15 */
static uint16_t kt_disc_i[2400] KT_POOL; /* the planet disc: pixel index, texture coords, shade */
static uint8_t kt_disc_u[2400] KT_POOL, kt_disc_v[2400] KT_POOL, kt_disc_s[2400] KT_POOL;
static uint8_t kt_tex[64 * 32] KT_POOL;
static uint16_t kt_glut[16 * 32];         /* glow colour x intensity */
static uint16_t kt_plut[64];              /* planet ramp */

/* main -> audio */
static volatile uint32_t ap_len = 8820, ap_spawn, ap_center, ap_pulse;
static volatile int32_t ap_scatter, ap_tone = 20000, ap_fb = 26000, ap_wet = 8000, ap_damp = 18000;
static volatile int32_t ap_ggain = 20000, ap_level = 0, ap_shimmer = 0;
static volatile uint32_t ap_kill, ap_bloom, ap_perc, ap_drum_period = 5512;
typedef struct {
    volatile uint32_t rate;               /* playback rate Q16 */
    volatile int32_t gate;                /* target level Q15, 0 = release */
    volatile int32_t att, rel;            /* level step per SUB frames */
} seedshare_t;
static seedshare_t sd[NSEED];
/* audio -> main */
static volatile int32_t ao_amp[NSEED], ao_level, ao_peak;
/* Real-time visual telemetry. Read-only to both the FM-1 UI and the browser.
 * These quantities come from the synthesis graph, not a fabricated animation clock. */
static volatile uint32_t ao_grain_events, ao_grain_count, ao_voice_count;
/* Three post-FX spectral bands, computed by audio owner. */
static volatile uint32_t ao_band_low, ao_band_mid, ao_band_high;
/* Native patch matrix interfaces; implementations follow visual envelope header. */
static int32_t av_dest_mod(int dst);
static void av_patch_scene(int scene);
static void av_matrix_step(uint32_t dt);
static void av_patch_edit_encoder(int e,int steps);
static uint8_t av_edit, av_focus;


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
static uint32_t a_drum_clock, a_kick_phase, a_hat_noise = 0x9f37a611u;

/* Integer-only live FX: per-project low-cost algorithms in the audio interrupt. */
/* ---- Cycle 5 signature stage + output leveller: audio side only */
#define C5_SVF(lo, bp, in, f, q) do { (lo) += ((f) * (bp)) >> 15; { int32_t hp_ = (in) - (lo) - (((q) * (bp)) >> 15); (bp) += ((f) * hp_) >> 15; } (lo) = clampi((lo), -60000, 60000); (bp) = clampi((bp), -60000, 60000); } while (0)
static int32_t c5_env, c5_lo[2], c5_bp[2], c5_s1, c5_s2, c5_pump = 32767, c5_lev = 4096, c5_rms = 3300;
static uint32_t c5_ph, c5_ph2, c5_w, c5_beat, c5_tick;
static int16_t c5_dl[2][1024] KT_POOL;
static volatile uint32_t ap_c5_period = 337u << 8;           /* P6: the comb's period in samples, Q8 (main -> audio) */
static volatile int32_t ap_c5_mod;                          /* the patch matrix's TONE destination (-84..84) steering the signature */
static int32_t a_fx_holdL,a_fx_holdR;
static int32_t a_band_slow,a_band_fast;
static uint32_t a_fx_counter,a_fx_phase,a_fx_write;
static int16_t a_fx_delayL[256] KT_POOL,a_fx_delayR[256] KT_POOL;

static int32_t a_kick_env, a_hat_env, a_snare_env;
static uint8_t a_drum_step;
static int32_t a_bloom, a_level, a_lpL, a_lpR, rv_z[4];
static uint32_t rv_pos[4];
static int16_t *const rv_line[4] = {kt_rv, kt_rv + RVL0, kt_rv + RVL0 + RVL1, kt_rv + RVL0 + RVL1 + RVL2};
static const uint32_t rv_len[4] = {RVL0, RVL1, RVL2, RVL3};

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
    for (i = 0, k = 0, best = 0; i < MAXG; i++) {   /* safety: all grain slots busy and equal phase -> valid slot zero */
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
        ao_grain_events++;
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

/* MV-CORE-6: the shared base and this instrument's own world (audio side) */
#define MV_PART 1
#include "mv_core6.h"
#include "world.h"
#undef MV_PART

KT_API void kt_audio(int32_t *out, uint32_t n)
{
    int32_t L[SUB], R[SUB];
    uint32_t base, i, j;
    uint32_t av_sum_low=0,av_sum_mid=0,av_sum_high=0;
    if (ap_kill != a_kill_seen) { a_kill_seen = ap_kill; for (i = 0; i < MAXG; i++) gr_on[i] = 0; }
    if (ap_bloom != a_bloom_seen) { a_bloom_seen = ap_bloom; a_bloom = 14; }
    for (base = 0; base < n; base += SUB) {
        uint32_t m = n - base < SUB ? n - base : SUB;
        int32_t lvl_t = ap_level, peak = 0;
        mv_block(m);
        for (i = 0; i < m; i++) L[i] = R[i] = 0;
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
        {   /* level (planet travel), tone, reverb */
            int32_t lv = a_level, step = (lvl_t > lv ? 48 : 64) * (int32_t)m / SUB;
            int32_t tone = ap_tone, fb = ap_fb, wet = ap_wet, dry = 32767 - (ap_wet >> 1), damp = ap_damp;
            if (lv < lvl_t) { lv += step; if (lv > lvl_t) lv = lvl_t; }
            else if (lv > lvl_t) { lv -= step; if (lv < lvl_t) lv = lvl_t; }
            a_level = lv;
            ao_level = lv;
            for (i = 0; i < m; i++) {
                int32_t x = (L[i] * lv) >> 15, y = (R[i] * lv) >> 15, d[4], a, b, c, e, k;
                /* Optional gentle 8-step pigeon-foot rhythm: kick, snap and feather hats.
                 * Pure integers / no dynamic allocation: also safe in the FM-1 audio ISR. */
                if (ap_perc) {
                    if (++a_drum_clock >= ap_drum_period) {
                        a_drum_clock = 0;
                        a_drum_step = (uint8_t)((a_drum_step + 1u) & 7u);
                        if (!(a_drum_step & 3u)) a_kick_env = 10500;
                        if (a_drum_step == 2u || a_drum_step == 6u) a_snare_env = 5700;
                        a_hat_env = (a_drum_step & 1u) ? 2200 : 1500;
                    }
                    a_hat_noise ^= a_hat_noise << 13;
                    a_hat_noise ^= a_hat_noise >> 17;
                    a_hat_noise ^= a_hat_noise << 5;
                    {
                        int32_t dkick = (kt_sine(a_kick_phase) * a_kick_env) >> 15;
                        int32_t dn = (int32_t)(a_hat_noise >> 17) - 16384;
                        int32_t dperc = dkick + ((dn * (a_hat_env + a_snare_env)) >> 15);
                        x += dperc; y += dperc;
                    }
                    a_kick_phase += (uint32_t)(28000000 + a_kick_env * 1250);
                    a_kick_env -= (a_kick_env >> 9) + 1;
                    a_hat_env -= (a_hat_env >> 6) + 1;
                    a_snare_env -= (a_snare_env >> 8) + 1;
                    if (a_kick_env < 0) a_kick_env = 0;
                    if (a_hat_env < 0) a_hat_env = 0;
                    if (a_snare_env < 0) a_snare_env = 0;
                }
                a_lpL += ((x - a_lpL) * tone) >> 15;
                a_lpR += ((y - a_lpR) * tone) >> 15;
                x = clamp16(a_lpL);
                y = clamp16(a_lpR);

                /* Scene effect slots use audio-generated signals, not fake modulation time. */
#if KT_PROFILE==1
                /* Alias/bit-hold integrated with the grain scattering macro. */
                if(++a_fx_counter >= 2u+(uint32_t)ap_scatter/8000u){
                    a_fx_counter=0;a_fx_holdL=x;a_fx_holdR=y;
                }
                x=(x*3+a_fx_holdL)/4;y=(y*3+a_fx_holdR)/4;
#elif KT_PROFILE==2
                /* Lush variable chorus around a slow architecture phase. */
                {uint32_t r=(a_fx_write+256u-36u-(uint32_t)((kt_sine(a_fx_phase)>>12)+8))&255u;
                    x=clamp16(x+((int32_t)a_fx_delayL[r]*7600>>15));
                    y=clamp16(y+((int32_t)a_fx_delayR[r]*7600>>15));
                    a_fx_delayL[a_fx_write]=(int16_t)x;
                    a_fx_delayR[a_fx_write]=(int16_t)y;
                    a_fx_write=(a_fx_write+1u)&255u;a_fx_phase+=16827u;
                }
#elif KT_PROFILE==3
                /* Twin mirrored wavefolders controlled by scattering and tone. */
                {int32_t drive=17000+(ap_scatter>>1);x=(x*drive)>>14;y=(y*drive)>>14;
                    if(x>25000)x=50000-x;else if(x < -25000)x=-50000-x;
                    if(y>25000)y=50000-y;else if(y < -25000)y=-50000-y;
                    x=clamp16(x);y=clamp16(y);
                }
#elif KT_PROFILE==4
                /* Soft magnetic tape blend / bilateral stereo diffusion. */
                {int32_t a=(x*13+y*3)>>4,b=(y*13+x*3)>>4;
                    x=clamp16(a-(a>>5));y=clamp16(b-(b>>5));
                }
#elif KT_PROFILE==5
                /* Double-voice gentle chorus. Grain LFO widens the dog duet. */
                {uint32_t d=23u+(uint32_t)((kt_sine(a_fx_phase)>>12)+8);
                    uint32_t r=(a_fx_write+256u-d)&255u;
                    int32_t a=(x*12+y*2+((int32_t)a_fx_delayR[r]*2))>>4;
                    int32_t b=(y*12+x*2+((int32_t)a_fx_delayL[r]*2))>>4;
                    a_fx_delayL[a_fx_write]=(int16_t)clamp16(x);
                    a_fx_delayR[a_fx_write]=(int16_t)clamp16(y);
                    a_fx_write=(a_fx_write+1u)&255u;
                    a_fx_phase+=10989u;
                    x=clamp16(a);y=clamp16(b);
                }
#endif
                mv_sample(&x, &y);                  /* MV-CORE-6: voices, black-key hits, the singer, the world FX */
                /* ---- C5-SIGNATURE: each instrument's own timbre, after its scene effect, before the reverb (audio side,
                 * integer, bounded, no allocation). Its strength follows the signal's own envelope, so it is dynamic. */
                {
                    int32_t ax = (x < 0 ? -x : x), ay = (y < 0 ? -y : y);
                    c5_env += (((ax + ay) >> 1) - c5_env) >> 9;
#if KT_PROFILE==1
                    {   /* alien formant swept by the envelope, a ring warble, and grain-triggered glitch chops */
                        uint32_t fc = (uint32_t)clampi(700 + clampi(c5_env, 0, 12000) * 16 / 100 + ap_c5_mod * 14, 300, 3600), ev = ao_grain_events;
                        int32_t f = 2 * kt_sine(fc * 48696u), rm;
                        C5_SVF(c5_lo[0], c5_bp[0], x, f, 5000); C5_SVF(c5_lo[1], c5_bp[1], y, f, 5000);
                        x = clamp16(((x * 17000) >> 15) + ((c5_bp[0] * 15000) >> 14)); y = clamp16(((y * 17000) >> 15) + ((c5_bp[1] * 15000) >> 14));
                        c5_ph += 2900000u + (uint32_t)clampi(c5_env, 0, 10000) * 270u; rm = kt_sine(c5_ph);
                        x += ((((x * rm) >> 15) - x) * 9000) >> 15; y += ((((y * kt_sine(c5_ph + 0x40000000u)) >> 15) - y) * 9000) >> 15;
                        if (ev != c5_beat) { c5_beat = ev; if ((ev & 3u) == 0u) c5_w = 530u; }
                        if (c5_w) { c5_w--; if (c5_w & 64u) { x >>= 2; y >>= 2; } }
                    }
#elif KT_PROFILE==2
                    {   /* darker, a slow cathedral swell (loud passages are held back, quiet ones rise), wider phase */
                        int32_t m, s, a, ap;
                        { int32_t k2 = clampi(5000 + ap_c5_mod * 150, 1200, 20000); c5_lo[0] += ((x - c5_lo[0]) * k2) >> 15; c5_lo[1] += ((y - c5_lo[1]) * k2) >> 15; }
                        { int32_t dk = clampi(24576 - ap_c5_mod * 380, 0, 32767);   /* TONE also opens the veil */
                          x = (c5_lo[0] * dk + x * (32767 - dk)) >> 15; y = (c5_lo[1] * dk + y * (32767 - dk)) >> 15; }
                        if (c5_env > c5_s1) c5_s1 += (c5_env - c5_s1) >> 13; else c5_s1 -= c5_s1 >> 15;
                        if ((c5_w++ & 15u) == 0u) c5_pump = 32767 * 2500 / (2500 + (c5_s1 >> 1));
                        x = (x * c5_pump) >> 15; y = (y * c5_pump) >> 15;
                        c5_ph += 2200u; a = 12000 + (kt_sine(c5_ph) >> 2);
                        m = (x + y) >> 1; s = (x - y) >> 1;
                        ap = ((-a * m) >> 15) + c5_s2 + ((a * c5_bp[0]) >> 15); c5_s2 = m; c5_bp[0] = clampi(ap, -60000, 60000);
                        s += (ap * 11000) >> 15;
                        x = clamp16(m + s); y = clamp16(m - s);
                    }
#elif KT_PROFILE==3
                    {   /* the robots pump on the beat (even with the drums off) and saturate */
                        int32_t g;
                        if (++c5_beat >= ap_drum_period * 4u) { c5_beat = 0; c5_pump = 32767; }
                        c5_pump -= (c5_pump >> 11) + 1; if (c5_pump < 0) c5_pump = 0;
                        g = 32767 - ((c5_pump * 21000) >> 15);
                        g = (g * clampi(64 + ap_c5_mod / 2, 24, 110)) >> 6;
                        x = clampi((x * g) >> 14, -32767, 32767); y = clampi((y * g) >> 14, -32767, 32767);
                        x = x - (((x * x >> 15) * x >> 15) / 3); y = y - (((y * y >> 15) * y >> 15) / 3);
                    }
#elif KT_PROFILE==4
                    {   /* felt piano: attacks lifted, a felt-soft top, tape wow, a narrower image */
                        int32_t d, rd, a, b;
                        c5_s1 += (c5_env - c5_s1) >> 5; c5_s2 += (c5_env - c5_s2) >> 11;
                        if ((c5_w & 15u) == 0u) c5_pump = 32767 + clampi((c5_s1 - c5_s2) * 32767 / (c5_s2 + 400), 0, 40000);
                        x = clampi((x * (c5_pump >> 1)) >> 14, -40000, 40000); y = clampi((y * (c5_pump >> 1)) >> 14, -40000, 40000);
                        { int32_t k2 = clampi(13000 + ap_c5_mod * 150, 2500, 26000); c5_lo[0] += ((x - c5_lo[0]) * k2) >> 15; c5_lo[1] += ((y - c5_lo[1]) * k2) >> 15; }
                        x = (c5_lo[0] * 3 + x * 2) / 5; y = (c5_lo[1] * 3 + y * 2) / 5;
                        c5_dl[0][c5_w & 1023u] = (int16_t)clamp16(x); c5_dl[1][c5_w & 1023u] = (int16_t)clamp16(y);
                        c5_ph += 26000u; d = 160 + (kt_sine(c5_ph) * 60 >> 15); rd = (int32_t)(c5_w - (uint32_t)d) & 1023;
                        a = c5_dl[0][rd]; b = c5_dl[1][rd]; c5_w++;
                        x = (a * 3 + b) >> 2; y = (b * 3 + a) >> 2;
                    }
#elif KT_PROFILE==5
                    {   /* two registers singing: oo<->aa vowels (F1, F2) that open with the voice, and vibrato */
                        int32_t v = clampi(((kt_sine(c5_ph) + 32768) >> 1) * 6 / 10 + clampi(c5_env * 3, 0, 32767) * 4 / 10 + ap_c5_mod * 300, 0, 32767);
                        int32_t f1 = 2 * kt_sine((uint32_t)clampi(300 + (v * 430 >> 15) + ap_c5_mod * 3, 180, 1100) * 48696u), f2 = 2 * kt_sine((uint32_t)clampi(870 + (v * 220 >> 15) + ap_c5_mod * 16, 500, 2600) * 48696u);
                        int32_t m = (x + y) >> 1, d, rd, s1, s2;
                        c5_ph += 7800u;
                        C5_SVF(c5_lo[0], c5_bp[0], m, f1, 6000); C5_SVF(c5_lo[1], c5_bp[1], m, f2, 4500);
                        c5_dl[0][c5_w & 1023u] = (int16_t)clamp16((c5_bp[0] + c5_bp[1]) >> 1);
                        c5_ph2 += 535000u; d = 60 + (kt_sine(c5_ph2) * 40 >> 15); rd = (int32_t)(c5_w - (uint32_t)d) & 1023; c5_w++;
                        s1 = c5_dl[0][rd];
                        s2 = c5_bp[1];
                        x = clamp16((x * 14000 + s1 * 24000 + c5_bp[0] * 9000) >> 15); y = clamp16((y * 14000 + s1 * 18000 + s2 * 14000) >> 15);
                    }
#elif KT_PROFILE==6
                    {   /* a comb resonator tuned to the scene's root (right: a fifth up), and a Haas widening */
                        uint32_t pl = ap_c5_period >> 8, pr = pl * 2u / 3u;
                        int32_t dl = c5_dl[0][(c5_w - pl) & 1023u], dr = c5_dl[1][(c5_w - pr) & 1023u], hz = c5_dl[0][(c5_w - 400u) & 1023u];
                        { int32_t dmp = clampi(20000 + ap_c5_mod * 140, 6000, 32000); c5_lo[0] += ((dl - c5_lo[0]) * dmp) >> 15; c5_lo[1] += ((dr - c5_lo[1]) * dmp) >> 15; }
                        { int32_t fbk = clampi(26000 + ap_c5_mod * 70, 12000, 31000);
                        c5_dl[0][c5_w & 1023u] = (int16_t)clamp16(x + ((c5_lo[0] * fbk) >> 15));
                        c5_dl[1][c5_w & 1023u] = (int16_t)clamp16(y + ((c5_lo[1] * fbk) >> 15)); c5_w++; }
                        { int32_t wet = clampi(15000 - ap_c5_mod * 120, 3000, 26000);   /* TONE up: brighter dry, less comb */
                          x = clamp16((x * 19000 + c5_lo[0] * wet) >> 15); y = clamp16((y * 19000 + c5_lo[1] * wet + hz * 9000) >> 15); }
                    }
#endif
                    x = clamp16(x); y = clamp16(y);
                }
                for (k = 0; k < 4; k++) {
                    d[k] = rv_line[k][rv_pos[k]];
                    rv_z[k] += ((d[k] - rv_z[k]) * damp) >> 15;
                }
                a = rv_z[0] + rv_z[1]; b = rv_z[0] - rv_z[1]; c = rv_z[2] + rv_z[3]; e = rv_z[2] - rv_z[3];
                d[0] = (a + c) >> 1; d[1] = (b + e) >> 1; d[2] = (a - c) >> 1; d[3] = (b - e) >> 1;
                rv_line[0][rv_pos[0]] = (int16_t)clamp16((x >> 2) + ((d[0] * fb) >> 15));
                rv_line[1][rv_pos[1]] = (int16_t)clamp16((y >> 2) + ((d[1] * fb) >> 15));
                rv_line[2][rv_pos[2]] = (int16_t)clamp16((x >> 2) + ((d[2] * fb) >> 15));
                rv_line[3][rv_pos[3]] = (int16_t)clamp16((y >> 2) + ((d[3] * fb) >> 15));
                for (k = 0; k < 4; k++) if (++rv_pos[k] >= rv_len[k]) rv_pos[k] = 0;
                x = ((x * dry) >> 15) + (((rv_z[0] + rv_z[2]) * wet) >> 14);
                y = ((y * dry) >> 15) + (((rv_z[1] + rv_z[3]) * wet) >> 14);
                x = clamp16(x); y = clamp16(y);
                /* ---- C5-OUTPUT: a leveller (-12..+6 dB, fast attack, slow release, no boost from silence) and a soft 4:1 limiter above -3.4 dBFS: no hard clipping */
                {
                    int32_t ax = (x < 0 ? -x : x), ay = (y < 0 ? -y : y), k;
                    { int32_t m = (ax + ay) >> 1; c5_rms += (m - c5_rms) >> (m > c5_rms ? 10 : 15); }   /* fast attack (~23 ms), slow release (~0.75 s) */
                    if ((c5_tick++ & 63u) == 0u) {
                        int32_t tgt = c5_rms < 450 ? 4096 : clampi(4400 * 4096 / c5_rms, 1024, 8192);  /* near-silence: drift to unity, never pre-boost */
                        c5_lev += (tgt - c5_lev) >> (tgt < c5_lev ? 2 : 6);
                    }
                    x = (x * c5_lev) >> 12; y = (y * c5_lev) >> 12;
                    for (k = 0; k < 2; k++) {
                        int32_t *v = k ? &y : &x, a = *v < 0 ? -*v : *v;
                        if (a > 22000) { a = 22000 + ((a - 22000) >> 2); if (a > 32700) a = 32700; *v = *v < 0 ? -a : a; }
                    }
                }
                mv_scope_push(x, y);
                /* Low (~80Hz) / mid / high: true PCM after spatial FX.
                   Tiny one-pole banks avoid FFT allocations in audio ISR. */
                {
                    int32_t mono=(x+y)>>1;
                    int32_t lo,md,hi;
                    a_band_slow+=(mono-a_band_slow)>>7;
                    a_band_fast+=(mono-a_band_fast)>>3;
                    lo=a_band_slow;md=a_band_fast-a_band_slow;hi=mono-a_band_fast;
                    av_sum_low+=(uint32_t)(lo<0?-lo:lo);
                    av_sum_mid+=(uint32_t)(md<0?-md:md);
                    av_sum_high+=(uint32_t)(hi<0?-hi:hi);
                }
                out[2u * (base + i)] += x;
                out[2u * (base + i) + 1u] += y;
                if (x < 0) x = -x;
                if (x > peak) peak = x;
            }
            ao_peak = peak;
        }
    }
    mv_block_end();
    {   /* Published once per audio block; no heap, no floating point, no work in the main loop. */
        uint32_t active = 0, voices = 0;
        for (i = 0; i < MAXG; i++) active += gr_on[i] != 0;
        for (i = 0; i < NSEED; i++) voices += sd_amp[i] > 300;
        ao_grain_count = active;
        ao_voice_count = voices;
        if(n){ao_band_low=av_sum_low/n;ao_band_mid=av_sum_mid/n;ao_band_high=av_sum_high/n;}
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
static uint32_t rot;                           /* planet rotation */
static int disc_n, src_note;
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
static int32_t gn_low, gn_band, gn_low2, gn_band2, g_prescale, g_peak;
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
    g_noise = g_crackle = g_fm = g_clip = g_strike_amp = g_air = 0;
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
    default:                                      /* NEBULA: a sub drone, far stars of high partials */
        gadd(f / 2u, 12000, 1, 6000); gadd(f, 9000, 2, 9000); gadd(f + 1u, 6000, 1, 9000);
        { static const uint8_t H[6] = {8, 11, 13, 17, 19, 23};
          for (i = 0; i < 6; i++) gadd(f * H[i], 2600, (uint32_t)(3 + i), 30000); }
        g_noise = 3000; g_noise_f = 3000; g_noise_q = 16000; g_noise_am = 26000;
        break;
    }
    /* Profile-conditioned new additive/frequency-modulated grains.
       Synthesized from harmonic partials; no referenced recordings or melodies. */
#if KT_PROFILE==1
    for (h=1;h<=7;h++) {uint32_t freq=f*(h*2u+1u);
       gadd(freq, (int32_t)(6000u/(h+1u)), h*3u, 24000); }
    if(pl==0||pl==6)g_clip=1;
#elif KT_PROFILE==2
    for (h=1;h<=10;h++) gadd(f*h+((h%3u)?h:0u), (int32_t)(4400u/(h+1u)), h%5u+1u, 21000);
    if(pl>=5) g_air=1;
#elif KT_PROFILE==3
    for (h=1;h<=12;h++) gadd(f*h+(h%4u), (int32_t)(5000u/(h+1u)), h%4u+1u, 25000);
    if(pl==0||pl==1||pl==6)g_clip=1;
#elif KT_PROFILE==4
    for (h=1;h<=5;h++) gadd(f*(h+1u)+h%2u, (int32_t)(2800u/(h+1u)), h, 12000);
#elif KT_PROFILE==5
    /* Low Mozart / airy Freud: two independently weighted formant-like overtone
       families plus evolving granular detuning (new synthesized material, no recordings). */
    for (h=1;h<=7;h++) {
      uint32_t moz=f*h;
      uint32_t freud=(f*3u*h)/2u+1u+(h%3u);
      int32_t m=(pl==3||pl==7)?9000:5200;
      int32_t n=(pl==3||pl==4||pl==7)?6100:3700;
      gadd(moz, m/(int32_t)(h+1u), 2u+(h%4u), (pl==3)?23000:8000);
      gadd(freud, n/(int32_t)(h+1u), 3u+(h%6u), (pl==4)?21000:16000);
    }
    if(pl==2||pl==3||pl==6||pl==7)g_air=1;
#endif
    if (g_strike_amp) {                           /* chimes: struck at fixed places, decaying, wrapping around */
        gs_n = 12;
        for (i = 0; i < gs_n; i++) {
            uint32_t r = kt_hash(g_seed + (uint32_t)i * 77u), deg = r % 5u;
            static const uint8_t PENT[5] = {0, 2, 4, 7, 9};
            int st = PENT[deg] + 12 * (int)((r >> 8) & 1u) + (P->kind == KIND_CRYSTAL ? 12 : 12);
            uint32_t c = cycles_for(src_note + st);
            static const uint32_t BR[4] = {1000, 2000, 3011, 4166};
            gs[i].pos = (uint32_t)i * (SRC_LEN / 12u) + ((r >> 12) & 2047u);
            for (k = 0; k < 4; k++) {
                gs[i].inc[k] = ((c * BR[k] + 500u) / 1000u) << 16;
                gs[i].amp[k] = (int32_t)(9000u >> k) * (P->kind == KIND_CRYSTAL ? 2 : 1);
                gs[i].sh[k] = (uint8_t)(7 - (k > 1));
            }
        }
    }
    {   /* prescale: the sum of all amplitudes fits in int16 */
        int32_t tot = g_noise + g_crackle + (g_fm ? 18000 : 0) + (g_strike_amp ? 30000 : 0);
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
            int32_t lfo = kt_sine(((uint32_t)(1 + k) << 16) * p + (uint32_t)k * 0x5000000u);
            uint32_t inc = g_fm_inc[k] + (uint32_t)(((int64_t)(int32_t)(g_fm_inc[k] >> 4) * lfo) >> 15);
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
    s = (int32_t)(((int64_t)s * g_prescale) >> 15);
    if (g_clip) {                                 /* a soft clip: warmth */
        int32_t x = clampi(s, -32767, 32767), x3 = (int32_t)(((int64_t)x * x >> 15) * x >> 15);
        s = x * 3 / 2 - x3 / 2;
    }
    return clamp16(s);
}

/* ---- the picture of a planet: sky, texture, the disc's geometry */
#define PCX 60
#define PCY 70
#define PR 25
static void visual_setup(int pl)
{
    const kt_planet_t *P = &KT_PLANETS[pl];
    uint32_t i, x, y;
    uint8_t c[3], c2[3];
    /* the sky: a gradient, a nebula of value noise, stars */
    for (y = 0; y < LH; y++) {
        lerp3(P->sky0, P->sky1, y * 256u / LH, c);
        for (x = 0; x < LW; x++) {
            uint32_t nb = (vnoise(x, y, 5, g_seed) * 3u + vnoise(x + 7u, y + 3u, 3, g_seed ^ 0x55u)) >> 2, t;
            int32_t dx = (int32_t)x - PCX, dy = (int32_t)y - PCY;
            uint32_t d2 = (uint32_t)(dx * dx + dy * dy);
            t = nb > 110u ? (nb - 110u) * 2u : 0u;
            lerp3(c, P->neb, t > 200u ? 200u : t, c2);
            if (d2 >= (uint32_t)(PR * PR) && d2 < (uint32_t)((PR + 7) * (PR + 7))) {   /* atmosphere */
                uint32_t dd = kt_isqrt(d2) - PR, a = (7u - dd) * 22u;
                lerp3(c2, P->pl2, a, c2);
            }
            kt_sky[y * LW + x] = RGB565(c2[0], c2[1], c2[2]);
            if ((kt_hash(x * 977u + y * 7919u + g_seed) & 1023u) < 9u) kt_sky[y * LW + x] = add565(kt_sky[y * LW + x], RGB565(150, 150, 170));
        }
    }
    /* the texture: 64 x 32, wraps in longitude */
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
            default: v = 130 + ((n1 - 128) >> 1) + (band >> 2); break;
            }
            kt_tex[y * 64u + x] = (uint8_t)clampi(v, 0, 255);
        }
    /* the planet's ramp */
    for (i = 0; i < 64u; i++) {
        if (i < 32u) lerp3(P->pl0, P->pl1, i * 8u, c); else lerp3(P->pl1, P->pl2, (i - 32u) * 8u, c);
        kt_plut[i] = RGB565(c[0], c[1], c[2]);
    }
    /* the disc: each pixel's texture coordinates and light */
    disc_n = 0;
    for (y = 0; y < LH; y++)
        for (x = 0; x < LW; x++) {
            int32_t dx = (int32_t)x - PCX, dy = (int32_t)y - PCY, d2 = dx * dx + dy * dy, nz, rxy, u, sh;
            if (d2 >= PR * PR || disc_n >= 2400) continue;
            nz = (int32_t)kt_isqrt((uint32_t)(PR * PR - d2));
            rxy = (int32_t)kt_isqrt((uint32_t)(PR * PR - dy * dy));
            u = rxy ? (dx * 16) / rxy + 16 : 16;     /* -1..1 across the visible half -> 0..32 */
            sh = (-dx * 90 - dy * 110 + nz * 150) * 256 / (PR * 220);
            kt_disc_i[disc_n] = (uint16_t)(y * LW + x);
            kt_disc_u[disc_n] = (uint8_t)clampi(u, 0, 32);
            kt_disc_v[disc_n] = (uint8_t)clampi((dy + PR) * 32 / (2 * PR), 0, 31);
            kt_disc_s[disc_n] = (uint8_t)clampi(sh + 40, 46, 255);
            disc_n++;
        }
}
static void glut_build(int pl)
{
    const kt_planet_t *P = &KT_PLANETS[pl];
    const uint8_t *a = P->gl0, *b = P->gl1, *cc = P->gl2;
    uint8_t c[3], tmp[3];
    uint32_t h, j;
    if (S.pal == 1) { a = P->gl2; cc = P->gl0; }
    for (h = 0; h < 16u; h++) {
        if (h < 8u) lerp3(a, b, h * 32u, c); else lerp3(b, cc, (h - 8u) * 32u, c);
        if (S.pal == 2) { tmp[0] = c[0]; c[0] = c[2]; c[2] = c[1]; c[1] = tmp[0]; }
        if (S.pal == 3) { uint32_t l = (c[0] * 3u + c[1] * 5u + c[2] * 2u) / 10u; c[0] = c[1] = c[2] = (uint8_t)l; }
        for (j = 0; j < 32u; j++) {
            uint32_t t = j * j / 4u + j * 2u;   /* gentle gamma: 0 .. 310 */
            if (t > 256u) t = 256u;
            kt_glut[h * 32u + j] = RGB565(c[0] * t >> 8, c[1] * t >> 8, c[2] * t >> 8);
        }
    }
}

/* ---- seeds (what sounds), keys, autoplay */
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
    return pick;
}
static void seed_stop(int i) { sm[i].on = 0; sd[i].gate = 0; }
static void all_stop(void) { int i; for (i = 0; i < NSEED; i++) seed_stop(i); }

static int key_black(int k); static int key_white_index(int k); static int mv_key(int k, int down);
static void mv_note_on(int note, int key, int vel); static void mv_note_off(int key);
static void mv_button(int b); static void mv_encoder(int e, int steps); static void mv_update(uint32_t dt);
static void w_params(void);
KT_API void kt_key(int k, int down)
{
    int i, kw;
    if (k < 0 || k > 26 || (warp && down)) return;
    if (mv_key(k, down)) return;                /* MV-CORE-6: a black key fires this world's triggers */
    kw = key_white_index(k);
    if (down) {
        const kt_scale_t *sc = &KT_SCALES[KT_PLANETS[cur_planet].scale];
        seed_start(key_note(kw), k, 0, 0, kw % sc->len);
        mv_note_on(key_note(kw), k, 100);
    } else {
        for (i = 0; i < NSEED; i++)
            if (sm[i].on && sm[i].key == k && !sm[i].autos) {
                if (S.hold) sm[i].latched = 1; else seed_stop(i);
            }
        mv_note_off(k);
    }
}
KT_API void kt_midi_note(int note, int vel, int on)
{
    int i;
    if ((unsigned)note > 127u || (warp && on && vel)) return;
    vel = clampi(vel,0,127);
    if (on && vel) { i = seed_start(note, 100 + note, 0, 0, (uint32_t)note % 12u); sd[i].gate = 9000 + vel * 140; mv_note_on(note, 100 + (note & 127), vel); }
    else mv_note_off(100 + (note & 127));
    if (!(on && vel)) for (i = 0; i < NSEED; i++) if (sm[i].on && sm[i].key == 100 + note) { if (S.hold) sm[i].latched = 1; else seed_stop(i); }
}

static void popup(int p) { popup_p = p; popup_until = now_ms + 1600u; }
static void travel(int dir)
{
    int n = cur_planet + dir;
    while (n < 0) n += KT_NPLANETS;
    n %= KT_NPLANETS;
    next_planet = n;
    if (!warp) { warp = 1; ap_level = 0; }
    title_until = now_ms + 4200u;
}
KT_API void kt_encoder(int e, int steps)
{
    static const int MAP[7] = {P_SPACE, P_TONE, P_SIZE, P_DENS, P_SCAT, P_DRIFT, -1};
    int p;
    if (e < 0 || e > 6 || !steps) return;
    if(av_edit && e<6){ av_patch_edit_encoder(e,steps); popup(21); return; }
    if (e == 6) { travel(steps > 0 ? 1 : -1); return; }
    (void)MAP; (void)p;
    mv_encoder(e, steps);                     /* MV-CORE-6: this world's own knob map */
}
KT_API void kt_button(int b) { mv_button(b); }   /* MV-CORE-6: this world's own button map */

/* ---- the planet changes, and the slow weather */
static void planet_apply(int pl)
{
    int i;
    cur_planet = pl;
    S.planet = (uint8_t)pl;
    av_patch_scene(pl);
    for (i = 0; i < 6; i++) { S.p[i] = KT_PLANETS[pl].def[i]; walk[i] = walk_t[i] = 0; }
    glut_build(pl);
    for (i = 0; i < LN; i++) kt_glow[i] = 0;
    center_q16 = 0;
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
    if (gen_phase == 2) {                       /* normalise to a common loudness */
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
static int32_t eff(int p)                       /* a parameter with the weather on it */
{
    int32_t depth = S.p[P_DRIFT];
    int32_t v = S.p[p] + ((walk[p] * depth) >> 7);
    /* Cycle 4: six editable signal routings, four banks, one consistent
       modulation architecture on both browser and native firmware. */
    v += av_dest_mod(p);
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
    if (!S.autoplay || warp || now_ms < next_auto) return;
    if (n < 3) {
        static const uint8_t CH[8] = {0, 2, 4, 7, 9, 11, 14, 4};
        deg = CH[m_rand() & 7u];
        if (sc->len == 5) deg = deg * 5 / 7;
        seed_start(key_note(deg + (m_rand() % 3u == 0 ? sc->len : 0)), -1, 1,
                   9000u + m_rand() % 16000u - S.p[P_DRIFT] * 30u, deg % sc->len);
    }
    next_auto = now_ms + 2500u + m_rand() % 7000u - S.p[P_DRIFT] * 12u;
}
static uint32_t c5_period_for(int note)            /* samples per cycle of a MIDI note (Q8), folded into 60..800 */
{
    uint32_t p;
    int st = note - 48;
    while (st > 24) st -= 12;
    while (st < -12) st += 12;
    p = 5521408u / (KT_SEMI_Q16[60 + st] >> 10);   /* 337 * 256 * 64: 32-bit (no 64-bit divide on the FM-1) */
    while ((p >> 8) > 800u) p >>= 1;
    while ((p >> 8) < 60u) p <<= 1;
    return p;
}
static void params_out(void)
{
    uint32_t len = KT_SIZE_LEN[eff(P_SIZE)], gps16 = KT_DENS_GPS_Q4[eff(P_DENS)], ov;
    ap_len = len;
    ap_spawn = KT_DENS_Q24[eff(P_DENS)];
    ap_scatter = eff(P_SCAT) * 258;
    ap_tone = KT_TONE[eff(P_TONE)];
    ap_fb = KT_SPACE_FB[eff(P_SPACE)];
    ap_wet = KT_SPACE_WET[eff(P_SPACE)];
    ap_damp = 6000 + eff(P_TONE) * 150;
    ap_center = center_q16;
    ap_shimmer = clampi((S.shimmer ? 9000 : 0)+av_dest_mod(6)*180,0,24000);
    ap_perc = S.perc ? 1u : 0u;
    ap_drum_period = (uint32_t)(KT_FS * 60u / (4u * (70u + S.p[P_DENS] / 2u)));
    ap_pulse = S.pulse ? (uint32_t)(((uint64_t)(70u + S.p[P_DENS] / 2u) << 32) / (60u * KT_FS) ) : 0u;
    ov = gps16 * len / KT_FS;                   /* grains overlapping, Q4 */
    ap_ggain = (int32_t)(((int64_t)KT_INVSQRT[ov > 1023u ? 1023u : ov] * 60000) >> 15);
    ap_c5_period = c5_period_for(KT_PLANETS[cur_planet < 0 ? 0 : cur_planet].root);
    ap_c5_mod = av_dest_mod(5);
    w_params();
}

/* ---- the picture's moving parts */
typedef struct { int32_t x, y, vx, vy; uint16_t age, life; uint8_t hue, amp, size, on; } part_t;
static part_t pt[NPART];
static uint32_t pt_next;
static void seed_xy(int i, int32_t *x, int32_t *y, int32_t *front) /* full-res position on the orbit */
{
    int32_t r = 40 + (sm[i].note & 63) * 3 / 2, c = kt_sine((uint32_t)sm[i].theta << 16), s = kt_sine(((uint32_t)sm[i].theta << 16) + 0x40000000u);
    r = clampi(r, 44, 116);
    *x = PCX * 2 + ((r * c) >> 15);
    *y = PCY * 2 + ((r * 40 / 100 * s) >> 15) - (sm[i].note % 24) * 2 + 10;
    *front = s > 0;
}
static void particles(uint32_t dt)
{
    const kt_planet_t *P = &KT_PLANETS[cur_planet];
    uint32_t h = ev_head, i, decay;
    int k;
    if (h - ev_tail > 64u) { ao_visual_event_drops += h - ev_tail - 64u; ev_tail = h - 64u; }
    while (ev_tail != h) {                      /* each grain heard becomes a mote of light */
        gev_t e = kt_ev[ev_tail & 63u];
        int32_t sx, sy, fr;
        part_t *p = &pt[pt_next++ % NPART];
        ev_tail++;
        if (e.seed >= NSEED) continue;
        seed_xy(e.seed, &sx, &sy, &fr);
        p->x = (sx << 7) + (((int32_t)(m_rand() & 1023u) - 512) * 6);
        p->y = (sy << 7) + (((int32_t)(m_rand() & 1023u) - 512) * 6);
        {
            int32_t dx = sx - PCX * 2, dy = sy - PCY * 2, sp = 1 + S.p[P_SCAT] / 20, d = 1 + (int32_t)kt_isqrt((uint32_t)(dx * dx + dy * dy));
            p->vx = dx * sp * 8 / d + ((int32_t)(m_rand() & 63u) - 32) + ((int32_t)e.pan - 128) / 4 + P->wind_x * 8;
            p->vy = dy * sp * 8 / d + ((int32_t)(m_rand() & 63u) - 32) + P->wind_y * 8;
        }
        p->age = 0;
        p->life = (uint16_t)clampi((int32_t)e.len8 * 12 + 900 + (int32_t)(m_rand() & 511u), 900, 4200);   /* ms: a mote outlives its grain */
        p->hue = (uint8_t)clampi((int32_t)(sm[e.seed].deg * 16 / KT_SCALES[P->scale].len) + e.iv / 3, 0, 15);
        p->amp = e.amp;
        p->size = (uint8_t)(e.len8 > 90 ? 3 : e.len8 > 30 ? 2 : 1);
        p->on = 1;
    }
    /* trails fade */
    decay = P->trail;
    if (dt > 50u) decay = decay * decay >> 8;
    for (i = 0; i < LN; i++) kt_glow[i] = (uint8_t)((kt_glow[i] * decay) >> 8);
    /* motes move and leave light */
    for (k = 0; k < NPART; k++) {
        part_t *p = &pt[k];
        int32_t lx, ly, b, r, dy2, dx2;
        if (!p->on) continue;
        p->x += p->vx * (int32_t)dt / 32;
        p->y += p->vy * (int32_t)dt / 32;
        p->vx = p->vx * 63 / 64;
        p->vy = p->vy * 63 / 64 + (cur_planet == 5 ? -1 : 0);
        p->age = (uint16_t)(p->age + dt);
        if (p->age >= p->life) { p->on = 0; continue; }
        lx = p->x >> 8; ly = p->y >> 8;             /* full-res Q7 -> low-res */
        b = (p->amp + 50) * (p->life - p->age) / p->life;
        r = p->size;
        for (dy2 = -r; dy2 <= r; dy2++)
            for (dx2 = -r; dx2 <= r; dx2++) {
                int32_t x = lx + dx2, y = ly + dy2, idx, v, d2 = dx2 * dx2 + dy2 * dy2, w;
                if ((uint32_t)x >= LW || (uint32_t)y >= LH || d2 > r * r + 1) continue;
                idx = y * LW + x;
                w = 256 - d2 * 200 / (r * r + 1);
                v = kt_glow[idx] + ((b * w) >> 10);
                kt_glow[idx] = (uint8_t)(v > 255 ? 255 : v);
                kt_hue[idx] = p->hue;
            }
    }
    /* the seeds turn on their orbits and glow where they are */
    for (k = 0; k < NSEED; k++) {
        int32_t sx, sy, fr, a = ao_amp[k];
        if (a < 200) continue;
        sm[k].theta = (uint16_t)(sm[k].theta + sm[k].speed * (int32_t)dt / 16);
        seed_xy(k, &sx, &sy, &fr);
        sx >>= 1; sy >>= 1;
        if ((uint32_t)sx < LW && (uint32_t)sy < LH) {
            int32_t idx = sy * LW + sx, v = kt_glow[idx] + (a >> 6);
            kt_glow[idx] = (uint8_t)(v > 255 ? 255 : v);
            kt_hue[idx] = (uint8_t)(sm[k].deg * 16 / KT_SCALES[P->scale].len);
        }
    }
    /* the warp: streaks from the middle */
    if (warp) {
        for (k = 0; k < 6; k++) {
            uint32_t r = m_rand(), a = r << 16;
            int32_t d, c = kt_sine(a), s = kt_sine(a + 0x40000000u);
            for (d = 10; d < 80; d += 3) {
                int32_t x = PCX + ((c * d) >> 15), y = PCY + ((s * d) >> 15);
                if ((uint32_t)x < LW && (uint32_t)y < LH) { kt_glow[y * LW + x] = (uint8_t)clampi(d * 3, 0, 255); kt_hue[y * LW + x] = (uint8_t)(r >> 28); }
            }
        }
    }
}
/* Visuals: 120x120 internal pixels for the hardware's 240x240 RGB565 panel. */

/* Four independent sound-linked sculptural stages, rendered in the real FM-1 RGB565 pipeline.
   This intentionally does NOT use a WebGL-only visual unavailable on hardware. */
static void f_dot(int x,int y,uint16_t c){if((unsigned)x<LW&&(unsigned)y<LH)kt_frame[y*LW+x]=c;}
static void f_line(int x0,int y0,int x1,int y1,uint16_t c){
    int dx=x1>x0?x1-x0:x0-x1,dy=y1>y0?y1-y0:y0-y1,sx=x0<x1?1:-1,sy=y0<y1?1:-1,e=dx-dy;
    for(;;){int q;f_dot(x0,y0,c);if(x0==x1&&y0==y1)break;q=e*2;if(q>-dy){e-=dy;x0+=sx;}if(q<dx){e+=dx;y0+=sy;}}
}
static void f_ellipse(int cx,int cy,int rx,int ry,uint16_t dark,uint16_t light){
    int x,y;if(rx<1||ry<1)return;
    for(y=cy-ry;y<=cy+ry;y++)for(x=cx-rx;x<=cx+rx;x++){
        int xx=x-cx,yy=y-cy,rr,shade;
        if((unsigned)x>=LW||(unsigned)y>=LH)continue;
        rr=(xx*xx*256)/(rx*rx)+(yy*yy*256)/(ry*ry);if(rr>=256)continue;
        shade=clampi(118-xx*3-yy*3+(256-rr)/2,0,256);
        kt_frame[y*LW+x]=mix565(dark,light,(uint32_t)shade);
    }
}
static void f_box(int x,int y,int w,int h,uint16_t c){int i,j;for(j=0;j<h;j++)for(i=0;i<w;i++)f_dot(x+i,y+j,c);}
static void f_ring(int x,int y,int r,uint16_t c){
    int i,x0=x+r,y0=y;for(i=1;i<=64;i++){uint32_t a=(uint32_t)i*0x04000000u;
    int x1=x+(int)((int64_t)kt_sine(a+0x40000000u)*r>>15),y1=y+(int)((int64_t)kt_sine(a)*r>>15);
    f_line(x0,y0,x1,y1,c);x0=x1;y0=y1;}
}
#include "av_modulation.h"
#include "av_patch_matrix.h"

#if KT_PROFILE==5
/* MV-EYES-5: big anime eyes. A white eye with a dark rim, an oversized iris shaded darker at the top, a pupil that
 * widens with the voice, two highlights, a lash line; they look along with the music and blink now and then. */
static void anime_eye(int cx, int cy, int r, uint16_t iris, int look, int sing, int lid)
{
    int x, y, ry = r * (8 - lid) / 8, ir = r * 7 / 10, pr = clampi(r * 3 / 10 + sing / 3, 1, ir - 1);
    int ix = cx + clampi(look, -(r - ir), r - ir), iy = cy + 1;
    if (ry < 1) { for (x = -r; x <= r; x++) { f_dot(cx + x, cy, RGB565(20,14,16)); f_dot(cx + x, cy + 1, RGB565(20,14,16)); } return; }
    for (y = -ry - 1; y <= ry + 1; y++) for (x = -r - 1; x <= r + 1; x++) {
        int e = (x * x) * ry * ry + (y * y) * r * r, R = r * r * ry * ry;
        int ox = x + 1, oy = y + 1, eo = (ox * ox) * (ry + 1) * (ry + 1) + (oy * oy) * (r + 1) * (r + 1);
        if (e <= R) {
            int dx = cx + x - ix, dy = cy + y - iy, d2 = dx * dx + dy * dy;
            uint16_t c = RGB565(250,250,246);
            if (d2 <= ir * ir) c = mix565(scale565(iris, 120u), iris, (uint32_t)clampi((dy + ir) * 256 / (2 * ir + 1) + 40, 0, 256));
            if (d2 <= pr * pr) c = RGB565(12,10,18);
            if ((dx + ir / 3) * (dx + ir / 3) + (dy + ir / 3) * (dy + ir / 3) <= (ir * ir) / 7) c = RGB565(255,255,255);
            if ((dx - ir / 3) * (dx - ir / 3) + (dy - ir / 2) * (dy - ir / 2) <= (ir * ir) / 25 + 1) c = RGB565(236,240,255);
            f_dot(cx + x, cy + y, c);
        } else if (eo <= (r + 1) * (r + 1) * (ry + 1) * (ry + 1) + 6 * r) f_dot(cx + x, cy + y, RGB565(24,16,18));
    }
    for (x = -r - 1; x <= r + 1; x++) f_dot(cx + x, cy - ry - 1, RGB565(16,10,12));       /* the upper lash line, thick */
    f_dot(cx + r + 1, cy - ry - 2, RGB565(16,10,12)); f_dot(cx + r + 2, cy - ry - 3, RGB565(16,10,12));
}
static int anime_lid(uint32_t seed)              /* 0 open .. 8 shut: a quick blink every few seconds */
{
    uint32_t t = (now_ms + seed) % (3600u + seed % 900u);
    return t < 70u ? (int)(t * 8u / 70u) : t < 140u ? (int)((140u - t) * 8u / 70u) : 0;
}
#endif
#if KT_PROFILE==5
/* MV-SPRITE-5: the portrait's own dark photo backdrop (palette 13..15, connected to the sprite's edge)
 * is cut away once at start, so Mozart sits in each painted room instead of in a dark box. */
#include "mozart_mask.h"
#endif
#if KT_PROFILE==5 || KT_PROFILE==6
/* ---- MV-MORPH-5: a pixel-exact scene morph. Each pixel shows either the outgoing or the incoming
 * scene's own RGB565 value (never a blend), chosen by an ordered-dither key, so every colour on the
 * screen is a native colour of one of the two scenes. Runs on the main loop, ~1.4 s per morph. */
static int mv_from, mv_to;
static int32_t mv_t = 256;                       /* 0..256: how far the incoming scene has arrived */
static const uint8_t mv_bayer[16] = {0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
static void mv_morph_step(uint32_t dt)
{
    int want = warp ? next_planet : cur_planet;
    if (want != mv_to) { mv_from = (mv_t >= 128) ? mv_to : mv_from; mv_to = want; mv_t = 0; }
    if (mv_t < 256) { mv_t += (int32_t)(dt * 256u / 1400u) + 1; if (mv_t > 256) mv_t = 256; }
}
static int mv_lum(uint16_t c)                    /* 0..255 */
{
    return (int)(((((c >> 11) & 31u) * 8u * 77u) + (((c >> 5) & 63u) * 4u * 150u) + ((c & 31u) * 8u * 29u)) >> 8);
}
#endif
#if KT_PROFILE==5
/* ---- MV-BG-5: eight original painted rooms and skies, one per scene, drawn natively at 120x120.
 * Each is cheap per pixel (shifts, the sine table, a hash) and listens to the sound: the bedside
 * lamp breathes with the low band, the sunbeam with the mids, the rain and stars with the grains. */
static uint32_t bg5_ms; static int bg5_lo, bg5_mid, bg5_hi, bg5_gr;
static uint16_t bg5(int s, int x, int y)
{
    uint32_t h = kt_hash((uint32_t)(y * 131 + x) * 2654435761u);
    int dx, dy, d2;
    switch (s) {
    case 0: {   /* BED DREAM: an indigo bedroom, a wooden headboard, a patchwork quilt, a lamp that breathes */
        uint16_t c;
        if (y < 56) { c = mix565(RGB565(18,22,52), RGB565(42,40,86), (uint32_t)(y * 4)); if (((x + 3) % 12) == 0) c = mix565(c, RGB565(70,64,120), 60u); }
        else if (y < 74) { c = (x > 14 && x < 106) ? mix565(RGB565(92,56,34), RGB565(130,84,48), (uint32_t)((h & 63u) + ((x & 7) == 0 ? 0 : 60))) : RGB565(36,36,72); }
        else { int q = ((x / 15) + (y / 12)) & 3; static const uint16_t pq[4] = {0x3a8f,0x6b52,0x9cd3,0x5b0b};
               c = pq[q]; if ((x % 15) == 0 || ((y - 74) % 12) == 0) c = RGB565(214,206,176); if (((x + y) & 3) == 0) c = scale565(c, 230u); }
        dx = x - 14; dy = y - 30; d2 = dx * dx + dy * dy;
        if (d2 < 2600) c = mix565(c, RGB565(255,196,120), (uint32_t)clampi((2600 - d2) * (40 + bg5_lo * 3) / 2600, 0, 200));
        if (x > 8 && x < 20 && y > 30 && y < 42) c = RGB565(250,214,150);
        return c; }
    case 1: {   /* COUCH NAP: a warm afternoon room, a deep teal sofa, a picture frame, a sunbeam */
        uint16_t c;
        if (y < 100) c = mix565(RGB565(214,190,150), RGB565(186,156,118), (uint32_t)(y * 2));
        else c = (((y - 100) % 6) == 0 || ((x + (y / 6) * 17) % 29) == 0) ? RGB565(96,60,34) : RGB565(150,98,58);
        if (x > 40 && x < 80 && y > 8 && y < 34) c = (x < 43 || x > 77 || y < 11 || y > 31) ? RGB565(120,82,40) : mix565(RGB565(110,150,160), RGB565(230,200,120), (uint32_t)(y * 6));
        if (y > 50 && y < 100) {
            int back = y < 78, arm = (x < 16 || x > 104) && y > 64;
            if ((x > 6 && x < 114 && back) || (arm && x > 2 && x < 118) || (y >= 78 && x > 6 && x < 114)) {
                c = back ? RGB565(34,104,110) : RGB565(28,88,96); if (arm) c = RGB565(24,78,86);
                if (back && ((x - 6) % 36) == 0) c = RGB565(20,66,72); if (((x + y) & 7) == 0) c = scale565(c, 235u); }
        }
        dx = x + (y >> 1) - 40 - (int)((bg5_ms >> 7) % 8u);
        if (dx > 0 && dx < 26) c = mix565(c, RGB565(255,238,190), (uint32_t)(36 + bg5_mid * 2));
        return c; }
    case 2: {   /* SNIFF WALK: a breezy field, rolling hills, a dirt path and scent motes */
        uint16_t c; int hz = 52 + (kt_sine((uint32_t)x * 30000000u) >> 13);
        if (y < hz) { c = mix565(RGB565(120,186,236), RGB565(196,228,246), (uint32_t)(y * 5));
            dx = (x + (int)(bg5_ms >> 6)) % 160 - 40; dy = y - 16; if (dx * dx / 4 + dy * dy * 3 < 150) c = RGB565(244,248,252);
            dx = (x + (int)(bg5_ms >> 7) + 90) % 180 - 60; dy = y - 28; if (dx * dx / 5 + dy * dy * 3 < 120) c = RGB565(236,242,248);
            return c; }
        c = mix565(RGB565(84,150,62), RGB565(52,112,40), (uint32_t)clampi((y - hz) * 6, 0, 256));
        if ((h & 7u) == 0) c = RGB565(124,184,80); if ((h & 255u) == 3) c = RGB565(250,226,90); if ((h & 255u) == 5) c = RGB565(240,150,190);
        { int half = (y - hz) * 3 / 4 + 2, cx = 60 + ((y - hz) >> 2); if (x > cx - half && x < cx + half) c = ((h & 3u) == 0) ? RGB565(150,116,74) : RGB565(176,140,92); }
        return c; }
    case 3: {   /* MOON HOWL: a deep night, a cratered moon, twinkling stars, hills and pines */
        uint16_t c = mix565(RGB565(10,14,40), RGB565(52,34,84), (uint32_t)(y * 2));
        int ridge = 92 + (kt_sine((uint32_t)x * 40000000u) >> 12), pine = (x % 17) - 8;
        if ((h & 127u) == 0 && ((h >> 9) + (bg5_ms >> 7) + (uint32_t)bg5_gr) % 5u) c = RGB565(230,232,255);
        dx = x - 92; dy = y - 24; d2 = dx * dx + dy * dy;
        if (d2 < 900) c = mix565(c, RGB565(180,190,220), (uint32_t)((900 - d2) / 8));
        if (d2 < 196) { c = RGB565(238,240,222); if ((dx - 3) * (dx - 3) + (dy + 4) * (dy + 4) < 10 || (dx + 5) * (dx + 5) + (dy - 3) * (dy - 3) < 6) c = RGB565(200,204,190); }
        if (y > ridge) c = RGB565(8,10,22);
        if (y > 70 && y > 70 + (pine < 0 ? -pine : pine) * 3 && ((x / 17) & 1)) c = RGB565(6,14,18);
        return c; }
    case 4: {   /* TREATS: a sunny kitchen, mint and cream tiles, a counter and a jar of biscuits */
        uint16_t c;
        if (y < 76) { c = (((x / 10) + (y / 10)) & 1) ? RGB565(206,236,220) : RGB565(246,240,220); if ((x % 10) == 0 || (y % 10) == 0) c = RGB565(170,180,170); }
        else if (y < 84) c = ((h & 15u) == 0) ? RGB565(150,96,52) : RGB565(186,126,70);
        else { c = RGB565(196,72,52); if ((x % 30) == 0 || y == 84 || y == 85) c = RGB565(120,40,30); if ((x % 30) == 15 && y > 92 && y < 98) c = RGB565(230,200,120); }
        if (x > 90 && x < 112 && y > 50 && y < 76) { c = mix565(RGB565(170,210,220), RGB565(230,246,250), (uint32_t)((x - 90) * 10)); if (y < 55) c = RGB565(196,120,60);
            if (y > 60 && ((h & 3u) == 0)) c = RGB565(214,160,90); }
        return c; }
    case 5: {   /* CUDDLES: a knitted blanket in rose and peach, a soft warm vignette */
        int r = (y / 6) & 1, v = ((x + (r ? 3 : 0)) % 6); uint16_t c;
        v = v < 3 ? v : 5 - v;
        c = ((y / 18) & 1) ? RGB565(232,150,140) : RGB565(246,196,160);
        if (((y + v) % 6) == 0) c = scale565(c, 205u);
        if (((y / 18) % 3) == 2 && (y % 18) > 6 && (y % 18) < 12) c = RGB565(250,236,214);
        dx = x - 60; dy = y - 70; d2 = dx * dx + dy * dy;
        c = mix565(c, RGB565(110,52,60), (uint32_t)clampi((d2 - 2600) / 30, 0, 150));
        return mix565(c, RGB565(255,220,190), (uint32_t)clampi(bg5_lo * 2, 0, 60)); }
    case 6: {   /* WINDOW: a sage wall, a big paned window on a rainy town, a sill */
        uint16_t c = RGB565(96,120,100);
        if (x > 16 && x < 104 && y > 6 && y < 72) {
            if (x < 20 || x > 100 || y < 10 || y > 68 || (x > 58 && x < 62) || (y > 37 && y < 41)) return RGB565(236,230,214);
            c = mix565(RGB565(110,130,160), RGB565(170,182,196), (uint32_t)(y * 3));
            if (y > 50 - ((x / 9) & 3) * 4) c = ((x / 9) & 1) ? RGB565(62,70,92) : RGB565(80,84,104);
            if (y > 50 - ((x / 9) & 3) * 4 && ((x + y) % 5) == 0 && (y % 6) < 2) c = RGB565(250,214,120);
            if ((((uint32_t)(x * 7) + (uint32_t)y * 3u + (bg5_ms >> 4)) % (37u - (uint32_t)clampi(bg5_gr, 0, 20))) == 0 && (h & 1u)) c = RGB565(214,226,240);
        }
        if (y >= 72 && y < 78 && x > 10 && x < 110) c = RGB565(226,220,200);
        if (y >= 78) c = RGB565(78,98,82);
        return c; }
    default: {  /* DREAM PACK: a slow nebula in violet and teal, a starfield */
        int a = kt_sine((uint32_t)x * 9000000u + (bg5_ms << 15)) + kt_sine((uint32_t)y * 12000000u - (bg5_ms << 14)) + kt_sine((uint32_t)(x + y) * 7000000u);
        uint16_t c = mix565(RGB565(30,14,58), RGB565(120,52,150), (uint32_t)clampi((a + 32767) >> 9, 0, 256));
        c = mix565(c, RGB565(40,150,160), (uint32_t)clampi((kt_sine((uint32_t)(x - y) * 11000000u + (bg5_ms << 14)) >> 8), 0, 110));
        if ((h & 63u) == 0) c = RGB565(250,240,255);
        if ((h & 511u) == 7) c = RGB565(255,214,150);
        return c; }
    }
}
static void bg5_paint(void)
{
    int x, y;
    bg5_ms = now_ms; bg5_lo = clampi(av_low / 4, 0, 40); bg5_mid = clampi(av_mid / 4, 0, 40); bg5_gr = clampi((int)ao_grain_count, 0, 20);
    for (y = 0; y < LH; y++) for (x = 0; x < LW; x++) {
        uint16_t c = bg5(mv_to, x, y);
        if (mv_t < 256) {                       /* an iris of dithered pixels, opening from the dogs outward */
            int dxx = x - 60, dyy = y - 78, key = (int)mv_bayer[((y & 3) << 2) | (x & 3)] * 8 + clampi((dxx * dxx + dyy * dyy) >> 6, 0, 128);
            if (key >= mv_t) c = bg5(mv_from, x, y);
        }
        kt_frame[y * LW + x] = c;
    }
}
#endif
#if KT_PROFILE==6
/* ---- MV-SRC-6: the eight source frames shown opaque, at their own RGB565 palette colours.
 * Sound moves the pixels (row and column displacement), it never repaints them; a scene change is a
 * dithered dissolve keyed by the incoming frame's own luminance (its highlights arrive first). */
static uint16_t src6(int s, int x, int y)
{
    int j = y * LW + x; uint8_t b = res_frame_pixel[s][j >> 1];
    return res_frame_palette[s][(j & 1) ? (b & 15u) : (b >> 4)];
}
static void src6_paint(void)
{
    int x, y;
    int32_t g = clampi((int32_t)ao_grain_count / 5, 0, 8);
    int32_t env = clampi(av_env / 10 + av_mid / 30 + av_dest_mod(10) / 10, 0, 13);
    int amp = (int)(g + env / 2) * (16 + (int)S.p[P_SIZE] / 4) / 32;          /* SIZE sets how far sound moves the image */
    int swirl = (mv_t < 256) ? (kt_sine((uint32_t)mv_t << 23) * 6 >> 15) : 0;  /* a breath of motion mid-morph */
    for (y = 0; y < LH; y++) {
        int wob = (kt_sine(now_ms * 87000u + (uint32_t)y * 25000000u) * (amp + swirl)) >> 15;
        for (x = 0; x < LW; x++) {
            int vy = (kt_sine(now_ms * 61000u + (uint32_t)x * 31000000u) * (amp / 2)) >> 15;
            int u = clampi(x + wob, 0, LW - 1), v = clampi(y + vy, 0, LH - 1);
            uint16_t c = src6(mv_to, u, v);
            if (mv_t < 256 && (int)mv_bayer[((y & 3) << 2) | (x & 3)] * 8 + (255 - mv_lum(c)) / 2 >= mv_t) c = src6(mv_from, u, v);
            kt_frame[y * LW + x] = c;
        }
    }
}
/* Light outlines of the sound: blended over the image (never solid black), only while it sounds. */
static void src6_score(void)
{
    int k, i, s = mv_to;
    int32_t g = clampi((int32_t)ao_grain_count / 5, 0, 8), env = clampi(av_env / 10 + av_mid / 30 + av_dest_mod(10) / 10, 0, 13);
    uint16_t hl = res_frame_palette[s][0]; int best = -1;
    for (k = 0; k < 16; k++) { int l = mv_lum(res_frame_palette[s][k]); if (l > best) { best = l; hl = res_frame_palette[s][k]; } }
    if (env + g < 2) return;
    for (k = 0; k < 3; k++) {
        int r = 14 + k * 13 + env + g;
        for (i = 0; i < 96; i++) {
            uint32_t a = (uint32_t)i * 44739243u;
            int px = 60 + ((kt_sine(a + 0x40000000u) * r) >> 15), py = 60 + ((kt_sine(a) * r) >> 15);
            if ((unsigned)px < LW && (unsigned)py < LH) kt_frame[py * LW + px] = mix565(kt_frame[py * LW + px], hl, (uint32_t)clampi((env + g) * 9, 0, 150));
        }
    }
}
#endif

/* MV-CORE-6: the shared base and this world (main side) */
#define MV_PART 2
#include "mv_core6.h"
#include "world.h"
#undef MV_PART
#define MV_PART 3
#include "mv_core6.h"
#undef MV_PART

static void scene_draw(uint32_t dt){
    const kt_planet_t *P=&KT_PLANETS[cur_planet];
    uint16_t dark=RGB565(P->pl0[0],P->pl0[1],P->pl0[2]);
    uint16_t mid=RGB565(P->pl1[0],P->pl1[1],P->pl1[2]);
    uint16_t pale=RGB565(P->pl2[0],P->pl2[1],P->pl2[2]);
    uint16_t hi=RGB565(P->gl2[0],P->gl2[1],P->gl2[2]);
    int peak=clampi(av_env/5,0,24), grains=clampi((int)ao_grain_count,0,28);
    int drift=clampi((int)S.p[P_DRIFT],0,127);
    int phase=(kt_sine((now_ms*(12+(uint32_t)drift))<<10)>>12);
    int breath=clampi((int)ao_level/2400,0,13);
    int i, j, rr=38+grains/3+((int)S.p[P_SPACE]/18);
    (void)dt;
    /* Reverb and grains expand rings. Real voice level drives body's expansion. */
#if KT_PROFILE<5   /* 05 and 06 now paint their own scenes; the generic dark rings would sit on top of them */
    for(i=0;i<3;i++)f_ring(60,65,rr+i*12,scale565(mid,(uint32_t)(45+i*17)));
#else
    (void)rr;
#endif
    for(i=0;i<12;i++){
        int x=(int)(kt_hash((uint32_t)i*778u+(rot>>7))%118u),y=(int)(kt_hash((uint32_t)i*191u+(rot>>8))%118u);
        f_dot(x,y,scale565(hi,(uint32_t)(40+(grains*5)%160)));
    }
#if KT_PROFILE==1
    /* Visibly alien: domed cranium, tracked irises, and an articulating modulator jaw. */
    if(cur_planet==1){
        /* fish-tank disguise: oval vessel, hair, smaller alien head */
        f_ellipse(60,70,37,38,dark,scale565(mid,135));
        for(i=0;i<8;i++)f_line(25+i*3,43,24+i*3,89,mid);
        f_ring(60,65,39,hi);
    }else if(cur_planet==2||cur_planet==4){
        f_ellipse(60,64,52,10,dark,pale);f_ellipse(60,55,21,14,mid,hi);
        for(i=0;i<7;i++)f_dot(30+i*10,69,hi);
    }
    f_ellipse(60,51-breath/3,29+breath/4,29+breath/5,dark,pale);
    /* Deep bulbous frontal lobe. */
    f_ellipse(60,37-breath/3,36+breath/4,22+breath/5,mid,pale);
    for(i=0;i<6;i++)f_line(35+i*9,27+((i%2)*4),37+i*8,42+((i%3)*3),scale565(dark,90));
    for(i=-1;i<=1;i+=2){
        int cx=60+i*16,py=51+phase/3;
        f_ellipse(cx,51,10,12,dark,RGB565(246,253,208));
        f_ellipse(cx+phase/3,py,4,6,RGB565(17,29,27),RGB565(23,40,45));
        f_dot(cx+phase/3-1,py-2,RGB565(255,255,255));
    }
    /* mouth opens on the true audio energy, lip ripple follows grain events */
    f_ellipse(60,77,16,3+peak/3,dark,RGB565(10,22,20));
    for(i=0;i<5;i++){int x=48+i*6;f_box(x,76,3,2,RGB565(247,251,213));}
    f_line(45,78+peak/5,75,78+peak/5,mid);
#elif KT_PROFILE==2
    /* Blue figure with a faceted Martian architectural ring behind it. */
    {
        int ascent=cur_planet*2+breath/3,rad=28+ascent;
        uint16_t glow=RGB565(89,215,255),blue=RGB565(13,70,157);
        for(i=0;i<4;i++){
            int r=rad+22+i*9;
            f_line(60-r,75,60,75-r/2,scale565(mid,120));
            f_line(60,75-r/2,60+r,75,scale565(hi,80));
            f_line(60+r,75,60,75+r/2,scale565(mid,115));
        }
        f_ellipse(60,91,30+ascent/2,26+ascent/3,blue,glow);
        f_ellipse(41,87,14+ascent/4,22,blue,pale); f_ellipse(79,87,14+ascent/4,22,blue,pale);
        f_ellipse(60,53-ascent/5,17+ascent/6,24+ascent/5,blue,glow);
        f_ellipse(54,50,3,2,glow,RGB565(255,255,255));
        f_ellipse(67,50,3,2,glow,RGB565(255,255,255));
        f_line(54,65+phase/7,66,65+phase/7,pale);
        for(i=0;i<5;i++){int x=29+i*15, yy=113-(i%2)*6;
             f_line(x,yy,x+5,yy-(grains+i)%23,scale565(glow,170));}
        if(cur_planet==7){for(i=0;i<7;i++)f_ring(60,63,16+i*8,scale565(glow,45+i*19));}
    }
#elif KT_PROFILE==3
    /* Two robot helmets; side bands and LED patterns are synthesis-driven. */
    for(j=0;j<2;j++){
        int cx=39+j*44;uint16_t metal=j?RGB565(65,117,145):RGB565(139,86,30);
        uint16_t sheen=j?RGB565(181,232,248):RGB565(251,211,134);
        f_ellipse(cx,60,21,30,metal,sheen);
        f_ellipse(cx,62,18,13,RGB565(10,11,31),RGB565(25,31,56));
        for(i=0;i<7;i++){
            int x=cx-14+i*5,h=2+(int)((kt_hash((uint32_t)i*3u+(uint32_t)j*66u+(now_ms>>6))%8u)+peak/3)%14;
            f_box(x,61-h/2,3,h,mix565(mid,hi,(uint32_t)clampi((i*38+phase*3)%256,0,256)));
        }
        f_ellipse(cx,41,15,4,metal,sheen);
        f_line(cx-19,87,cx+19,87,sheen);
    }
    for(i=0;i<6;i++){int y=103+i*2;f_line(14,y,106,y,scale565(mid,40u+(uint32_t)(i*11)));}
#elif KT_PROFILE==4
    /* Minimal winter beagle and little bird, mood shifts with scene temperature. */
    {
        uint16_t snow=RGB565(242,245,238),ear=RGB565(24,34,47),nose=RGB565(11,16,26);
        f_ellipse(60,100,50,8,dark,mid); /* snow floor */
        for(i=0;i<16;i++){int x=(i*47+(int)(rot>>7))%116,y=(i*31+(int)(rot>>9))%94;
            f_dot(x,y,snow);}
        f_ellipse(58,86,25+breath/3,15,dark,snow); /* body */
        f_ellipse(57,57,26,25,dark,snow);
        f_ellipse(35,57+phase/6,11,28,ear,nose);/* flopping ear */
        f_ellipse(76,64,16,12,dark,snow);
        f_ellipse(89,64,7,6,ear,nose);
        f_ellipse(63,49,3,4,ear,nose);
        f_dot(62,48,snow);
        f_line(75,72,79+peak/5,75,nose);
        /* Woodstock-like tiny bird partner. */
        f_ellipse(97,30+phase/5,9,6,RGB565(173,110,32),RGB565(255,217,101));
        for(i=0;i<4;i++)f_line(90+i*3,24+phase/5,89+i*3,20+phase/5,hi);
        f_ellipse(101,28+phase/5,2,2,nose,nose);
        if(cur_planet==0||cur_planet==2){
            for(i=0;i<9;i++)f_box(12+i*11,110,10,8, i%2?dark:snow);
            for(i=0;i<7;i++)f_box(18+i*12,110,5,4,nose);
        }
    }
#elif KT_PROFILE==5
    /* Mozart: bigger, upright ears; Freud: smaller, slim profile.
       Real granular energy and amplitude drive separate morphing vocal expressions. */
    {
        int k,px,py;
        int openA=clampi(av_low/16+av_mid/22+(int)ao_grain_count/7+av_dest_mod(10)/9+mv_wv_level()/24+mv_vx_level()/14,0,10);
        int openB=clampi(av_high/18+av_burst/20+mv_wv_level()/26+mv_vx_level()/14+mv_hit_level()/20,0,9);
        int swayA=phase/8+av_low/34;
        int swayB=-phase/10-av_mid/31;
        uint16_t blank=RGB565(8,13,22),sky=RGB565(129,198,208),warm=RGB565(232,185,132);
        /* Cycle 5: the rooms and skies are painted by bg5(); only the sound-driven treat sparkles stay here. */
        if(0){
        }else if(cur_planet==4){
            for(k=0;k<11;k++){
                int xx=12+(k*43)%98,yy=18+(k*29)%67;
                f_ellipse(xx,yy,2+(k%2),2+(k%2),warm,hi);
            }
        }
        /* sound and space create singing halos */
        for(k=0;k<2;k++)f_ring(59,78,28+k*19+clampi((int)ao_grain_count/4,0,10),scale565(sky,48u+(uint32_t)k*35u));
        /* photos are prequantized to 4-bit source palettes; edge-masked in native frame */
        {
           int x0=8+swayA,y0=43-breath/5,tw=SZ_MOZART_W,th=SZ_MOZART_H;
           for(py=0;py<th;py++)for(px=0;px<tw;px++){
              int pix=py*tw+px;
              if(((spr_mozart_mask[pix>>3]>>(7-(pix&7)))&1) && !((mz_cut[pix>>3]>>(pix&7))&1))
                f_dot(x0+px,y0+py,spr_mozart_pal[(spr_mozart_packed[pix>>1]>>((pix&1)?0:4))&15]);
           }
           /* eye glints and low baritone mouth over the true bearded portrait */
           anime_eye(x0+18,y0+24,8,RGB565(196,120,40),phase/9+openA/4,openA,anime_lid(0u));     /* Mozart: amber */
           anime_eye(x0+38,y0+24,8,RGB565(196,120,40),phase/9+openA/4,openA,anime_lid(0u));
           f_ellipse(x0+29,y0+48,9,1+openA/2,blank,scale565(warm,120));
           f_line(x0+22,y0+48,x0+37,y0+48,scale565(warm,125));
           if(openA>4)f_dot(x0+29,y0+49,RGB565(242,145,139));
        }
        {
           int x0=62+swayB,y0=57-breath/7,tw=SZ_FREUD_W,th=SZ_FREUD_H;
           /* Freud stand-in graphic: identity of source portrait is NOT verified; do not attribute it as owner-supplied Freud image. */
           for(py=0;py<th;py++)for(px=0;px<tw;px++){
              int pix=py*tw+px;
              if((spr_freud_mask[pix>>3]>>(7-(pix&7)))&1)
                f_dot(x0+px,y0+py,spr_freud_pal[(spr_freud_packed[pix>>1]>>((pix&1)?0:4))&15]);
           }
           anime_eye(x0+27,y0+14,7,RGB565(70,150,110),-phase/10-openB/4,openB,anime_lid(1777u));  /* Freud: green */
           anime_eye(x0+41,y0+16,7,RGB565(70,150,110),-phase/10-openB/4,openB,anime_lid(1777u));
           f_ellipse(x0+18,y0+29,6,1+openB/2,blank,scale565(warm,105));
           if(openB>4)f_dot(x0+18,y0+29+openB/4,RGB565(232,144,136));
        }
        /* Cycle 8: DUET-SIGNAL — distinct spectral bands drive two expressive collars.
           Geometry mirrors audio telemetry already captured in the renderer: no new
           heap allocations, framebuffer, audio engine or persistent state. */
        {
           int left=clampi(av_low/16+av_mid/36+mv_wv_level()/30,0,8);
           int right=clampi(av_high/18+av_burst/30+mv_vx_level()/35,0,8);
           int j;
           for(j=0;j<8;j++){
              uint16_t cL=j<left?RGB565(247,177,89):RGB565(62,60,65);
              uint16_t cR=j<right?RGB565(103,228,176):RGB565(52,67,70);
              f_dot(12+j*3,102,cL);
              f_dot(82+j*3,102,cR);
           }
           /* A paired event responds to BOTH voices rather than a generic LFO. */
           if(left>=5 && right>=5){
              f_line(48,98,54,95,scale565(hi,145));
              f_line(54,95,60,98,scale565(hi,145));
              f_line(60,98,66,95,scale565(hi,145));
              f_line(66,95,72,98,scale565(hi,145));
           }
        }
        /* Distinct duet waveform, displayed as a geometry orbit above their noses. */
        for(k=1;k<25;k++){
           int xx=9+k*4,yy=12+(kt_sine((now_ms*(25000u+(uint32_t)S.p[P_SCAT]*600u))+((uint32_t)k<<26))>>12)/3;
           f_dot(xx,yy,scale565(hi,55u+(uint32_t)(ao_grain_count*11)%170u));
        }
    }
#endif
    /* Kick drives a pulse perimeter, and shimmer drives a gentle diamond. */
    if(a_kick_env>1000)f_ring(60,65,48+a_kick_env/1500,scale565(hi,(uint32_t)clampi(a_kick_env/70,0,220)));
    if(S.shimmer)for(i=0;i<5;i++)f_line(40+i*9,15,60,3+phase/4,scale565(hi,90));
}


static void planet_frame(uint32_t dt){
 const kt_planet_t *P=&KT_PLANETS[cur_planet];
 int i; rot+=(uint32_t)P->spin*dt;
#if W_OWN_WORLD
 (void)i; (void)P; w_paint(); w_overlay();
#else
 (void)i; mv_morph_step(dt); bg5_paint();   /* MV-BG-5: the scene's own room or sky */
 scene_draw(dt);
 w_overlay();
#endif
 av_modulate_scene(dt);
}

/* ---- public: start, update, draw */
KT_API void kt_init(uint32_t seed)
{
    int i;
    m_rng = seed | 1u;
    a_rng = (seed * 2654435761u) | 1u;
    for (i=0;i<8;i++)av_patch_ready[i]=0;
    av_edit=0;av_focus=0;
    S.ver = 2; S.perc = 0; S.planet = 0; S.octave = 0; S.autoplay = 1; S.shimmer = 0; S.lens = 0; S.pal = 0; S.pulse = 0; S.swell = 0; S.hold = 0;
    for (i = 0; i < (int)sizeof(kt_rv) / 2; i++) kt_rv[i] = 0;
    next_planet = 0;
    gen_phase = 0;
    while (!gen_step(65536u)) {}
    planet_apply(0);
    ap_level = 32767;
    splash_until = 5200u;
    mv_say_at = 900u;                           /* MV-CORE-6: the name, sung at power-on */
    title_until = 0;
    next_auto = 600u;
    params_out();
}
KT_API void kt_get_settings(kt_settings_t *o) { *o = S; o->planet = (uint8_t)cur_planet; }
KT_API void kt_set_settings(const kt_settings_t *in)   /* at boot, after kt_init */
{
    int pl;
    if (in->ver != 2) return;
    pl = in->planet % KT_NPLANETS;
    if (pl != cur_planet) {
        next_planet = pl; gen_phase = 0;
        while (!gen_step(65536u)) {}
        planet_apply(pl);
    }
    S = *in;
    S.perc = !!S.perc;
    S.planet = (uint8_t)pl;
    S.hold = 0;
    glut_build(pl);
    params_out();
}
KT_API int kt_take_save(void) { int r = save_req; save_req = 0; return r; }
KT_API int kt_quiet(void) { return ao_peak < 40; }
/* Host/Web UI integration. Hardware knobs and these setters enter the same state. */
KT_API int kt_get_species(void) { return cur_planet; }
KT_API int kt_get_param(int p) { return p >= 0 && p < 6 ? S.p[p] : 0; }
KT_API int kt_get_flag(int f)
{
    switch (f) { case 0: return S.perc; case 1: return S.autoplay;
                 case 2: return S.pulse; case 3: return S.shimmer;
                 case 4: return S.hold; default: return 0; }
}
KT_API uint32_t kt_visual_peak(void) { return (uint32_t)ao_peak; }
KT_API uint32_t kt_visual_grain_events(void) { return ao_grain_events; }
KT_API uint32_t kt_visual_event_drops(void) { return ao_visual_event_drops; }
KT_API uint32_t kt_visual_grain_count(void) { return ao_grain_count; }
KT_API uint32_t kt_visual_voice_count(void) { return ao_voice_count; }
KT_API uint32_t kt_visual_kick(void) { return (uint32_t)a_kick_env; }
KT_API uint32_t kt_visual_snare(void) { return (uint32_t)a_snare_env; }
KT_API uint32_t kt_visual_hat(void) { return (uint32_t)a_hat_env; }
KT_API uint32_t kt_visual_wet(void) { return (uint32_t)ap_wet; }
KT_API uint32_t kt_visual_pulse_phase(void) { return a_beat >> 16; }
KT_API uint32_t kt_visual_scan_phase(void) { return (center_q16 >> 16) & 65535u; }
KT_API uint32_t kt_visual_bloom(void) { return ap_bloom; }
KT_API void kt_set_param(int p, int val)
{
    if (p < 0 || p >= 6) return;
    S.p[p] = (uint8_t)clampi(val, 0, 127);
    popup(p);
}
KT_API void kt_set_species(int species)
{
    if (species < 0 || species >= KT_NPLANETS || species == cur_planet) return;
    next_planet = species;
    if (!warp) { warp = 1; ap_level = 0; }
    title_until = now_ms + 3400u;
}


KT_API void kt_update(uint32_t ms)
{
    uint32_t dt;
    now_ms = ms;
    dt = last_ms ? ms - last_ms : 16u;
    if (dt > 120u) dt = 120u;
    last_ms = ms;
    if (warp == 1 && ao_level == 0) { ap_kill++; all_stop(); warp = 2; gen_phase = 0; }
    if (warp == 2) {
        if (gen_step(6144u)) { planet_apply(next_planet); warp = 3; ap_level = 32767; next_auto = now_ms + 300u; }
    } else if (warp == 3 && ao_level > 30000) warp = 0;
    if (!warp && next_planet != cur_planet) { warp = 1; ap_level = 0; }   /* MV-SCENE-5: a scene asked for during the fade-in is not lost */
    if (warp != 2) {
        av_tick(dt);
        av_matrix_step(dt);
        weather(dt);
        autoplay();
        params_out();
    }
    mv_update(dt);
    particles(dt);
    planet_frame(dt);
}

/* LEDs: buttons lit (bits by Dinghy's BTN_ ids), keys sounding, keys glowing (the roots) */
KT_API void kt_leds(uint32_t *btn, uint32_t *keys, uint32_t *glow)
{
    const kt_scale_t *sc = &KT_SCALES[KT_PLANETS[cur_planet].scale];
    uint32_t b = 0, k = 0, g = 0;
    int i;
    for (i = 0; i < 14; i++) if (mv_state(W_BTN[i])) b |= 1u << i;   /* MV-CORE-6 */
    if (0) b |= 1u << 2;
    if (S.swell) b |= 1u << 4;
    if (S.pulse) b |= 1u << 10;
    if (S.perc) b |= 1u << 11;
    if (S.autoplay) b |= 1u << 12;
    if (S.hold) b |= 1u << 13;
    if (now_ms < flash_until) b |= 1u << 7;
    for (i = 0; i < NSEED; i++) if (sm[i].on && sm[i].key >= 0 && sm[i].key < 27) k |= 1u << sm[i].key;
    for (i = 0; i < 27; i += sc->len) g |= 1u << i;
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
static void shade_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t t)
{
    int32_t i, j;
    for (j = y; j < y + h; j++) {
        int32_t yy = j - ry0;
        if ((uint32_t)yy >= (uint32_t)rh) continue;
        for (i = x; i < x + w; i++) if ((uint32_t)i < 240u) rb[yy * 240 + i] = scale565(rb[yy * 240 + i], t);
    }
}
static int32_t text(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c, uint32_t alpha)
{
    if (y >= ry0 + rh || y + f->h <= ry0) {   /* not in this strip: just measure */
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

#define MV_PART 4
#include "mv_core6.h"
#include "world.h"
#undef MV_PART
KT_API void kt_render(uint16_t *buf, int y0, int h, int swap)
{
    const kt_planet_t *P = &KT_PLANETS[cur_planet];
    int32_t x, y, k;
    uint32_t warpdim = 256;
    rb = buf; ry0 = y0; rh = h;
    if (warp == 1) warpdim = 64u + (uint32_t)ao_level * 192u / 32767u;
    else if (warp == 2) warpdim = 64u;
    else if (warp == 3) warpdim = 64u + (uint32_t)ao_level * 192u / 32767u;
#if KT_PROFILE==5 || KT_PROFILE==6
    warpdim = 256u;   /* MV-MORPH-5: the pixel-exact morph carries the change; no dimming, so every pixel stays a native scene colour */
#endif
    /* the low-res layers, doubled: sky + planet, then the glow, smoothed */
    for (y = y0; y < y0 + h; y++) {
        int32_t ly = y >> 1, ly2 = ly + ((y & 1) && ly < LH - 1);
        uint16_t *row = buf + (y - y0) * 240;
        for (x = 0; x < 240; x++) {
            int32_t lx = x >> 1, lx2 = lx + ((x & 1) && lx < LW - 1), i = ly * LW + lx;
            uint32_t g = ((uint32_t)kt_glow[i] + kt_glow[ly * LW + lx2] + kt_glow[ly2 * LW + lx] + kt_glow[ly2 * LW + lx2]) >> 2;
            uint16_t c = kt_frame[i];
            if (S.lens == 2) c = scale565(c, 205); /* Spectral mode preserves subject contrast. */
            if (warpdim < 256u) c = scale565(c, warpdim);
            if (g) c = add565(c, kt_glut[kt_hue[i] * 32u + (g >> 3)]);
            row[x] = c;
        }
    }
    w_vec();                                    /* MV-CORE-6: this world's own full-resolution drawing */
#if 0   /* the shared K-Tea orbit/seed/ring vectors are retired: every world draws its own */
    /* vectors: rings, orbits, seeds, sparks */
    if (S.lens != 1 && !warp) {
        uint16_t acc = RGB565(P->gl1[0], P->gl1[1], P->gl1[2]);
        if (P->ring) {                              /* a planetary ring, tilted */
            for (k = 0; k < 96; k++) {
                uint32_t a = (uint32_t)k << 26 >> 0;
                int32_t c = kt_sine((uint32_t)k * 0x2AAAAAAu), s = kt_sine((uint32_t)k * 0x2AAAAAAu + 0x40000000u), rx = PR * 2 + 22;
                (void)a;
                if (s < 0 && (c * c >> 15) < 20000) continue;   /* behind the planet */
                pxadd(PCX * 2 + ((rx * c) >> 15), PCY * 2 + ((rx * 28 / 100 * s) >> 15), scale565(acc, 120));
            }
        }
        for (k = 0; k < NSEED; k++) {
            int32_t sx, sy, fr, a = ao_amp[k], r;
            uint16_t col;
            uint8_t cc[3];
            if (a < 300) continue;
            seed_xy(k, &sx, &sy, &fr);
            if (!fr) {                              /* behind the planet: hidden by it */
                int32_t dx = sx - PCX * 2, dy = sy - PCY * 2;
                if (dx * dx + dy * dy < PR * PR * 4) continue;
            }
            {
                uint32_t hh = (uint32_t)sm[k].deg * 256u / KT_SCALES[P->scale].len;
                if (hh < 128u) lerp3(P->gl0, P->gl1, hh * 2u, cc); else lerp3(P->gl1, P->gl2, (hh - 128u) * 2u, cc);
            }
            col = RGB565(cc[0], cc[1], cc[2]);
            r = 3 + (a >> 11);
            polygon(sx, sy, r, P->sides, ((uint32_t)sm[k].theta << 18) * 3u, scale565(col, 140u + (uint32_t)(a >> 8)));
            if (S.lens == 2) polygon(sx, sy, r + 6, P->sides, (uint32_t)sm[k].theta << 19, scale565(col, 70));
            pxadd(sx, sy, RGB565(255, 255, 255));
        }
        for (k = 0; k < NPART; k++) {               /* the freshest motes, crisp */
            part_t *p = &pt[k];
            if (!p->on || p->age > 1500u) continue;
            pxadd(p->x >> 7, p->y >> 7, scale565(kt_glut[p->hue * 32u + 31u], ((uint32_t)p->amp + 60u) * (1500u - p->age) / 1500u + 30u));
        }
    }
    /* Audio-domain overlays: every ring follows the actual synthesis graph.
     * - grain density creates a halo; voice count supplies points
     * - reverb sets radial spread; kick envelopes produce the low ring
     * These are cheap wireframe strokes, intentionally distinct from browser WebGL. */
    if (!warp && S.lens != 1) {
        uint32_t grains = ao_grain_count, voices = ao_voice_count;
        int32_t wetspread = (int32_t)ap_wet / 900;
        uint16_t lc = RGB565(P->gl0[0], P->gl0[1], P->gl0[2]);
        if (grains > 0) {
            int32_t radius = 48 + wetspread + (int32_t)grains / 2;
            polygon(PCX * 2, PCY * 2, radius, 48, now_ms * 16500u,
                    scale565(lc, 34u + (grains > 28u ? 28u : grains) * 3u));
        }
        if (ap_perc && a_kick_env > 180) {
            int32_t radius = 48 + (a_kick_env * 42 / 10500);
            polygon(PCX * 2, PCY * 2, radius, 40, 0,
                    scale565(RGB565(P->gl2[0], P->gl2[1], P->gl2[2]),
                             42u + (uint32_t)a_kick_env * 130u / 10500u));
        }
        if (voices > 0 && S.shimmer) {
            polygon(PCX * 2, PCY * 2, 82 + ((int32_t)voices * 2), 32,
                    now_ms * 12000u, scale565(RGB565(245, 245, 255), 42u + voices * 5u));
        }
    }
#endif
    /* quiet always-visible species identifier; readable even without a popup. */
    if (!help_on && now_ms >= splash_until && now_ms >= title_until) {
        text(10, 8, &FONT_S, P->name, RGB565(P->gl2[0], P->gl2[1], P->gl2[2]), 228);
        text(10, 194, &FONT_S, W_TITLE, RGB565(P->pl2[0], P->pl2[1], P->pl2[2]), 165);
    }
    /* words */
    if (now_ms < splash_until) {
        uint32_t a = splash_until - now_ms > 1500u ? 256u : (splash_until - now_ms) * 256u / 1500u;
        text_c(20, tw(&FONT_L, W_TITLE) > 232 ? &FONT_S : &FONT_L, W_TITLE, RGB565(255, 220, 200), a);
        text_c(56, &FONT_S, W_SUB, RGB565(255, 160, 180), a);
    } else if (now_ms < title_until) {
        const kt_planet_t *T = &KT_PLANETS[warp ? next_planet : cur_planet];
        uint32_t a = title_until - now_ms > 1200u ? 256u : (title_until - now_ms) * 256u / 1200u;
        text_c(8, &FONT_L, T->name, RGB565(T->gl2[0], T->gl2[1], T->gl2[2]), a);
        text_c(42, &FONT_S, T->mood, RGB565(T->pl2[0], T->pl2[1], T->pl2[2]), a * 3u / 4u);
    }
    if (popup_p >= 0 && now_ms < popup_until && !help_on) {
        char b[24];
        const char *nm = "";
        int v = -1, n;
        uint16_t col = RGB565(P->gl2[0], P->gl2[1], P->gl2[2]);
        shade_rect(0, 212, 240, 28, 90);
        if (popup_p >= 100) mv_popup_label(popup_p, &nm, &v);   /* MV-CORE-6 */
        else switch (popup_p) {
        case 10: nm = S.octave < 0 ? (S.octave == -2 ? "OCTAVE -2" : "OCTAVE -1") : S.octave ? (S.octave == 2 ? "OCTAVE +2" : "OCTAVE +1") : "OCTAVE 0"; break;
        case 11: nm = S.shimmer ? "SHIMMER ON" : "SHIMMER OFF"; break;
        case 12: nm = "MUTATED"; break;
        case 13: nm = S.swell ? "SLOW SWELL" : "QUICK TOUCH"; break;
        case 14: nm = S.pal == 0 ? "COLOURS: TRUE" : S.pal == 1 ? "COLOURS: TURNED" : S.pal == 2 ? "COLOURS: STRANGE" : "COLOURS: MOON"; break;
        case 15: nm = S.lens == 0 ? "LENS: ORRERY" : S.lens == 1 ? "LENS: TEXTURE" : "LENS: GEOMETRY"; break;
        case 16: nm = "SAVED"; break;
        case 17: nm = S.pulse ? "PULSE ON" : "PULSE OFF"; break;
        case 18: nm = S.autoplay ? "AUTO PLAYS" : "YOU PLAY"; break;
        case 19: nm = S.hold ? "HOLD: FROZEN" : "HOLD OFF"; break;
        case 20: nm = S.perc ? "DRUMS: ON" : "DRUMS: OFF"; break;
        case 21: nm = av_edit ? "PATCHBAY: EDIT" : "PATCHBAY: LIVE"; break;
        default: nm = mv_param_name(popup_p); v = S.p[popup_p]; break;
        }
        for (n = 0; nm[n] && n < 20; n++) b[n] = nm[n];
        b[n] = 0;
        text(8, 218, &FONT_S, b, col, 256);
        if (v >= 0) {
            int32_t bx = 110, bw = 120 * v / 127, yy;
            for (yy = 222; yy < 230; yy++) for (x = 0; x < 120; x++) px(bx + x, yy, x < bw ? col : RGB565(30, 30, 40));
        }
    }
    /* Hardware patchbay overlay: source -> destination, signed amount, 
       with an active-row indicator. Uses the same actual editable patch data. */
    if(av_edit && !help_on && now_ms >= splash_until){
        int i,n;
        char rowtxt[24];
        uint16_t highlight=RGB565(P->gl2[0],P->gl2[1],P->gl2[2]);
        shade_rect(4,99,232,112,110);
        text(10,103,&FONT_S,"PATCHBAY  EDIT : 6 ROUTES",highlight,255);
        for(i=0;i<6;i++){
            const av_edge_t *edge=av_edge(S.pal,i);
            const char *src=av_source_names[edge->source],*dst=av_target_names[edge->dest];
            int nrow=0,t;
            rowtxt[nrow++]=(i==(int)av_focus)?'>':' ';
            rowtxt[nrow++]=(char)('1'+i);rowtxt[nrow++]=' ';
            for(t=0;t<5;t++)rowtxt[nrow++]=src[t];
            rowtxt[nrow++]='>';
            for(t=0;t<5;t++)rowtxt[nrow++]=dst[t];
            rowtxt[nrow++]=' ';
            rowtxt[nrow++]=edge->amount<0?'-':'+';
            n=edge->amount<0?-(int)edge->amount:(int)edge->amount;
            rowtxt[nrow++]=(char)('0'+n/10);
            rowtxt[nrow++]=(char)('0'+n%10);
            rowtxt[nrow]=0;
            text(10,119+i*14,&FONT_S,rowtxt,highlight,i==(int)av_focus?255:160);
        }
    }
    if (help_on) {
        const char *const *H = W_HELP;           /* MV-CORE-6: this world's own manual */
        shade_rect(0, 0, 240, 240, 60);
        for (k = 0; k < 10; k++) text(10, 12 + k * 22, &FONT_S, H[k], RGB565(P->gl2[0], P->gl2[1], P->gl2[2]), 256);
    }
    if (swap) {
        uint32_t n = (uint32_t)h * 240u, i;
        for (i = 0; i < n; i++) buf[i] = (uint16_t)((buf[i] >> 8) | (buf[i] << 8));
    }
}
