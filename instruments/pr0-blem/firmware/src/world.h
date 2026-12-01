/* SPDX-License-Identifier: GPL-3.0-only */
/* ==================================================================================================================
 * WORLD 06 · PR0 BLEM — the eight video worlds (the user's own frames and audio) caught in a beautiful malfunction.
 * Sound: a chip arpeggiator per key (a pulse with a moving width, racing through the chord at RATE), crushed by CRUSH.
 * Black keys don't play notes: they break the sound: STUTTER (beat-repeat a slice), REVERSE, TAPE STOP, an ERROR
 * beep, DROPOUT gating, and SCRAMBLE (slices out of order) — all on a 4096-sample record of the real output.
 * LOOP LOCK holds the record looping. Picture: the source frames datamoshed and RGB-split by the sound, error
 * windows for every glitch, and the oscilloscope drawn as stepped sample-and-hold bars.
 * ================================================================================================================== */
#if MV_PART == 1
#define W_OWN_WORLD 0
#define W_NO_GENERIC_GEOM 1
static int16_t w6_buf[2][4096] KT_POOL;
static uint32_t w6_w, w6_mode, w6_mt, w6_len = 2756, w6_start, w6_rd, w6_cr;
static int32_t w6_rate_q8 = 256, w6_hold[2];
static volatile int32_t w6_crush = 1, w6_bits = 0, w6_slice = 2756, w6_arp = 3000, w6_lock, w6_chord;
static void w_voice(wv_t *v, int32_t *l, int32_t *r)
{
    static const uint8_t CHS[4][4] = {{0, 4, 7, 12}, {0, 3, 7, 10}, {0, 5, 7, 12}, {0, 7, 12, 19}};
    const uint8_t *CH = CHS[w6_chord & 3];
    int32_t s, a;
    v->ph[2]++;
    if (v->ph[2] >= (uint32_t)w6_arp) { v->ph[2] = 0; v->ph[3] = (v->ph[3] + 1u) & 3u; v->inc = (uint32_t)(((uint64_t)v->tinc * KT_SEMI_Q16[60 + CH[v->ph[3]]]) >> 16); }
    if (!v->inc) v->inc = v->tinc;
    v->ph[0] += v->inc; v->ph[1] += 31000u;
    s = v->ph[0] < (0x40000000u + (uint32_t)(kt_sine(v->ph[1]) + 32768) * 32768u) ? 9000 : -9000;
    if (v->on) v->amp += (v->tgt - v->amp) >> 5; else { v->amp -= (v->amp >> 8) + 1; if (v->amp < 0) v->amp = 0; }
    v->t++;
    a = (s * v->amp) >> 15;
    *l += a; *r += v->ph[3] & 1u ? a >> 1 : a;
}
static void w_hit_init(wh_t *h)
{
    if (h->type == 3) { h->inc = (880u + h->var * 110u) * 97391u; return; }
    w6_mode = (uint32_t)h->type + 1u; w6_mt = 0; w6_start = w6_w; w6_rd = 0; w6_rate_q8 = 256;
    w6_len = (uint32_t)clampi(w6_slice >> (h->var & 1), 600, 4000);
}
static void w_hit(wh_t *h, int32_t *l, int32_t *r)
{
    int32_t s = 0, e = h->env;
    if (h->type == 3) { h->ph += h->inc; s = ((h->t / 2200u) & 1u) ? 0 : (h->ph < 0x80000000u ? 7000 : -7000); e = h->t < 13200u ? 32767 : 0; }   /* ERROR beeps */
    else { e = h->t < 26000u ? 32767 : 0; }                        /* the glitch lives in w_fx; this slot just keeps time */
    h->env = e;
    if (!e) { h->on = 0; if (h->type != 3 && !w6_lock) w6_mode = 0; return; }
    *l += s; *r += s;
}
static void w_fx(int32_t *x, int32_t *y)
{
    uint32_t q;
    if (w6_crush > 1) { if ((w6_cr++ % (uint32_t)w6_crush) == 0u) { w6_hold[0] = *x; w6_hold[1] = *y; } *x = w6_hold[0]; *y = w6_hold[1]; }
    if (w6_bits) { *x = (*x >> w6_bits) * (1 << w6_bits); *y = (*y >> w6_bits) * (1 << w6_bits); }
    if (!w6_mode && !w6_lock) { w6_buf[0][w6_w & 4095u] = (int16_t)*x; w6_buf[1][w6_w & 4095u] = (int16_t)*y; w6_w++; return; }
    if (w6_lock && !w6_mode) w6_mode = 1;
    w6_mt++;
    switch (w6_mode) {
    case 1: q = w6_start - w6_len + (w6_mt % w6_len); break;                                    /* STUTTER */
    case 2: q = w6_start - (w6_mt % 4000u); break;                                              /* REVERSE */
    case 3: w6_rd += (uint32_t)w6_rate_q8; w6_rate_q8 -= w6_rate_q8 > 2 ? (w6_mt & 31u) == 0u : 0; q = w6_start - 4000u + (w6_rd >> 8) % 4000u; break;   /* TAPE STOP */
    case 5: if ((w6_mt / 900u) & 1u) { *x = *y = 0; } return;                                   /* DROPOUT */
    case 6: q = w6_start - 4000u + ((kt_hash(w6_mt / 1100u) % 4u) * 1000u) + (w6_mt % 1100u); break;   /* SCRAMBLE */
    default: return;
    }
    *x = w6_buf[0][q & 4095u]; *y = w6_buf[1][q & 4095u];
}

