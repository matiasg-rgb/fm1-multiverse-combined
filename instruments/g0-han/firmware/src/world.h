/* SPDX-License-Identifier: GPL-3.0-only */
/* ==================================================================================================================
 * WORLD 19 · G0 HAN (v2) — the little robot with a camera eye, now in a post-apocalyptic steampunk wasteland under a
 * synthwave sun. It is built from parts (brass dome, copper band, eye, antenna, arms, legs, and as it evolves rivets,
 * a boiler chimney, a gauge, gears, plates and a neon core) and every knob and button takes it apart its own way:
 * GRAVITY floats the parts off (or squashes them), GLITCH dissolves it into dust, TAPE melts it, TEMPO sets its gears
 * and clockwork spinning, ECHO leaves neon ghosts, WARMTH heats the boiler until it glows and steams. POD opens it into
 * little machines. Sound: each world's voice with a synthwave layer (supersaw shimmer, chorus, gated snare, outrun
 * bass, an arpeggiator tied to the eye), and a steam/rust/VHS flavour from the THEME.
 * ================================================================================================================== */
#if MV_PART == 1
#define W_OWN_WORLD 1
#define W_NO_GENERIC_GEOM 1
static volatile int32_t w19_mode, w19_cut = 20000, w19_glitch, w19_tape, w19_chords, w19_beat, w19_scene, w19_wobd = 0;
static volatile int32_t w19_e_d = 6000, w19_e_fb = 9000, w19_e_wet = 5000, w19_e_lp = 20000;
static volatile int32_t w19_flav, w19_drive, w19_steam, w19_chor, w19_bass_root = 36;
static volatile uint32_t w19_step = 6000u, w19_stut_req, w19_stut_seen;
static volatile int32_t w19_lvl_audio;
static int16_t w19_eb[8192] KT_POOL;
static int16_t w19_sb[4096] KT_POOL;                              /* the last moments, for the glitch stutter */
static int16_t w19_cb[1024] KT_POOL;                              /* the chorus: a short line that sways */
static uint32_t w19_clk, w19_sn, w19_ew, w19_sw, w19_cw, w19_cph, w19_lfo, w19_half, w19_nz = 0x9E3779B9u, w19_stut_left, w19_stut_pos, w19_stut_len, w19_stut_start;
static int32_t w19_eo, w19_lp[2], w19_ash[2], w19_bed, w19_crk, w19_rain, w19_hiss;
typedef struct { uint8_t type, var; } w19rq_t;
static w19rq_t w19_rq[8];
static volatile uint32_t w19_rq_head, w19_rq_tail;
static uint32_t w19_rnd(void) { w19_nz ^= w19_nz << 13; w19_nz ^= w19_nz >> 17; w19_nz ^= w19_nz << 5; return w19_nz; }
static int32_t w19_saw(uint32_t ph) { return (int32_t)(ph >> 17) - 16384; }
static int32_t w19_triw(uint32_t ph) { uint32_t t = ph >> 16; return t < 32768u ? (int32_t)t * 2 - 32768 : (int32_t)(65535u - t) * 2 - 32768; }
static void w_voice(wv_t *v, int32_t *l, int32_t *r)
{
    int32_t s = 0, a, idx = (int32_t)(v - wv), mode = w19_mode, att = 6, rel = 11;
    uint32_t inc;
    v->inc += (uint32_t)(((int32_t)v->tinc - (int32_t)v->inc) >> 5);
    inc = v->inc;
    if (w19_wobd) inc += (uint32_t)(((int64_t)(int32_t)(inc >> 10) * ((kt_sine(w19_lfo * 3u) * w19_wobd) >> 15)) >> 6);   /* TAPE: the wow */
    switch (mode) {
    case 0: {   /* THE ROBOT: a bleep, a pulse with a little chirp at its start */
        uint32_t i2 = inc + (v->t < 700u ? inc >> 3 : 0u);
        v->ph[0] += i2; s = v->ph[0] < 0x50000000u ? 11000 : -11000;
        v->z[0] += ((s - v->z[0]) * (w19_cut >> 1)) >> 15; s = v->z[0]; att = 3; rel = 10;
        break; }
    case 1: {   /* COOL POSE: a funky pluck, the filter snapping shut */
        int32_t f = (w19_cut >> 2) + (v->t < 9000u ? (int32_t)(9000u - v->t) * 2 : 0);
        v->ph[0] += inc; v->ph[2] += inc + (inc >> 9);
        s = (w19_saw(v->ph[0]) + w19_saw(v->ph[2])) >> 1;
        v->z[0] += ((s - v->z[0]) * clampi(f, 800, 30000)) >> 15; v->z[1] += ((v->z[0] - v->z[1]) * clampi(f, 800, 30000)) >> 15; s = v->z[1] * 2;
        att = 2; rel = 9;
        break; }
    case 2: case 5: {   /* SPACE: a slow pad of three saws (DEEP: the same, dark and heavy) */
        v->ph[0] += inc; v->ph[2] += inc + (inc >> 8); v->ph[3] += inc - (inc >> 8);
        s = (w19_saw(v->ph[0]) + w19_saw(v->ph[2]) + w19_saw(v->ph[3])) / 2;
        v->z[0] += ((s - v->z[0]) * (mode == 5 ? 2600 : (w19_cut >> 2))) >> 15; v->z[1] += ((v->z[0] - v->z[1]) * (mode == 5 ? 3200 : (w19_cut >> 2))) >> 15; s = v->z[1] * 2;
        att = mode == 5 ? 11 : 10; rel = 13;
        break; }
    case 3: {   /* POD OPENS (the foundry): a mechanical pluck, a square that ticks */
        v->ph[0] += inc; s = (v->ph[0] >> 31) ? 9000 : -9000; s += w19_saw(v->ph[0] * 2u) >> 2;
        s = (s >> 9) << 9; att = 2; rel = 8;
        if (v->t > 6000u && v->on) v->tgt -= v->tgt >> 10;
        break; }
    case 4: {   /* LOFI: an electric piano, a bell on the attack, a slow tremolo */
        int32_t e = 32767 - (int32_t)(v->t > 30000u ? 30000u : v->t);
        v->ph[0] += inc; v->ph[2] += inc;
        s = kt_sine(v->ph[0] + (uint32_t)(((kt_sine(v->ph[2]) * (e >> 4)) >> 13) << 16)) * 3 / 4 + ((kt_sine(v->ph[0] * 7u) * (e >> 2)) >> 17);
        s = (s * (26000 + (kt_sine(w19_lfo * 5u) >> 3))) >> 15; att = 4; rel = 12;
        break; }
    case 6: {   /* RED HYPER: a bright supersaw, high */
        v->ph[0] += inc; v->ph[2] += inc + (inc >> 7); v->ph[3] += inc - (inc >> 7); v->ph[1] += inc * 2u + (inc >> 6);
        s = (w19_saw(v->ph[0]) + w19_saw(v->ph[2]) + w19_saw(v->ph[3]) + (w19_saw(v->ph[1]) >> 1)) / 2;
        v->z[0] += ((s - v->z[0]) * (w19_cut >> 1)) >> 15; s = v->z[0]; att = 3; rel = 10;
        break; }
    default: {  /* FRUITY: a glossy marimba */
        int32_t e = v->t > 26000u ? 0 : 32767 - (int32_t)(v->t * 32767u / 26000u);
        v->ph[0] += inc; s = kt_sine(v->ph[0]) + ((kt_sine(v->ph[0] * 4u) * (e >> 1)) >> 15);
        s = (s * (e + 3000)) >> 15; att = 2; rel = 10;
        break; }
    }
    if (w19_flav == 1 && mode != 6) {                             /* NEON: a supersaw shimmer on top of every voice */
        v->z[3] = (int32_t)((uint32_t)v->z[3] + inc + (inc >> 6)); v->z[4] = (int32_t)((uint32_t)v->z[4] + inc - (inc >> 6));
        s += (w19_saw((uint32_t)v->z[3]) + w19_saw((uint32_t)v->z[4])) >> 2;
    } else if (w19_flav == 0 && mode != 4 && mode != 7) s += (s * kt_sine(v->ph[0] * 3u)) >> 17;   /* RUST: a ring of metal in it */
    if (w19_chords && mode != 1 && mode != 3) {                   /* CHORDS (the calliope): a third and a fifth with every note */
        v->ph[1] += inc * 5u / 4u + (inc >> 9); s += w19_triw(v->ph[1]) >> 2;
        v->z[5] = (int32_t)((uint32_t)v->z[5] + inc * 3u / 2u); s += w19_triw((uint32_t)v->z[5]) >> 2;
    }
    if (v->on) v->amp += (v->tgt - v->amp) >> att;
    else { v->amp -= (v->amp >> rel) + 1; if (v->amp < 0) v->amp = 0; }
    v->t++;
    a = (clamp16(s) * v->amp) >> 15;
    *l += (a * (idx & 1 ? 13000 : 19000)) >> 15; *r += (a * (idx & 1 ? 19000 : 13000)) >> 15;
}
static void w_hit_init(wh_t *h)
{
    uint32_t v = h->var & 15u, ty = h->type % 13u;
    static const uint16_t HZ[13] = {900, 0, 0, 500, 0, 1300, 523, 52, 200, 0, 0, 0, 0};
    static const uint16_t KZ[6] = {700, 900, 600, 500, 1600, 1200};
    if (ty == 10u || ty == 11u) { h->inc = 99531u * (KT_SEMI_Q16[h->var > 120 ? 120 : h->var] >> 8); h->inc2 = h->inc; return; }   /* bass and arp: a real note */
    if (ty == 12u) { h->inc = (uint32_t)KZ[h->var % 6u] * 97391u; h->inc2 = h->inc; return; }
    h->inc = ((uint32_t)HZ[ty] + v * 37u) * 97391u; h->inc2 = h->inc;
    if (ty == 4u) w19_stut_req++;                                 /* GLITCH: the sound catches on itself */
}
static void w_hit(wh_t *h, int32_t *l, int32_t *r)
{
    int32_t s = 0, e = h->env, n = (int32_t)(w19_rnd() >> 17) - 16384;
    uint32_t t = h->t;
    switch (h->type) {
    case 0: {   /* BLEEP: the robot talks, two tones that bend */
        uint32_t f = (t / 1800u) & 1u ? h->inc + (h->inc >> 1) : h->inc;
        h->ph += f + (uint32_t)(kt_sine(t * 90000u) >> 4) * 400u; s = (h->ph >> 31) ? 9000 : -9000; h->z1 += ((s - h->z1) * 9000) >> 15; s = h->z1;
        if (t > 7000u) e -= (e >> 8) + 20;
        break; }
    case 1: {   /* CLANK: the anvil: partials that do not agree, a knock of noise */
        h->ph += 330u * 97391u; h->ph2 += 797u * 97391u; h->z3 = (int32_t)((uint32_t)h->z3 + 1513u * 97391u);
        s = (kt_sine(h->ph) + kt_sine(h->ph2) + kt_sine((uint32_t)h->z3)) / 3 + (t < 400u ? n : 0); e -= (e >> 10) + 4;
        break; }
    case 2: {   /* STEAM: hiss through a band that falls, a valve letting go */
        int32_t f = 2 * kt_sine((uint32_t)(2600 - (t < 20000u ? t / 9u : 2200u)) * 48696u), hi, g = t < 3000u ? (int32_t)t * 10 : 30000;
        h->z1 = clampi(h->z1 + ((f * h->z2) >> 15), -60000, 60000); hi = n - h->z1 - ((7000 * h->z2) >> 15); h->z2 = clampi(h->z2 + ((f * hi) >> 15), -60000, 60000);
        s = ((h->z2 + (hi >> 2)) * g) >> 15; if (t > 14000u) e -= (e >> 9) + 6;
        break; }
    case 3: {   /* BUBBLE: a blip that rises, then another */
        uint32_t tt = t % 5000u;
        h->ph += h->inc + tt * 900u; s = tt < 3500u ? (kt_sine(h->ph) * (int32_t)(3500u - tt)) / 3500 : 0; if (t > 15000u) e = 0;
        break; }
    case 4:     /* GLITCH: a crushed click (the stutter is in the bed) */
        s = ((n >> 11) << 11) * (t < 1500u ? 1 : 0); if (t > 2000u) e = 0;
        break;
    case 5: {   /* POP: a glossy button: a quick drop in pitch and a click */
        h->inc -= h->inc >> 9; h->ph += h->inc; s = kt_sine(h->ph) + (t < 120u ? n : 0); e -= (e >> 9) + 12;
        break; }
    case 6: {   /* the intro: it boots up, four bells, a whirr of gears, a breath of steam */
        uint32_t k = t / 7000u; static const uint8_t ST[4] = {0, 4, 7, 12};
        h->ph += (h->inc * (uint32_t)(KT_SEMI_Q16[60 + ST[k < 4u ? k : 3u]] >> 8)) >> 8; h->ph2 += 60u * 97391u + t * 6u;
        h->z1 += ((n - h->z1) * 3000) >> 15;
        s = ((kt_sine(h->ph) + (kt_sine(h->ph * 3u) >> 2)) * (int32_t)(7000u - t % 7000u)) / 7000 + (t < 30000u ? (w19_saw(h->ph2) >> 3) : 0) + (t > 30000u && t < 42000u ? (n - h->z1) >> 2 : 0);
        if (t > 42000u) e -= (e >> 9) + 8;
        break; }
    case 7:     /* kick */
        h->ph += h->inc + (uint32_t)(((uint64_t)h->inc * 3u * (uint32_t)e) >> 15); s = kt_sine(h->ph); e -= (e >> 10) + 3;
        break;
    case 8:     /* rim (lofi), or the synthwave snare: a gated room that stops dead */
        h->ph += h->inc; h->z1 += ((n - h->z1) * 14000) >> 15;
        if (w19_scene == 4) { s = (t < 900u ? kt_sine(h->ph * 4u) : 0) + ((n - h->z1) >> 2); e -= (e >> 9) + 8; }
        else { s = (kt_sine(h->ph) * (t < 2500u ? 1 : 0) >> 1) + (n - h->z1) + ((n - h->z1) >> 1); if (t < 5600u) e -= (e >> 12) + 1; else e -= (e >> 4) + 60; }
        break;
    case 9:     /* hat, or a shaker */
        h->z1 += ((n - h->z1) * 26000) >> 15; s = (n - h->z1) >> (w19_scene == 4 ? 1 : 0); e -= (e >> 6) + (w19_scene == 4 ? 30 : 60);
        break;
    case 10: {  /* the bass: outrun, two saws an octave apart and a filter closing (lofi and the deep: a round sub) */
        h->ph += h->inc; h->ph2 += (h->inc >> 1) + (h->inc >> 9);
        if (w19_scene == 4 || w19_scene == 5) { s = kt_sine(h->ph) + (kt_sine(h->ph * 2u) >> 3); e -= (e >> 11) + 2; }
        else { int32_t f = 1500 + (e >> 2); s = w19_saw(h->ph) + w19_saw(h->ph2); h->z1 += ((s - h->z1) * f) >> 15; h->z2 += ((h->z1 - h->z2) * f) >> 15; s = h->z2 * 2; e -= (e >> 10) + 3; }
        if (t > 9000u) e -= e >> 6;
        break; }
    case 11: {  /* the arp: a bright pluck */
        int32_t f = 2000 + (e >> 1);
        h->ph += h->inc; h->ph2 += h->inc + (h->inc >> 8);
        s = ((h->ph >> 31) ? 8000 : -8000) + (w19_saw(h->ph2) >> 1);
        h->z1 += ((s - h->z1) * f) >> 15; s = h->z1; e -= (e >> 9) + 6;
        break; }
    default:    /* 12: a knob's own gesture, small */
        switch (h->var % 6u) {
        case 0: h->z1 += ((n - h->z1) * 7000) >> 15; s = (n - h->z1) >> 1; e -= (e >> 10) + 8; break;                         /* WARMTH: a puff of steam */
        case 1: h->inc -= h->inc >> 11; h->ph += h->inc; s = kt_sine(h->ph) >> 1; e -= (e >> 11) + 4; break;                   /* GRAVITY: a falling whoop */
        case 2: if (t % 400u == 0u) h->inc = (300u + w19_rnd() % 2000u) * 97391u; h->ph += h->inc; s = (h->ph >> 29) & 1u ? 7000 : -7000; e -= (e >> 10) + 6; break;   /* GLITCH */
        case 3: h->ph += h->inc + (uint32_t)((kt_sine(t * 9000u) * (int32_t)(h->inc >> 6)) >> 15); s = kt_sine(h->ph) >> 1; e -= (e >> 11) + 3; break;   /* TAPE: a bent tone */
        case 4: h->ph += h->inc; s = t < 600u ? kt_sine(h->ph) : 0; e -= (e >> 8) + 20; break;                                  /* TEMPO: a tick */
        default: h->ph += h->inc; s = kt_sine(h->ph) >> 1; e -= (e >> 10) + 4; break;                                           /* ECHO: a ping */
        }
        break;
    }
    if (e < 0) e = 0;
    h->env = e;
    if (!e && h->t > 64u) { h->on = 0; return; }
    s = (clamp16(s) * e) >> 15;
    if (h->type == 10 || h->type == 11) { *l += (s * 22) >> 5; *r += (s * 22) >> 5; return; }
    *l += (s * (24 + (h->var & 3))) >> 5; *r += (s * (30 - (h->var & 3))) >> 5;
}
static void w_fx(int32_t *x, int32_t *y)
{
    int32_t L = *x, R = *y, o, m;
    if (w19_rq_head != w19_rq_tail) { uint32_t i = w19_rq_tail & 7u; mv_hit_start(w19_rq[i].type, w19_rq[i].var); w19_rq_tail++; }
    if (w19_beat && ++w19_clk >= w19_step) {                     /* the beat, per world: kick, the gated snare, hats, and the outrun bass */
        static const uint16_t P[8][4] = {{0x0101, 0x1010, 0x4444, 0x5555}, {0x0909, 0x1010, 0x5555, 0x5555}, {0x0001, 0x0000, 0x1111, 0x0101}, {0x0111, 0x1010, 0x5555, 0x0909},
                                         {0x0105, 0x1010, 0x5555, 0x0101}, {0x0001, 0x0100, 0x0000, 0x0001}, {0x5555, 0x1010, 0xFFFF, 0xFFFF}, {0x0101, 0x1010, 0x4444, 0x1111}};
        const uint16_t *p = P[w19_scene & 7];
        int k;
        w19_clk = 0; w19_sn = (w19_sn + 1u) & 15u;
        for (k = 0; k < 3; k++) if (p[k] >> w19_sn & 1u) mv_hit_start(7u + (uint32_t)k, w19_sn);
        if (p[3] >> w19_sn & 1u) mv_hit_start(10u, (uint32_t)clampi(w19_bass_root + ((w19_scene == 6 ? (w19_sn & 1u) : (w19_sn >> 1) & 1u) ? 12 : 0), 24, 96));
        if (w19_glitch > 30 && (w19_rnd() & 127u) < (uint32_t)w19_glitch / 3u) w19_stut_req++;   /* GLITCH: now and then the beat catches */
    }
    if ((w19_half ^= 1u) != 0u) {                                 /* the room: crackle and rain (lofi), a hum (space), the deep, and steam */
        int32_t nz = (int32_t)(w19_rnd() >> 17) - 16384;
        w19_lfo += 40000u;
        w19_bed = 0;
        if (w19_scene == 4) { if ((w19_rnd() & 2047u) < 6u) w19_crk = (w19_rnd() & 1u) ? 14000 : -14000; w19_crk -= w19_crk >> 2; w19_rain += (nz - w19_rain) >> 3; w19_bed = w19_crk + ((nz - w19_rain) >> 4); }
        else if (w19_scene == 2) w19_bed = kt_sine(w19_lfo * 267u) >> 7;
        else if (w19_scene == 5) { w19_rain += (nz - w19_rain) >> 7; w19_bed = w19_rain >> 1; }
        else if (w19_flav == 2) { if ((w19_rnd() & 4095u) < 5u) w19_crk = (w19_rnd() & 1u) ? 9000 : -9000; w19_crk -= w19_crk >> 2; w19_bed = w19_crk; }   /* ASH: a gramophone's dust */
        w19_hiss += (nz - w19_hiss) >> 2;
        if (w19_steam) w19_bed += ((nz - w19_hiss) * w19_steam) >> 8;   /* the boiler breathing */
        if (w19_flav == 4) w19_bed += nz >> 6;                    /* VHS: tape hiss */
    }
    L += w19_bed; R += w19_bed;
    w19_sb[w19_sw & 4095u] = (int16_t)clamp16((L + R) >> 1); w19_sw++;
    if (w19_stut_req != w19_stut_seen) { w19_stut_seen = w19_stut_req; w19_stut_len = 900u + (w19_rnd() % 2400u); w19_stut_start = w19_sw - w19_stut_len; w19_stut_left = 9000u + (w19_rnd() % 9000u); w19_stut_pos = 0; }
    if (w19_stut_left) { w19_stut_left--; m = w19_sb[(w19_stut_start + (w19_stut_pos++ % w19_stut_len)) & 4095u]; m = (m >> 7) << 7; L = R = m; }
    if (w19_glitch > 64) { int b = (w19_glitch - 64) / 9; L = (L >> b) << b; R = (R >> b) << b; }
    if (w19_drive) {                                              /* WARMTH: the valves glow, the sound saturates */
        int32_t g = 32768 + w19_drive * 700;
        L = clamp16((L * (g >> 6)) >> 9); R = clamp16((R * (g >> 6)) >> 9);
        L = L - ((((L * L) >> 15) * L) >> 15) / 3; R = R - ((((R * R) >> 15) * R) >> 15) / 3;
    }
    if (w19_flav == 2) { w19_ash[0] += ((L - w19_ash[0]) * 9000) >> 15; w19_ash[1] += ((R - w19_ash[1]) * 9000) >> 15; L = w19_ash[0]; R = w19_ash[1]; }   /* ASH: an old record */
    w19_lp[0] += ((L - w19_lp[0]) * w19_cut) >> 15; w19_lp[1] += ((R - w19_lp[1]) * w19_cut) >> 15; L = w19_lp[0]; R = w19_lp[1];
    if (w19_chor) {                                               /* the chorus: neon, VHS, space and hyper */
        int32_t c1, c2; uint32_t d1, d2;
        w19_cph += 58000u;
        w19_cb[w19_cw & 1023u] = (int16_t)clamp16((L + R) >> 1);
        d1 = 260u + (uint32_t)((kt_sine(w19_cph) + 32768) >> 8); d2 = 260u + (uint32_t)((kt_sine(w19_cph + 0x80000000u) + 32768) >> 8);
        c1 = w19_cb[(w19_cw - d1) & 1023u]; c2 = w19_cb[(w19_cw - d2) & 1023u]; w19_cw++;
        L += (c1 * w19_chor) >> 6; R += (c2 * w19_chor) >> 6;
    }
    {   int32_t d = w19_e_d + (w19_tape ? (kt_sine(w19_lfo * 2u) >> 7) : 0);   /* the tape echo: it wows with TAPE */
        o = w19_eb[(w19_ew - (uint32_t)d) & 8191u]; w19_eo += ((o - w19_eo) * w19_e_lp) >> 15;
        w19_eb[w19_ew & 8191u] = (int16_t)clamp16(((L + R) >> 1) + ((w19_eo * w19_e_fb) >> 15)); w19_ew++;
        L += (w19_eo * w19_e_wet) >> 15; R += (w19_eo * w19_e_wet) >> 15; }
    w19_lvl_audio = (L < 0 ? -L : L);
    *x = clamp16(L); *y = clamp16(R);
}

