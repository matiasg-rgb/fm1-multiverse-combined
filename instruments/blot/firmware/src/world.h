/* SPDX-License-Identifier: GPL-3.0-only */
/* ==================================================================================================================
 * WORLD 15 · BLOT — an ink-blot, static and vibration soundscape synth. The user's own twelve ink blots morph into one
 * another (each kept as a signed-distance field, so one shape flows into the next rather than cross-fading), ripple with
 * the vibration, swell on the low hits and throw droplets on the black keys; TV static rises with its knob; and
 * hundreds of tiny pixels (the TABULA particle fields) stream along the edges of the ink, scatter on hits, and on SWARM
 * gather into the TABULA forms.
 * Sound: VIBRATION (two saws through a breathing resonant band), GLASS (FM), HUM (beating sines), TAPE CHOIR
 * (triangles with wow); black keys INK DROP, STATIC, TAPE STOP, THUMP, SHIMMER, PAPER; a bed of static hiss, crackle
 * and a drone that beats; a tape echo.
 * ================================================================================================================== */
#if MV_PART == 1
#define W_OWN_WORLD 1
#define W_NO_GENERIC_GEOM 1
static volatile int32_t w15_mode, w15_vib = 6, w15_cut = 20000, w15_tape, w15_pulse, w15_static = 1500, w15_drone = 2600;
static volatile int32_t w15_e_d = 7000, w15_e_fb = 12000, w15_e_wet = 6000;
static volatile uint32_t w15_step = 7000u, w15_root_inc = 55u * 97391u;
static int16_t w15_eb[8192] KT_POOL;
static uint32_t w15_half, w15_nz = 0xC0FFEE11u, w15_clk, w15_sn, w15_ew, w15_lfo, w15_dph[3];
static int32_t w15_bed[2], w15_eo, w15_lp[2], w15_hp, w15_crk;
typedef struct { uint8_t type, var; } w15rq_t;
static w15rq_t w15_rq[8];
static volatile uint32_t w15_rq_head, w15_rq_tail;
static uint32_t w15_rnd(void) { w15_nz ^= w15_nz << 13; w15_nz ^= w15_nz >> 17; w15_nz ^= w15_nz << 5; return w15_nz; }
static int32_t w15_tri(uint32_t ph) { uint32_t t = ph >> 16; return t < 32768u ? (int32_t)t * 2 - 32768 : (int32_t)(65535u - t) * 2 - 32768; }
static void w_voice(wv_t *v, int32_t *l, int32_t *r)
{
    int32_t s, a, idx = (int32_t)(v - wv), mode = w15_mode;
    uint32_t inc;
    v->inc += (uint32_t)(((int32_t)v->tinc - (int32_t)v->inc) >> 3);
    v->ph[1] += 160000u + (uint32_t)w15_vib * 7000u;                /* the vibration: faster and deeper with ALG */
    inc = v->inc + (uint32_t)(((int32_t)(v->inc >> 12) * ((kt_sine(v->ph[1]) * w15_vib) >> 15)) >> 4);
    switch (mode) {
    case 0: {   /* VIBRATION: two saws a hair apart through a resonant band that breathes */
        int32_t c, f, hi;
        v->ph[0] += inc; v->ph[2] += inc + (inc >> 8);
        c = (((int32_t)(v->ph[0] >> 17) - 16384) + ((int32_t)(v->ph[2] >> 17) - 16384)) >> 1;
        v->ph[3] += 60000u;
        f = clampi((w15_cut >> 2) + (kt_sine(v->ph[3]) >> 3), 900, 12000);
        v->z[0] = clampi(v->z[0] + ((f * v->z[1]) >> 15), -60000, 60000); hi = c - v->z[0] - ((11000 * v->z[1]) >> 15); v->z[1] = clampi(v->z[1] + ((f * hi) >> 15), -60000, 60000);
        s = (v->z[1] >> 1) + (v->z[0] >> 2);
        break; }
    case 1: {   /* GLASS: a sine struck by its own 3.5x partner; the brightness falls away */
        int32_t e = 32767 - (int32_t)(v->t > 90000u ? 30000u : v->t * 30000u / 90000u);
        v->ph[0] += inc; v->ph[2] += inc * 7u / 2u;
        s = kt_sine(v->ph[0] + (uint32_t)(((kt_sine(v->ph[2]) * (e >> 3)) >> 12) << 17)) + (kt_sine(v->ph[0] * 2u) >> 3);
        s = (s * 3) >> 2;
        break; }
    case 2: {   /* HUM: two sines beating against each other, a little second and third */
        v->ph[0] += inc; v->ph[2] += inc + (inc >> 9) + 1500u;
        s = (kt_sine(v->ph[0]) >> 1) + (kt_sine(v->ph[2]) >> 1) + (kt_sine(v->ph[0] * 2u) >> 3) + (kt_sine(v->ph[0] * 3u) >> 4);
        s = (s * (22000 + (kt_sine(v->ph[1] >> 1) >> 2))) >> 15;
        break; }
    default: {  /* TAPE CHOIR: three triangles, the tape wowing under them */
        uint32_t w = (uint32_t)((int32_t)(inc >> 10) * (kt_sine(w15_lfo * 2u) >> 12));
        int32_t c;
        v->ph[0] += inc + w; v->ph[2] += inc + (inc >> 7) + w; v->ph[3] += inc - (inc >> 7) + w;
        c = (w15_tri(v->ph[0]) + w15_tri(v->ph[2]) + w15_tri(v->ph[3])) / 3;
        v->z[0] += ((c - v->z[0]) * (w15_cut >> 1)) >> 15;
        s = v->z[0];
        break; }
    }
    if (v->on) v->amp += (v->tgt - v->amp) >> (mode == 1 ? 2 : 7);
    else { v->amp -= (v->amp >> (mode == 1 ? 13 : 12)) + 1; if (v->amp < 0) v->amp = 0; }
    v->t++;
    a = (clamp16(s) * v->amp) >> 15;
    *l += (a * (idx & 1 ? 12000 : 20000)) >> 15; *r += (a * (idx & 1 ? 20000 : 12000)) >> 15;
}
static void w_hit_init(wh_t *h)
{
    uint32_t v = h->var & 15u;
    static const uint16_t HZ[10] = {700, 0, 520, 52, 2100, 0, 420, 48, 0, 1300};
    h->inc = ((uint32_t)HZ[h->type % 10u] + v * 23u) * 97391u; h->inc2 = h->inc;
}
static void w_hit(wh_t *h, int32_t *l, int32_t *r)
{
    int32_t s = 0, e = h->env, n;
    uint32_t t = h->t;
    n = (int32_t)(a_hrand() >> 17) - 16384;
    switch (h->type) {
    case 0: case 9:   /* INK DROP: a drip, the pitch running up as it falls in */
        h->ph += h->inc + t * (h->type == 9 ? 4200u : 2600u); s = kt_sine(h->ph); e -= (e >> 9) + 5; if (t > (h->type == 9 ? 5000u : 9000u)) e = 0;
        break;
    case 1: case 8:   /* STATIC: crackles, then hiss (a tick in the pulse) */
        if ((a_hrand() & 255u) < 26u) h->z1 = (a_hrand() & 1u) ? 26000 : -26000;
        h->z1 -= h->z1 >> 3; h->z2 += ((n - h->z2) * 9000) >> 15;
        s = h->z1 + ((n - h->z2) >> 1);
        if (h->type == 8) { e -= (e >> 6) + 40; } else { e -= (e >> 13) + 1; if (t > 22000u) e = 0; }
        break;
    case 2:     /* TAPE STOP: a tone running down to nothing */
        h->inc -= h->inc >> 11; h->ph += h->inc; s = ((int32_t)(h->ph >> 17) - 16384) + (kt_sine(h->ph) >> 1);
        h->z1 += ((s - h->z1) * 6000) >> 15; s = h->z1; if (t > 30000u) e -= (e >> 10) + 4;
        break;
    case 3: case 7:   /* THUMP: low, round (shorter in the pulse) */
        h->ph += h->inc + (uint32_t)(((uint64_t)h->inc * 3u * (uint32_t)e) >> 15); s = kt_sine(h->ph); e -= (e >> (h->type == 7 ? 9 : 11)) + 3;
        break;
    case 4: {   /* SHIMMER: four bells that do not agree */
        h->ph += h->inc; h->ph2 += h->inc * 3u / 2u + 9000u; h->z3 = (int32_t)((uint32_t)h->z3 + h->inc * 227u / 100u); h->z4 = (int32_t)((uint32_t)h->z4 + h->inc * 313u / 100u);
        s = (kt_sine(h->ph) + kt_sine(h->ph2) + kt_sine((uint32_t)h->z3) + kt_sine((uint32_t)h->z4)) >> 2; e -= (e >> 12) + 1; if (t > 90000u) e = 0;
        break; }
    case 5: {   /* PAPER: a sheet moving, noise through a band that walks */
        int32_t f = 2 * kt_sine((uint32_t)(900 + ((kt_sine(t * 2000u) + 32768) >> 5)) * 97391u), hi, g = t < 12000u ? (int32_t)t * 2 : 24000 - (int32_t)((t - 12000u) / 2u);
        if (g < 0) g = 0;
        h->z1 = clampi(h->z1 + ((f * h->z2) >> 15), -60000, 60000); hi = n - h->z1 - ((6000 * h->z2) >> 15); h->z2 = clampi(h->z2 + ((f * hi) >> 15), -60000, 60000);
        s = (h->z2 * g) >> 14; if (t > 60000u) e = 0;
        break; }
    default: {  /* the intro: one drop, then the ink blooms (a low swell) */
        int32_t bloom = t < 9000u ? 0 : t < 40000u ? (int32_t)(t - 9000u) * 26000 / 31000 : 26000 - (int32_t)((t - 40000u) / 6u);
        if (bloom < 0) bloom = 0;
        h->ph += h->inc + t * 2600u; h->ph2 += 55u * 97391u; h->z3 = (int32_t)((uint32_t)h->z3 + 55u * 97391u * 3u / 2u + 4000u);
        s = (t < 9000u ? (kt_sine(h->ph) * (int32_t)(9000u - t)) / 9000 : 0) + (((kt_sine(h->ph2) + (kt_sine((uint32_t)h->z3) >> 1)) * bloom) >> 15);
        if (t > 200000u) e = 0;
        break; }
    }
    if (e < 0) e = 0;
    h->env = e;
    if (!e && h->t > 64u) { h->on = 0; return; }
    s = (clamp16(s) * e) >> 15;
    if (h->type >= 7) s = (s * 3) >> 2;
    *l += (s * (20 + (h->var & 7) * 2)) >> 5; *r += (s * (34 - (h->var & 7) * 2)) >> 5;
}
static void w_fx(int32_t *x, int32_t *y)
{
    int32_t L = *x, R = *y;
    if (w15_rq_head != w15_rq_tail) { uint32_t i = w15_rq_tail & 7u; mv_hit_start(w15_rq[i].type, w15_rq[i].var); w15_rq_tail++; }
    if (w15_pulse && ++w15_clk >= w15_step) {                    /* PULSE: a slow heart of thump, crackle and drip */
        static const uint16_t P[3] = {0x0101, 0x4444, 0x0820};
        int k;
        w15_clk = 0; w15_sn = (w15_sn + 1u) & 15u;
        for (k = 0; k < 3; k++) if (P[k] >> w15_sn & 1u) mv_hit_start(7u + (uint32_t)k, w15_sn);
    }
    if ((w15_half ^= 1u) != 0u) {                                /* the bed: static hiss and crackle, a drone that beats */
        int32_t nz = (int32_t)(w15_rnd() >> 17) - 16384, d;
        w15_lfo += 900u;
        w15_hp += (nz - w15_hp) >> 2;                            /* hiss: the noise with its lows taken out */
        if ((w15_rnd() & 4095u) < (uint32_t)(w15_static >> 6)) w15_crk = (w15_rnd() & 1u) ? 20000 : -20000;
        w15_crk -= w15_crk >> 2;
        w15_dph[0] += w15_root_inc; w15_dph[1] += w15_root_inc + 2600u; w15_dph[2] += w15_root_inc * 3u / 2u;
        d = (kt_sine(w15_dph[0]) + kt_sine(w15_dph[1]) + (kt_sine(w15_dph[2]) >> 1)) >> 2;
        {   int32_t st = (((nz - w15_hp) >> 2) + w15_crk) * w15_static >> 15, dr = (d * w15_drone) >> 15;
            w15_bed[0] = st + dr; w15_bed[1] = st - (st >> 2) + dr; }
    }
    L += w15_bed[0]; R += w15_bed[1];
    w15_lp[0] += ((L - w15_lp[0]) * w15_cut) >> 15; w15_lp[1] += ((R - w15_lp[1]) * w15_cut) >> 15; L = w15_lp[0]; R = w15_lp[1];
    {   int32_t o, d = w15_e_d;
        if (w15_tape) d += kt_sine(w15_lfo * 3u) >> 8;            /* TAPE: the echo wows */
        w15_eb[w15_ew & 8191u] = (int16_t)clamp16(((L + R) >> 1) + ((w15_eo * w15_e_fb) >> 15));
        o = w15_eb[(w15_ew - (uint32_t)d) & 8191u]; w15_eo += (o - w15_eo) >> 1; w15_ew++;
        L += (w15_eo * w15_e_wet) >> 15; R -= (w15_eo * w15_e_wet) >> 16;
    }
    *x = clamp16(L); *y = clamp16(R);
}