#elif MV_PART == 2
static const char W_TITLE[] = "PR0 BLEM", W_SUB[] = "BROKEN VIDEO WORLDS";
static const uint8_t W_BTN[14] = {A_OCT_DN, A_OCT_UP, A_W0, A_W2, A_W3, A_PATCH, A_SAY, A_W1, A_HELP, A_SAVE, A_PULSE, A_DRUMS, A_AUTO, A_HOLD};
static const char *const W_ACT_NAME[A_N] = {"DOWNGRADE", "UPGRADE", "OVERCLOCK", "REWIRE", "LAG", "BANK", "FOCUS", "BLUESCREEN",
    "README.TXT", "SAVED", "PACKETS", "BREAKBEAT", "SCREENSAVER", "STUCK KEYS", "PR0 BLEM", "DATAMOSH", "CRASH", "RGB SPLIT", "LOOP LOCK", "", "", "", ""};
static const uint8_t W_KNOB_P[6] = {P_TONE, P_SIZE, P_SCAT, P_DENS, P_DRIFT, P_SPACE};
static const char *const W_KNOB_NAME[6] = {"CRUSH", "SLICE", "SCRAMBLE", "RATE", "DECAY", "BUFFER"};
static const char *const W_HELP[10] = {"K1 CRUSH    K2 SLICE", "K3 SCRAMBLE K4 RATE", "SEL DECAY  ALG BUFFER", "PRESETS: 8 VIDEO WORLDS",
    "BLACK KEYS BREAK IT", "STUTTER REVERSE TAPE", "ERROR DROPOUT SCRAMBLE", "FX DATAMOSH SCL RGB", "ENV LOOP LOCK GLO CRASH", "EDIT SAYS PR0 BLEM"};