#elif MV_PART == 2
static const char W_TITLE[] = "G0 HAN", W_SUB[] = "A LITTLE ROBOT WITH A CAMERA EYE";
static const uint8_t W_BTN[14] = {A_OCT_DN, A_OCT_UP, A_W1, A_W2, A_W3, A_W5, A_PATCH, A_SAY, A_HELP, A_SAVE, A_W6, A_W0, A_W4, A_HOLD};
static const char *const W_ACT_NAME[A_N] = {"DOWN", "UP", "SHIMMER", "WIRING", "SWELL", "BANK", "FOCUS", "GLOW",
    "HOW IT WORKS", "SAVED", "PULSE", "DRUMS", "DRIFT", "SUSTAIN", "HELLO!", "BEAT", "GLITCH", "CALLIOPE", "TAPE", "MACHINES", "THEME", "EYE ARP", ""};
static const uint8_t W_KNOB_P[6] = {P_TONE, P_SIZE, P_SCAT, P_DRIFT, P_DENS, P_SPACE};
static const char *const W_KNOB_NAME[6] = {"WARMTH", "GRAVITY", "GLITCH", "TAPE", "TEMPO", "ECHO"};
static const char *const W_HELP[10] = {"K1 WARMTH: BOILER, DRIVE", "K2 GRAVITY: PARTS FLOAT", "K3 GLITCH: DISSOLVE  K4 TAPE", "SEL TEMPO: GEARS  ALG ECHO",
    "BLACK: BLEEP CLANK STEAM", " BUBBLE GLITCH POP", "FX GLITCH  SCL CALLIOPE", "ENV TAPE  LFO THEME", "ARP EYE+ARP  SEQ BEAT",
    "PLAY: IT OPENS INTO MACHINES"};