#elif MV_PART == 2
#include "blot_assets.h"
static const char W_TITLE[] = "BLOT", W_SUB[] = "WHAT DO YOU SEE?";
static const uint8_t W_BTN[14] = {A_OCT_DN, A_OCT_UP, A_W1, A_W2, A_W3, A_W5, A_PATCH, A_SAY, A_HELP, A_SAVE, A_W6, A_W0, A_W4, A_HOLD};
static const char *const W_ACT_NAME[A_N] = {"DOWN", "UP", "SHIMMER", "WIRING", "SWELL", "BANK", "FOCUS", "GLOW",
    "HOW IT WORKS", "SAVED", "PULSE", "DRUMS", "DRIFT", "SUSTAIN", "BLOT!", "PULSE", "TAPE", "MIRROR", "SPLATTER", "NEXT BLOT", "SWARM", "NEGATIVE", ""};
static const uint8_t W_KNOB_P[6] = {P_DENS, P_SPACE, P_TONE, P_SIZE, P_DRIFT, P_SCAT};
static const char *const W_KNOB_NAME[6] = {"MORPH", "STATIC", "TONE", "PIXELS", "ECHO", "VIBRATION"};
static const char *const W_HELP[10] = {"K1 MORPH   K2 STATIC", "K3 TONE    K4 PIXELS", "SEL ECHO   ALG VIBRATION", "PRESETS: 8 PLATES",
    "BLACK KEYS: DROP STATIC", " TAPE STOP THUMP SHIMMER PAPER", "FX TAPE  SCL MIRROR", "ENV SPLATTER LFO SWARM", "ARP NEGATIVE SEQ PULSE",
    "PLAY NEXT BLOT  GLO NAME"};
