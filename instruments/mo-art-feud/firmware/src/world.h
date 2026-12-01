/* SPDX-License-Identifier: GPL-3.0-only */
/* ==================================================================================================================
 * WORLD 05 · MO ZART & FR EUD — the two schnauzers' rooms (painted in Cycle 5) gain their own voices and triggers.
 * Sound: a howl synth per key: Mozart low and Freud above him by the DUET interval, each a sine that scoops up into
 * the note and wags with vibrato (TAIL), through an "oo" formant. Black keys: Mozart's bark, Freud's yip, a whine, a
 * pant, a tail thumping the floor, a squeaky toy. FX: the Cycle 5 vowel stage stays; nothing else needed.
 * Picture: unchanged rooms and dogs, plus speech bubbles and paw prints for every hit, and a sniff-trail oscilloscope.
 * ================================================================================================================== */
#if MV_PART == 1
#define W_OWN_WORLD 0
#define W_NO_GENERIC_GEOM 1
static volatile int32_t w5_duet = 7, w5_tail = 20, w5_scoop = 30, w5_zoom, w5_lp1 = 9000, w5_lp2 = 12000;
static void w_voice(wv_t *v, int32_t *l, int32_t *r)
{
    int32_t s1, s2, a;
    uint32_t i1, i2, ratio = (uint32_t)KT_SEMI_Q16[60 + w5_duet];
    v->inc = (uint32_t)((int32_t)v->inc + (((int32_t)v->tinc - (int32_t)v->inc) >> 9));        /* the scoop up into the howl */
    v->ph[3] += 260000u + (uint32_t)w5_tail * (w5_zoom ? 9000u : 3000u);
    i1 = v->inc + (uint32_t)(((int64_t)(int32_t)(v->inc >> 7) * kt_sine(v->ph[3])) >> 15);
    i2 = (uint32_t)(((uint64_t)i1 * ratio) >> 16);
    v->ph[0] += i1; v->ph[1] += i2;
    s1 = kt_sine(v->ph[0]) + (kt_sine(v->ph[0] << 1) >> 2);
    s2 = kt_sine(v->ph[1]) + (kt_sine(v->ph[1] * 3u) >> 3);
    /* "oo": a gentle low-pass on each dog */
    v->z[0] += ((s1 - v->z[0]) * w5_lp1) >> 15; v->z[1] += ((s2 - v->z[1]) * w5_lp2) >> 15;
    if (v->on) v->amp += (v->tgt - v->amp) >> 10; else { v->amp -= (v->amp >> 11) + 1; if (v->amp < 0) v->amp = 0; }
    v->t++;
    a = v->amp;
    *l += (v->z[0] * a) >> 15; *r += (v->z[1] * a) >> 15;
    *l += (v->z[1] * a) >> 17; *r += (v->z[0] * a) >> 17;
}
static void w_hit_init(wh_t *h)
{
    static const uint16_t BASE[6] = {300, 720, 900, 0, 70, 1400};
    h->inc = ((uint32_t)BASE[h->type] + h->var * 17u) * 97391u;
}
static void w_hit(wh_t *h, int32_t *l, int32_t *r)
{
    int32_t s = 0, e = h->env, n, f;
    a_hrng ^= a_hrng << 13; a_hrng ^= a_hrng >> 17; a_hrng ^= a_hrng << 5;
    n = (int32_t)(a_hrng >> 17) - 16384;
    switch (h->type) {
    case 0: case 1:   /* BARK (Mozart) / YIP (Freud): a pulse burst through a quick "wuh" formant */
        h->inc += (h->t < 900u ? h->inc >> 10 : 0u) - (h->t >= 900u ? h->inc >> 11 : 0u); h->ph += h->inc;
        s = (h->ph < 0x50000000u ? 12000 : -7000) + (n >> 2);
        f = 2 * kt_sine((uint32_t)(h->type ? 1500 : 800) * 48696u);
        h->z1 = clampi(h->z1 + ((f * h->z2) >> 15), -60000, 60000); h->z2 = clampi(h->z2 + ((f * (s - h->z1 - ((7000 * h->z2) >> 15))) >> 15), -60000, 60000);
        s = h->z2 + (s >> 3); e -= (e >> (h->type ? 9 : 10)) + 2; break;
    case 2:   /* WHINE: up and down, nasal */
        h->ph2 += 30000u; h->inc = (900u + (uint32_t)((kt_sine(h->ph2) + 32768) >> 6)) * 97391u; h->ph += h->inc; s = kt_sine(h->ph) + (kt_sine(h->ph * 2u) >> 1);
        e = h->t < 3000u ? (int32_t)h->t * 8 : e - (e >> 12) - 1; if (h->t > 40000u) e = 0; break;
    case 3:   /* PANT: breathy in-out */
        h->z1 += ((n - h->z1) * 9000) >> 15; s = (h->z1 * ((h->t % 6000u) < 2600u ? 2 : 1)) * (int32_t)KT_EXPDEC[clampi((int32_t)(h->t % 3000u) >> 4, 0, 254)] >> 15;
        if (h->t > 24000u) e -= (e >> 9) + 1; break;
    case 4:   /* TAIL THUMP on the floor */
        h->inc -= h->inc >> 10; h->ph += h->inc; s = kt_sine(h->ph) + (n >> 3); e -= (e >> 9) + 2; break;
    default:  /* SQUEAKY TOY */
        h->ph2 += 90000u; h->inc = (1400u + (uint32_t)((kt_sine(h->ph2) + 32768) >> 5)) * 97391u; h->ph += h->inc; s = h->ph < 0x80000000u ? 10000 : -10000; e -= (e >> 11) + 2; break;
    }
    if (e < 0) e = 0;
    h->env = e;
    if (!e && h->t > 64u) { h->on = 0; return; }
    s = (clamp16(s) * e) >> 15;
    if (h->type == 0 || h->type == 4) { *l += s; *r += s >> 2; } else if (h->type == 1 || h->type == 5) { *l += s >> 2; *r += s; } else { *l += s; *r += s; }
}
static void w_fx(int32_t *x, int32_t *y) { (void)x; (void)y; }