static const vx_seg_t W19_SAY[] = {   /* "GO-HAN", in a little robot voice */
    {  50,  300, 1200, 2400,  60, 40, 20, 180,  0, 0, 0 }, { 300,  500,  880, 2400, 255,180, 70, 255,  0, 0, 0 },
    {  70, 1100, 1800, 2900,  20, 30, 40,   0,160, 1, 4 }, { 340,  750, 1250, 2500, 255,200, 90, 255,  0, 1, 4 }, { 160,  280, 1700, 2600, 160, 80, 40, 230,  0, 1, 2 },
};
static const char *const W19_THEMES[5] = {"WHITE", "GRAIN", "GRID", "BLUE", "NIGHT"};
static const char *const W19_EYES[6] = {"LENS  (ARP OFF)", "SPIRAL  (ARP UP)", "SCOPE  (ARP DOWN)", "DOTS  (ARP RANDOM)", "HEART  (ARP UP-DOWN)", "STAR  (ARP OCTAVES)"};
static const char *const W19_STAGES[5] = {"", "MODULE 1: SCREWS", "MODULE 2: EXHAUST", "MODULE 3: GEARBOX", "MODULE 4: HALO"};
static int8_t w19_flag[7] = {0, 0, 0, 0, 0, 0, 0};                /* BEAT GLITCH CALLIOPE TAPE (MACHINES) (THEME) (EYE) */
static uint8_t w19_theme, w19_eyep;
static uint32_t w19_theme_t, w19_eye_t, w19_pod_req, w19_pod_seen, w19_pod_t = 0xFFFF0000u, w19_btn_t[8];
static int w19_last_note = 60, w19_bpm = 96;
static uint32_t w19_note_t;
static int w_transpose(void) { int sc = cur_planet < 0 ? 0 : cur_planet; return sc == 5 ? -12 : sc == 6 ? 12 : sc == 4 ? -12 : 0; }   /* the deep sinks an octave; hyper flies one up */
static void w_note_on(wv_t *v) { v->z[0] = v->z[1] = 0; v->z[5] = 0; w19_last_note = v->note; w19_note_t = now_ms; }
static void w_phrase(int which) { (void)which; ap_vx_tab = W19_SAY; ap_vx_n = sizeof W19_SAY / sizeof W19_SAY[0]; ap_vx_style = 2; ap_vx_fs = 256; ap_vx_base = 62; ap_vx_harm = 1; }
static uint16_t w_bk_pattern(uint32_t b) { static const uint16_t P[6] = {0x0101, 0x1010, 0x0040, 0x0404, 0x0001, 0x2020}; return P[b % 6u]; }
static void w19_req(int type, int var) { uint32_t h = w19_rq_head; if (h - w19_rq_tail < 8u) { w19_rq[h & 7u].type = (uint8_t)type; w19_rq[h & 7u].var = (uint8_t)var; w19_rq_head = h + 1u; } }
static int w19_on(int i)
{
    int sc = cur_planet < 0 ? 0 : cur_planet;
    if (i == 0 && (sc == 4 || sc == 6 || sc == 1) && w19_flag[0] == 0) return 1;   /* lofi, hyper and the pose come with a beat */
    if (i == 3 && (sc == 4 || sc == 5) && w19_flag[3] == 0) return 1;               /* lofi and the deep come with tape */
    if (i == 1 && sc == 4 && w19_flag[1] == 0) return 1;                            /* lofi glitches */
    return w19_flag[i] > 0;
}
static void w_action(int i)
{
    if (i >= 0 && i < 8) w19_btn_t[i] = now_ms;
    if (i == 4) { w19_pod_req++; return; }
    if (i == 5) { w19_theme = (uint8_t)((w19_theme + 1u) % 5u); w19_theme_t = now_ms; w19_req(12, 5); return; }
    if (i == 6) { w19_eyep = (uint8_t)((w19_eyep + 1u) % 6u); w19_eye_t = now_ms; w19_req(0, (int)w19_eyep * 2); return; }
    if (i < 4) { w19_flag[i] = (int8_t)(w19_on(i) ? -1 : 1); if (i == 0 && w19_on(0)) w19_req(7, 0); if (i == 1 && w19_on(1)) w19_req(4, 0); if (i == 2 && w19_on(2)) w19_req(2, 1); if (i == 3) w19_req(12, 3); }
}
static int w_action_state(int i) { return i < 4 ? w19_on(i) : -1; }
static int w19_ts_q8(void)                                         /* GRAVITY: how fast the world runs (q8), and the deep and hyper worlds' own */
{
    int sc = cur_planet < 0 ? 0 : cur_planet, g = 128 + (S.p[P_SIZE] - 64) * 2;
    if (sc == 5) g = g / 2; if (sc == 6) g = g * 2; if (sc == 7) g = g * 3 / 4;
    return clampi(g, 40, 560);
}
static int w19_evo, w19_stage, w19_stage_shown;
static int32_t w19_evo_acc;
static void w_params(void)
{
    int sc = cur_planet < 0 ? 0 : cur_planet, ts = w19_ts_q8();
    static const uint8_t BPM[8] = {96, 100, 84, 110, 76, 70, 92, 104};
    int32_t tone = S.p[P_TONE], gl = S.p[P_SCAT], tape = S.p[P_DRIFT], tempo = S.p[P_DENS], echo = S.p[P_SPACE];
    uint32_t bpm = (uint32_t)clampi((BPM[sc] * (80 + tempo / 2) / 112) * ts / 128, 40, 240);
    w19_bpm = (int)bpm;
    w19_scene = sc; w19_mode = sc;
    w19_cut = clampi(6000 + tone * 210 - (sc == 5 ? 9000 : 0) - (w19_theme == 1 ? 4000 : 0), 3000, 32767);
    w19_glitch = gl; w19_chords = w19_on(2); w19_beat = w19_on(0); w19_tape = w19_on(3);
    w19_wobd = (w19_tape ? 8 + tape / 3 : tape / 10) + (w19_theme == 4 ? 10 : 0);
    w19_step = (uint32_t)(KT_FS * 60u / (4u * bpm));
    w19_e_d = sc == 5 ? 7600 : 1800 + echo * 40; w19_e_fb = sc == 5 ? 22000 : 3000 + echo * 140; w19_e_wet = sc == 5 ? 12000 : 1200 + echo * 90;
    w19_e_lp = sc == 5 || w19_tape ? 7000 : 26000;
    { static const int8_t FL[5] = {3, 2, 0, 1, 4}; w19_flav = FL[w19_theme % 5u]; }
    w19_drive = clampi(tone - 64, 0, 63);
    w19_steam = w19_stage >= 2 ? clampi((tone - 70) / 3, 0, 20) : 0;
    w19_chor = (w19_theme == 3 || w19_theme == 4) ? 40 : (sc == 2 || sc == 6) ? 28 : 0;
    ap_bk_period = w19_step;
    ap_bk_types = 6u; ap_wv_gain = 15000; ap_hit_gain = 22000;
}
/* ---------------------------------------------------------------- the robot's mood, its evolution, the arp (main side) */
static int w19_happy, w19_lvl, w19_lookx, w19_looky, w19_tlx, w19_tly, w19_pop_k = -1, w19_morph_k = -1, w19_arp_i, w19_arp_note;
static uint32_t w19_intro, w19_sacc_t, w19_blink_t, w19_pop_t, w19_bub_t, w19_clank_t, w19_steam_t, w19_vis_t, w19_kick_t, w19_snare_t, w19_glitch_t;
static uint32_t w19_morph_t = 0xFFFF0000u, w19_kgest_t, w19_arp_t, w19_stage_t;
static const uint8_t W19_ARPM[6] = {0, 1, 2, 3, 4, 5};
static void w_update(uint32_t dt)
{
    int type, var, amp, k, n = 0;
    uint32_t t = now_ms;
    if (mv_say_at == 900u) mv_say_at = 3000u;
    if (!w19_intro && t > 100u) { w19_req(6, 0); w19_intro = 1; }
    w19_vis_t += dt * (uint32_t)w19_ts_q8() / 128u;                 /* the world's own clock: slow in the deep, fast in hyper */
    for (k = 0; k < NWV; k++) if (wv[k].on) n++;
    w19_lvl = clampi(mv_wv_level() + mv_hit_level(), 0, 255);
    /* happiness: playing makes it happy; WARMTH is where it rests */
    {   int base = S.p[P_TONE];
        if (n > 0 || w19_lvl > 30) w19_happy += (int)dt / 14 + w19_lvl / 96; else w19_happy -= (int)dt / 25;
        w19_happy = clampi(w19_happy, base, 255); }
    /* evolution: playing builds it up (and WARMTH stokes the boiler); a long silence and it sheds parts again */
    {   int st;
        if (n > 0 || w19_lvl > 40) w19_evo_acc += (int32_t)dt * (1 + w19_lvl / 64); else if (t - w19_note_t > 9000u) w19_evo_acc -= (int32_t)dt * 2;
        w19_evo_acc = clampi(w19_evo_acc, 0, 255 * 260); w19_evo = (int)(w19_evo_acc / 260);
        st = w19_evo / 56; if (st < (S.p[P_TONE] - 40) / 22) st = (S.p[P_TONE] - 40) / 22; st = clampi(st, 0, 4);
        if (st > w19_stage_shown && t > 3000u) { w19_stage_t = t; w19_req(1, 5); w19_req(2, 3); }
        w19_stage = st; w19_stage_shown = st; }
    if (w19_pod_req != w19_pod_seen) { w19_pod_seen = w19_pod_req; w19_pod_t = t; w19_req(1, 2); w19_req(2, 6); }
    while (mv_take_event(&type, &var, &amp)) {
        if (type == 5) { w19_pop_t = t; w19_pop_k = (int)(m_rand() % 6u); }
        if (type == 3) w19_bub_t = t;
        if (type == 1) w19_clank_t = t;
        if (type == 2) w19_steam_t = t;
        if (type == 4) w19_glitch_t = t;
        if (type == 7) w19_kick_t = t;
        if (type == 8) w19_snare_t = t;
        if (type < 6) w19_happy = clampi(w19_happy + 12, 0, 255);
    }
    if (w19_stut_left > 0u && t - w19_glitch_t > 200u) w19_glitch_t = t;
    w19_bass_root = (w19_last_note % 12) + (cur_planet == 6 ? 36 : 28);
    /* each knob: its own little sound, and the robot's own morph (drawn in w_vec) */
    {   static int prev_pl = -2; static uint8_t prev[6];
        if (cur_planet != prev_pl) { prev_pl = cur_planet; for (k = 0; k < 6; k++) prev[k] = S.p[W_KNOB_P[k]]; }
        for (k = 0; k < 6; k++) { uint8_t p = S.p[W_KNOB_P[k]]; if (p != prev[k]) { prev[k] = p; w19_morph_k = k; w19_morph_t = t; if (t - w19_kgest_t > 260u) { w19_kgest_t = t; w19_req(12, k); } } }
    }
    /* the eye's arpeggiator: the held notes, played in the eye's pattern */
    {   int md = W19_ARPM[w19_eyep % 6u];
        if (md) {
            int held[NWV], nh = 0, i, j, iv = 60000 / (w19_bpm * 4);
            for (k = 0; k < NWV; k++) if (wv[k].on) held[nh++] = wv[k].note;
            for (i = 1; i < nh; i++) { int v = held[i]; for (j = i - 1; j >= 0 && held[j] > v; j--) held[j + 1] = held[j]; held[j + 1] = v; }
            if (nh == 0) w19_arp_i = 0;
            else if (t - w19_arp_t >= (uint32_t)iv) {
                int note, c = w19_arp_i;
                w19_arp_t = t;
                switch (md) {
                case 1: note = held[c % nh]; break;
                case 2: note = held[nh - 1 - c % nh]; break;
                case 3: note = held[kt_hash((uint32_t)c * 977u + t) % (uint32_t)nh]; break;
                case 4: { int L = nh > 1 ? nh * 2 - 2 : 1, p = c % L; note = held[p < nh ? p : L - p]; break; }
                default: note = held[(c / 2) % nh] + ((c & 1) ? 12 : 0); break;
                }
                note += 12; w19_arp_note = note;
                w19_req(11, clampi(note, 24, 108)); w19_arp_i++;
            }
        }
    }
    /* where the eye looks: at the note just played, or around the room */
    if (t - w19_note_t < 1200u) { w19_tlx = clampi(((w19_last_note % 12) - 6) * 2, -10, 10); w19_tly = clampi((w19_last_note - 60) / 3, -6, 6) * -1; }
    else if (t - w19_sacc_t > 1400u + (kt_hash(w19_sacc_t) % 1600u)) { w19_sacc_t = t; w19_tlx = (int)(kt_hash(t) % 21u) - 10; w19_tly = (int)(kt_hash(t + 7u) % 11u) - 5; }
    w19_lookx += (w19_tlx * 16 - w19_lookx) / 4; w19_looky += (w19_tly * 16 - w19_looky) / 4;
    if (t - w19_blink_t > 3200u + (kt_hash(w19_blink_t) % 2500u)) w19_blink_t = t;
}
static void w_paint(void)                                          /* low-res: a clean, smooth field: white by default, nothing else */
{
    int x, y, sc = cur_planet & 7, th = w19_theme;
    uint16_t top, bot, dot = 0;
    switch (th) {
    case 4: top = RGB565(30, 32, 38); bot = RGB565(14, 15, 18); break;                          /* NIGHT */
    case 3: top = RGB565(236, 243, 252); bot = RGB565(222, 232, 246); dot = RGB565(206, 220, 240); break;   /* BLUE: a faint drafting grid */
    case 2: top = RGB565(246, 246, 244); bot = RGB565(236, 236, 234); dot = RGB565(212, 212, 210); break;   /* GRID: a dot grid */
    default: top = RGB565(252, 252, 252); bot = RGB565(236, 237, 240); break;                   /* WHITE, GRAIN */
    }
    if (th < 2) {                                                  /* each world tints the white, barely */
        static const uint8_t TT[8][3] = {{236, 237, 240}, {250, 236, 228}, {226, 230, 242}, {238, 236, 232}, {234, 230, 236}, {222, 238, 242}, {255, 228, 222}, {226, 244, 236}};
        bot = RGB565(TT[sc][0], TT[sc][1], TT[sc][2]);
    }
    for (y = 0; y < LH; y++) {
        uint16_t *f = kt_frame + y * LW, row = mix565(top, bot, (uint32_t)clampi(y * 256 / LH, 0, 256));
        for (x = 0; x < LW; x++) f[x] = row;
        if (dot) { if (th == 2) { if ((y & 7) == 4) for (x = 4; x < LW; x += 8) f[x] = dot; } else if ((y % 10) == 0) for (x = 0; x < LW; x++) f[x] = dot; else for (x = 0; x < LW; x += 10) f[x] = dot; }
    }
}
static void w_overlay(void) { }