static const vx_seg_t W15_SAY[] = {   /* "BLOT", whispered into the static, then sung low */
    {  30,  300,  800, 2300,  40, 20, 10, 140,  0, 0, 0 }, {  90,  360, 1100, 2600, 200,120, 60, 220,  0, 0, 0 },
    { 520,  600, 1000, 2500, 255,170, 70, 255,  0, 0, -2 }, {  60, 1800, 2900, 3400,  40, 60, 90,   0,200, 0, -2 },
};
static const char *const W15_SEE[12] = {"TWO FACES", "SMOKE AND A MOON", "A FIRE DANCER", "THE EYE AND THE CUP", "A BIRD IN THE RING", "THE OPEN SHELL",
    "THE CROWN", "A RIVER", "TWO WHO PART", "THE DANCER", "THE TOTEM", "THE OCTOPUS"};
static const uint8_t W15_SEQ[8][3] = {{0, 8, 10}, {3, 6, 10}, {9, 2, 7}, {11, 10, 3}, {5, 4, 1}, {4, 1, 5}, {8, 7, 2}, {10, 5, 0}};
static int8_t w15_flag[7] = {0, 0, 0, 1, 0, 0, 0};                /* PULSE TAPE MIRROR SPLATTER (NEXT) SWARM NEGATIVE */
static uint32_t w15_next_req, w15_next_seen;
static int w_transpose(void) { return 0; }
static void w_note_on(wv_t *v) { v->z[0] = v->z[1] = 0; if (w15_mode == 1) v->t = 0; }
static void w_phrase(int which) { (void)which; ap_vx_tab = W15_SAY; ap_vx_n = sizeof W15_SAY / sizeof W15_SAY[0]; ap_vx_style = 3; ap_vx_fs = 250; ap_vx_base = 50; ap_vx_harm = 1; }
static uint16_t w_bk_pattern(uint32_t b) { static const uint16_t P[6] = {0x0101, 0x1010, 0x0004, 0x1111, 0x0040, 0x0400}; return P[b % 6u]; }
static void w15_req(int type, int var) { uint32_t h = w15_rq_head; if (h - w15_rq_tail < 8u) { w15_rq[h & 7u].type = (uint8_t)type; w15_rq[h & 7u].var = (uint8_t)var; w15_rq_head = h + 1u; } }
static int w15_on(int i)
{
    int sc = cur_planet < 0 ? 0 : cur_planet;
    if (i == 5 && sc == 7 && w15_flag[5] == 0) return 1;                 /* TABULA swarms by itself */
    if (i == 6 && sc == 2 && w15_flag[6] == 0) return 1;                 /* the dancer is white on black */
    return w15_flag[i] > 0;
}
static void w_action(int i) { if (i == 4) { w15_next_req++; return; } if (i < 7) w15_flag[i] = (int8_t)(w15_on(i) ? -1 : 1); }
static int w_action_state(int i) { return i == 4 || i > 6 ? -1 : w15_on(i); }
static void w_params(void)
{
    int sc = cur_planet < 0 ? 0 : cur_planet;
    int32_t tone = S.p[P_TONE], echo = S.p[P_DRIFT], vib = S.p[P_SCAT], stat = S.p[P_SPACE];
    static const uint8_t MODE[8] = {0, 1, 0, 2, 1, 3, 2, 3};
    w15_mode = MODE[sc];
    w15_vib = 1 + vib / 8;
    w15_cut = clampi(5000 + tone * 220, 5000, 32767);
    w15_static = 400 + stat * 90 + (sc == 6 ? 3000 : 0);
    w15_drone = 1800 + (sc == 3 || sc == 6 ? 1200 : 0);
    w15_tape = w15_on(1); w15_pulse = w15_on(0);
    w15_step = (uint32_t)(KT_FS * 60u / (4u * 76u));
    w15_e_d = 3000 + echo * 38; w15_e_fb = 4000 + echo * 150; w15_e_wet = 1500 + echo * 95;
    w15_root_inc = mv_inc((int)KT_PLANETS[sc].root - 24);
    ap_bk_period = (uint32_t)(KT_FS * 60u / (4u * 76u));
    ap_bk_types = 6u; ap_wv_gain = w15_mode == 0 ? 19000 : 22000; ap_hit_gain = 21000;
}
/* ---------------------------------------------------------------- the ink (main side): a field, morphing; droplets; the pixels */
#define W15_N 640
static uint8_t w15_F[LN];                                          /* this frame's ink field, 120x120: 128 is the edge */
static int16_t w15_px[W15_N], w15_py[W15_N], w15_vx[W15_N], w15_vy[W15_N];   /* the tiny pixels, 1/16 px on the 240 screen */
static unsigned w15_m_remainder;
static int w15_from, w15_to, w15_seq, w15_m = 256, w15_swell, w15_last_sc = -1, w15_lvl, w15_shape, w15_kick, w15_spark;
static uint32_t w15_land_t, w15_intro, w15_hold_t, w15_static_t;
typedef struct { int16_t x, y, r; uint16_t age; } w15d_t;
static w15d_t w15_drop[8];
static void w15_splash(int x, int y, int r) { int i; for (i = 0; i < 8; i++) if (w15_drop[i].age >= 2400u || !w15_drop[i].r) break; if (i == 8) i = (int)(m_rand() & 7u); w15_drop[i].x = (int16_t)x; w15_drop[i].y = (int16_t)y; w15_drop[i].r = (int16_t)r; w15_drop[i].age = 0; }
static void w15_next(void) { int sc = cur_planet & 7; w15_seq = (w15_seq + 1) % 3; w15_from = w15_to; w15_to = W15_SEQ[sc][w15_seq]; w15_m = 0; w15_m_remainder = 0; }
static void w_update(uint32_t dt)
{
    int type, var, amp, k, sc = cur_planet < 0 ? 0 : cur_planet, n, steps;
    uint32_t t = now_ms;
    if (mv_say_at == 900u) mv_say_at = 3400u;
    if (!w15_intro && t > 100u) {                                  /* the intro: the pixels start at the edges of the screen */
        w15_req(6, 0); w15_intro = 1;
        for (k = 0; k < W15_N; k++) { uint32_t h = kt_hash((uint32_t)k * 2654435761u); int side = (int)(h & 3u), p = (int)((h >> 4) % 240u);
            w15_px[k] = (int16_t)(16 * (side == 0 ? 0 : side == 1 ? 239 : p)); w15_py[k] = (int16_t)(16 * (side == 2 ? 0 : side == 3 ? 239 : p)); w15_vx[k] = w15_vy[k] = 0; }
        w15_from = w15_to = W15_SEQ[0][0];
    }
    if (sc != w15_last_sc) { if (w15_last_sc >= 0) { w15_from = w15_to; w15_to = W15_SEQ[sc][0]; w15_seq = 0; w15_m = 0; w15_m_remainder = 0; } w15_last_sc = sc; }
    if (w15_next_req != w15_next_seen) { w15_next_seen = w15_next_req; w15_next(); w15_req(5, 3); }
    while (mv_take_event(&type, &var, &amp)) {                     /* what the black keys do to the ink */
        if (type >= 6) { if (type == 7) w15_swell = clampi(w15_swell + 8, 0, 40); continue; }
        switch (type) {
        case 0: if (w15_on(3)) { int r1 = (int)(m_rand() % 80u), r2 = (int)(m_rand() % 80u); w15_splash(20 + r1, 20 + r2, 3 + (int)(m_rand() % 5u)); } w15_kick += 40; break;   /* DROP */
        case 1: w15_static_t = t; break;                                                                         /* STATIC: a burst of snow */
        case 2: w15_hold_t = t; break;                                                                           /* TAPE STOP: the ink slows, sags */
        case 3: w15_swell = clampi(w15_swell + 24, 0, 40); w15_kick += 90; break;                               /* THUMP: the ink swells */
        case 4: w15_spark = 255; break;                                                                          /* SHIMMER: the pixels light */
        default: if (w15_m >= 256) w15_next(); break;                                                           /* PAPER: turn to the next blot */
        }
        if (w15_on(3) && type != 1) { int r1 = (int)(m_rand() % 100u), r2 = (int)(m_rand() % 100u); w15_splash(10 + r1, 10 + r2, 2 + (int)(m_rand() % 3u)); }
    }
    if (t > 1600u) {                                              /* the morph: K1 sets the pace; it lands, rests, moves on */
        int speed = 1 + S.p[P_DENS] / 12;
        if (t - w15_hold_t < 700u) speed = 0;
        if (w15_m < 256 && speed > 0) {
            unsigned advance = (unsigned)(speed + 1) * dt + w15_m_remainder;
            w15_m_remainder = advance % 16u;
            w15_m += (int)(advance / 16u);
            if (w15_m >= 256) { w15_m = 256; w15_land_t = t; }
        }
        else if (w15_m >= 256 && S.p[P_DENS] > 4 && t - w15_land_t > 9000u - (uint32_t)S.p[P_DENS] * 55u) w15_next();
    }
    for (k = 0; k < 8; k++) if (w15_drop[k].r && w15_drop[k].age < 2400u) w15_drop[k].age = (uint16_t)(w15_drop[k].age + dt);
    if (w15_swell > 0) w15_swell -= (int)(dt / 30u) + 1; if (w15_swell < 0) w15_swell = 0;
    w15_spark = w15_spark > (int)(dt / 3u) ? w15_spark - (int)(dt / 3u) : 0;
    w15_lvl = clampi(mv_wv_level() + mv_hit_level(), 0, 255);
    /* ---- the tiny pixels: they run along the edges of the ink, scatter on hits, gather on SWARM */
    n = 160 + S.p[P_SIZE] * (W15_N - 160) / 127; if (n > W15_N) n = W15_N;
    steps = (int)(dt / 16u); if (steps < 1) steps = 1; if (steps > 3) steps = 3;
    w15_shape = (int)((t / 12000u) % 3u);
    {   int swarm = w15_on(5) || t < 3600u, kick = w15_kick, jit = 1 + av_high / 24 + w15_lvl / 64;
        w15_kick = 0;
        while (steps--) for (k = 0; k < n; k++) {
            int x = w15_px[k] >> 4, y = w15_py[k] >> 4, ax = 0, ay = 0;
            uint32_t h = kt_hash((uint32_t)k * 2246822519u + t / 50u);
            if (swarm) {                                          /* gather into a TABULA form */
                const uint8_t *P = W15_PTS[t < 3600u ? 0 : w15_shape][k];
                ax = ((int)P[0] * 16 - w15_px[k]) >> 5; ay = ((int)P[1] * 16 - w15_py[k]) >> 5;
            } else {                                              /* follow the edge of the ink: pulled to it, then along it */
                int lx = clampi(x >> 1, 1, LW - 2), ly = clampi(y >> 1, 1, LH - 2), f = w15_F[ly * LW + lx] - 128;
                int gx = w15_F[ly * LW + lx + 1] - w15_F[ly * LW + lx - 1], gy = w15_F[(ly + 1) * LW + lx] - w15_F[(ly - 1) * LW + lx];
                ax = (-f * gx) >> 6; ay = (-f * gy) >> 6;
                ax += ((k & 1) ? -gy : gy) * 3; ay += ((k & 1) ? gx : -gx) * 3;
                if (gx == 0 && gy == 0) { if (f < 0) { ax = (120 * 16 - w15_px[k]) >> 6; ay = (120 * 16 - w15_py[k]) >> 6; } else { ax = (int)(h >> 8 & 31u) - 16; ay = (int)(h >> 13 & 31u) - 16; } }   /* far out on the paper: drift in; deep in the ink: wander */
            }
            ax += (int)(h & 15u) * jit / 4 - 2 * jit; ay += (int)((h >> 4) & 15u) * jit / 4 - 2 * jit;
            if (kick) { int dx = w15_px[k] - 120 * 16, dy = w15_py[k] - 120 * 16; ax += (dx * kick) >> 11; ay += (dy * kick) >> 11; }
            w15_vx[k] = (int16_t)clampi(((w15_vx[k] * 7) >> 3) + ax, -160, 160); w15_vy[k] = (int16_t)clampi(((w15_vy[k] * 7) >> 3) + ay, -160, 160);
            w15_px[k] = (int16_t)clampi(w15_px[k] + w15_vx[k], 0, 239 * 16); w15_py[k] = (int16_t)clampi(w15_py[k] + w15_vy[k], 0, 239 * 16);
            kick = kick * 15 / 16;
        }
    }
}
static void w_paint(void)                                          /* low-res: the field of the ink, morphing, rippling, splashed */
{
    const kt_planet_t *P = &KT_PLANETS[cur_planet & 7];
    static int8_t rx[LH];
    int x, y, k, m = w15_m, mir = w15_on(2), vib = S.p[P_SCAT], sw = w15_swell / 3 + w15_lvl / 64;
    const uint8_t *A = W15_BLOT[w15_from], *B = W15_BLOT[w15_to];
    uint32_t t = now_ms;
    uint16_t paper = RGB565(P->sky0[0], P->sky0[1], P->sky0[2]);
    if (t < 1300u) { m = 0; A = B = W15_BLOT[W15_SEQ[0][0]]; }
    for (y = 0; y < LH; y++) rx[y] = (int8_t)(((kt_sine(t * (40000u + (uint32_t)vib * 900u) + (uint32_t)y * 60000000u) * (1 + vib / 22 + w15_lvl / 48)) >> 15) + (sc_snap[0][y] * (vib / 32 + 1)) / 32768);
    for (y = 0; y < LH; y++) {
        int sy = clampi(y * 4 / 5, 0, 95);
        uint8_t *f = w15_F + y * LW;
        int width = mir ? LW / 2 : LW;
        for (x = 0; x < width; x++) {
            int sx = clampi(x * 4 / 5 + rx[y], 0, 95), j = sy * 96 + sx;
            int v = A[j] + (((int)B[j] - (int)A[j]) * m >> 8) + sw;
            f[x] = (uint8_t)(v > 255 ? 255 : v);
            if (mir) f[LW - 1 - x] = f[x];
        }
    }
    if (t < 2900u) {                                              /* the intro: one drop falls; where it lands the ink blooms */
        int bloom = t < 1300u ? -255 : (int)(t - 1300u) * 255 / 1600 - 255, dy = t < 1300u ? (int)(t * 60u / 1300u) : 60;
        for (k = 0; k < LN; k++) { int v = w15_F[k] + bloom; w15_F[k] = (uint8_t)(v < 0 ? 0 : v); }
        if (t < 1300u) for (y = dy - 4; y <= dy + 4; y++) for (x = 56; x <= 64; x++) if (y >= 0 && (x - 60) * (x - 60) + (y - dy) * (y - dy) * 2 < 18) w15_F[y * LW + x] = 255;
    }
    for (k = 0; k < 8; k++) {                                     /* droplets: little discs of ink that dry (fade) */
        w15d_t *d = &w15_drop[k];
        int r, x0, y0, life;
        if (!d->r || d->age >= 2400u) continue;
        life = 2400 - d->age; r = d->r;
        for (y0 = d->y - r - 3; y0 <= d->y + r + 3; y0++) for (x0 = d->x - r - 3; x0 <= d->x + r + 3; x0++) {
            int dx = x0 - d->x, dy2 = y0 - d->y, v;
            if ((unsigned)x0 >= LW || (unsigned)y0 >= LH) continue;
            v = 128 + (r * r - dx * dx - dy2 * dy2) * 4 * life / 2400;
            if (v > w15_F[y0 * LW + x0]) w15_F[y0 * LW + x0] = (uint8_t)clampi(v, 0, 255);
            if (mir) { int xm = LW - 1 - x0; if (v > w15_F[y0 * LW + xm]) w15_F[y0 * LW + xm] = (uint8_t)clampi(v, 0, 255); }
        }
    }
    for (k = 0; k < LN; k++) kt_frame[k] = paper;
}
static void w_overlay(void) { }

