/* SPDX-License-Identifier: GPL-3.0-only */
/* ==================================================================================================================
 * WORLD 02 · MANHATTAN — a glass city at the edge of time, under a giant clockwork orrery (original design).
 * Sound: two-operator FM glass bells (the modulator's index decays with the note, its ratio sets how crystalline),
 * a detuned twin for width, over the planet bed. Black keys: clock ticks, tocks, tower chimes, gear ratchets, the
 * subway's rumble, a far-off horn. FX: a ping-pong "crystal" delay and TIME FREEZE (a seamless loop of the moment).
 * Picture: a night (or dawn) skyline mirrored in the river, windows that twinkle with the grains, the orrery whose
 * hands keep the tempo and whose rim is the live polar oscilloscope; every hit is drawn on the clock or the city.
 * ================================================================================================================== */
#if MV_PART == 1
#define W_OWN_WORLD 1
#define W_NO_GENERIC_GEOM 1
static volatile int32_t w2_ratio = 896, w2_index = 9000, w2_decay = 20, w2_split = 3000, w2_fb = 12000, w2_freeze, w2_quantum;
static int16_t w2_buf[2][4096] KT_POOL;
static uint32_t w2_w, w2_fr, w2_frpos;
static void w_voice(wv_t *v, int32_t *l, int32_t *r)
{
    int32_t m, s, s2, a, idx;
    uint32_t mi = (uint32_t)(((uint64_t)v->inc * (uint32_t)w2_ratio) >> 8);
    v->inc = v->tinc;
    if (v->t == 0) v->amp = v->tgt;                              /* struck: the bell starts at full */
    v->ph[1] += mi;
    idx = (w2_index * (v->amp >> 3)) >> 12;                       /* brightness follows the ring-out */
    m = (kt_sine(v->ph[1]) * idx) >> 15;
    v->ph[0] += v->inc; v->ph[2] += v->inc + (v->inc >> 9);
    s = kt_sine(v->ph[0] + (uint32_t)(m << 15)); s2 = kt_sine(v->ph[2] + (uint32_t)(m << 15));
    if (w2_quantum) { v->ph[3] += v->inc << 1; s += kt_sine(v->ph[3] + (uint32_t)(m << 14)) >> 1; }
    v->amp -= (v->amp >> clampi(w2_decay, 9, 17)) + (v->on ? 0 : (v->amp >> 9)) + 1;
    if (v->amp < 0) v->amp = 0;
    if (!v->amp) v->on = v->on == 1 ? 1 : 0;
    v->t++;
    a = v->amp;
    *l += (s * a) >> 16; *r += (s2 * a) >> 16;
}
static void w_hit_init(wh_t *h)
{
    static const uint16_t BASE[6] = {3200, 900, 520, 0, 40, 220};
    h->inc = ((uint32_t)BASE[h->type] + h->var * 23u) * 97391u;
    h->inc2 = h->inc + (h->inc >> 5);
}
static void w_hit(wh_t *h, int32_t *l, int32_t *r)
{
    int32_t s = 0, e = h->env, n;
    a_hrng ^= a_hrng << 13; a_hrng ^= a_hrng >> 17; a_hrng ^= a_hrng << 5;
    n = (int32_t)(a_hrng >> 17) - 16384;
    switch (h->type) {
    case 0: h->ph += h->inc; s = kt_sine(h->ph) + ((n - h->z1) >> 1); h->z1 = n; e -= (e >> 6) + 4; break;                    /* TICK */
    case 1: h->ph += h->inc; h->inc -= h->inc >> 9; s = kt_sine(h->ph); e -= (e >> 8) + 2; break;                              /* TOCK */
    case 2: h->ph += h->inc; h->ph2 += h->inc * 2u + (h->inc >> 2); h->ph = h->ph; s = (kt_sine(h->ph) + (kt_sine(h->ph2) >> 1) + (kt_sine(h->ph * 5u + (h->ph >> 1)) >> 2)) >> 1;
            e -= (e >> 13) + 1; break;                                                                                         /* CHIME */
    case 3: if ((h->t % 1400u) < 300u) s = n; else s = n >> 4; e -= (e >> 12) + 1; if (h->t > 26000u) e = 0; break;          /* GEARS */
    case 4: h->z1 += ((n - h->z1) * 600) >> 15; h->z2 += ((h->z1 - h->z2) * 900) >> 15; h->ph += 6000000u; s = h->z2 * 6 + (kt_sine(h->ph) >> 3);
            e = h->t < 18000u ? (int32_t)(h->t * 18 / 10) : e - (e >> 12) - 1; if (e > 32767) e = 32767; break;                  /* SUBWAY */
    default: h->ph += h->inc; h->ph2 += h->inc + (h->inc >> 1); s = (int32_t)(h->ph >> 17) - 16384 + (int32_t)(h->ph2 >> 17) - 16384;
            h->z1 += ((s - h->z1) * 2500) >> 15; s = h->z1 * 2; e = h->t < 3000u ? (int32_t)h->t * 10 : e - (e >> 11) - 1; if (h->t > 33000u) e = 0; break;   /* HORN */
    }
    if (e < 0) e = 0;
    h->env = e;
    if (!e && h->t > 64u) { h->on = 0; return; }
    s = (clamp16(s) * e) >> 15;
    if (h->type == 0) { *l += s; *r += s >> 2; } else if (h->type == 1) { *l += s >> 2; *r += s; } else { *l += s; *r += s; }
}
static void w_fx(int32_t *x, int32_t *y)
{
    uint32_t d = (uint32_t)w2_split, rd = (w2_w - d) & 4095u;
    int32_t el, er;
    if (w2_freeze) {                                             /* TIME FREEZE: the last ~93 ms, looped with a crossfade */
        uint32_t p = w2_frpos % 4096u, q = (w2_fr - 4096u + p) & 4095u;
        int32_t fx = w2_buf[0][q], fy = w2_buf[1][q], wgt = p < 256u ? (int32_t)p * 128 : p > 3840u ? (int32_t)(4096u - p) * 128 : 32767;
        w2_frpos++;
        *x = clamp16(((*x) >> 2) + ((fx * wgt) >> 15)); *y = clamp16(((*y) >> 2) + ((fy * wgt) >> 15));
        return;
    }
    el = w2_buf[1][rd]; er = w2_buf[0][rd];                       /* ping-pong: left feeds right */
    w2_buf[0][w2_w & 4095u] = (int16_t)clamp16(*x + ((er * w2_fb) >> 15));
    w2_buf[1][w2_w & 4095u] = (int16_t)clamp16(*y + ((el * w2_fb) >> 15));
    w2_w++; w2_fr = w2_w;
    *x = clamp16(*x + ((el * 14000) >> 15)); *y = clamp16(*y + ((er * 14000) >> 15));
}