static const vx_seg_t W6_PB[] = {   /* "PR- PR- PRO-BLEM", stuttering, crushed */
    {  25,  300, 1000, 2500,  20, 10, 10,   0,200, 0, 7 }, {  45,  430, 1180, 1650, 220,150, 70, 160,  0, 0, 7 }, {  50,  300, 1000, 2500,  10,  0,  0,   0,  0, 0, 7 },
    {  25,  300, 1000, 2500,  20, 10, 10,   0,200, 0, 7 }, {  45,  430, 1180, 1650, 220,150, 70, 160,  0, 0, 7 }, {  50,  300, 1000, 2500,  10,  0,  0,   0,  0, 0, 7 },
    {  25,  300, 1000, 2500,  20, 10, 10,   0,200, 0, 7 }, {  45,  430, 1180, 1650, 220,150, 70, 160,  0, 0, 7 }, { 190,  460,  790, 2400, 255,170, 55, 255,  0, 0, 7 },
    {  40,  300, 1700, 2700,  60, 40, 40,   0,  0, 1, 0 }, {  50,  400, 1200, 2600, 200,150, 90, 200,  0, 1, 0 }, { 170,  550, 1800, 2600, 255,210,120, 255,  0, 1, 0 },
    { 220,  280, 1100, 2300, 255, 70, 40, 140,  0, 1,-12 },
};
static uint8_t w6_flag[4] = {1, 0, 1, 0};                       /* DATAMOSH CRASH RGB SPLIT LOOP LOCK */
static uint32_t w6_next_crash;
static int w_transpose(void) { return 12; }
static void w_note_on(wv_t *v) { v->inc = v->tinc; v->ph[3] = 0; v->ph[2] = 0; }
static void w_phrase(int which) { (void)which; ap_vx_tab = W6_PB; ap_vx_n = sizeof W6_PB / sizeof W6_PB[0]; ap_vx_style = 5; ap_vx_fs = 256; ap_vx_base = 60; ap_vx_harm = 0; }
static uint16_t w_bk_pattern(uint32_t b) { static const uint16_t P[6] = {0x0101, 0x0001, 0x0001, 0x0F0F, 0x0011, 0x0001}; return P[b % 6u]; }
static void w_action(int i) { if (i < 4) w6_flag[i] ^= 1u; }
static int w_action_state(int i) { return i < 4 ? w6_flag[i] : -1; }
static void w_params(void)
{
    int sc = cur_planet < 0 ? 0 : cur_planet, tn = clampi(S.p[P_TONE] + av_dest_mod(5) * 2, 0, 127);
    w6_crush = 1 + (127 - tn) / 22 + (sc & 1); w6_bits = (127 - tn) / 18; w6_chord = sc;
    w6_slice = 600 + S.p[P_SIZE] * 26;
    w6_arp = 900 + (127 - S.p[P_DENS]) * 40;
    w6_lock = w6_flag[3];
    ap_bk_period = (uint32_t)(KT_FS * 60u / (4u * (90u + S.p[P_DRIFT] / 2u)));
    ap_bk_types = 6u; ap_wv_gain = 8800; ap_hit_gain = 18000;
}
typedef struct { uint8_t on, type, var; uint16_t age; int16_t x, y; } w6o_t;
static w6o_t w6o[10];
static void w_update(uint32_t dt)
{
    int type, var, amp, i;
    while (mv_take_event(&type, &var, &amp)) {
        for (i = 0; i < 10; i++) if (!w6o[i].on) break;
        if (i == 10) i = (int)(m_rand() % 10u);
        w6o[i].on = 1; w6o[i].type = (uint8_t)type; w6o[i].var = (uint8_t)var; w6o[i].age = 0;
        w6o[i].x = (int16_t)(10 + (int)(m_rand() % 140u)); w6o[i].y = (int16_t)(30 + (int)(m_rand() % 150u));
    }
    for (i = 0; i < 10; i++) if (w6o[i].on && (w6o[i].age += (uint16_t)dt) > 800u) w6o[i].on = 0;
    if (w6_flag[1] && !warp && now_ms >= w6_next_crash) { ap_bk_shot_k = m_rand() % 11u; ap_bk_shot++; w6_next_crash = now_ms + 600u + m_rand() % 3000u; }   /* CRASH */
}
static void w_paint(void) {}
static void w_overlay(void)                                      /* datamosh and RGB split, driven by the real waveform */
{
    int y, x, k, energy = clampi(mv_hit_level() + av_burst + mv_wv_level() / 2, 0, 255);
    static uint16_t row[LW];
    if (w6_flag[0] && energy > 20) for (k = 0; k < 6; k++) {      /* DATAMOSH: blocks of rows slide by the waveform */
        int y0 = (int)(kt_hash((uint32_t)k * 97u + (now_ms >> 7)) % 110u), h = 3 + (int)(kt_hash((uint32_t)k * 31u + (now_ms >> 8)) % 8u), dx = sc_snap[0][k * 20] * (8 + energy / 16) / 32768;
        for (y = y0; y < y0 + h && y < LH; y++) { for (x = 0; x < LW; x++) row[x] = kt_frame[y * LW + clampi(x - dx, 0, LW - 1)]; for (x = 0; x < LW; x++) kt_frame[y * LW + x] = row[x]; }
    }
    if (w6_flag[2]) {                                              /* RGB SPLIT: the red channel drifts with the right side */
        int dx = clampi(sc_snap[1][0] * 4 / 32768 + energy / 64, -6, 6);
        for (y = 0; y < LH; y++) {
            for (x = 0; x < LW; x++) row[x] = kt_frame[y * LW + x];
            for (x = 0; x < LW; x++) { uint16_t c = row[x], rsrc = row[clampi(x - dx, 0, LW - 1)]; kt_frame[y * LW + x] = (uint16_t)((rsrc & 0xF800u) | (c & 0x07FFu)); }
        }
    }
}

#elif MV_PART == 4
static void w_vec(void)
{
    int i, k;
    uint16_t mag = RGB565(255, 40, 200), grn = RGB565(40, 255, 120);
    if (warp == 2) return;
    for (i = 0; i < 128; i += 4) {                                /* sample-and-hold bars */
        int h = sc_snap[0][i] * 18 / 32768;
        for (k = 0; k < 7; k++) pxadd(4 + i * 232 / 127 + k, 214 - h, (i / 4) & 1 ? mag : grn);
        vline(4 + i * 232 / 127, 214, 4 + i * 232 / 127, 214 - h, scale565((i / 4) & 1 ? mag : grn, 120u), 1);
    }
    for (i = 0; i < 10; i++) {
        w6o_t *o = &w6o[i];
        static const char *const T[6] = {"STUTTER", "ESREVER", "TAPE STOP", "ERR 0x0F", "NO SIGNAL", "SCRAMBLE"};
        if (!o->on) continue;
        shade_rect(o->x, o->y, 88, 22, 40);
        vline(o->x, o->y, o->x + 88, o->y, RGB565(200, 200, 255), 0); vline(o->x, o->y + 5, o->x + 88, o->y + 5, RGB565(60, 60, 200), 0);
        text(o->x + 4, o->y + 8, &FONT_S, T[o->type], (o->age / 100) & 1 ? mag : RGB565(255, 255, 255), 255);
    }
}
#endif
