/* SPDX-License-Identifier: GPL-3.0-only */
/* ==================================================================================================================
 * WORLD 07 · MELT WITH MIAMI — a groovebox whose picture is pure abstraction: eight liquid fields (plasma, metaballs,
 * moire rings, flow stripes, cells, a kaleidoscope, chrome, interference) that melt into one another, never a figure.
 * Sound: a wavefolded sine lead that melts (its pitch slides down as it fades; MELT sets how far), a chorus twin, over
 * the planet bed and the user's own track micrograins. Black keys: a groovebox kit of its own: an 808 boom, a rim, a
 * shaker, a snap, a pitched tom, and VOX CHOPS cut live from the user's own track for the scene. FX: tape melt (a
 * varispeed delay that sags), heat shimmer.
 * Picture: the field is computed per pixel from two scene recipes and a morph amount; the bass warps it, the mids turn
 * it, every hit sends a ripple, and the live waveform is a mirrored kaleidoscopic trace on top.
 * ================================================================================================================== */
#if MV_PART == 1
#include "melt_groove_data.h"
#define W_OWN_WORLD 1
#define W_NO_GENERIC_GEOM 1
static volatile int32_t w7_fold = 12000, w7_melt = 20, w7_heat, w7_mdepth = 0;
static volatile uint32_t w7_scene;
static int16_t w7_buf[2][2048] KT_POOL;
static uint32_t w7_w, w7_lfo;
/* Cycle 7: time-quantized, track-derived 16-step accents.  Data measured from source recordings,
 * not MIDI stems. No heap; the audio thread owns the sequencer state. */