#elif MV_PART == 2
static const char W_TITLE[] = "MANHATTAN", W_SUB[] = "A GLASS CITY OUTSIDE TIME";
static const uint8_t W_BTN[14] = {A_OCT_DN, A_OCT_UP, A_W4, A_W1, A_SWELL, A_PATCH, A_W3, A_W2, A_HELP, A_SAVE, A_SAY, A_W0, A_AUTO, A_HOLD};
static const char *const W_ACT_NAME[A_N] = {"DESCEND", "ASCEND", "STARLIGHT", "CIRCUITRY", "SLOW TIME", "PATCH BANK", "FOCUS", "CITY FLASH",
    "CITY MAP", "SAVED", "PULSAR", "METRO BEAT", "CITY AUTO", "SUSTAIN", "MANHATTAN", "TIME FREEZE", "TICK TOCK", "DAWN", "ORRERY", "QUANTUM", "", "", ""};
static const uint8_t W_KNOB_P[6] = {P_SPACE, P_SIZE, P_TONE, P_DENS, P_SCAT, P_DRIFT};
static const char *const W_KNOB_NAME[6] = {"HALL", "TIME", "GLOW", "PARTICLES", "SPLIT", "ENTROPY"};
static const char *const W_HELP[10] = {"K1 HALL     K2 TIME", "K3 GLOW     K4 PARTICLE", "SEL SPLIT  ALG ENTROPY", "PRESETS: 8 DISTRICTS",
    "BLACK KEYS: CLOCKWORK", "SCL TICK TOCK FX QUANT", "SEQ TIME FREEZE", "EDIT ORRERY GLO DAWN", "ARP SINGS MANHATTAN", "LFO PATCH  REC SUSTAIN"};