#elif MV_PART == 2
static const char W_TITLE[] = "MO ZART & FR EUD", W_SUB[] = "TWO DOGS, EIGHT DREAMS";
static const uint8_t W_BTN[14] = {A_OCT_DN, A_OCT_UP, A_SHIMMER, A_W1, A_W2, A_PATCH, A_W3, A_SAY, A_HELP, A_SAVE, A_W0, A_DRUMS, A_AUTO, A_HOLD};
static const char *const W_ACT_NAME[A_N] = {"LOW WOOF", "HIGH YIP", "MOONLIGHT", "LEASH", "SLOW WAKE", "BANK", "FOCUS", "FLASH",
    "GOOD DOG GUIDE", "SAVED", "PITTER PAT", "PAW BEAT", "DOG DREAMS", "STAY", "MO ZART & FR EUD", "TREAT TIME", "ZOOMIES", "SLEEPY", "WALKIES", "", "", "", ""};
static const uint8_t W_KNOB_P[6] = {P_SIZE, P_DENS, P_SCAT, P_DRIFT, P_SPACE, P_TONE};
static const char *const W_KNOB_NAME[6] = {"HOWL", "DUET", "SNIFF", "TAIL", "KENNEL", "FUR"};
static const char *const W_HELP[10] = {"K1 HOWL     K2 DUET", "K3 SNIFF    K4 TAIL", "SEL KENNEL  ALG FUR", "PRESETS: 8 DREAMS",
    "BLACK KEYS: WOOF YIP", "ARP TREAT TIME", "SCL ZOOMIES ENV SLEEPY", "EDIT WALKIES FX MOON", "LFO LEASH (PATCH)", "GLO: THEY SAY HELLO"};