#define W7_MINUTE_SAMPLES (KT_FS * 60u)
static volatile uint32_t w7_step_rate = 4u * 120u;
static volatile uint32_t w7_beat_env;
static uint32_t w7_groove_clock;
static uint8_t w7_groove_step = 15u, w7_last_scene = 255u;
static void w7_groove_tick(void)
{
    uint32_t scene = w7_scene & 7u, ch;
    if (w7_beat_env) w7_beat_env -= (w7_beat_env >> 12) + 1u;
    /* Existing spectral/VJ telemetry follows the new drums as well. */
    if (a_kick_env) a_kick_env -= (a_kick_env >> 10) + 1;
    if (a_snare_env) a_snare_env -= (a_snare_env >> 9) + 1;
    if (a_hat_env) a_hat_env -= (a_hat_env >> 7) + 1;
    if (scene != w7_last_scene) { w7_last_scene = (uint8_t)scene; w7_groove_step = 15u; w7_groove_clock = 0; }
    if (!ap_perc) return;
    w7_groove_clock += w7_step_rate;
    if (w7_groove_clock < W7_MINUTE_SAMPLES) return;
    w7_groove_clock -= W7_MINUTE_SAMPLES;
    w7_groove_step = (uint8_t)((w7_groove_step + 1u) & 15u);
    w7_beat_env = 28000u;
    for (ch = 0; ch < 3u; ++ch)
        if (MELT_GROOVE_MASK[scene][ch] & (uint16_t)(1u << w7_groove_step)) {
            mv_hit_start(ch, (uint32_t)(w7_groove_step + 3u * ch));
            if (ch == 0u) a_kick_env = 10500;
            else if (ch == 1u) a_snare_env = 5500;
            else a_hat_env = 2500;
        }
    /* Musical micro-slice accents are also taken from the recording, not synthesized kit samples.
     * Every fourth 16th, use a fresh slice to keep the groove connected to its own track. */
    if ((w7_groove_step & 3u) == 0u) mv_hit_start(5u, w7_groove_step);
}
static void w_voice(wv_t *v, int32_t *l, int32_t *r)
{
    int32_t s, s2, a, fold;
    if (!v->on && v->amp) v->inc -= (v->inc >> 16) * (uint32_t)w7_melt / 8u;           /* the melt: the pitch sags as it fades */
    else v->inc = v->tinc;
    v->ph[0] += v->inc; v->ph[1] += v->inc + (v->inc >> 8);
    /* Q15 unity plus drive. The residual product stays within int32_t at maximum drive. */
    fold = w7_fold-1;
    s = kt_sine(v->ph[0]); s2 = kt_sine(v->ph[1]);
    s += (s * fold) >> 15; s2 += (s2 * fold) >> 15;
    while (s > 26000 || s < -26000) s = s > 0 ? 52000 - s : -52000 - s;            /* the wavefolder */
    while (s2 > 26000 || s2 < -26000) s2 = s2 > 0 ? 52000 - s2 : -52000 - s2;
    v->z[0] += ((s - v->z[0]) * 14000) >> 15; v->z[1] += ((s2 - v->z[1]) * 14000) >> 15;
    if (v->on) v->amp += (v->tgt - v->amp) >> 7; else { v->amp -= (v->amp >> 12) + 1; if (v->amp < 0) v->amp = 0; }
    v->t++;
    a = v->amp;
    *l += (v->z[0] * a) >> 15; *r += (v->z[1] * a) >> 15;
}
static void w_hit_init(wh_t *h)
{
    static const uint16_t BASE[6] = {55, 1800, 0, 0, 110, 0};
    h->inc = ((uint32_t)BASE[h->type] + h->var * 9u) * 97391u;
    h->inc2 = w7_scene & 7u;                       /* keep the original scene throughout a chop */
    h->ph2 = (kt_hash(h->var * 7919u + a_hrng) % (MELT_MOTIF_LEN - 2200u));                  /* where the vox chop starts */
}
static void w_hit(wh_t *h, int32_t *l, int32_t *r)
{
    int32_t s = 0, e = h->env, n;
    a_hrng ^= a_hrng << 13; a_hrng ^= a_hrng >> 17; a_hrng ^= a_hrng << 5;
    n = (int32_t)(a_hrng >> 17) - 16384;
    switch (h->type) {
    case 0: h->inc -= h->inc >> 13; h->ph += h->inc; s = kt_sine(h->ph); s = s + (s >> 1); e -= (e >> 13) + 1; break;                                      /* 808 BOOM */
    case 1: h->ph += h->inc; s = kt_sine(h->ph) + (n >> 2); e -= (e >> 7) + 8; break;                                                                    /* RIM */
    case 2: h->z1 += ((n - h->z1) * 24000) >> 15; s = n - h->z1; e = h->t < 800u ? (int32_t)h->t * 40 : e - (e >> 9) - 2; break;                          /* SHAKER */
    case 3: h->z1 += ((n - h->z1) * 16000) >> 15; s = (n - h->z1) * 2; e -= (e >> 8) + 4; break;                                                          /* SNAP */
    case 4: h->inc -= h->inc >> 12; h->ph += h->inc; s = kt_sine(h->ph) + (kt_sine(h->ph * 2u) >> 2); e -= (e >> 11) + 1; break;                        /* TOM */
    default: { uint32_t p = h->ph2 + (h->t >> 2);
        if (p >= MELT_MOTIF_LEN) { e = 0; s = 0; }
        else { s = (int32_t)MELT_MOTIF[h->inc2][p] * 170;
               e = h->t < 1000u ? (int32_t)h->t * 30 : e - (e >> 13) - 2; }
    }   /* Recording-derived short source-motif chop */
    }
    if (e < 0) e = 0;
    h->env = e;
    if (!e && h->t > 64u) { h->on = 0; return; }
    s = (clamp16(s) * e) >> 15;
    if (h->type == 2) { *l += s >> 1; *r += s; } else if (h->type == 1) { *l += s; *r += s >> 1; } else { *l += s; *r += s; }
}
static void w_fx(int32_t *x, int32_t *y)
{
    uint32_t d, rd;
    w7_groove_tick();
    int32_t el, er;
    w7_lfo += 2200u + (uint32_t)w7_heat * 120u;
    d = 600u + (uint32_t)((kt_sine(w7_lfo) + 32768) >> 7) * (uint32_t)(4 + w7_mdepth) / 8u;   /* tape melt: a sagging varispeed */
    if (d > 2000u) d = 2000u;
    rd = (w7_w - d) & 2047u; el = w7_buf[0][rd]; er = w7_buf[1][rd];
    w7_buf[0][w7_w & 2047u] = (int16_t)clamp16(*x + (er >> 2)); w7_buf[1][w7_w & 2047u] = (int16_t)clamp16(*y + (el >> 2)); w7_w++;
    *x = clamp16(*x + ((el * (9000 + w7_mdepth * 80)) >> 15)); *y = clamp16(*y + ((er * (9000 + w7_mdepth * 80)) >> 15));
}