static const vx_seg_t W2_MAN[] = {   /* "MAN-HAT-TAN", a low choir */
    {  90,  280, 1100, 2300, 255, 70, 40, 110,  0, 0,  7 }, { 220,  680, 1700, 2450, 255,220,120, 255,  0, 0,  7 }, {  80,  270, 1550, 2500, 255, 80, 50, 120,  0, 0,  7 },
    {  60,  600, 1600, 2500,  60, 60, 60,   0,160, 1, 12 }, { 190,  690, 1720, 2450, 255,220,120, 255,  0, 1, 12 }, {  45,  300, 1700, 2700,  60, 40, 40,   0,  0, 1, 12 },
    {  25,  400, 1800, 2800, 150,220,200,  30,220, 2,  5 }, { 380,  680, 1650, 2400, 255,220,120, 250,  0, 2,  5 }, { 180,  270, 1550, 2500, 255, 80, 50, 140,  0, 2,  3 },
    { 260,  270, 1550, 2500, 120, 30, 20,   0,  0, 2,  0 },
};
static uint8_t w2_flag[5] = {0, 0, 0, 1, 0};                    /* FREEZE TICKTOCK DAWN ORRERY QUANTUM */
static uint32_t w2_tick_next, w2_beat;
static int w_transpose(void) { return 0; }
static void w_note_on(wv_t *v) { v->amp = 0; }
static void w_phrase(int which) { (void)which; ap_vx_tab = W2_MAN; ap_vx_n = sizeof W2_MAN / sizeof W2_MAN[0]; ap_vx_style = 1; ap_vx_fs = 240; ap_vx_base = 48; ap_vx_harm = 1; }
static uint16_t w_bk_pattern(uint32_t b) { static const uint16_t P[6] = {0x5555, 0x1010, 0x0101, 0x0F00, 0x0001, 0x0101}; return P[b % 6u]; }
static void w_action(int i) { if (i < 5) w2_flag[i] ^= 1u; if (i == 0 && w2_flag[0]) w2_frpos = 0; }
static int w_action_state(int i) { return i < 5 ? w2_flag[i] : -1; }
static void w_params(void)
{
    int sc = cur_planet < 0 ? 0 : cur_planet;
    w2_decay = 10 + S.p[P_SIZE] / 18 + (sc & 1);
    w2_index = 2000 + S.p[P_TONE] * 160 + sc * 900 + av_dest_mod(5) * 180;
    w2_ratio = 256 * 2 + S.p[P_DENS] * 3 + ((S.p[P_DENS] & 16) ? 37 : 0) + sc * 23;   /* 2.0 .. 3.6, sometimes off the harmonic grid */
    w2_split = 900 + S.p[P_SCAT] * 24;
    w2_fb = 6000 + S.p[P_SPACE] * 160;
    w2_freeze = w2_flag[0]; w2_quantum = w2_flag[4];
    ap_bk_period = (uint32_t)(KT_FS * 60u / (4u * (72u + S.p[P_DRIFT] / 3u)));
    ap_bk_types = 6u; ap_wv_gain = 19200; ap_hit_gain = 21000;
}
typedef struct { uint8_t on, type, var; uint16_t age; int16_t x, y; } w2o_t;
static w2o_t w2o[12];
static uint32_t w2_hand;
static void w_update(uint32_t dt)
{
    int type, var, amp, i;
    while (mv_take_event(&type, &var, &amp)) {
        for (i = 0; i < 12; i++) if (!w2o[i].on) break;
        if (i == 12) i = (int)(m_rand() % 12u);
        w2o[i].on = 1; w2o[i].type = (uint8_t)type; w2o[i].var = (uint8_t)var; w2o[i].age = 0;
        w2o[i].x = (int16_t)(20 + (int)(m_rand() % 200u)); w2o[i].y = (int16_t)(120 + (int)(m_rand() % 50u));
        if (type <= 1) w2_hand += 178956970u;                     /* a tick moves the second hand */
    }
    for (i = 0; i < 12; i++) if (w2o[i].on && (w2o[i].age += (uint16_t)dt) > 1400u) w2o[i].on = 0;
    if (w2_flag[1] && !warp && now_ms >= w2_tick_next) {           /* TICK TOCK: the city's own clock */
        ap_bk_shot_k = (w2_beat++ & 1u) ? 1u : 0u; ap_bk_shot++;
        w2_tick_next = now_ms + 60000u / (72u + S.p[P_DRIFT] / 3u);
    }
}
static void w_paint(void)
{
    int x, y, dawn = w2_flag[2] || cur_planet == 7, tw = clampi((int)ao_grain_count * 6 + mv_hit_level(), 0, 255);
    static const uint8_t SK[8][4][3] = {   /* sky top, horizon, glass, window light */
        {{6, 8, 30}, {50, 30, 90}, {14, 18, 40}, {255, 214, 120}},     {{30, 16, 6}, {150, 90, 30}, {40, 26, 14}, {255, 180, 80}},
        {{0, 20, 30}, {30, 120, 130}, {10, 40, 50}, {170, 255, 240}},  {{20, 0, 30}, {120, 30, 110}, {30, 10, 40}, {255, 120, 200}},
        {{10, 16, 12}, {50, 70, 60}, {20, 26, 24}, {160, 255, 160}},   {{60, 20, 40}, {255, 120, 60}, {50, 30, 40}, {255, 230, 140}},
        {{0, 6, 30}, {20, 40, 110}, {10, 14, 40}, {255, 200, 90}},     {{250, 150, 110}, {255, 220, 160}, {70, 80, 110}, {255, 250, 220}} };
    const uint8_t (*K)[3] = SK[dawn ? 7 : (cur_planet & 7)];
    uint16_t top = RGB565(K[0][0], K[0][1], K[0][2]), hor = RGB565(K[1][0], K[1][1], K[1][2]);
    uint16_t glass = RGB565(K[2][0], K[2][1], K[2][2]), lit = RGB565(K[3][0], K[3][1], K[3][2]);
    for (x = 0; x < LW; x++) {
        uint32_t hx = kt_hash((uint32_t)(x / 7 + cur_planet * 31) * 2654435761u);
        int tower = (hx & 7u) == 0u ? 0 : 14 + (int)(hx % 38u) + ((hx >> 8) % 5u == 0u ? 22 : 0), top_y = 84 - tower, spire = ((x % 7) == 3 && (hx & 3u) == 0) ? 8 : 0;
        for (y = 0; y < 84; y++) {
            uint16_t c = mix565(top, hor, (uint32_t)(y * 3));
            if (!dawn && (kt_hash((uint32_t)(y * 977 + x * 13)) & 511u) == 3u) c = RGB565(220, 230, 255);
            if (tower && (x % 7) != 6 && y >= top_y - spire && (y >= top_y || (x % 7) == 3)) {      /* a tower, its windows */
                c = glass;
                if ((x % 7) != 0 && (y % 4) == 1 && ((x + y) % 3) != 0) {
                    uint32_t wh = kt_hash((uint32_t)(x * 31 + y * 7) + (uint32_t)(now_ms >> 9) * (uint32_t)(tw > 40));
                    if ((wh & 255u) < (uint32_t)(70 + tw / 3)) c = mix565(lit, RGB565(180, 230, 255), (wh >> 8) & 255u);
                }
            }
            kt_frame[y * LW + x] = c;
        }
    }
    for (y = 84; y < LH; y++) for (x = 0; x < LW; x++) {      /* the river: the city mirrored, rippling */
        int my = 168 - y + (kt_sine((uint32_t)y * 90000000u + now_ms * 600000u) >> 14), mx = clampi(x + (kt_sine((uint32_t)y * 50000000u + now_ms * 400000u) >> 13), 0, LW - 1);
        uint16_t c = mix565(RGB565(4, 10, 24), kt_frame[clampi(my, 0, 83) * LW + mx], 120u);
        if ((y & 3) == 0) c = scale565(c, 200u);
        kt_frame[y * LW + x] = c;
    }
}
static void w_overlay(void) {}