static const vx_seg_t W5_MF[] = {   /* "MO ZART AND FR EUD", howled in two parts */
    {  80,  280, 1100, 2300, 255, 70, 40, 110,  0, 0, 0 }, { 260,  460,  790, 2400, 255,170, 55, 255,  0, 0, 0 },
    {  60,  300, 1600, 2700,  40, 40, 60,  60,180, 1, 5 }, { 200,  760, 1300, 2600, 255,220,130, 255,  0, 1, 5 }, {  50,  430, 1180, 1650, 220,150, 70, 150,  0, 1, 5 }, {  40,  400, 1800, 2800,  40, 30, 30,   0,240, 1, 5 },
    {  60,  700, 1600, 2500, 200,150, 90, 200,  0, 2, 3 }, {  50,  270, 1550, 2500, 255, 80, 50, 120,  0, 2, 3 },
    {  60, 1300, 2600, 3300,  30, 60, 90,   0,200, 3, 7 }, {  40,  430, 1180, 1650, 220,150, 70, 150,  0, 3, 7 },
    { 160,  460,  790, 2400, 255,170, 55, 250,  0, 3, 9 }, { 200,  300, 2200, 3000, 255,200,140, 245,  0, 3, 7 }, {  60,  300, 1700, 2700,  40, 30, 30,   0,  0, 3, 7 },
    { 200,  300, 1700, 2700,  10,  0,  0,   0,  0, 3, 5 },
};
static uint8_t w5_flag[4] = {0, 0, 0, 0};                       /* TREAT TIME ZOOMIES SLEEPY WALKIES */
static uint32_t w5_next_treat;
static int w_transpose(void) { return -5; }
static void w_note_on(wv_t *v) { v->inc = v->tinc - (v->tinc >> 3) * (uint32_t)w5_scoop / 64u; }   /* start below: the scoop */
static void w_phrase(int which) { (void)which; ap_vx_tab = W5_MF; ap_vx_n = sizeof W5_MF / sizeof W5_MF[0]; ap_vx_style = 4; ap_vx_fs = 256; ap_vx_base = 57; ap_vx_harm = 1; }
static uint16_t w_bk_pattern(uint32_t b) { static const uint16_t P[6] = {0x0101, 0x0505, 0x0001, 0x3333, 0x1111, 0x0011}; return P[b % 6u]; }
static void w_action(int i) { if (i < 4) w5_flag[i] ^= 1u; }
static int w_action_state(int i) { return i < 4 ? w5_flag[i] : -1; }
static void w_params(void)
{
    static const int8_t IV[8] = {3, 4, 5, 7, 8, 9, 12, -5};
    int sc = cur_planet < 0 ? 0 : cur_planet;
    w5_duet = IV[((S.p[P_DENS] >> 4) + sc) & 7];
    w5_lp1 = clampi(5000 + S.p[P_TONE] * 60 + sc * 900 + av_dest_mod(5) * 200, 1500, 30000); w5_lp2 = clampi(w5_lp1 + 3000, 1500, 32000);
    w5_tail = S.p[P_DRIFT] / 2 + (w5_flag[1] ? 30 : 0);
    w5_scoop = S.p[P_SIZE] / 2; w5_zoom = w5_flag[1];
    {   uint32_t bpm = (w5_flag[2] ? 60u : 92u) + S.p[P_DRIFT] / 4u; ap_bk_period = (uint32_t)(KT_FS * 60u / (4u * bpm)); }
    ap_bk_types = 6u; ap_wv_gain = w5_flag[2] ? 15000 : 20000; ap_hit_gain = 22000;
}
typedef struct { uint8_t on, type, var; uint16_t age; int16_t x, y; } w5o_t;
static w5o_t w5o[12];
static void w_update(uint32_t dt)
{
    int type, var, amp, i;
    while (mv_take_event(&type, &var, &amp)) {
        for (i = 0; i < 12; i++) if (!w5o[i].on) break;
        if (i == 12) i = (int)(m_rand() % 12u);
        w5o[i].on = 1; w5o[i].type = (uint8_t)type; w5o[i].var = (uint8_t)var; w5o[i].age = 0;
        w5o[i].x = (int16_t)((type == 1 || type == 5) ? 170 + (int)(m_rand() % 50u) : 30 + (int)(m_rand() % 60u)); w5o[i].y = (int16_t)(60 + (int)(m_rand() % 40u));
    }
    for (i = 0; i < 12; i++) if (w5o[i].on && (w5o[i].age += (uint16_t)dt) > 1000u) w5o[i].on = 0;
    if (w5_flag[0] && !warp && now_ms >= w5_next_treat) { ap_bk_shot_k = m_rand() % 2u; ap_bk_shot++; w5_next_treat = now_ms + 700u + m_rand() % 2200u; }   /* TREAT TIME */
}
static void w_paint(void) {}
static void w_overlay(void)
{
    int i;
    if (w5_flag[3]) for (i = 0; i < 8; i++) {                    /* WALKIES: paw prints march across the floor */
        int x = (int)((now_ms / 30u + (uint32_t)i * 16u) % 130u) - 5, y = 112 - (i & 1) * 3;
        f_ellipse(x, y, 2, 1, RGB565(60, 40, 30), RGB565(90, 60, 40)); f_dot(x - 2, y - 2, RGB565(90, 60, 40)); f_dot(x + 2, y - 2, RGB565(90, 60, 40));
    }
}

#elif MV_PART == 4
static void w_vec(void)
{
    int i, k;
    const kt_planet_t *P = &KT_PLANETS[cur_planet];
    uint16_t acc = RGB565(P->gl2[0], P->gl2[1], P->gl2[2]);
    if (warp == 2) return;
    for (i = 0; i < 128; i += 2) pxadd(4 + i * 232 / 127, 226 - sc_snap[0][i] * 10 / 32768, acc);    /* the sniff trail */
    for (i = 0; i < 12; i++) {
        w5o_t *o = &w5o[i];
        uint32_t a = 256u - (uint32_t)o->age * 256u / 1000u;
        static const char *const T[6] = {"WOOF!", "YIP!", "", "HUFF", "", "SQUEAK"};
        if (!o->on) continue;
        if (o->type == 2) { for (k = 0; k < 3; k++) polygon(o->x + k * 10, o->y - o->age / 30, 3, 4, 0x20000000u, scale565(RGB565(255, 120, 160), a)); continue; }
        if (o->type == 4) { polygon(o->x, 220, 4 + o->age / 60, 12, 0, scale565(RGB565(200, 160, 120), a)); continue; }
        shade_rect(o->x - 4, o->y - 4 - o->age / 40, 52, 16, 110);
        text(o->x, o->y - o->age / 40, &FONT_S, T[o->type], scale565(RGB565(255, 250, 230), a), a);
    }
}
#endif