#elif MV_PART == 4
static int w19_cx0 = 0, w19_cx1 = 239;                         /* a column window: the morph reveals a figure strip by strip */
static void w19_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)   /* a solid line (the shared one adds light; ink must cover) */
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1, dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1, err = dx + dy, n = 600;
    if ((y0 < ry0 - 2 && y1 < ry0 - 2) || (y0 >= ry0 + rh + 2 && y1 >= ry0 + rh + 2)) return;
    while (n--) {
        int32_t e2 = 2 * err;
        px(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
static int w19_isqrt(int v) { int r = 0, b = 1 << 14; if (v <= 0) return 0; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return r; }
static void w19_span(int y, int x0, int x1, uint16_t c)
{
    int yy = y - ry0; uint16_t *p;
    if ((uint32_t)yy >= (uint32_t)rh || x1 < w19_cx0 || x0 > w19_cx1) return;
    if (x0 < w19_cx0) x0 = w19_cx0;
    if (x1 > w19_cx1) x1 = w19_cx1;
    p = rb + yy * 240; for (; x0 <= x1; x0++) p[x0] = c;
}
static void w19_ell(int cx, int cy, int rx, int ry, uint16_t c)
{
    int y, y0 = cy - ry, y1 = cy + ry;
    if (rx < 1 || ry < 1 || cx + rx < 0 || cx - rx > 239) return;
    if (y0 < ry0) y0 = ry0;
    if (y1 > ry0 + rh - 1) y1 = ry0 + rh - 1;
    for (y = y0; y <= y1; y++) { int dy = y - cy, w = w19_isqrt(ry * ry - dy * dy) * rx / ry; w19_span(y, cx - w, cx + w, c); }
}
static void w19_ellh(int cx, int cy, int rx, int ry, uint16_t cl, uint16_t cr)   /* an oval painted in two halves: one face, two sides */
{
    int y, y0 = cy - ry, y1 = cy + ry;
    if (rx < 1 || ry < 1) return;
    if (y0 < ry0) y0 = ry0;
    if (y1 > ry0 + rh - 1) y1 = ry0 + rh - 1;
    for (y = y0; y <= y1; y++) { int dy = y - cy, w = w19_isqrt(ry * ry - dy * dy) * rx / ry, sk = dy / 4; w19_span(y, cx - w, cx + sk, cl); w19_span(y, cx + sk + 1, cx + w, cr); }
}
static void w19_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c)
{
    int t, y, ya, yb;
    if (y0 > y1) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    if (y1 > y2) { t = x1; x1 = x2; x2 = t; t = y1; y1 = y2; y2 = t; }
    if (y0 > y1) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    if (y2 < ry0 || y0 > ry0 + rh - 1) return;
    ya = y0 < ry0 ? ry0 : y0; yb = y2 > ry0 + rh - 1 ? ry0 + rh - 1 : y2;
    for (y = ya; y <= yb; y++) {
        int xa = y2 == y0 ? x0 : x0 + (x2 - x0) * (y - y0) / (y2 - y0), xb;
        if (y < y1) xb = y1 == y0 ? x1 : x0 + (x1 - x0) * (y - y0) / (y1 - y0); else xb = y2 == y1 ? x1 : x1 + (x2 - x1) * (y - y1) / (y2 - y1);
        if (xa > xb) { t = xa; xa = xb; xb = t; }
        w19_span(y, xa, xb, c);
    }
}
static void w19_thick(int x0, int y0, int x1, int y1, uint16_t c) { w19_line(x0, y0, x1, y1, c); w19_line(x0 + 1, y0, x1 + 1, y1, c); w19_line(x0, y0 + 1, x1, y1 + 1, c); }
static void w19_raw(int x0, int y0, int x1, int y1, uint16_t c, uint32_t seed)   /* a hand-drawn stroke: it wavers */
{
    int k, px0 = x0, py0 = y0, n = 6;
    for (k = 1; k <= n; k++) {
        uint32_t h = kt_hash(seed + (uint32_t)k * 77u);
        int xx = x0 + (x1 - x0) * k / n + (k < n ? (int)(h & 3u) - 1 : 0), yy = y0 + (y1 - y0) * k / n + (k < n ? (int)((h >> 3) & 3u) - 1 : 0);
        w19_thick(px0, py0, xx, yy, c);
        px0 = xx; py0 = yy;
    }
}
static const uint16_t W19_INK = RGB565(44, 44, 50), W19_CREAM = RGB565(248, 247, 244), W19_ORANGE = RGB565(250, 104, 38), W19_DARK = RGB565(70, 72, 80);
static const uint16_t W19_BRASS = RGB565(206, 208, 214), W19_BRASSD = RGB565(150, 152, 162), W19_STEEL = RGB565(176, 180, 190), W19_MAG = RGB565(250, 104, 38), W19_CYAN = RGB565(40, 110, 240);
static int w19_E, w19_H, w19_T, w19_G, w19_heat, w19_echo, w19_eyex = 120, w19_eyey = 110;
static uint32_t w19_gang;
static void w19_disc(int x, int y, int r, uint16_t c) { w19_ell(x, y, r, r, c); }
static void w19_limb(int x0, int y0, int x1, int y1, int r, uint16_t c)
{
    int i, n = 1 + ((x1 > x0 ? x1 - x0 : x0 - x1) + (y1 > y0 ? y1 - y0 : y0 - y1)) / 2;
    if (n > 80) n = 80;
    for (i = 0; i <= n; i++) w19_disc(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, r, c);
}
static void w19_ring(int x, int y, int r, uint16_t c) { int k; for (k = 0; k < 72; k++) { uint32_t a = (uint32_t)k * 59652323u; px(x + (kt_sine(a + 0x40000000u) * r >> 15), y - (kt_sine(a) * r >> 15), c); } }
static void w19_gear(int x, int y, int r, int teeth, uint32_t ang, uint16_t c, uint16_t hub)   /* a cog: teeth round a disc, a hub */
{
    int k; uint32_t st = 0xFFFFFFFFu / (uint32_t)teeth;
    for (k = 0; k < teeth; k++) { uint32_t a = ang + (uint32_t)k * st; w19_disc(x + (kt_sine(a + 0x40000000u) * r >> 15), y - (kt_sine(a) * r >> 15), r > 9 ? 2 : 1, c); }
    w19_disc(x, y, r - 1, c); w19_disc(x, y, r / 3 + 1, hub);
    w19_line(x, y, x + (kt_sine(ang + 0x40000000u) * (r - 2) >> 15), y - (kt_sine(ang) * (r - 2) >> 15), hub);
}
static void w19_puff(int x, int y, int age, uint32_t seed)         /* a puff of steam: it rises, grows and thins */
{
    int j;
    if (age < 0 || age > 1600) return;
    for (j = 0; j < 3; j++) {
        uint32_t h = kt_hash(seed + (uint32_t)j * 31u);
        int rr = 2 + age / 240 + (int)(h % 3u), xx = x + (int)(h % 9u) - 4 + age * ((int)((h >> 4) % 5u) - 2) / 400, yy = y - age / 26 - j * 3;
        w19_disc(xx, yy, rr, mix565(RGB565(200, 202, 210), RGB565(240, 240, 242), (uint32_t)clampi(age / 7, 0, 220)));
    }
}
static uint16_t w19_eye_col(void)                                  /* cool white-cyan when calm, warm red when happy */
{
    int hpy = w19_happy;
    return hpy < 128 ? mix565(RGB565(150, 230, 255), RGB565(255, 200, 120), (uint32_t)(hpy * 2)) : mix565(RGB565(255, 200, 120), RGB565(255, 40, 40), (uint32_t)((hpy - 128) * 2));
}
static void w19_eye(int ex, int ey, int re)                        /* the camera: a brass bezel, and a little screen that shows a pattern */
{
    uint32_t t = now_ms;
    int k, lx = w19_lookx * re / 160, ly = w19_looky * re / 160, blink = t - w19_blink_t < 140u;
    uint16_t col = w19_eye_col(), dim = scale565(col, 70u);
    w19_eyex = ex; w19_eyey = ey;
    if (w19_stage >= 4) for (k = 0; k < 24; k++) { uint32_t a = (uint32_t)k * 0x0AAAAAAAu + t * 900000u; px(ex + (kt_sine(a + 0x40000000u) * (re + 8) >> 15), ey - (kt_sine(a) * (re + 8) >> 15), (k & 1) ? W19_MAG : W19_CYAN); }   /* NEON CORE: a halo */
    w19_disc(ex, ey, re + 4, W19_INK); w19_disc(ex, ey, re + 3, W19_BRASS); w19_disc(ex, ey, re + 1, W19_BRASSD); w19_disc(ex, ey, re, RGB565(10, 12, 18));
    for (k = 0; k < 8; k++) { uint32_t a = (uint32_t)k * 0x20000000u; px(ex + (kt_sine(a + 0x40000000u) * (re + 2) >> 15), ey - (kt_sine(a) * (re + 2) >> 15), RGB565(255, 240, 190)); }   /* bezel screws */
    if (w19_happy > 150) for (k = 0; k < 16; k++) { uint32_t a = (uint32_t)k * 0x10000000u + t * 400000u; px(ex + (kt_sine(a) * (re + 6) >> 15), ey + (kt_sine(a + 0x40000000u) * (re + 6) >> 15), scale565(col, (uint32_t)(w19_happy - 100))); }
    switch (w19_eyep) {
    case 0:   /* LENS: an iris and a pupil that look around */
        w19_disc(ex + lx, ey + ly, re * 2 / 3, dim); w19_disc(ex + lx, ey + ly, re / 2, col); w19_disc(ex + lx, ey + ly, re / 4 + w19_lvl / 80, RGB565(10, 10, 14));
        w19_disc(ex + lx - re / 5, ey + ly - re / 5, 1 + re / 9, RGB565(255, 255, 255));
        break;
    case 1:   /* SPIRAL */
        for (k = 0; k < 60; k++) { uint32_t a = (uint32_t)k * 0x06000000u + t * 600000u; int rr = k * re / 62; px(ex + lx / 2 + (kt_sine(a) * rr >> 15), ey + ly / 2 + (kt_sine(a + 0x40000000u) * rr >> 15), col); }
        break;
    case 2:   /* SCOPE: what it hears */
        for (k = 0; k < re * 2 - 4; k++) { int yy = ey + (sc_snap[0][k * 2 % 120] * (re - 3)) / 32768; px(ex - re + 2 + k, clampi(yy, ey - re + 2, ey + re - 2), col); }
        break;
    case 3:   /* DOTS: a grid that brightens with the level */
        for (k = -2; k <= 2; k++) { int j; for (j = -2; j <= 2; j++) { int on = (int)(kt_hash((uint32_t)(k * 5 + j) + t / 120u) & 255u) < 60 + w19_lvl; if (k * k + j * j <= 5) w19_disc(ex + k * re / 3, ey + j * re / 3, 1 + re / 12, on ? col : dim); } }
        break;
    case 4: { /* HEART: it beats with the level */
        int s = re / 2 + w19_lvl / 40;
        w19_disc(ex - s / 2, ey - s / 4, s / 2 + 1, col); w19_disc(ex + s / 2, ey - s / 4, s / 2 + 1, col); w19_tri(ex - s, ey, ex + s, ey, ex, ey + s, col);
        break; }
    default: {/* STAR: turning */
        for (k = 0; k < 5; k++) { uint32_t a = t * 300000u + (uint32_t)k * 858993459u; int ax = ex + (kt_sine(a) * re * 4 / 5 >> 15), ay = ey - (kt_sine(a + 0x40000000u) * re * 4 / 5 >> 15); w19_tri(ex, ey, ax, ay, ex + (kt_sine(a + 429496729u) * re / 3 >> 15), ey - (kt_sine(a + 429496729u + 0x40000000u) * re / 3 >> 15), col); }
        break; }
    }
    if (blink) { int b; for (b = -re; b <= re; b++) w19_span(ey + b, ex - re, ex + re, b < 0 ? RGB565(150, 110, 60) : RGB565(120, 86, 46)); }   /* the brass shutter closes */
    else if (w19_happy > 190) for (k = -re; k <= re; k++) { int yy = ey + re / 2 + (k * k) / (re * 2); if (yy < ey + re) w19_span(yy, ex + k, ex + k, RGB565(10, 12, 18)); }   /* a smile in the lens */
}
/* the robot, in parts. pose 0 standing, 1 the cool pose, 2 flying, 3 at the desk, 4 floating, 5 diving, 6 rocket flight, 7 overgrown.
   Parts: 0 body, 1 eye, 2 antenna, 3 left arm, 4 right arm, 5 left leg, 6 right leg, 7 chimney, 8 gear, 9 gauge.
   GRAVITY floats them off along their own directions (or squashes them), TAPE melts them, GLITCH jumps and dissolves them. */
static void w19_robot(int x, int y, int s, int pose)
{
    uint32_t t = now_ms, vt = w19_vis_t;
    int R = 22 * s / 16, sway = (kt_sine(vt * 4000000u) * 2) >> 15, lw = 2 + s / 12, k, E = w19_E, H = w19_H, T = w19_T, G = w19_G, st = w19_stage;
    int ox[10], oy[10], Ry, bx, by, kyb, pump = (kt_sine(w19_gang * 2u) * 2) >> 15;
    uint16_t limb = RGB565(196, 198, 206), dome, band;
    static const uint32_t PA[10] = {0u, 0x40000000u, 0x40000000u, 0x80000000u, 0x00000000u, 0xA0000000u, 0xE0000000u, 0x20000000u, 0x60000000u, 0xC0000000u};
    static const uint8_t PD[10] = {0, 10, 46, 38, 38, 30, 30, 44, 40, 14}, PH[10] = {0, 18, 30, 10, 10, 0, 0, 26, 12, 6};
    int fl = pose >= 4 || pose == 2;
    for (k = 0; k < 10; k++) {
        uint32_t a = PA[k] + (E > 0 ? vt * (16000u + (uint32_t)k * 5000u) : 0u);
        int amt = E * PD[k] / 32;
        ox[k] = (kt_sine(a + 0x40000000u) * amt) >> 15; oy[k] = -((kt_sine(a) * amt) >> 15);
        oy[k] += H * PH[k] / 64;
        if (T) { ox[k] += (kt_sine(vt * 2600000u + (uint32_t)k * 900000000u) * T) >> 19; if (k >= 3 && k <= 6) oy[k] += T / 14; }
        if (G > 16) { uint32_t h = kt_hash((t / 70u) * 16u + (uint32_t)k); if ((int)(h & 63u) < G / 4) { ox[k] += (int)((h >> 8) % (uint32_t)(G / 3 + 1)) - G / 6; oy[k] += (int)((h >> 16) % (uint32_t)(G / 5 + 1)) - G / 10; } }
    }
    Ry = R - R * H / 200; if (Ry < R / 2) Ry = R / 2;
    bx = x + ox[0]; by = y + oy[0]; kyb = (R / 3) * Ry / R;
    dome = mix565(W19_CREAM, RGB565(255, 200, 176), (uint32_t)(w19_heat / 3)); band = mix565(W19_ORANGE, RGB565(230, 40, 30), (uint32_t)(w19_heat / 2));
        /* red hot: it shimmers */
    /* ECHO: neon ghosts of it, behind */
    for (k = w19_echo; k >= 1; k--) {
        int gx = bx - k * (fl ? 14 : 9) + sway * k, gy = by + ((kt_sine((vt - (uint32_t)k * 110u) * 1800000u) - kt_sine(vt * 1800000u)) >> 13);
        uint16_t c = (k & 1) ? W19_MAG : W19_CYAN;
        w19_ring(gx, gy, R + 1, c); w19_ring(gx, gy, R, c); w19_ring(gx, gy - R / 8, R * 9 / 16, c); w19_line(gx - R, gy + kyb, gx + R, gy + kyb, c);
    }
    /* GEARWORKS: copper plates fanned behind, and a big gear at its back */
    if (st >= 3) {
        int sd, j;
        for (sd = -1; sd <= 1; sd += 2) for (j = 0; j < 3; j++) {
            int open = 8 + E / 4 + (fl ? 6 : 0);
            w19_tri(bx + sd * R / 2, by - R / 3, bx + sd * (R + open + j * 5), by - R + j * 9 - 4, bx + sd * (R + open / 2 + j * 4), by - R / 3 + j * 11, j & 1 ? RGB565(180, 96, 48) : RGB565(150, 76, 40));
        }
        w19_gear(bx - R + 2 + ox[8], by - R / 3 + oy[8], R / 2 + 2, 10, w19_gang, W19_BRASSD, W19_INK);
    }
    /* the CALLIOPE: three brass pipes on its back, and each note blows them */
    if (w19_on(2)) {
        int j;
        for (j = 0; j < 3; j++) {
            int px0 = bx + R / 6 + j * 7 + ox[7] / 2, top = by - Ry - 8 - j * 7 + oy[7] / 2, yy;
            for (yy = top; yy < by - Ry / 2; yy++) w19_span(yy, px0, px0 + 4, (yy & 3) ? W19_BRASS : W19_BRASSD);
            w19_span(top, px0 - 1, px0 + 5, W19_INK); w19_span(top + 4, px0 + 1, px0 + 3, W19_INK);
            w19_puff(px0 + 2, top - 2, (int)(t - w19_note_t) - j * 60, (uint32_t)j * 7u + w19_note_t);
        }
    }
    /* the BOILER: a chimney (it puffs as the boiler heats, and on the beat) */
    if (st >= 2) {
        int cx = bx + R / 2 + ox[7], cy = by - Ry * 3 / 4 + oy[7], ch = R * 2 / 3, yy, j;
        for (yy = cy - ch; yy < cy + 4; yy++) w19_span(yy, cx - 3, cx + 3, (yy & 1) ? RGB565(70, 66, 72) : RGB565(90, 86, 92));
        w19_span(cy - ch, cx - 5, cx + 5, W19_INK); w19_span(cy - ch + 1, cx - 5, cx + 5, W19_BRASSD);
        if (w19_heat > 40 || t - w19_steam_t < 1500u || t - w19_kick_t < 500u) for (j = 0; j < 3; j++) w19_puff(cx, cy - ch - 2, (int)((vt * (uint32_t)(1 + w19_heat / 60) + (uint32_t)j * 533u) % 1600u), (uint32_t)j * 13u + (vt / 1600u) * 7u);
        if (t - w19_steam_t < 1600u) w19_puff(cx, cy - ch - 4, (int)(t - w19_steam_t), 99u);
    }
    /* legs and feet (TEMPO: knees that pump like pistons) */
    {   int hlx = bx - R / 3 + ox[5] - ox[0], hly = by + Ry - 2 + oy[5] - oy[0], hrx = bx + R / 3 + ox[6] - ox[0], hry = by + Ry - 2 + oy[6] - oy[0];
        int flx, fly, frx, fry;
        if (pose == 0 || pose == 1) { int sp = pose == 1 ? R : R / 2; flx = x - sp + ox[5]; fly = y + R + R * 3 / 4 + pump + oy[5]; frx = x + sp + ox[6]; fry = y + R + R * 3 / 4 - pump + oy[6]; }
        else if (pose == 2 || pose == 6) { flx = x - R - 6 + ox[5]; fly = y + R / 2 + 4 + oy[5]; frx = x - R / 2 - 8 + ox[6]; fry = y + R + 6 + oy[6]; }
        else if (pose == 3) { flx = x + R / 3 + ox[5]; fly = y + R * 2 + oy[5]; frx = x + R + ox[6]; fry = y + R * 2 + oy[6]; w19_limb(hlx, hly, flx, y + R + 4 + oy[5], lw, limb); w19_limb(hrx, hry, frx, y + R + 4 + oy[6], lw, limb); hlx = flx; hly = y + R + 4 + oy[5]; hrx = frx; hry = y + R + 4 + oy[6]; }
        else { flx = x - R + sway + ox[5]; fly = y + R + R / 2 + oy[5]; frx = x + R - sway + ox[6]; fry = y + R + R / 2 + 4 + oy[6]; }
        w19_limb(hlx, hly, flx, fly, lw, limb); w19_limb(hrx, hry, frx, fry, lw, limb);
        if (st >= 1) { w19_disc((hlx + flx) / 2, (hly + fly) / 2, lw + 1, W19_BRASSD); w19_disc((hrx + frx) / 2, (hry + fry) / 2, lw + 1, W19_BRASSD); }   /* knee joints */
        w19_ell(flx - 2, fly + 2, R / 3, R / 6, W19_DARK); w19_ell(frx + 2, fry + 2, R / 3, R / 6, W19_DARK);
        if (pose == 6 || (st >= 4 && fl)) {                         /* jets under the feet */
            int fk, fy2 = (int)(kt_hash(t / 40u) % 6u);
            for (fk = 0; fk < 2; fk++) { int fx = fk ? frx + 2 : flx - 2, fy = fk ? fry : fly; w19_tri(fx - 4, fy + 4, fx + 4, fy + 4, fx - (pose == 6 ? 18 : 0), fy + 14 + fy2, RGB565(255, 150, 40)); w19_tri(fx - 2, fy + 4, fx + 2, fy + 4, fx - (pose == 6 ? 10 : 0), fy + 9 + fy2 / 2, W19_CYAN); }
        }
    }
    /* the body: brass dome above a copper band; TAPE melts it row by row */
    {   int ky;
        for (ky = -Ry - 2; ky <= Ry + 2; ky++) {
            int dyn = ky * R / Ry, wob = T ? (kt_sine(vt * 2600000u + (uint32_t)(ky + 64) * 90000000u) * T) >> 19 : 0, yy = by + ky, hw, hi;
            if (dyn < -R - 2) dyn = -R - 2; if (dyn > R + 2) dyn = R + 2;
            hw = w19_isqrt((R + 2) * (R + 2) - dyn * dyn); w19_span(yy, bx + wob - hw, bx + wob + hw, W19_INK);
            if (dyn < -R || dyn > R) continue;
            hi = w19_isqrt(R * R - dyn * dyn);
            if (ky == kyb || ky == kyb + 1) { w19_span(yy, bx + wob - hi, bx + wob + hi, W19_INK); continue; }
            w19_span(yy, bx + wob - hi, bx + wob + hi, ky < kyb ? mix565(dome, RGB565(255, 252, 236), (uint32_t)clampi(70 - (dyn + R) * 3, 0, 70)) : band);
            if (ky < kyb && hi > 3) { px(bx + wob - hi + 1, yy, mix565(dome, W19_BRASSD, 120u)); px(bx + wob + hi - 1, yy, mix565(dome, W19_BRASSD, 160u)); }
        }
        w19_ell(bx - R / 3, by - Ry / 2, R / 4, R / 8, RGB565(255, 255, 255));   /* a shine */
        if (T > 40) for (k = 0; k < 3; k++) { int dl = (int)((vt / 7u + (uint32_t)k * 47u) % (uint32_t)(T + 20)); w19_disc(bx - R / 2 + k * R / 2, by + Ry + dl, 2, band); }   /* drips */
        if (w19_happy > 160) { w19_ell(bx - R * 2 / 3, by + Ry / 6, R / 6, R / 10, RGB565(255, 130, 140)); w19_ell(bx + R * 2 / 3, by + Ry / 6, R / 6, R / 10, RGB565(255, 130, 140)); }   /* blush */
        if (st >= 1) for (k = -3; k <= 3; k++) { int rx = bx + k * R / 4, ry = by + kyb + (Ry - kyb) / 2; w19_disc(rx, ry, 1, W19_BRASSD); px(rx, ry - 1, RGB565(255, 230, 170)); }   /* RIVETS */
        if (st >= 2) {                                             /* a gauge: its needle swings with the level */
            int gx = bx + R / 2 + ox[9] - ox[0], gy = by + kyb + (Ry - kyb) / 2 + oy[9] - oy[0], gr = R / 5 + 1; uint32_t a = 0xC0000000u - (uint32_t)clampi(w19_lvl * 4, 0, 1000) * 2147483u;
            w19_disc(gx, gy, gr + 1, W19_INK); w19_disc(gx, gy, gr, RGB565(250, 244, 226)); w19_line(gx, gy, gx + (kt_sine(a + 0x40000000u) * gr >> 15), gy - (kt_sine(a) * gr >> 15), RGB565(200, 30, 30));
        }
    }
    /* the antenna (NEON CORE: a little propeller on top) */
    {   int ax = bx + R / 3 + sway + ox[2] - ox[0], ay = by - Ry - R / 2 + oy[2] - oy[0];
        w19_line(bx + R / 4, by - Ry, ax, ay, W19_INK); w19_line(bx + R / 4 + 1, by - Ry, ax + 1, ay, W19_BRASSD);
        w19_disc(ax, ay, 2 + s / 16, w19_lvl > 60 ? w19_eye_col() : W19_ORANGE);
        if (st >= 4) { int pw = (kt_sine(t * 9000000u) * 9) >> 15; w19_line(ax - pw, ay - 3, ax + pw, ay - 3, W19_INK); w19_line(ax - pw, ay - 4, ax + pw, ay - 4, W19_CYAN); }
        if (pose == 7) { int j; for (j = 0; j < 4; j++) { int vx = ax - 2 + j * 2, vy = ay + 4 + j * 5; w19_disc(vx + ((j & 1) ? 3 : -3), vy, 2, RGB565(80, 170, 70)); } w19_disc(ax, ay - 4, 3, RGB565(255, 120, 170)); w19_disc(ax, ay - 4, 1, RGB565(255, 230, 90)); }   /* a flower grown on it */
    }
    /* arms and mitten hands: the shoulders come off with the arms */
    {   int hlx, hly, hrx, hry, slx = bx - R + 2 + ox[3] - ox[0], sly = by + oy[3] - oy[0], srx = bx + R - 2 + ox[4] - ox[0], sry = by + oy[4] - oy[0];
        switch (pose) {
        case 1: hlx = x - R - R / 2; hly = y - R - R / 2; hrx = x + R - 2; hry = y + R / 3; break;
        case 2: case 6: hlx = x + R + R / 2; hly = y - R / 4; hrx = x + R + R / 3; hry = y + R / 4; break;
        case 3: hlx = x + R + 6; hly = y + R / 2; hrx = x + R + 14; hry = y + R / 2 + 2; break;
        case 4: case 5: case 7: hlx = x - R - R / 2 + sway; hly = y - R / 2; hrx = x + R + R / 2 - sway; hry = y - R / 3; break;
        default: hlx = x - R - 6 + sway; hly = y + R / 2; hrx = x + R + 6 - sway; hry = y + R / 2; break;
        }
        hlx += ox[3]; hly += oy[3]; hrx += ox[4]; hry += oy[4];
        if (pose == 1) { w19_limb(slx, sly, slx - R / 3, sly - R / 2, lw, limb); w19_limb(slx - R / 3, sly - R / 2, hlx, hly, lw, limb); w19_limb(srx, sry, srx + R / 3, sry + R / 6, lw, limb); w19_limb(srx + R / 3, sry + R / 6, hrx, hry, lw, limb); }
        else { w19_limb(slx, sly, hlx, hly, lw, limb); w19_limb(srx, sry, hrx, hry, lw, limb); }
        if (st >= 1) { w19_disc(slx, sly, lw + 2, W19_BRASSD); w19_disc(srx, sry, lw + 2, W19_BRASSD); }   /* shoulder bolts */
        w19_disc(hlx, hly, R / 5 + 1, W19_DARK); w19_disc(hrx, hry, R / 5 + 1, W19_DARK);
        if (pose == 1) { w19_line(hlx - 2, hly - R / 5, hlx - 4, hly - R / 2, W19_DARK); w19_line(hlx + 2, hly - R / 5, hlx + 4, hly - R / 2, W19_DARK); }   /* a V for victory */
        if (t - w19_clank_t < 180u) for (k = 0; k < 6; k++) { uint32_t a = (uint32_t)k * 0x2AAAAAAAu + t * 7000000u; w19_line(hrx, hry, hrx + (kt_sine(a + 0x40000000u) * 9 >> 15), hry - (kt_sine(a) * 9 >> 15), RGB565(255, 210, 90)); }   /* CLANK: sparks off its hand */
    }
    /* what it wears in each world */
    if (pose == 1) { int gy = by - Ry * 2 / 3; w19_span(gy, bx - R + 2, bx + R - 2, W19_BRASSD); w19_span(gy + 1, bx - R + 3, bx + R - 3, W19_BRASSD); w19_disc(bx - R / 3, gy - 1, 4, W19_INK); w19_disc(bx + R / 3, gy - 1, 4, W19_INK); w19_disc(bx - R / 3, gy - 1, 3, W19_MAG); w19_disc(bx + R / 3, gy - 1, 3, W19_CYAN); }   /* goggles up */
    if (pose == 3) { int r2 = R + 3, k2; for (k2 = -r2; k2 <= r2; k2++) { int yy = by - w19_isqrt(r2 * r2 - k2 * k2); px(bx + k2, yy - 1, RGB565(90, 70, 50)); px(bx + k2, yy - 2, RGB565(90, 70, 50)); } w19_ell(bx - R - 1, by - 2, 4, 7, W19_BRASS); w19_ell(bx + R + 1, by - 2, 4, 7, W19_BRASS); }   /* brass headphones */
    w19_eye(bx + ox[1] - ox[0], by - Ry / 8 + oy[1] - oy[0], R * 9 / 16);
    if (pose == 5) { w19_ring(bx, by, R + 9, RGB565(200, 240, 255)); w19_ring(bx, by, R + 10, RGB565(140, 200, 230)); w19_ell(bx - R / 2, by - R / 2 - 4, 3, 5, RGB565(230, 250, 255)); w19_span(by + R + 8, bx - R, bx + R, W19_BRASS); w19_span(by + R + 9, bx - R, bx + R, W19_BRASSD); }   /* the diving helmet */
    /* GLITCH: it comes apart into dust */
    if (G > 24) {
        int amt = clampi(G - 24, 0, 120), x0 = clampi(x - R - 24, 0, 239), x1 = clampi(x + R + 24, 0, 239), y0 = y - R - 30, y1 = y + R + R, yy;
        for (yy = y0 > ry0 ? y0 : ry0; yy < y1 && yy < ry0 + rh; yy++) {
            uint16_t *p = rb + (yy - ry0) * 240; int xx;
            for (xx = x0; xx <= x1; xx += 2) { uint32_t h = kt_hash((uint32_t)(xx * 7 + yy * 1031) + (t / 90u) * 2654435761u); if ((int)(h & 255u) < amt) p[clampi(xx + (int)((h >> 8) % 13u) - 6 + amt / 10, 0, 239)] = p[xx]; }
        }
        for (k = 0; k < amt / 2; k++) { uint32_t h = kt_hash((uint32_t)k * 911u); int life = (int)((t / 3u + h) % 900u); px(x - R + (int)(h % (uint32_t)(2 * R)) + life / 12, y - R + (int)((h >> 8) % (uint32_t)(2 * R)) - life / 30, (h >> 20) & 1u ? band : dome); }
    }
    (void)st;
}
static void w19_pod(int x, int y, int r, int open_ms)              /* the brass pod: a riveted sphere with a porthole; it opens into machines */
{
    int k, sep = open_ms < 0 ? 0 : clampi(open_ms / 25, 0, 30), walk = open_ms < 0 ? 0 : clampi((open_ms - 800) / 30, 0, 60);
    if (sep > 0) {                                                 /* inside: gears turning, little machines walking out */
        for (k = 0; k < 3; k++) w19_gear(x - r / 2 + k * r / 2, y, r / 4 + 2, 8, now_ms * 900000u * (uint32_t)(k + 1) * ((k & 1) ? 1u : 0xFFFFFFFFu), W19_STEEL, W19_DARK);
        for (k = 0; k < 3; k++) { int mx = x + (k - 1) * (r / 2 + walk), my = y + r / 2 + 6, st = (int)((now_ms / 120u + (uint32_t)k) & 1u) * 3;
            w19_span(my - 6, mx - 6, mx + 6, W19_ORANGE); w19_span(my - 5, mx - 6, mx + 6, W19_ORANGE); w19_span(my - 4, mx - 6, mx + 6, W19_BRASS); w19_span(my - 3, mx - 6, mx + 6, W19_BRASS);
            w19_disc(mx, my - 9, 3, w19_eye_col()); w19_line(mx - 4, my - 2, mx - 6 + st, my + 6, W19_DARK); w19_line(mx + 4, my - 2, mx + 6 - st, my + 6, W19_DARK); }
    }
    for (k = -r; k <= r; k++) {                                   /* the two halves */
        int hw = w19_isqrt(r * r - k * k), yy = k < 0 ? y + k - sep : y + k + sep;
        uint16_t c = (k > -r / 6 && k < r / 6) ? W19_ORANGE : mix565(W19_BRASS, W19_BRASSD, (uint32_t)clampi((k + r) * 128 / r, 0, 256));
        if (k == 0 && sep > 0) continue;
        w19_span(yy, x - hw - 1, x - hw, W19_INK); w19_span(yy, x + hw, x + hw + 1, W19_INK); w19_span(yy, x - hw + 1, x + hw - 1, c);
        if ((k == -r / 6 || k == r / 6 - 1) && hw > 4) { int j; for (j = -hw + 3; j < hw - 2; j += 6) px(x + j, yy, RGB565(255, 230, 170)); }   /* rivets */
    }
    if (sep > 3) {
        /* Contacts travel on the inner rim as the two shells move apart. */
        for (k = -2; k <= 2; k++) {
            int lamp = x + k * (r / 5);
            uint16_t brass = mix565(W19_BRASSD, RGB565(255, 208, 153), 95u);
            uint16_t glass = mix565(W19_BRASSD, RGB565(104, 204, 189), (unsigned)(105 + w19_lvl / 2));
            px(lamp, y - sep - 2, brass);
            px(lamp + 1, y - sep - 2, W19_BRASSD);
            px(lamp, y + sep + 2, glass);
            px(lamp + 1, y + sep + 3, W19_BRASSD);
        }
    }
    w19_span(y - r - sep, x - 6, x + 6, W19_INK); w19_span(y + r + sep, x - 6, x + 6, W19_INK);
    if (sep < 6) { w19_disc(x + r / 4, y - r / 3, r / 3 + 3, W19_INK); w19_disc(x + r / 4, y - r / 3, r / 3 + 2, W19_BRASSD); w19_disc(x + r / 4, y - r / 3, r / 3, RGB565(40, 70, 110)); w19_disc(x + r / 4, y - r / 3, r / 6, w19_eye_col()); }   /* the porthole: its eye inside */
    for (k = 0; k < 4; k++) { int lx = x - r + k * (2 * r / 3); w19_line(lx, y + r - 4 + sep, lx - 4 + k * 3, y + r + 8 + sep, W19_DARK); }   /* little landing legs */
}
static void w19_cloud(int x, int y, int s, uint16_t c) { w19_ell(x, y, s * 2, s, c); w19_disc(x - s, y - s / 2, s, c); w19_disc(x + s / 2, y - s, s + s / 3, c); }
static void w19_button(int x, int y, int r, uint16_t c, int pressed)   /* a glossy button in a brass rim, the kind that clicks */
{
    w19_disc(x + 2, y + 3, r + 2, RGB565(90, 110, 90)); w19_disc(x, y + pressed, r + 2, W19_BRASSD); w19_disc(x, y + pressed, r, c); w19_disc(x, y + pressed, r - 2, mix565(c, RGB565(255, 255, 255), 50u));
    w19_ell(x, y - r / 2 + pressed, r * 2 / 3, r / 3, mix565(c, RGB565(255, 255, 255), 200u));
}
static void w19_shadow(int cx, int cy, int rx, int ry)          /* a soft shadow on the floor */
{
    int y, x;
    for (y = cy - ry; y <= cy + ry; y++) { uint16_t *p; int dy = y - cy, hw; if (y < ry0 || y >= ry0 + rh) continue; p = rb + (y - ry0) * 240; hw = w19_isqrt(rx * rx - dy * dy * rx * rx / (ry * ry)); for (x = clampi(cx - hw, 0, 239); x <= clampi(cx + hw, 0, 239); x++) { int d = (x - cx) * 256 / (hw + 1); d = d < 0 ? -d : d; p[x] = mix565(p[x], RGB565(120, 122, 132), (uint32_t)clampi((256 - d) / 5 + 10, 0, 70)); } }
}
static void w19_title(uint32_t a)                                  /* G0 HAN: booting up, letter by letter */
{
    uint32_t t = now_ms;
    char buf[8]; int i, n = t < 1600u ? 0 : (int)((t - 1600u) / 140u);
    if (n > 6) n = 6;
    for (i = 0; i < n; i++) buf[i] = W_TITLE[i]; buf[n] = 0;
    if (n) text_c(16, &FONT_L, buf, W19_INK, a);
}
static void w_vec(void)
{
    int k, sc = cur_planet & 7, th = w19_theme;
    uint32_t t = now_ms, vt = w19_vis_t, pod_ms = t - w19_pod_t, mt = t - w19_morph_t;
    int bob = kt_sine(vt * 1800000u) >> 13, mp = mt < 1400u ? (int)(1400u - mt) * 255 / 1400 : 0, kick = t - w19_kick_t < 160u;
    if (warp == 2) return;
    if (t < 1500u) {                                               /* the intro: dark, gears turning, then the eye powers on */
        for (k = ry0; k < ry0 + rh; k++) w19_span(k, 0, 239, RGB565(250, 250, 250));
        w19_gear(84, 150, 22, 12, t * 2000000u, RGB565(220, 222, 228), RGB565(250, 250, 250)); w19_gear(160, 96, 16, 10, 0u - t * 2800000u, RGB565(220, 222, 228), RGB565(250, 250, 250));
        if (t > 400u) { int re = (int)clampi((int)(t - 400u) / 40, 0, 24); w19_disc(120, 120, re + 4, W19_BRASSD); w19_disc(120, 120, re, RGB565(10, 12, 18)); w19_disc(120, 120, re * 2 / 3, w19_eye_col()); for (k = 0; k < re; k += 2) w19_span(120 - re + k * 2, 120 - re / 2, 120 + re / 2, RGB565(20, 24, 30)); }
        
        return;
    }
    /* the knobs, read as the robot's body (and each knob's own morph when it moves) */
    w19_E = clampi(64 - S.p[P_SIZE], 0, 64) + (w19_morph_k == 1 ? mp / 6 : 0);
    w19_H = clampi(S.p[P_SIZE] - 72, 0, 55);
    w19_T = clampi((S.p[P_DRIFT] - 30) / 2, 0, 60) + (w19_on(3) ? 22 : 0) + (w19_morph_k == 3 ? mp / 5 : 0); if (w19_T < 6) w19_T = 0;
    w19_G = clampi((S.p[P_SCAT] - 40) / 2, 0, 50) + (w19_flag[1] > 0 ? 24 : 0) + (t - w19_glitch_t < 400u ? 50 : 0) + (w19_morph_k == 2 ? mp / 3 : 0);
    w19_heat = clampi((S.p[P_TONE] - 50) * 2 + w19_happy / 4 - 40, 0, 200) + (w19_morph_k == 0 ? mp / 4 : 0);
    w19_echo = clampi((S.p[P_SPACE] - 40) / 22 + (w19_morph_k == 5 && mp ? 2 : 0) + (sc == 6 ? 1 : 0), 0, 4);
    w19_gang = vt * (uint32_t)(3000 + S.p[P_DENS] * 700) + (w19_morph_k == 4 ? (uint32_t)mp * 40000000u : 0u);
    if (sc != 3 && pod_ms < 6000u) { int pm = (int)pod_ms; w19_E += pm < 700 ? pm * 90 / 700 : pm < 4200 ? 90 : pm < 5200 ? 90 - (pm - 4200) * 90 / 1000 : 0; }   /* MACHINES: it opens up */
    if (w19_E > 110) w19_E = 110;
    /* the backdrop's fine layer: GRAIN (the white grain-dot field) and BLUE (the robot's own drawings) */
    if (th == 1) {
        for (k = 0; k < 420; k++) {
            uint32_t h = kt_hash((uint32_t)k * 2654435761u);
            int ring = (int)(h % 3u), rr = 40 + ring * 30 + (int)((h >> 8) % 18u) + (sc_snap[0][k % 120] * (6 + w19_lvl / 20)) / 32768;
            uint32_t a = (h >> 2) + vt * (40000u + (h % 90000u)) * (ring == 1 ? 1u : 0u) - (ring != 1 ? vt * (30000u + (h % 60000u)) : 0u);
            int xx = 120 + (kt_sine(a) * rr * 5 / 4 >> 15), yy = 112 + (kt_sine(a + 0x40000000u) * rr >> 15);
            px(xx, yy, (h >> 20) % 9u == 0u ? W19_ORANGE : (h & 1u) ? RGB565(60, 62, 70) : RGB565(150, 154, 166));
        }
    } else if (th == 3) {
        for (k = 0; k < 3; k++) { int gx = 40 + k * 80, gy = 70 + (k & 1) * 40, r = 22 + k * 4, j; uint32_t a0 = w19_gang / (uint32_t)(k + 2);
            w19_ring(gx, gy, r, RGB565(150, 180, 230)); w19_ring(gx, gy, r / 3, RGB565(150, 180, 230));
            for (j = 0; j < 12; j++) { uint32_t a = a0 + (uint32_t)j * 357913941u; w19_line(gx + (kt_sine(a + 0x40000000u) * r >> 15), gy - (kt_sine(a) * r >> 15), gx + (kt_sine(a + 0x40000000u) * (r + 5) >> 15), gy - (kt_sine(a) * (r + 5) >> 15), RGB565(150, 180, 230)); } }
    }
    switch (sc) {
    case 0:                                                       /* the robot, alone, on white */
        w19_shadow(120, 184, 44, 6);
        w19_robot(120, 120 + bob, 24, 0);
        break;
    case 1:                                                       /* the pose: a thin orange sun behind, two kinds of sparkle */
        w19_ring(120, 112, 70, W19_ORANGE); w19_ring(120, 112, 71, W19_ORANGE);
        for (k = 0; k < 6; k++) { uint32_t a = (uint32_t)k * 0x2AAAAAAAu + vt * 600000u; int sx = 120 + (kt_sine(a) * 92 >> 15), sy = 116 + (kt_sine(a + 0x40000000u) * 74 >> 15); uint16_t c = k & 1 ? W19_ORANGE : W19_CYAN; w19_line(sx - 4, sy, sx + 4, sy, c); w19_line(sx, sy - 4, sx, sy + 4, c); }
        w19_shadow(120, 192, 50, 6);
        w19_robot(120, 124 + bob, 26, 1);
        break;
    case 2: {                                                     /* space: the pod glides; a trail of fine dots; a planet in outline */
        int px0 = 132 + bob, py0 = 100 + (bob >> 1);
        w19_ring(206, 236, 74, RGB565(190, 194, 206)); w19_line(110, 214, 236, 186, RGB565(210, 212, 220));
        for (k = 0; k < 7; k++) { uint32_t h = kt_hash((uint32_t)k * 31u); int sx = (int)((h % 240u + 240u - (vt / 40u) % 240u) % 240u), sy = 20 + (int)((h >> 8) % 140u); w19_line(sx - 2, sy, sx + 2, sy, RGB565(170, 174, 186)); w19_line(sx, sy - 2, sx, sy + 2, RGB565(170, 174, 186)); }
        for (k = 1; k < 24; k++) w19_disc(px0 - 30 - k * 4, py0 + (kt_sine((uint32_t)k * 300000000u + vt * 900000u) >> 14), k < 8 ? 2 : 1, mix565(W19_ORANGE, RGB565(220, 222, 228), (uint32_t)(k * 10)));
        w19_pod(px0, py0, 30, -1);
        if (w19_E > 30 || pod_ms < 6000u) w19_robot(px0 - 70, py0 + 40, 14, 4);
        break; }
    case 3: {                                                     /* the pod opens into machines, on a clean floor */
        int cyc = (int)((t - w19_pod_t < 6000u) ? (int)pod_ms : (int)(vt % 6000u));
        w19_shadow(120, 168, 52, 6);
        w19_pod(120, 108, 34, cyc < 4000 ? cyc : 4000 - (cyc - 4000) * 2 > 0 ? 4000 - (cyc - 4000) * 2 : -1);
        if (t - w19_clank_t < 150u) for (k = 0; k < 6; k++) w19_line(120 + (kt_sine((uint32_t)k * 715827882u) * 40 >> 15), 108 + (kt_sine((uint32_t)k * 715827882u + 0x40000000u) * 40 >> 15), 120 + (kt_sine((uint32_t)k * 715827882u) * 56 >> 15), 108 + (kt_sine((uint32_t)k * 715827882u + 0x40000000u) * 56 >> 15), W19_ORANGE);
        break; }
    case 4: {                                                     /* the lofi room, drawn with a few lines: a window of rain, a desk, a lamp, a little screen */
        int y;
        w19_line(150, 40, 214, 40, RGB565(170, 174, 186)); w19_line(150, 104, 214, 104, RGB565(170, 174, 186)); w19_line(150, 40, 150, 104, RGB565(170, 174, 186)); w19_line(214, 40, 214, 104, RGB565(170, 174, 186)); w19_line(182, 40, 182, 104, RGB565(200, 204, 214));
        for (k = 0; k < 14; k++) { uint32_t h = kt_hash((uint32_t)k * 37u); int x = 152 + (int)(h % 60u), yy = 42 + (int)((vt / 6u + h) % 56u); w19_line(x, yy, x - 1, yy + 5, RGB565(120, 160, 220)); }
        w19_line(14, 170, 226, 170, RGB565(120, 124, 136)); w19_line(14, 171, 226, 171, RGB565(200, 204, 214));
        w19_line(30, 168, 30, 134, RGB565(90, 92, 100)); w19_tri(20, 136, 40, 136, 30, 124, W19_ORANGE);
        for (y = 140; y < 166; y++) w19_span(y, 156, 196, RGB565(46, 48, 56)); for (y = 143; y < 163; y++) w19_span(y, 159, 193, RGB565(16, 30, 22));
        for (k = 0; k < 34; k++) { int yy = 153 + (sc_snap[0][k * 3 % 120] * 8) / 32768; px(159 + k, clampi(yy, 144, 162), RGB565(90, 255, 140)); }
        w19_robot(98, 134 + (bob >> 1), 22, 3);
        if (w19_on(1) && (kt_hash(vt / 90u) & 3u) == 0u) {
            int g0 = (int)(kt_hash(vt / 90u + 1u) % 200u), g1 = g0 + 6 + (int)(kt_hash(vt) % 18u), sh = (int)(kt_hash(vt / 90u + 2u) % 21u) - 10;
            for (y = (g0 > ry0 ? g0 : ry0); y < g1 && y < ry0 + rh; y++) { uint16_t *p = rb + (y - ry0) * 240, tmp[240]; int x; for (x = 0; x < 240; x++) tmp[x] = p[x]; for (x = 0; x < 240; x++) p[x] = tmp[clampi(x - sh, 0, 239)]; }
        }
        break; }
    case 5: {                                                     /* the deep: a glass tank of pale water, slow bubbles */
        int y, fy = 116 + (kt_sine(vt * 900000u) >> 12);
        for (y = 40; y < 196; y++) { uint16_t *p; int x; if (y < ry0 || y >= ry0 + rh) continue; p = rb + (y - ry0) * 240; for (x = 74; x <= 166; x++) p[x] = mix565(p[x], RGB565(120, 200, 230), 70u + (uint32_t)(y - 40) / 2u); }
        w19_line(73, 40, 73, 196, RGB565(150, 170, 190)); w19_line(167, 40, 167, 196, RGB565(150, 170, 190)); w19_line(80, 44, 80, 190, RGB565(255, 255, 255));
        w19_ring(120, 196, 47, RGB565(170, 180, 196)); w19_line(73, 40, 167, 40, RGB565(150, 170, 190));
        for (k = 0; k < 20; k++) { uint32_t h = kt_hash((uint32_t)k * 77u); int by = 190 - (int)((vt / (18u + h % 20u) + h) % 146u), bx = 82 + (int)(h % 78u) + (kt_sine(vt * 200000u + h) >> 13); w19_ring(bx, by, 1 + (int)(h % 3u) + (t - w19_bub_t < 300u ? 2 : 0), RGB565(255, 255, 255)); }
        w19_robot(120, fy, 18, 5);
        break; }
    case 6: {                                                     /* red hyper: speed, and nothing else */
        int fy = 104 + (kt_sine(vt * 4000000u) >> 12), sh = (int)(kt_hash(vt / 40u) % 5u) - 2;
        for (k = 0; k < 12; k++) { uint32_t h = kt_hash((uint32_t)k * 19u + vt / 50u); int yy = 40 + (int)(h % 160u), x0 = (int)(h >> 8) % 160; w19_line(x0, yy, x0 + 30 + (int)(h % 50u), yy, (h >> 4) & 1u ? RGB565(250, 160, 140) : RGB565(240, 200, 196)); }
        w19_shadow(124, 200, 30, 4);
        w19_robot(124 + sh, fy, 22, 6);
        break; }
    default: {                                                    /* the fruity planet: flat colour, soft clouds, glossy buttons */
        static const uint16_t BC[6] = {RGB565(40, 110, 240), RGB565(60, 190, 110), RGB565(250, 104, 38), RGB565(255, 90, 140), RGB565(150, 110, 240), RGB565(255, 200, 40)};
        int y;
        for (y = 176; y < 240; y++) { int dy = y - 300, hw = w19_isqrt(140 * 140 - dy * dy); w19_span(y, 120 - hw, 120 + hw, y < 180 ? RGB565(150, 220, 160) : RGB565(90, 190, 120)); }
        for (k = 0; k < 3; k++) w19_cloud(40 + k * 80 + (int)((vt / 90u) % 40u) - 20, 40 + (k & 1) * 16, 8 + k * 2, RGB565(255, 240, 180));
        for (k = 0; k < 6; k++) { uint32_t a = vt * (120000u + (uint32_t)k * 30000u) + (uint32_t)k * 0x2AAAAAAAu; int bx = 120 + (kt_sine(a) * 84 >> 15), by = 96 + (kt_sine(a * 2u + 0x40000000u + (uint32_t)k * 0x30000000u) * 54 >> 15), pressed = (k == w19_pop_k && t - w19_pop_t < 200u) ? 2 : 0, j;
            w19_button(bx, by, 8 + (k % 3) * 2, BC[k], pressed); if (pressed) for (j = 0; j < 8; j++) { uint32_t b = (uint32_t)j * 0x20000000u; px(bx + (kt_sine(b) * 16 >> 15), by + (kt_sine(b + 0x40000000u) * 16 >> 15), BC[k]); } }
        w19_robot(120, 100 + (kt_sine(vt * 700000u) >> 12), 20, 7);
        break; }
    }
    /* the scene dots (bottom right): where you are among the eight */
    for (k = 0; k < 8; k++) w19_disc(176 + k * 7, 228, k == sc ? 2 : 1, k == sc ? W19_ORANGE : RGB565(170, 174, 186));
    /* MACHINES: the little machines that come out of it, fly a circle, and go home */
    if (sc != 3 && pod_ms < 6000u) {
        int pm = (int)pod_ms, d = pm < 1500 ? pm / 15 : pm < 4500 ? 100 : (6000 - pm) / 15;
        for (k = 0; k < 5; k++) {
            uint32_t a = (uint32_t)k * 0x33333333u + (uint32_t)pm * 600000u;
            int mx = w19_eyex + (kt_sine(a + 0x40000000u) * d * 4 / 3 >> 15), my = w19_eyey - (kt_sine(a) * d * 3 / 4 >> 15), pw = (kt_sine(t * 9000000u + (uint32_t)k * 0x30000000u) * 7) >> 15;
            if (k == 4) { mx = w19_eyex - 50 + (pm / 20) % 100; my = 200; w19_ell(mx, my, 7, 4, W19_BRASS); w19_disc(mx + 4, my - 3, 2, W19_CYAN); w19_line(mx - 5, my + 3, mx - 7 + ((pm / 100) & 1) * 3, my + 7, W19_DARK); w19_line(mx + 5, my + 3, mx + 7 - ((pm / 100) & 1) * 3, my + 7, W19_DARK); continue; }   /* a crawler */
            w19_ell(mx, my, 7, 4, W19_INK); w19_ell(mx, my, 6, 3, k & 1 ? W19_BRASS : W19_ORANGE); w19_disc(mx + 3, my, 2, k & 1 ? W19_MAG : W19_CYAN);
            w19_line(mx, my - 4, mx, my - 6, W19_INK); w19_line(mx - pw, my - 7, mx + pw, my - 7, W19_STEEL);
        }
        if (pm < 300) for (k = 0; k < 10; k++) { uint32_t a = (uint32_t)k * 0x19999999u; w19_line(w19_eyex + (kt_sine(a + 0x40000000u) * 20 >> 15), w19_eyey - (kt_sine(a) * 20 >> 15), w19_eyex + (kt_sine(a + 0x40000000u) * (30 + pm / 8) >> 15), w19_eyey - (kt_sine(a) * (30 + pm / 8) >> 15), RGB565(255, 210, 90)); }
    }
    /* EYE ARP: each step of the arp, the eye throws a beam */
    if (w19_eyep && t - w19_arp_t < 110u) {
        int tx = 30 + (int)((w19_arp_note * 37) % 180);
        w19_line(w19_eyex, w19_eyey, tx, 236, (w19_arp_i & 1) ? W19_MAG : W19_CYAN); w19_line(w19_eyex + 1, w19_eyey, tx + 3, 236, (w19_arp_i & 1) ? W19_MAG : W19_CYAN);
    }
    /* the knobs' own morphs, as they move */
    if (mp) switch (w19_morph_k) {
    case 0: for (k = 0; k < 16; k++) { uint32_t h = kt_hash((uint32_t)k * 41u); int age = (int)((mt + h) % 1400u); px(w19_eyex - 30 + (int)(h % 60u) + (kt_sine(mt * 900000u + h) >> 13), w19_eyey + 20 - age / 10, mix565(RGB565(255, 230, 90), RGB565(255, 60, 20), (uint32_t)(age / 6))); } break;   /* WARMTH: embers rise */
    case 1: w19_ring(w19_eyex, 196, 10 + (255 - mp) / 3, RGB565(200, 170, 130)); w19_ring(w19_eyex, 196, 4 + (255 - mp) / 5, RGB565(160, 130, 100)); break;   /* GRAVITY: the dust kicks up */
    case 3: { int ty = (int)((mt / 6u) % 240u), y; for (y = ty; y < ty + 5; y++) for (k = 0; k < 30; k++) px((int)(kt_hash((uint32_t)(k + y * 31) + mt) % 240u), y, RGB565(120, 124, 136)); break; }   /* TAPE: a tracking line rolls */
    case 4: for (k = 0; k < 4; k++) { uint32_t a = (uint32_t)k * 0x40000000u + mt * 3000000u; w19_gear(w19_eyex + (kt_sine(a + 0x40000000u) * 52 >> 15), w19_eyey - (kt_sine(a) * 44 >> 15), 8 + (k & 1) * 3, 8, mt * 40000000u * ((k & 1) ? 1u : 0xFFFFFFFFu), W19_BRASS, W19_INK); } break;   /* TEMPO: clockwork round it */
    case 5: w19_ring(w19_eyex, w19_eyey, 26 + (255 - mp) / 3, W19_MAG); w19_ring(w19_eyex, w19_eyey, 16 + (255 - mp) / 4, W19_CYAN); break;   /* ECHO: neon ripples */
    default: break;   /* GLITCH: it dissolves (in the robot) */
    }
    /* GLITCH: the picture slips (everywhere but the bunker, which has its own) */
    if (sc != 4 && w19_on(1) && (kt_hash(vt / 80u) & 3u) == 0u) {
        int g0 = (int)(kt_hash(vt / 80u + 1u) % 200u), g1 = g0 + 4 + (int)(kt_hash(vt) % 14u), sh = (int)(kt_hash(vt / 80u + 2u) % 21u) - 10, y;
        for (y = (g0 > ry0 ? g0 : ry0); y < g1 && y < ry0 + rh; y++) { uint16_t *p = rb + (y - ry0) * 240, tmp[240]; int x; for (x = 0; x < 240; x++) tmp[x] = p[x]; for (x = 0; x < 240; x++) p[x] = (uint16_t)(tmp[clampi(x - sh, 0, 239)] ^ ((x & 7) == 0 ? 0x0841u : 0u)); }
    }
    /* TAPE: a VHS line now and then */
    if (w19_on(3) && (kt_hash(vt / 400u) & 3u) == 0u) { int ty = (int)((vt / 5u) % 240u); for (k = 0; k < 40; k++) px((int)(kt_hash((uint32_t)k * 7u + vt) % 240u), ty, RGB565(120, 124, 136)); }
    if (t - w19_theme_t < 1300u && w19_theme_t) text_c(206, &FONT_S, W19_THEMES[w19_theme], W19_ORANGE, 230);
    if (t - w19_eye_t < 1300u && w19_eye_t) text_c(192, &FONT_S, W19_EYES[w19_eyep], W19_ORANGE, 230);
    if (t - w19_stage_t < 1800u && w19_stage_t && w19_stage > 0) text_c(38, &FONT_S, W19_STAGES[w19_stage], W19_ORANGE, 240);
}
#endif