#elif MV_PART == 4
static void w_vec(void)
{
    int i, k, cx = 120, cy = 62, R = 50;
    uint16_t gold = RGB565(255, 210, 120), cyan = RGB565(140, 230, 255);
    uint32_t rot = now_ms * (1100u + (uint32_t)S.p[P_DRIFT] * 30u);
    if (warp == 2) return;
    if (w2_flag[3]) {                                            /* the ORRERY: three rings, tick marks, planets on orbits */
        polygon(cx, cy, R, 60, 0, scale565(gold, 150u));
        for (k = 0; k < 12; k++) { uint32_t a = (uint32_t)k * 0x15555555u; vline(cx + (kt_sine(a + 0x40000000u) * (R - 6) >> 15), cy + (kt_sine(a) * (R - 6) >> 15), cx + (kt_sine(a + 0x40000000u) * R >> 15), cy + (kt_sine(a) * R >> 15), gold, 1); }
        for (k = 0; k < 3; k++) {
            uint32_t a = rot * (uint32_t)(k + 1) + (uint32_t)k * 0x55555555u; int rr = 14 + k * 11;
            polygon(cx, cy, rr, 40, 0, scale565(cyan, 60u));
            polygon(cx + (kt_sine(a + 0x40000000u) * rr >> 15), cy + (kt_sine(a) * rr >> 15), 2 + k, 8, 0, cyan);
        }
        { uint32_t a = w2_hand - 0x40000000u; vline(cx, cy, cx + (kt_sine(a + 0x40000000u) * (R - 8) >> 15), cy + (kt_sine(a) * (R - 8) >> 15), RGB565(255, 120, 90), 1); }
        { uint32_t a = rot / 12u - 0x40000000u; vline(cx, cy, cx + (kt_sine(a + 0x40000000u) * 24 >> 15), cy + (kt_sine(a) * 24 >> 15), gold, 1); }
    }
    vscope_polar(cx, cy, R + 8, 10, rot / 4u, scale565(gold, 230u));        /* the live waveform rides the clock's rim */
    vscope_line(0, 188, 240, 24, 0, scale565(cyan, 160u), 0);                /* and ripples in the river */
    for (i = 0; i < 12; i++) {
        w2o_t *o = &w2o[i];
        uint32_t a = 256u - (uint32_t)o->age * 256u / 1400u;
        if (!o->on) continue;
        switch (o->type) {
        case 0: case 1: polygon(cx, cy, R + 4 + o->age / 40, 60, 0, scale565(o->type ? cyan : gold, a / 2)); break;
        case 2: polygon(o->x, o->y - 60, 3 + o->age / 20, 20, 0, scale565(gold, a)); break;
        case 3: polygon(o->x, o->y - 40, 8, 10, now_ms * 30000000u, scale565(RGB565(200, 200, 220), a)); polygon(o->x + 12, o->y - 40, 6, 8, (uint32_t)-(int32_t)(now_ms * 30000000u), scale565(RGB565(200, 200, 220), a)); break;
        case 4: vline(0, 172, (int32_t)o->age * 240 / 1400, 172, scale565(RGB565(255, 240, 200), a), 1); vline(0, 173, (int32_t)o->age * 240 / 1400, 173, scale565(RGB565(255, 160, 60), a), 1); break;
        default: for (k = 0; k < 8; k++) pxadd(o->x + k * 3 - 12, o->y - 20 - (k & 1) * 4, scale565(RGB565(255, 230, 160), a)); break;
        }
    }
}
#endif