#elif MV_PART == 2
static const char W_TITLE[] = "MELT WITH MIAMI", W_SUB[] = "LIQUID GROOVEBOX";
static const uint8_t W_BTN[14] = {A_OCT_DN, A_OCT_UP, A_W0, A_W2, A_SWELL, A_W1, A_PATCH, A_SAY, A_HELP, A_SAVE, A_W4, A_DRUMS, A_HOLD, A_AUTO};
static const char *const W_ACT_NAME[A_N] = {"SUB", "HIGH", "GLITTER", "ROUTING", "SLOW MELT", "BANK", "FOCUS", "FLASHBULB",
    "SET LIST", "SAVED", "STROBE PULSE", "GROOVE", "AUTO VJ", "FREEZE FRAME", "MELT WITH MIAMI", "HEATWAVE", "LIQUIFY", "NEON", "SUNSET", "VOX CHOPS", "", "", ""};
static const uint8_t W_KNOB_P[6] = {P_SCAT, P_DENS, P_DRIFT, P_SIZE, P_SPACE, P_TONE};
static const char *const W_KNOB_NAME[6] = {"DRIVE", "GRAINS", "MELT", "PULSE", "SPACE", "TONE"};
static const char *const W_HELP[10] = {"K1 DRIVE    K2 GRAINS", "K3 MELT     K4 PULSE", "SEL SPACE   ALG TONE", "PRESETS: 8 TRACKS",
    "BLACK KEYS: GROOVE KIT", "+ SOURCE CHOPS FROM TRACK", "FX HEATWAVE LFO LIQUIFY", "SCL NEON  ARP VOX CHOPS", "PLAY FREEZE REC AUTO VJ", "GLO SAYS THE NAME"};