#elif MV_PART == 4
static void w15_title(uint32_t a)                                /* BLOT: wet black letters, mirrored below as if folded */
{
    const kt_planet_t *P = &KT_PLANETS[cur_planet & 7];
    uint16_t ink = RGB565(P->sky1[0], P->sky1[1], P->sky1[2]);
    uint32_t t = now_ms;
    int wob = kt_sine(t * 300000u) >> 14;
    if (t < 2900u) return;
    uint16_t paper = RGB565(P->sky0[0], P->sky0[1], P->sky0[2]);
    int x = (240 - tw(&FONT_L, W_TITLE)) / 2;
    text(x - 2, 20 + wob, &FONT_L, W_TITLE, paper, a); text(x + 2, 20 + wob, &FONT_L, W_TITLE, paper, a); text(x, 18 + wob, &FONT_L, W_TITLE, paper, a); text(x, 22 + wob, &FONT_L, W_TITLE, paper, a);
    text(x, 20 + wob, &FONT_L, W_TITLE, ink, a);
}
static uint32_t w15_rng = 0x2545F491u;
static void w_vec(void)
{
    const kt_planet_t *P = &KT_PLANETS[cur_planet & 7];
    int x, y, k, sc = cur_planet & 7, neg = w15_on(6), grain = 10 + w15_lvl / 24, st;
    uint32_t t = now_ms, gofs = (t / 90u) & 63u;
    uint16_t paper = RGB565(P->sky0[0], P->sky0[1], P->sky0[2]), ink = RGB565(P->sky1[0], P->sky1[1], P->sky1[2]), tmp, edge;
    uint16_t pc[4];
    if (warp == 2) return;
    if (neg) { tmp = paper; paper = ink; ink = tmp; }
    edge = mix565(paper, ink, 150u);
    st = S.p[P_SPACE] * 2 / 3 + (t - w15_static_t < 400u ? 120 : 0);   /* how much snow, 0..~200 per 256 */
    for (y = ry0; y < ry0 + rh; y++) {                            /* the ink, at full resolution: the field smoothed, grained, thresholded */
        uint16_t *p = rb + (y - ry0) * 240;
        int ly = y >> 1, ly2 = ly + ((y & 1) && ly < LH - 1);
        const uint8_t *f0 = w15_F + ly * LW, *f1 = w15_F + ly2 * LW, *g = W15_GRAIN + (y & 63) * 64;
        for (x = 0; x < 240; x++) {
            int lx = x >> 1, lx2 = lx + ((x & 1) && lx < LW - 1), v = (f0[lx] + f0[lx2] + f1[lx] + f1[lx2]) >> 2, gr = g[(x + (int)gofs) & 63], q = v + (((gr - 128) * grain) >> 8);
            uint16_t c = q >= 128 ? ink : paper;
            if (q >= 126 && q < 130) c = edge;                    /* a soft bleed at the edge */
            if (v > 190 && gr > 248) c = mix565(ink, paper, 120u);   /* specks inside the ink, like the print */
            if (sc == 6 && q >= 128) { w15_rng = w15_rng * 1664525u + 1013904223u; c = RGB565(w15_rng >> 24, w15_rng >> 24, (w15_rng >> 24) + 0u); }   /* STATIC: the ink is snow */
            else if (st) { w15_rng = w15_rng * 1664525u + 1013904223u; if ((int)(w15_rng >> 24) < st / 6) { uint32_t gg = (w15_rng >> 8) & 255u; c = RGB565(gg, gg, gg); } }
            p[x] = c;
        }
    }
    {   /* the tiny pixels: TABULA blue and orange; brighter when they are lit */
        uint32_t sp = (uint32_t)w15_spark;
        int dark = (((paper >> 11) & 31) * 2 + ((paper >> 5) & 63) + (paper & 31) * 2) < 100;
        pc[0] = dark ? RGB565(90, 150, 240) : RGB565(26, 62, 128); pc[1] = dark ? RGB565(140, 190, 255) : RGB565(64, 110, 184);
        pc[2] = dark ? RGB565(255, 170, 90) : RGB565(214, 136, 76); pc[3] = RGB565(P->pl0[0], P->pl0[1], P->pl0[2]);
        {   int n = 160 + S.p[P_SIZE] * (W15_N - 160) / 127;
            if (n > W15_N) n = W15_N;
            for (k = 0; k < n; k++) {
                int px0 = w15_px[k] >> 4, py0 = w15_py[k] >> 4, cl = t < 3600u || w15_on(5) ? W15_PTS[t < 3600u ? 0 : w15_shape][k][2] : (k & 3);
                uint16_t c = cl < 3 ? pc[cl] : pc[3];
                if (sp) c = mix565(c, RGB565(255, 255, 255), sp);
                px(px0, py0, c);
                if ((k & 7) == 0) px(px0 + 1, py0, c);            /* a few are two pixels wide */
            }
        }
    }
    if (t > 5200u && w15_m >= 256 && t - w15_land_t < 2600u) {    /* what do you see? the blot's name, quietly */
        uint32_t a = t - w15_land_t < 2000u ? 220u : (2600u - (t - w15_land_t)) * 220u / 600u;
        const char *caption = W15_SEE[w15_to];
        int left = (240 - tw(&FONT_S, caption)) / 2;
        text(left - 1, 202, &FONT_S, caption, paper, a);
        text(left + 1, 202, &FONT_S, caption, paper, a);
        text_c(202, &FONT_S, caption, ink, a);
        uint8_t tint = (uint8_t)(a * 3u / 4u);
        for (k = 0; k < 3; k++) {
            uint16_t register_ink = mix565(paper, pc[k], tint);
            px(left - 9 - k * 3, 205, register_ink);
            px(239 - left + 9 + k * 3, 205, register_ink);
        }
    }
}
#endif