static const vx_seg_t W7_MM[] = {   /* "MELT WITH MIAMI", a dreamy chorus */
    {  70,  280, 1100, 2300, 255, 70, 40, 110,  0, 0, 7 }, { 150,  550, 1800, 2600, 255,210,120, 255,  0, 0, 7 }, {  60,  400, 1200, 2600, 200,150, 90, 200,  0, 0, 7 }, {  50, 1200, 2400, 3300, 160,200,220,   0,220, 0, 7 },
    {  50,  300,  700, 2200, 200, 80, 40, 150,  0, 1, 5 }, { 110,  400, 1900, 2600, 255,200,120, 255,  0, 1, 5 }, {  60, 1300, 2600, 3300,  30, 60, 90,   0,160, 1, 5 },
    {  70,  280, 1100, 2300, 255, 70, 40, 110,  0, 2, 12 }, { 120,  300, 2200, 3000, 255,200,140, 250,  0, 2, 12 }, { 160,  760, 1300, 2600, 255,220,130, 255,  0, 2, 9 },
    {  70,  280, 1100, 2300, 255, 70, 40, 110,  0, 2, 7 }, { 380,  300, 2200, 3000, 255,200,140, 250,  0, 2, 7 }, { 260,  300, 2200, 3000,  60, 30, 20,   0,  0, 2, 7 },
};
static uint8_t w7_flag[5] = {0, 0, 0, 0, 0};                    /* HEATWAVE LIQUIFY NEON SUNSET VOX CHOPS */
static uint32_t w7_chop_next, w7_morph = 256;
static int w7_from, w7_to, w7_shown = -1;
static int32_t w7_ripple[6][3];                                  /* x, y, age: a ring per hit */
static int w_transpose(void) { return 0; }
static void w_note_on(wv_t *v) { (void)v; }
static void w_phrase(int which) { (void)which; ap_vx_tab = W7_MM; ap_vx_n = sizeof W7_MM / sizeof W7_MM[0]; ap_vx_style = 1; ap_vx_fs = 272; ap_vx_base = 55; ap_vx_harm = 1; }
static uint16_t w_bk_pattern(uint32_t b) { return b < 3u ? MELT_GROOVE_MASK[(cur_planet < 0 ? 0 : cur_planet) & 7][b] : (b == 5u ? 0x1111u : 0x1010u); }
static void w_action(int i) { if (i < 5) w7_flag[i] ^= 1u; if (i == 2 && w7_flag[2]) w7_flag[3] = 0; if (i == 3 && w7_flag[3]) w7_flag[2] = 0; }
static int w_action_state(int i) { return i < 5 ? w7_flag[i] : -1; }
static void w_params(void)
{
    int sc = cur_planet < 0 ? 0 : cur_planet;
    w7_fold = clampi(S.p[P_SCAT] * 380 + sc * 1500 + av_dest_mod(5) * 300, 0, 60000);
    w7_melt = S.p[P_DRIFT] / 2;
    w7_heat = w7_flag[0] ? 60 : 0; w7_mdepth = S.p[P_DRIFT] / 4 + (w7_flag[0] ? 20 : 0);
    w7_scene = (uint32_t)(cur_planet < 0 ? 0 : cur_planet);
    {
        int bpm = (int)MELT_SCENE_BPM[sc & 7] + ((int)S.p[P_SIZE] - 64) / 4;
        bpm = clampi(bpm, 55, 190);
        w7_step_rate = 4u * (uint32_t)bpm;
        ap_bk_period = W7_MINUTE_SAMPLES / w7_step_rate;
    }
    ap_bk_types = 6u; ap_wv_gain = 12000; ap_hit_gain = 15500;
}
static void w_update(uint32_t dt)
{
    int type, var, amp, i, want = warp ? next_planet : cur_planet;
    while (mv_take_event(&type, &var, &amp)) {
        for (i = 0; i < 6; i++) if (w7_ripple[i][2] <= 0) break;
        if (i == 6) i = (int)(m_rand() % 6u);
        w7_ripple[i][0] = (int32_t)(m_rand() % 120u); w7_ripple[i][1] = (int32_t)(m_rand() % 120u); w7_ripple[i][2] = 1000;
    }
    for (i = 0; i < 6; i++) if (w7_ripple[i][2] > 0) w7_ripple[i][2] -= (int32_t)dt;
    if (want != w7_to) { w7_from = w7_morph >= 128u ? w7_to : w7_from; w7_to = want < 0 ? 0 : want; w7_morph = 0; }
    if (w7_morph < 256u) { w7_morph += dt * (w7_flag[1] ? 512u : 160u) / 1000u + 1u; if (w7_morph > 256u) w7_morph = 256u; }
    if (w7_flag[4] && !warp && now_ms >= w7_chop_next) { ap_bk_shot_k = 5u; ap_bk_shot++; w7_chop_next = now_ms + 60000u / (96u + S.p[P_SIZE] / 2u) * ((m_rand() & 1u) + 1u) / 2u; }   /* VOX CHOPS */
    w7_shown = w7_to;
}
static int32_t w7_field(int s, int x, int y, uint32_t t)          /* 0..65535: eight abstract recipes */
{
    int32_t v, dx = x - 60, dy = y - 60;
    switch (s & 7) {
    case 0: v = kt_sine((uint32_t)x * 40000000u + t * 3u) + kt_sine((uint32_t)y * 52000000u - t * 2u) + kt_sine((uint32_t)(x + y) * 30000000u + t); break;          /* plasma */
    case 1: { int k; v = 0; for (k = 0; k < 4; k++) { int cx = 60 + (kt_sine(t * (uint32_t)(k + 2) + (uint32_t)k * 0x40000000u) >> 10), cy = 60 + (kt_sine(t * (uint32_t)(k + 3) + (uint32_t)k * 0x30000000u) >> 10); int d = (x - cx) * (x - cx) + (y - cy) * (y - cy) + 30; v += 2600000 / d; } v = (v - 7000) * 6; } break;   /* metaballs */
    case 2: { uint32_t r = kt_isqrt((uint32_t)(dx * dx + dy * dy) << 8); v = kt_sine(r * 9000000u - t * 4u) + kt_sine((uint32_t)kt_isqrt((uint32_t)((dx - 20) * (dx - 20) + dy * dy) << 8) * 9500000u - t * 3u); } break;   /* moire rings */
    case 3: v = kt_sine((uint32_t)(y * 30000000) + (uint32_t)(kt_sine((uint32_t)x * 30000000u + t) << 12) + t * 2u) * 2; break;                                         /* flow stripes */
    case 4: { int gx = (x + (int)(t >> 25)) / 20, gy = y / 20; uint32_t h = kt_hash((uint32_t)(gx * 73 + gy * 151)); int px2 = (int)(h & 15u) + gx * 20 - (int)(t >> 25), py = (int)((h >> 4) & 15u) + gy * 20; v = ((x - px2) * (x - px2) + (y - py) * (y - py)) * 160 - 32768; } break;   /* cells */
    case 5: { int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, m = ax > ay ? ax : ay, n2 = ax < ay ? ax : ay; v = kt_sine((uint32_t)m * 60000000u + t * 3u) + kt_sine((uint32_t)n2 * 90000000u - t * 2u); } break;   /* kaleidoscope */
    case 6: v = kt_sine((uint32_t)(dx * dx - dy * dy) * 300000u + t * 2u) * 2; break;                                                                             /* chrome saddle */
    default: v = kt_sine((uint32_t)(dx * 3 + dy) * 25000000u + t * 3u) + kt_sine((uint32_t)(dy * 3 - dx) * 23000000u - t * 2u); break;                          /* interference */
    }
    return clampi((v >> 1) + 32768, 0, 65535);
}
static uint16_t w7_pal(int s, int32_t v)                          /* the Miami palettes: magenta, cyan, orange, violet */
{
    static const uint8_t PAL[8][3][3] = {
        {{20, 0, 40}, {255, 40, 180}, {40, 230, 250}}, {{0, 10, 40}, {40, 160, 250}, {120, 255, 230}}, {{40, 0, 20}, {255, 120, 40}, {255, 220, 120}}, {{10, 0, 30}, {140, 60, 255}, {255, 60, 200}},
        {{0, 20, 30}, {0, 200, 160}, {255, 240, 120}}, {{30, 0, 30}, {255, 70, 120}, {120, 240, 255}}, {{10, 10, 30}, {120, 130, 200}, {210, 200, 255}}, {{40, 10, 0}, {255, 90, 60}, {255, 40, 200}} };
    uint8_t c[3];
    int k = s & 7;
    if (w7_flag[2]) k = 1 + (k & 1) * 2;                           /* NEON */
    if (w7_flag[3]) k = 2;                                         /* SUNSET */
    if (v < 32768) lerp3(PAL[k][0], PAL[k][1], (uint32_t)v >> 7, c); else lerp3(PAL[k][1], PAL[k][2], (uint32_t)(v - 32768) >> 7, c);
    return RGB565(c[0], c[1], c[2]);
}
static void w_paint(void)
{
    int x, y, i, warpv = clampi(av_low / 3 + mv_hit_level() / 8 + (int)(w7_beat_env >> 11), 0, 40), turn = (av_lfo - 64) * 2;
    uint32_t t = now_ms * (40000u + (uint32_t)S.p[P_DENS] * 600u) * (w7_flag[1] ? 3u : 1u);
    int32_t m = (int32_t)w7_morph;
    for (y = 0; y < LH; y++) {
        int sx = (sc_snap[0][y] * warpv) / 32768 + (w7_flag[0] ? (kt_sine((uint32_t)y * 80000000u + now_ms * 2000000u) >> 13) : 0);
        for (x = 0; x < LW; x++) {
            int xx = x + sx + ((y - 60) * turn) / 512, yy = y + ((x - 60) * turn) / 512;
            int32_t v, v2;
            for (i = 0; i < 6; i++) if (w7_ripple[i][2] > 0) {                     /* each hit sends a ripple */
                int dx = x - w7_ripple[i][0], dy = y - w7_ripple[i][1], rr = (1000 - w7_ripple[i][2]) / 12, d2 = dx * dx + dy * dy;
                if (d2 < (rr + 3) * (rr + 3) && d2 > (rr - 3) * (rr - 3)) { xx += dx > 0 ? 3 : -3; yy += dy > 0 ? 3 : -3; }
            }
            v = w7_field(w7_to, xx, yy, t);
            if (m < 256) { v2 = w7_field(w7_from, xx, yy, t); v = (v * m + v2 * (256 - m)) >> 8; }
            kt_frame[y * LW + x] = w7_pal(m < 128 ? w7_from : w7_to, v);
        }
    }
}
static void w_overlay(void) {}

#elif MV_PART == 4
static void w_vec(void)
{
    int i, k;
    if (warp == 2) return;
    for (k = 0; k < 4; k++) {                                     /* the waveform, mirrored four ways: a kaleidoscopic trace */
        int32_t px0 = 0, py0 = 0;
        for (i = 0; i < 128; i++) {
            int32_t a = i * 120 / 127, b = sc_snap[k & 1][i] * 50 / 32768;
            int32_t x = 120 + ((k & 1) ? -a : a) * ((k & 2) ? 1 : 1), y = 120 + ((k & 2) ? -b : b) + ((k & 2) ? -a / 3 : a / 3);
            if (i) vline(px0, py0, x, y, RGB565(255, 255, 255), 1);
            px0 = x; py0 = y;
        }
    }
    vscope_xy(120, 120, 40 + mv_vx_level() / 6, RGB565(255, 230, 250));
}
#endif
