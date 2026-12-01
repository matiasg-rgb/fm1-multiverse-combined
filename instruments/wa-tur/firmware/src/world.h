/* SPDX-License-Identifier: GPL-3.0-only */
/* ==================================================================================================================
 * WORLD 10 · WA TUR — this is water. A bass-string, opera and sphere-groove instrument about the things too close to
 * see: a supermarket queue, a late drive with the radio on, two fish who have never heard the word "water".
 * Pictures in a cubist manner (faces and fish seen from two sides at once, flat planes, black outlines) over
 * scrawled, crowned, crossed-out street-painting marks; a shaggy narrator in glasses talks in pop-up bubbles.
 * The lines he says are original (written for this instrument in the spirit of the "This Is Water" speech; none of
 * the speech's text is used). The starry night sky is an original swirl in a post-impressionist manner.
 * Sound:
 *   - white keys: four plucked bass strings (PURE, FELT, THUMB, WIRE) and four voices (SOPRANO, BARITONE, a CHOIR,
 *     a 1930s LAGOON crooner on shellac). OPERA lays a voice over a string, or a string under a voice;
 *   - black keys: a DROP, a wooden SPHERE that bounces, a scanner BEEP, RADIO static, a brass CROWN, the DEEP gong;
 *   - SPHERES: a groove of round thumps, wood ticks and drips that fall on the picture;
 *   - FX: CUBISM (the sound cut into facets: repeated, reversed, an octave up), SCRAWL (grit), DEEP (underwater),
 *     CROWN (a glass octave above every note) and the shared hall (DEPTH).
 * ================================================================================================================== */
#if MV_PART == 1
#define W_OWN_WORLD 1
#define W_NO_GENERIC_GEOM 1
#define W_KNOB_GLYPH 1
static volatile int32_t w10_mode, w10_both, w10_crn, w10_deep, w10_scrawl, w10_cub, w10_sph, w10_scene;
static volatile int32_t w10_damp = 32600, w10_lpk = 20000, w10_buzz, w10_sub = 6000, w10_width = 10000, w10_bright = 20000;
static volatile uint32_t w10_step = 5512u, w10_pad_inc[3], w10_rad_inc, w10_rad_trig;
static volatile int32_t w10_pad_lvl = 5000, w10_tex_lvl = 6000, w10_rad_lvl;
static volatile uint16_t w10_pat[3];
typedef struct { uint8_t type, var; } w10rq_t;
static w10rq_t w10_rq[8];
static volatile uint32_t w10_rq_head, w10_rq_tail;
static int16_t w10_ks[6][1024] KT_POOL;                         /* the bass strings */
static int16_t w10_st[6144] KT_POOL;                            /* CUBISM: the last moments, cut into facets */
static int32_t w10_fz[6][4];                                    /* the voices' two formants */
static uint32_t w10_half, w10_nz = 0x2468ACE1u, w10_pad_ph[3], w10_lfo, w10_clk, w10_sn, w10_sw, w10_sr, w10_slen = 5512u, w10_sfac, w10_rad_ph, w10_rad_seen, w10_rad_t;
static int32_t w10_bed[2], w10_tx, w10_tx2, w10_drop, w10_lp[2][2], w10_hp[2], w10_bp[2], w10_rlo, w10_rbp, w10_rad_env, w10_crk;
static const int16_t W10_VF[5][2] = {{3966, 5828}, {2101, 3733}, {3733, 5363}, {1401, 10689}, {1634, 4200}};   /* ah (high), oh, ah, ee, oo: 2 sin(pi F / fs) */
static uint32_t w10_rnd(void) { w10_nz ^= w10_nz << 13; w10_nz ^= w10_nz >> 17; w10_nz ^= w10_nz << 5; return w10_nz; }
static void w_voice(wv_t *v, int32_t *l, int32_t *r)
{
    int32_t s = 0, a, idx = (int32_t)(v - wv), mode = w10_mode, str = mode < 4 || w10_both, voc = mode >= 4 || w10_both;
    if (str) {                                                   /* a plucked string: a delay line that loses a little each pass */
        int32_t P = clampi(v->z[5], 16, 1023), pos = (int32_t)(v->ph[0] % (uint32_t)P), nx = pos + 1 >= P ? 0 : pos + 1, o, nw, sig;
        int sm = mode < 4 ? mode : 0;
        o = w10_ks[idx][pos];
        nw = ((o + w10_ks[idx][nx]) >> 1) * w10_damp >> 15;
        v->z[3] += ((nw - v->z[3]) * (sm == 1 ? (w10_lpk >> 2) : w10_lpk)) >> 15;   /* FELT: the loop is dark */
        nw = v->z[3];
        if (sm == 3 || w10_buzz > 0) {                           /* WIRE: the string touches its fret and buzzes */
            int32_t bz = sm == 3 ? 10 + w10_buzz : w10_buzz;
            if (nw > 0) nw -= (nw * nw >> 15) * bz >> 7; else nw += (nw * nw >> 15) * bz >> 7;
        }
        w10_ks[idx][pos] = (int16_t)clamp16(nw);
        v->ph[0]++;
        v->z[2] += (o - v->z[2]) >> 8;
        sig = o - v->z[2];
        v->ph[1] += v->inc;
        sig += (kt_sine(v->ph[1]) * w10_sub) >> 15;              /* the body: a sine an octave below the brightness */
        if (sm == 2) { sig += (kt_sine(v->ph[1] >> 1) * v->z[4]) >> 15; v->z[4] -= (v->z[4] >> 10) + 1; if (v->z[4] < 0) v->z[4] = 0; sig = sig > 20000 ? 20000 + ((sig - 20000) >> 2) : sig < -20000 ? -20000 + ((sig + 20000) >> 2) : sig; }   /* THUMB */
        if (w10_crn) sig += kt_sine(v->ph[1] << 2) >> 3;      /* CROWN: glass, two octaves up */
        s += voc ? (sig * 3) >> 2 : sig;
    }
    if (voc) {                                                   /* a voice: two saws through two vowel formants, vibrato that grows */
        int vm = mode >= 4 ? mode : 6, vw = vm == 4 ? 0 : vm == 5 ? 1 : vm == 6 ? (idx % 3 == 0 ? 2 : idx % 3 == 1 ? 1 : 3) : 4, k;
        int32_t sh = vm == 4 ? 2 : vm == 5 ? 0 : 1, vd = (int32_t)(v->t >> 7), inc, c, out = 0, q1 = vm == 7 ? 7000 : 5200, q2 = vm == 7 ? 6000 : 3600;
        if (vd > 150) vd = 150;
        v->ph[3] += vm == 7 ? 420000u : 560000u;
        inc = (int32_t)(v->inc << sh);
        inc += ((inc >> 13) * ((kt_sine(v->ph[3]) * vd) >> 15)) >> 2;
        v->ph[2] += (uint32_t)inc; v->z[0] = (int32_t)((uint32_t)v->z[0] + (uint32_t)inc + ((uint32_t)inc >> 9));
        c = ((int32_t)(v->ph[2] >> 17) - 16384) + (vm == 6 ? ((int32_t)((uint32_t)v->z[0] >> 17) - 16384) : (((int32_t)((uint32_t)v->z[0] >> 18) - 8192)));
        c = (c * 3) >> 2;
        for (k = 0; k < 2; k++) {
            int32_t f = W10_VF[vw][k], q = k ? q2 : q1, hi;
            w10_fz[idx][k * 2] = clampi(w10_fz[idx][k * 2] + ((f * w10_fz[idx][k * 2 + 1]) >> 15), -60000, 60000);
            hi = c - w10_fz[idx][k * 2] - ((q * w10_fz[idx][k * 2 + 1]) >> 15);
            w10_fz[idx][k * 2 + 1] = clampi(w10_fz[idx][k * 2 + 1] + ((f * hi) >> 15), -60000, 60000);
            out += k ? (w10_fz[idx][3] * 5) >> 3 : w10_fz[idx][1];
        }
        out = ((out * q1) >> 15) + (c >> 4);
        if (w10_crn && !str) out += kt_sine(v->ph[2] << 1) >> 4;
        s += str ? out >> 1 : out;
    }
    if (v->on) v->amp += (v->tgt - v->amp) >> (mode >= 4 ? 10 : 4);
    else { v->amp -= (v->amp >> (mode >= 4 ? 12 : 13)) + 1; if (v->amp < 0) v->amp = 0; }
    v->t++;
    a = (clamp16(s) * v->amp) >> 15;
    {   int32_t pan = ((idx & 1) ? w10_width : -w10_width) * (1 + (idx >> 1)) / 3;   /* the voices spread across the stereo field */
        *l += (a * (16384 - (pan >> 1))) >> 15; *r += (a * (16384 + (pan >> 1))) >> 15; }
}
static void w_hit_init(wh_t *h)
{
    uint32_t v = h->var & 127u;
    static const uint16_t HZ[10] = {1200, 190, 1800, 700, 220, 66, 900, 52, 2600, 6000};
    h->inc = ((uint32_t)HZ[h->type % 10u] + (v & 15u) * (h->type == 0 ? 90u : 9u)) * 97391u; h->inc2 = h->inc * 3u / 2u;
    if (h->type == 4) h->inc2 = h->inc * 2u;
}
static void w_hit(wh_t *h, int32_t *l, int32_t *r)
{
    int32_t s = 0, e = h->env, n;
    uint32_t t = h->t;
    n = (int32_t)(a_hrand() >> 17) - 16384;
    switch (h->type) {
    case 0:     /* DROP: a plink, the pitch flying up as it lands */
        if (t < 1400u) h->inc += h->inc >> 9;
        h->ph += h->inc; s = kt_sine(h->ph); e -= (e >> 10) + 2;
        break;
    case 1:     /* SPHERE: a wooden ball, bouncing, each bounce closer to the last */
        if (t == 0u || t == 9000u || t == 15500u || t == 20000u || t == 23200u || t == 25400u || t == 26900u) h->z2 = 30000 - (int32_t)(t / 1100u) * 1000;
        h->ph += h->inc; h->ph2 += h->inc * 2u + (h->inc >> 2);
        s = (kt_sine(h->ph) + ((kt_sine(h->ph2) * (h->z2 >> 8)) >> 7)) >> 1; s = (s * h->z2) >> 15; h->z2 -= (h->z2 >> 9) + 1; if (h->z2 < 0) h->z2 = 0;
        if (t > 30000u) e = 0;
        break;
    case 2:     /* BEEP: the scanner at the checkout */
        h->ph += h->inc; s = (h->ph < 0x80000000u ? 7000 : -7000); h->z1 += ((s - h->z1) * 9000) >> 15; s = h->z1;
        e = t < 3500u ? 26000 : 0;
        break;
    case 3: {   /* RADIO: the dial between stations, a whistle sliding through the static */
        int32_t f = 2 * kt_sine((uint32_t)(600 + (int32_t)((kt_sine((uint32_t)t * 4000u) + 32768) >> 5)) * 48696u);
        h->z1 = clampi(h->z1 + ((f * h->z2) >> 15), -60000, 60000);
        h->z2 = clampi(h->z2 + ((f * (n - h->z1 - ((9000 * h->z2) >> 15))) >> 15), -60000, 60000);
        h->ph += h->inc + (uint32_t)(kt_sine((uint32_t)t * 2000u) * 40); s = (h->z2 >> 1) + (kt_sine(h->ph) >> 3);
        e = t < 2000u ? (int32_t)t * 15 : e - (e >> 12) - 1; if (e > 30000) e = 30000;
        if (t > 30000u) e = 0;
        break; }
    case 4: {   /* CROWN: a brass stab, root, fifth and octave, the filter closing */
        int32_t c;
        h->ph += h->inc; h->ph2 += h->inc2; h->z3 = (int32_t)((uint32_t)h->z3 + h->inc + (h->inc >> 1));
        c = ((int32_t)(h->ph >> 17) - 16384) + ((int32_t)(h->ph2 >> 17) - 16384) + ((int32_t)((uint32_t)h->z3 >> 17) - 16384);
        h->z1 += ((c - h->z1) * clampi(2000 + (e >> 1), 2000, 18000)) >> 15; s = h->z1;
        e -= (e >> 12) + 2;
        break; }
    case 5:     /* DEEP: a gong far down, partials that do not agree */
        h->ph += h->inc; h->ph2 += h->inc * 2u + (h->inc * 3u >> 2); h->z3 = (int32_t)((uint32_t)h->z3 + h->inc * 5u + (h->inc >> 2));
        s = kt_sine(h->ph) + (kt_sine(h->ph2) >> 1) + (kt_sine((uint32_t)h->z3) >> 2); e -= (e >> 14) + 1;
        if (t > 100000u) e = 0;
        break;
    case 6:     /* the intro: one drop into a still pool, and the pool answering */
        if (t < 2000u) h->inc += h->inc >> 10;
        h->ph += h->inc; h->ph2 += 55u * 97391u; s = (kt_sine(h->ph) * (t < 8000u ? 32767 - (int32_t)t * 4 : 0) >> 15) + ((kt_sine(h->ph2) * (int32_t)(t < 30000u ? t / 2u : 15000u)) >> 15);
        e -= (e >> 15) + 1; if (t > 140000u) e = 0;
        break;
    case 7:     /* the groove: a round thump */
        h->ph += h->inc + (uint32_t)(e > 20000 ? (e - 20000) * 120 : 0); s = kt_sine(h->ph); e -= (e >> 9) + 3;
        break;
    case 8:     /* the groove: a wood tick */
        h->ph += h->inc; s = (kt_sine(h->ph) + (n >> 2)) >> 1; e -= (e >> 7) + 8;
        break;
    default:    /* the groove: a drip */
        h->z1 += ((n - h->z1) * 20000) >> 15; s = n - h->z1; e -= (e >> 7) + 10;
        break;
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
    if (w10_rq_head != w10_rq_tail) { uint32_t i = w10_rq_tail & 7u; mv_hit_start(w10_rq[i].type, w10_rq[i].var); w10_rq_tail++; }
    if (w10_sph && ++w10_clk >= w10_step) {                      /* SPHERES: the groove, three rows of sixteen */
        int k;
        w10_clk = 0; w10_sn = (w10_sn + 1u) & 15u;
        for (k = 0; k < 3; k++) if (w10_pat[k] >> w10_sn & 1u) mv_hit_start(7u + (uint32_t)k, w10_sn);
    }
    if ((w10_half ^= 1u) != 0u) {                                /* ---- the bed, at half rate: a pad and the scene's own texture */
        int32_t pl = 0, pr = 0, tx = 0, k, nz = (int32_t)(w10_rnd() >> 17) - 16384;
        w10_lfo += 3000u;
        for (k = 0; k < 3; k++) {
            int32_t o;
            w10_pad_ph[k] += (w10_pad_inc[k] << 1) + (uint32_t)(kt_sine(w10_lfo + (uint32_t)k * 0x55555555u) >> 6);
            o = kt_sine(w10_pad_ph[k]) + (kt_sine(w10_pad_ph[k] << 1) >> 3);
            if (k == 1) pr += o; else if (k == 2) pl += o; else { pl += o >> 1; pr += o >> 1; }
        }
        switch (w10_scene) {
        case 1: tx = (kt_sine(w10_lfo * 80u) >> 3) + (kt_sine(w10_lfo * 160u) >> 4); break;          /* the fluorescent hum */
        case 2: case 4:                                                                              /* rain */
            if ((w10_rnd() & 255u) < (w10_scene == 4 ? 40u : 18u)) w10_drop = (int32_t)(w10_rnd() >> 17) - 16384;
            w10_drop -= w10_drop >> 4; w10_tx += ((w10_drop + (nz >> 3) - w10_tx) * 9000) >> 15; tx = w10_tx; break;
        case 7: if ((w10_rnd() & 1023u) < 6u) w10_crk = 26000; w10_crk -= w10_crk >> 3; tx = ((w10_rnd() & 1u) ? w10_crk : -w10_crk) + (nz >> 4); break;   /* shellac */
        default: w10_tx += ((nz - w10_tx) * 900) >> 15; w10_tx2 += ((w10_tx - w10_tx2) * 900) >> 15; tx = (w10_tx2 * (16384 + (kt_sine(w10_lfo >> 1) >> 1))) >> 13; break;   /* the surf */
        }
        if (w10_rad_trig != w10_rad_seen) { w10_rad_seen = w10_rad_trig; w10_rad_env = 22000; }
        if (w10_rad_lvl) {                                       /* the car radio: a far, small song, between stations */
            int32_t o, hi;
            w10_rad_ph += w10_rad_inc << 1;
            o = ((kt_sine(w10_rad_ph) + (kt_sine(w10_rad_ph * 3u) >> 2)) * w10_rad_env >> 15) + (nz >> 4);
            w10_rad_env -= w10_rad_env >> 11;
            w10_rlo += ((o - w10_rlo) * 12000) >> 15; hi = o - w10_rlo;
            w10_rbp += ((hi - w10_rbp) * 16000) >> 15;
            tx += (w10_rbp * w10_rad_lvl) >> 14;
        }
        w10_bed[0] = ((pl * w10_pad_lvl) >> 15) + ((tx * w10_tex_lvl) >> 15);
        w10_bed[1] = ((pr * w10_pad_lvl) >> 15) + ((tx * w10_tex_lvl) >> 15);
    }
    L += w10_bed[0]; R += w10_bed[1];
    if (w10_scrawl) {                                            /* SCRAWL: grit, the edges chewed */
        L = (L * 3) >> 1; R = (R * 3) >> 1;
        L = L > 14000 ? 14000 + ((L - 14000) >> 2) : L < -14000 ? -14000 + ((L + 14000) >> 2) : L;
        R = R > 14000 ? 14000 + ((R - 14000) >> 2) : R < -14000 ? -14000 + ((R + 14000) >> 2) : R;
        L &= ~511; R &= ~511;
    }
    if (w10_cub) {                                               /* CUBISM: the last moment cut into facets, each shown again from another side */
        uint32_t len = w10_slen, ph = w10_sr % len, rd;
        int32_t o, win;
        w10_st[w10_sw % 6144u] = (int16_t)clamp16((L + R) >> 1);
        if (ph == 0u) w10_sfac = w10_rnd() & 3u;                 /* 0 as is, 1 again, 2 backwards, 3 an octave up */
        switch (w10_sfac) {
        case 1: rd = w10_sw - len - ph; break;
        case 2: rd = w10_sw - ph * 2u - 1u; break;
        case 3: rd = w10_sw - len * 2u + ph * 2u; break;
        default: rd = w10_sw; break;
        }
        o = w10_st[rd % 6144u];
        win = (int32_t)(ph < 128u ? ph * 256u : (len - ph) < 128u ? (len - ph) * 256u : 32767u);
        if (w10_sfac) { int32_t m = ((L + R) >> 1); o = (o * win + m * (32767 - win)) >> 15; L = o + ((L - m) >> 1); R = o + ((R - m) >> 1); }
        w10_sw++; w10_sr++;
    }
    if (w10_deep) {                                              /* DEEP: under the surface, and the surface moving */
        int32_t k = 2200 + (kt_sine(w10_lfo * 2u) >> 5);
        w10_lp[0][0] += ((L - w10_lp[0][0]) * k) >> 15; w10_lp[0][1] += ((w10_lp[0][0] - w10_lp[0][1]) * k) >> 15;
        w10_lp[1][0] += ((R - w10_lp[1][0]) * k) >> 15; w10_lp[1][1] += ((w10_lp[1][0] - w10_lp[1][1]) * k) >> 15;
        L = w10_lp[0][1] * 3 / 2; R = w10_lp[1][1] * 3 / 2;
    }
    if (w10_scene == 7) {                                        /* the LAGOON's shellac: no lows, no highs */
        w10_hp[0] += (L - w10_hp[0]) >> 6; w10_hp[1] += (R - w10_hp[1]) >> 6;
        w10_bp[0] += (((L - w10_hp[0]) - w10_bp[0]) * 14000) >> 15; w10_bp[1] += (((R - w10_hp[1]) - w10_bp[1]) * 14000) >> 15;
        L = (w10_bp[0] * 3) >> 1; R = (w10_bp[1] * 3) >> 1;
    }
    *x = clamp16(L); *y = clamp16(R);
}

#elif MV_PART == 2
static const char W_TITLE[] = "WA TUR", W_SUB[] = "THIS IS WATER";
static const uint8_t W_BTN[14] = {A_OCT_DN, A_OCT_UP, A_W1, A_W2, A_W5, A_W4, A_PATCH, A_SAY, A_HELP, A_SAVE, A_W3, A_W6, A_W0, A_HOLD};
static const char *const W_ACT_NAME[A_N] = {"DOWN", "UP", "SHIMMER", "WIRING", "SWELL", "BANK", "FOCUS", "GLOW",
    "HOW IT WORKS", "SAVED", "PULSE", "DRUMS", "DRIFT", "SUSTAIN", "WA TUR!", "NEXT THOUGHT", "CUBISM", "SCRAWL", "CROWN", "DEEP", "OPERA", "SPHERES", ""};
static const uint8_t W_KNOB_P[6] = {P_DENS, P_DRIFT, P_SCAT, P_SIZE, P_SPACE, P_TONE};
static const char *const W_KNOB_NAME[6] = {"TONE", "PLUCK", "BUZZ", "TERRAIN", "DEPTH", "DIMENSION"};
static const char *const W_HELP[10] = {"K1 TONE    K2 PLUCK", "K3 BUZZ    K4 TERRAIN", "SEL DEPTH  ALG DIMENSION", "PRESETS: 8 WATERS",
    "BLACK KEYS: DROP SPHERE..", "FX CUBISM  SCL SCRAWL", "ENV OPERA  LFO DEEP", "ARP CROWN  SEQ SPHERES", "PLAY NEXT THOUGHT",
    "REC SUSTAIN GLO SINGS"};
static const vx_seg_t W10_SAY[] = {   /* "WAAA - TUUUR": an operatic swell, the second syllable a fifth up, then the octave */
    {  70,  300,  700, 2200, 200,120, 40, 200,  0, 0, 0 }, { 560,  750, 1200, 2600, 255,200, 90, 255,  0, 0, 0 },
    {  45, 1500, 2600, 3300,  30, 60, 90,   0,220, 1, 7 }, { 640,  490, 1350, 1690, 255,190,110, 255,  0, 1, 7 },
    { 420,  470, 1320, 1700, 200,120, 60, 200,  0, 1, 12 }, { 260,  450, 1300, 1700,  60, 40, 20,  40,  0, 1, 12 },
};
static const vx_seg_t W10_SAY2[] = {  /* "THIS IS WA-TER": the title, sung plainly */
    {  60,  300, 1700, 2600,  30, 80,120,   0,180, 0, 0 }, { 170,  400, 1900, 2550, 255,190,110, 255,  0, 0, 0 },
    {  90,  400, 1900, 2700,  40, 90,180,  40,200, 0, 0 }, { 150,  400, 1900, 2550, 255,190,110, 255,  0, 1, 2 },
    {  80,  400, 1700, 2700,  40, 90,180,  60,180, 1, 2 }, {  60,  300,  700, 2200, 200,120, 40, 200,  0, 2, 4 },
    { 340,  750, 1200, 2600, 255,200, 90, 255,  0, 2, 4 }, {  40, 1500, 2600, 3300,  30, 60, 90,   0,200, 3, 7 },
    { 560,  490, 1350, 1690, 255,190,110, 255,  0, 3, 7 }, { 260,  450, 1300, 1700,  80, 50, 30,  60,  0, 3, 0 },
};
static int8_t w10_flag[8] = {-1, 0, 0, 0, 0, 0, 0, -1};          /* (NEXT THOUGHT) CUBISM SCRAWL CROWN DEEP OPERA SPHERES */
static uint32_t w10_says, w10_thought, w10_thought_t;
static int w_transpose(void) { return 0; }
static void w_note_on(wv_t *v)                                   /* a pluck fills the string with a burst; a felt one is softened */
{
    int idx = (int)(v - wv), i, P = (int)(4294967295u / (v->tinc ? v->tinc : 1u)), sm = w10_mode;
    int32_t lp = 0;
    while (P > 1023) P >>= 1;
    v->z[5] = P; v->ph[0] = 0; v->z[2] = 0; v->z[3] = 0; v->z[4] = sm == 2 ? 26000 : 0;
    w10_fz[idx][0] = w10_fz[idx][1] = w10_fz[idx][2] = w10_fz[idx][3] = 0;
    for (i = 0; i < 1024; i++) {
        uint32_t h = kt_hash((uint32_t)i * 2654435761u + now_ms);
        int32_t n = ((int32_t)(h >> 17) - 16384) * 3 / 2;
        lp += ((n - lp) * (sm == 1 ? 6000 : sm == 0 ? 20000 : 32767)) >> 15;
        w10_ks[idx][i] = (int16_t)(i < P ? (sm == 1 ? lp * 2 : lp) : 0);
    }
}
static void w_phrase(int which) { (void)which; if (w10_says++ & 1u) { ap_vx_tab = W10_SAY2; ap_vx_n = sizeof W10_SAY2 / sizeof W10_SAY2[0]; } else { ap_vx_tab = W10_SAY; ap_vx_n = sizeof W10_SAY / sizeof W10_SAY[0]; } ap_vx_style = 4; ap_vx_fs = 270; ap_vx_base = 60; ap_vx_harm = 1; }
static uint16_t w_bk_pattern(uint32_t b) { static const uint16_t P[6] = {0x0101, 0x0011, 0x1000, 0x0001, 0x0404, 0x0001}; return P[b % 6u]; }
static void w10_req(int type, int var) { uint32_t h = w10_rq_head; if (h - w10_rq_tail < 8u) { w10_rq[h & 7u].type = (uint8_t)type; w10_rq[h & 7u].var = (uint8_t)var; w10_rq_head = h + 1u; } }
static int w10_on(int i)
{
    int sc = cur_planet < 0 ? 0 : cur_planet;
    if (i == 6 && (sc == 1 || sc == 2) && w10_flag[6] == 0) return 1;        /* the queue and the drive have their own pulse */
    if (i == 4 && sc == 5 && w10_flag[4] == 0) return 1;                     /* THE DEEP END is under the surface */
    if (i == 3 && sc == 3 && w10_flag[3] == 0) return 1;                     /* DEFAULT SETTING wears a crown */
    return w10_flag[i] > 0;
}
static void w_action(int i)
{
    if (i == 0) { w10_thought++; w10_thought_t = now_ms; return; }          /* NEXT THOUGHT: the narrator says the next line */
    if (i < 7) w10_flag[i] = (int8_t)(w10_on(i) ? -1 : 1);
}
static int w_action_state(int i) { return i >= 1 && i < 7 ? w10_on(i) : -1; }
static void w_params(void)
{
    int sc = cur_planet < 0 ? 0 : cur_planet;
    int32_t tone = S.p[P_DENS], pluck = S.p[P_DRIFT], buzz = S.p[P_SCAT], terr = S.p[P_SIZE], dim = S.p[P_TONE];
    static const uint8_t MODE[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    static const uint16_t PAT[8][3] = {{0x0101, 0x1010, 0x4444}, {0x1001, 0x0420, 0x0000}, {0x1111, 0x0404, 0xAAAA}, {0x5151, 0x2222, 0xAAAA},
                                       {0x0101, 0x0000, 0x5555}, {0x1001, 0x0010, 0x0000}, {0x1111, 0x0808, 0x5555}, {0x1010, 0x0404, 0x2222}};
    w10_scene = sc; w10_mode = MODE[sc];
    w10_both = w10_on(5); w10_crn = w10_on(3); w10_deep = w10_on(4); w10_scrawl = w10_on(2); w10_cub = w10_on(1); w10_sph = w10_on(6);
    w10_damp = clampi(32300 + pluck * 3, 32300, 32740);
    w10_lpk = clampi(5000 + tone * 220, 5000, 32767);
    w10_buzz = buzz > 30 ? (buzz - 30) / 6 : 0;
    w10_sub = w10_mode == 1 ? 9000 : w10_mode == 2 ? 4000 : 6000;
    w10_width = 4000 + dim * 160;
    w10_step = (uint32_t)(KT_FS * 60u / (4u * (64u + (uint32_t)terr * 3u / 4u)));
    w10_slen = w10_step * (dim > 80 ? 1u : 2u); if (w10_slen > 3000u) w10_slen = 3000u;
    w10_pat[0] = PAT[sc][0]; w10_pat[1] = PAT[sc][1]; w10_pat[2] = PAT[sc][2];
    w10_pad_lvl = sc == 1 ? 900 : 1500 + tone * 5; w10_tex_lvl = sc == 4 ? 5000 : sc == 7 ? 3600 : sc == 1 ? 1300 : 2600;
    w10_rad_lvl = sc == 2 ? 9000 : 0;
    ap_bk_period = (uint32_t)(KT_FS * 60u / (4u * (70u + (uint32_t)terr / 2u)));
    ap_bk_types = 6u; ap_wv_gain = w10_mode >= 4 ? 21000 : 25000; ap_hit_gain = 21000;
}
/* ---------------------------------------------------------------- the pictures' moving parts (main side) */
typedef struct { int16_t x, y, vx, vy; uint16_t age, life; uint8_t on, type; } w10p_t;
static w10p_t w10p[40];
static uint32_t w10_intro, w10_t_chord, w10_chord_i, w10_rad_next, w10_rad_i, w10_beep_t, w10_radio_t, w10_crown_t, w10_deep_t, w10_q_t;
static int w10_lvl, w10_vlvl, w10_station = 881;
static void w10_part(int type, int x, int y, int vx, int vy, int life)
{
    int i;
    for (i = 0; i < 40; i++) if (!w10p[i].on) break;
    if (i == 40) i = (int)(m_rand() % 40u);
    w10p[i].on = 1; w10p[i].type = (uint8_t)type; w10p[i].x = (int16_t)(x * 8); w10p[i].y = (int16_t)(y * 8); w10p[i].vx = (int16_t)vx; w10p[i].vy = (int16_t)vy; w10p[i].age = 0; w10p[i].life = (uint16_t)life;
}
static void w_update(uint32_t dt)
{
    int type, var, amp, i, sc = cur_planet < 0 ? 0 : cur_planet;
    uint32_t t = now_ms;
    const kt_planet_t *P = &KT_PLANETS[sc];
    const kt_scale_t *scl = &KT_SCALES[P->scale];
    if (mv_say_at == 900u) mv_say_at = 1500u;
    if (!w10_intro && t > 100u) { w10_req(6, 0); w10_intro = 1; }
    while (mv_take_event(&type, &var, &amp)) {
        int r1 = (int)(m_rand() % 200u);
        switch (type) {
        case 0: w10_part(0, 20 + r1, -6, 0, 30, 1600); break;                  /* a drop falls */
        case 1: case 7: w10_part(1, 20 + r1, -10, (r1 & 7) - 3, 4, 2600); break;   /* a sphere falls and bounces */
        case 2: w10_beep_t = t; break;
        case 3: w10_radio_t = t; w10_station = 881 + (int)(m_rand() % 200u); break;
        case 4: w10_crown_t = t; break;
        case 5: w10_deep_t = t; break;
        case 8: w10_part(2, 20 + r1, 120, 0, -6, 900); break;                  /* a wood tick: a splinter of colour */
        case 9: w10_part(0, 20 + r1, -6, 0, 40, 1200); break;
        default: break;
        }
    }
    if (t >= w10_t_chord) {                                       /* the pad moves through the scene's scale */
        static const uint8_t PROG[8] = {0, 5, 3, 4, 0, 2, 5, 4};
        int deg = PROG[w10_chord_i++ & 7u], k;
        for (k = 0; k < 3; k++) { int dd = deg + k * 2 + (k == 2 ? 2 : 0), note = (int)P->root + 24 + scl->st[dd % scl->len] + 12 * (dd / scl->len); w10_pad_inc[k] = mv_inc(note); }
        w10_t_chord = t + 7000u;
    }
    if (sc == 2 && t >= w10_rad_next) {                           /* the radio's small song (an original lullaby, in the scene's scale) */
        static const int8_t MEL[16] = {4, 2, 0, 2, 4, 4, 4, -1, 3, 4, 5, 4, 2, 0, 1, -1};
        int d = MEL[w10_rad_i++ & 15u];
        if (d >= 0) { w10_rad_inc = mv_inc((int)P->root + 36 + scl->st[d % scl->len] + 12 * (d / scl->len)); w10_rad_trig++; }
        w10_rad_next = t + 520u;
    }
    if (t - w10_q_t > 9000u) { w10_q_t = t; w10_thought++; w10_thought_t = t; }   /* the narrator speaks again every few seconds */
    for (i = 0; i < 40; i++) {
        w10p_t *p = &w10p[i];
        if (!p->on) continue;
        p->age = (uint16_t)(p->age + dt);
        if (p->age >= p->life) { p->on = 0; continue; }
        if (p->type == 1) { p->vy += 1; if (p->y > 8 * 196 && p->vy > 0) { p->vy = (int16_t)(-p->vy * 2 / 3); if (p->vy > -3) p->vy = 0; } }
        p->x = (int16_t)(p->x + p->vx * (int32_t)dt / 16);
        p->y = (int16_t)(p->y + p->vy * (int32_t)dt / 16);
        if (p->type == 0 && p->y > 8 * (sc == 2 ? 140 : 190)) { p->type = 3; p->age = 0; p->life = 900; p->vy = 0; }   /* a drop lands: a ring */
    }
    w10_lvl = clampi(mv_wv_level() + mv_hit_level(), 0, 255);
    w10_vlvl = mv_vx_level();
}
static int16_t w10_triw(int32_t v) { v &= 0xFFFF; return (int16_t)(v < 0x8000 ? v - 0x4000 : 0xC000 - v); }   /* a triangle wave: planes, not curves */
static void w_paint(void)                                         /* low-res: the ground the figures stand on */
{
    const kt_planet_t *P = &KT_PLANETS[cur_planet & 7];
    int sc = cur_planet & 7, x, y, cub = w10_on(1), terr = S.p[P_SIZE], dim = S.p[P_TONE];
    uint32_t t = now_ms;
    uint16_t top = RGB565(P->sky0[0], P->sky0[1], P->sky0[2]), bot = RGB565(P->sky1[0], P->sky1[1], P->sky1[2]);
    uint16_t c1 = RGB565(P->neb[0], P->neb[1], P->neb[2]), c2 = RGB565(P->pl1[0], P->pl1[1], P->pl1[2]), c3 = RGB565(P->gl1[0], P->gl1[1], P->gl1[2]), c4 = RGB565(P->pl2[0], P->pl2[1], P->pl2[2]);
    int amp = 2 + terr / 10 + w10_lvl / 40;
    for (y = 0; y < LH; y++) {
        uint16_t row = mix565(top, bot, (uint32_t)(y * 2 + 10)), *f = kt_frame + y * LW;
        int lastb = -1;
        for (x = 0; x < LW; x++) {
            uint16_t c = row;
            int X = x, Y = y;
            if (cub) { int q = ((x + y * 2 + (int)(t / 300u)) / (24 + dim / 8)) & 3; X += q * 3 - 4; Y += (q & 1) * 4 - 2; }   /* CUBISM: the ground cut into planes, each shifted */
            switch (sc) {
            case 1: {                                            /* the supermarket: shelves of things, a tiled floor */
                if (Y < 70) {
                    int sh = Y % 18, slot = (X + (Y / 18) * 7) / 6;
                    uint32_t h = kt_hash((uint32_t)(slot * 131 + Y / 18));
                    if (sh < 2) c = RGB565(200, 200, 190);
                    else if (sh < 15 && (h & 3u)) c = mix565(RGB565((h >> 4) & 255u, (h >> 12) & 255u, (h >> 20) & 255u), RGB565(230, 220, 190), 90u);
                    else c = RGB565(150, 160, 140);
                    if ((t / 70u + (uint32_t)Y) % 97u == 0u) c = add565(c, RGB565(40, 40, 30));   /* the lights, flickering */
                } else c = (((X + (Y - 70) * 2) / 12 + (Y / 8)) & 1) ? RGB565(205, 210, 196) : RGB565(170, 176, 160);
                break; }
            case 2: {                                            /* the night: a swirling sky of stars, the town low, the road */
                if (Y < 62) {
                    int32_t sw = kt_sine((uint32_t)(X * 3 + Y * 5) * 9000000u + t * 30000u + (uint32_t)(kt_sine((uint32_t)Y * 30000000u + t * 20000u) * 2048));
                    int b = (sw + 32768) >> 13;
                    c = b == 0 ? RGB565(10, 20, 70) : b == 1 ? RGB565(20, 45, 120) : b == 2 ? RGB565(40, 80, 170) : b == 3 ? RGB565(80, 130, 200) : b == 4 ? RGB565(40, 60, 140) : b == 5 ? RGB565(20, 40, 110) : b == 6 ? RGB565(120, 160, 210) : RGB565(15, 30, 90);
                    if (((X - 92) * (X - 92) + (Y - 14) * (Y - 14)) < 50) c = RGB565(255, 220, 90);          /* the moon */
                    else if (((X - 92) * (X - 92) + (Y - 14) * (Y - 14)) < 120) c = mix565(c, RGB565(255, 210, 80), 120u);
                } else if (Y < 70) c = ((kt_hash((uint32_t)(X / 3)) & 7u) > 2u && (Y > 62 + (int)(kt_hash((uint32_t)(X / 3) + 9u) & 7u))) ? (((X + Y) & 3) == 0 && (kt_hash((uint32_t)X) & 1u) ? RGB565(255, 200, 80) : RGB565(10, 10, 20)) : RGB565(20, 25, 50);
                else c = RGB565(14, 14, 22);
                break; }
            case 3: {                                            /* a raw canvas: ochre, painted blocks, a grid scratched in */
                uint32_t h = kt_hash((uint32_t)((X / 20) * 17 + (Y / 16) * 131));
                c = (h & 7u) == 0u ? RGB565(200, 40, 30) : (h & 7u) == 1u ? RGB565(30, 60, 150) : (h & 7u) == 2u ? RGB565(250, 250, 240) : RGB565(225, 175, 50);
                if (((X % 20) == 0 || (Y % 16) == 0) && (kt_hash((uint32_t)(X * 7 + Y * 13)) & 3u)) c = RGB565(25, 20, 20);
                if ((kt_hash((uint32_t)(X * 31 + Y * 977 + (int)(t / 400u))) & 63u) == 0u) c = mix565(c, RGB565(20, 20, 20), 120u);
                break; }
            default: {                                           /* water: the height cut into flat planes, neon where they meet */
                int32_t h = w10_triw(X * 900 + (int32_t)(t * 9u)) + w10_triw(Y * 1300 - (int32_t)(t * 7u)) + w10_triw((X + Y) * 600 + (int32_t)(t * 5u) + w10_triw(Y * 400) / 2);
                int b = clampi((h * amp >> 15) + 4 + Y / 30, 0, 7);
                static const uint8_t SH[8] = {40, 70, 100, 130, 160, 190, 220, 250};
                if (sc == 7) c = mix565(RGB565(60, 45, 25), RGB565(190, 160, 110), SH[b]);
                else c = b & 1 ? mix565(c1, c2, SH[b]) : mix565(bot, c4, SH[b] >> 1);
                if (lastb >= 0 && lastb != b) c = c3;            /* the contour, glowing */
                lastb = b;
                if (Y < 4 + (kt_sine((uint32_t)X * 70000000u + t * 160000u) >> 13) && sc != 5) c = mix565(c, RGB565(255, 255, 255), 100u);
                break; }
            }
            f[x] = c;
        }
    }
}
static void w_overlay(void) { }

#elif MV_PART == 4
static void w10_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)   /* a solid line (the shared one adds light; ink must cover) */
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
static int w10_isqrt(int v) { int r = 0, b = 1 << 14; if (v <= 0) return 0; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return r; }
static void w10_span(int y, int x0, int x1, uint16_t c)
{
    int yy = y - ry0; uint16_t *p;
    if ((uint32_t)yy >= (uint32_t)rh || x1 < 0 || x0 > 239) return;
    if (x0 < 0) x0 = 0;
    if (x1 > 239) x1 = 239;
    p = rb + yy * 240; for (; x0 <= x1; x0++) p[x0] = c;
}
static void w10_ell(int cx, int cy, int rx, int ry, uint16_t c)
{
    int y, y0 = cy - ry, y1 = cy + ry;
    if (rx < 1 || ry < 1 || cx + rx < 0 || cx - rx > 239) return;
    if (y0 < ry0) y0 = ry0;
    if (y1 > ry0 + rh - 1) y1 = ry0 + rh - 1;
    for (y = y0; y <= y1; y++) { int dy = y - cy, w = w10_isqrt(ry * ry - dy * dy) * rx / ry; w10_span(y, cx - w, cx + w, c); }
}
static void w10_ellh(int cx, int cy, int rx, int ry, uint16_t cl, uint16_t cr)   /* an oval painted in two halves: one face, two sides */
{
    int y, y0 = cy - ry, y1 = cy + ry;
    if (rx < 1 || ry < 1) return;
    if (y0 < ry0) y0 = ry0;
    if (y1 > ry0 + rh - 1) y1 = ry0 + rh - 1;
    for (y = y0; y <= y1; y++) { int dy = y - cy, w = w10_isqrt(ry * ry - dy * dy) * rx / ry, sk = dy / 4; w10_span(y, cx - w, cx + sk, cl); w10_span(y, cx + sk + 1, cx + w, cr); }
}
static void w10_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c)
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
        w10_span(y, xa, xb, c);
    }
}
static void w10_thick(int x0, int y0, int x1, int y1, uint16_t c) { w10_line(x0, y0, x1, y1, c); w10_line(x0 + 1, y0, x1 + 1, y1, c); w10_line(x0, y0 + 1, x1, y1 + 1, c); }
static void w10_raw(int x0, int y0, int x1, int y1, uint16_t c, uint32_t seed)   /* a hand-drawn stroke: it wavers */
{
    int k, px0 = x0, py0 = y0, n = 6;
    for (k = 1; k <= n; k++) {
        uint32_t h = kt_hash(seed + (uint32_t)k * 77u);
        int xx = x0 + (x1 - x0) * k / n + (k < n ? (int)(h & 3u) - 1 : 0), yy = y0 + (y1 - y0) * k / n + (k < n ? (int)((h >> 3) & 3u) - 1 : 0);
        w10_thick(px0, py0, xx, yy, c);
        px0 = xx; py0 = yy;
    }
}
static void w10_crown(int cx, int cy, int w, uint16_t c, uint32_t seed)          /* the crown: three points, scrawled */
{
    int h = w * 3 / 4;
    if (cy + 4 < ry0 || cy - h * 2 > ry0 + rh) return;
    w10_raw(cx - w, cy, cx + w, cy, c, seed);
    w10_raw(cx - w, cy, cx - w, cy - h, c, seed + 1u); w10_raw(cx - w, cy - h, cx - w / 2, cy - h / 2, c, seed + 2u);
    w10_raw(cx - w / 2, cy - h / 2, cx, cy - h - h / 3, c, seed + 3u); w10_raw(cx, cy - h - h / 3, cx + w / 2, cy - h / 2, c, seed + 4u);
    w10_raw(cx + w / 2, cy - h / 2, cx + w, cy - h, c, seed + 5u); w10_raw(cx + w, cy - h, cx + w, cy, c, seed + 6u);
    w10_ell(cx - w, cy - h - 3, 2, 2, c); w10_ell(cx, cy - h - h / 3 - 3, 2, 2, c); w10_ell(cx + w, cy - h - 3, 2, 2, c);
}
static void w10_eye(int x, int y, int r, int look, int almond)
{
    if (almond) { w10_ell(x, y, r + 2, r / 2 + 2, RGB565(20, 16, 16)); w10_ell(x, y, r + 1, r / 2 + 1, RGB565(250, 248, 236)); }
    else { w10_ell(x, y, r + 1, r + 1, RGB565(20, 16, 16)); w10_ell(x, y, r, r, RGB565(250, 248, 236)); }
    w10_ell(x + look, y, r / 2 + 1, almond ? r / 3 + 1 : r / 2 + 1, RGB565(20, 16, 16));
    px(x + look - 1, y - 1, RGB565(255, 255, 255));
}
/* a cubist fish: front and back seen from two sides at once, flat planes, two eyes on one side */
static void w10_fish(int cx, int cy, int s, int dir, uint16_t a, uint16_t b, uint16_t c, uint16_t d)
{
    uint32_t t = now_ms;
    int wag = (kt_sine(t * 900000u + (uint32_t)cx * 30000000u) * s) >> 18, sh = (kt_sine(t * 300000u + (uint32_t)cy * 9000000u) * s) >> 19;
    int nx = cx + dir * s, tx = cx - dir * s * 3 / 4, tq = cx - dir * s * 5 / 4;
    uint16_t k = RGB565(15, 12, 12);
    if (cy + s < ry0 || cy - s > ry0 + rh || cx + s * 2 < 0 || cx - s * 2 > 239) return;
    w10_tri(tx, cy + sh, tq, cy - s * 2 / 3 + wag, tq, cy + s * 2 / 3 + wag, d);                         /* the tail */
    w10_tri(nx, cy, cx, cy - s * 2 / 3, cx + dir * s / 8, cy, a);                                       /* front, from above */
    w10_tri(nx, cy, cx + dir * s / 8, cy, cx + dir * s / 6, cy + s / 2 + sh, b);                        /* front, from below */
    w10_tri(cx, cy - s * 2 / 3, cx + dir * s / 8, cy + sh, tx, cy + sh, c);                             /* back, shifted: another side */
    w10_tri(cx + dir * s / 8, cy + sh, cx + dir * s / 6, cy + s / 2 + sh, tx, cy + sh, a);
    w10_line(nx, cy, cx, cy - s * 2 / 3, k); w10_line(cx, cy - s * 2 / 3, tx, cy + sh, k); w10_line(nx, cy, cx + dir * s / 6, cy + s / 2 + sh, k);
    w10_line(cx + dir * s / 6, cy + s / 2 + sh, tx, cy + sh, k); w10_line(tx, cy + sh, tq, cy - s * 2 / 3 + wag, k); w10_line(tx, cy + sh, tq, cy + s * 2 / 3 + wag, k);
    w10_line(cx + dir * s / 8, cy - s / 2, cx + dir * s / 8, cy + s / 2, k);                                /* the gill, a scratch */
    w10_eye(cx + dir * s / 2, cy - s / 5, s / 7 + 1, dir, 0);                                           /* two eyes on the same side */
    w10_eye(cx + dir * s / 3, cy + s / 6 + sh / 2, s / 7 + 1, dir, 1);
    w10_line(nx, cy, nx - dir * s / 5, cy + s / 10, k);
}
/* a cubist face: frontal on one side, profile on the other; the mouth sings */
static void w10_face(int cx, int cy, int s, uint16_t a, uint16_t b, int open, int crown)
{
    uint16_t k = RGB565(15, 12, 12);
    int m = open * s / 300;
    if (cy + s * 3 / 2 < ry0 || cy - s * 2 > ry0 + rh) return;
    w10_tri(cx - s / 3, cy + s, cx + s / 3, cy + s, cx, cy + s * 3 / 2, mix565(a, k, 60u));             /* the neck, a wedge */
    w10_ellh(cx, cy, s * 3 / 4 + 2, s + 2, k, k);
    w10_ellh(cx, cy, s * 3 / 4, s, a, b);
    w10_tri(cx + s * 3 / 4 - 2, cy - s / 5, cx + s + s / 5, cy + s / 4, cx + s * 3 / 4 - 2, cy + s / 3, b);   /* the nose, in profile */
    w10_line(cx + s * 3 / 4 - 2, cy - s / 5, cx + s + s / 5, cy + s / 4, k); w10_line(cx + s + s / 5, cy + s / 4, cx + s * 3 / 4 - 2, cy + s / 3, k);
    w10_eye(cx - s / 3, cy - s / 5, s / 6 + 1, 1, 0);                                                    /* frontal eye */
    w10_eye(cx + s / 3, cy - s / 3, s / 6 + 1, 2, 1);                                                    /* profile eye, higher */
    w10_thick(cx - s / 2, cy - s / 2, cx - s / 8, cy - s / 2 - 3, k); w10_thick(cx + s / 6, cy - s * 2 / 3, cx + s / 2, cy - s / 2 - 2, k);
    w10_ell(cx + s / 6, cy + s / 2, s / 4 + m / 3, m / 2 + 2, RGB565(200, 40, 50));                      /* the mouth */
    if (m > 2) w10_ell(cx + s / 6, cy + s / 2, s / 6 + m / 4, m / 3 + 1, RGB565(60, 10, 20));
    {   int k2; for (k2 = 0; k2 < 7; k2++) w10_raw(cx - s * 3 / 4 + k2 * s / 4, cy - s + 2, cx - s * 3 / 4 + k2 * s / 4 + (k2 & 1 ? 4 : -4), cy - s - s / 3, k, (uint32_t)k2 * 9u); }   /* hair, scratched in */
    if (crown) w10_crown(cx, cy - s - s / 3 - 2, s / 2, RGB565(250, 200, 30), (uint32_t)(now_ms / 250u));
}
/* the narrator: shaggy, glasses, a little rumpled; he talks in pop-up bubbles */
static void w10_narrator(int x, int y, int talk)
{
    uint32_t t = now_ms;
    uint16_t hair = RGB565(70, 50, 35), skin = RGB565(235, 195, 160), k = RGB565(15, 12, 12), shirt = RGB565(90, 110, 140);
    int i, bob = kt_sine(t * 200000u) >> 14, mo = talk ? 1 + (int)((t / 90u) & 3u) : 0;
    if (y - 50 > ry0 + rh || y + 40 < ry0) return;
    y += bob;
    w10_ell(x, y + 34, 26, 16, shirt); w10_tri(x - 6, y + 20, x + 6, y + 20, x, y + 30, RGB565(240, 240, 235));   /* shoulders, an open collar */
    w10_ell(x, y + 2, 21, 25, hair);                                                                     /* the mop behind */
    for (i = 0; i < 9; i++) { uint32_t h = kt_hash((uint32_t)i * 41u); w10_raw(x - 20 + i * 5, y - 18 + (int)(h & 3u), x - 24 + i * 6 + (int)(h & 7u) - 3, y + 14 + (int)((h >> 4) & 7u), hair, h); }
    w10_ell(x, y + 4, 14, 17, skin);
    for (i = 0; i < 7; i++) w10_raw(x - 16 + i * 5, y - 16, x - 12 + i * 5 + ((i & 1) ? 3 : -3), y - 6 + (int)(i & 1) * 3, hair, (uint32_t)i * 13u);   /* the fringe */
    w10_ell(x - 6, y + 2, 5, 4, k); w10_ell(x - 6, y + 2, 4, 3, RGB565(210, 230, 240));                  /* the glasses */
    w10_ell(x + 6, y + 2, 5, 4, k); w10_ell(x + 6, y + 2, 4, 3, RGB565(210, 230, 240));
    w10_line(x - 1, y + 2, x + 1, y + 2, k); w10_line(x - 11, y + 1, x - 14, y, k); w10_line(x + 11, y + 1, x + 14, y, k);
    px(x - 7, y + 2, k); px(x + 5, y + 2, k); px(x - 4, y + 1, RGB565(255, 255, 255)); px(x + 8, y + 1, RGB565(255, 255, 255));
    for (i = 0; i < 14; i++) { uint32_t h = kt_hash((uint32_t)i * 97u); px(x - 8 + (int)(h % 17u), y + 12 + (int)((h >> 8) % 7u), RGB565(140, 110, 90)); }   /* stubble */
    if (mo) w10_ell(x, y + 14, 3, mo, RGB565(110, 40, 40)); else w10_line(x - 3, y + 14, x + 3, y + 13, RGB565(110, 50, 50));
}
/* the narrator's lines (original), one word crossed out the way a painter crosses one out. "~" marks it. "|" breaks the line. */
static const char *const W10_SAYS[8][3] = {
    {"YOU ARE SWIMMING|IN ~NOTHING~ IT", "THE OBVIOUS IS|THE HARDEST THING|TO SEE", "TWO FISH. ONE WORD|THEY NEVER NEEDED"},
    {"THIS LINE IS|~A WASTE OF~ YOUR LIFE", "EVERYONE HERE IS|THE CENTRE OF|A WORLD", "THE CART THAT|BLOCKS YOU IS ~RUDE~|ALSO TIRED"},
    {"THE TRAFFIC IS|~IN MY WAY~|ALSO GOING HOME", "THE RADIO KNOWS|YOU ARE TIRED", "STARS OVER|THE PARKING LOT.|STILL STARS"},
    {"THE DEFAULT SETTING|IS ~ME~ NOT THE|ONLY SETTING", "IRONY IS A CAGE|THAT LOOKS LIKE|A WINDOW", "EVERY HEAD|WEARS A ~CROWN~|WORLD"},
    {"EVERY DROP IS|~NOTHING~|THE WHOLE SKY", "PAY ATTENTION.|IT IS ALREADY|HERE", "THE RAIN DOES NOT|MIND YOU"},
    {"BOREDOM|IS A DOOR", "THE SELF IS A|~KING~|LOUD ROOMMATE", "GO DOWN DEEP|ENOUGH AND IT|GETS QUIET"},
    {"WATER HAS NO|~SHAPE~ OPINION", "WHERE YOU LOOK|IS WHERE YOU|LIVE", "IT FOLDS INTO|WHATEVER HOLDS IT"},
    {"SAY IT WITHOUT|THE ~WINK~", "THE OLD SONGS|STILL WORK", "MEAN IT.|EVEN IF IT IS|CORNY"},
};
static void w10_bubble(int bx, int bottom, const char *s, uint32_t a, int tailx, int taily)
{
    char ln[4][24];
    int n = 0, i = 0, j = 0, w = 0, h, k, strike = 0, by;
    uint16_t ink = RGB565(20, 16, 16), paper = RGB565(250, 246, 230);
    while (s[i] && n < 4) { if (s[i] == '|' || j >= 23) { ln[n][j] = 0; n++; j = 0; if (s[i] == '|') { i++; continue; } } ln[n][j++] = s[i++]; }
    if (n < 4) { ln[n][j] = 0; n++; }
    for (k = 0; k < n; k++) { char b2[24]; int q = 0, r2 = 0; while (ln[k][q]) { if (ln[k][q] != '~') b2[r2++] = ln[k][q]; q++; } b2[r2] = 0; if (tw(&FONT_S, b2) > w) w = tw(&FONT_S, b2); }
    h = n * 14 + 8; w += 14; by = bottom - h;
    if (bx + w > 236) bx = 236 - w;
    if (bx < 4) bx = 4;
    if (by + h + 2 < ry0 || by - 2 > ry0 + rh) return;
    {   int tx2 = bx + w / 3 + 6 + clampi(tailx - (bx + w / 3 + 6), -18, 18), ty2 = by + h + 12;   /* a short tail, leaning toward the speaker */
        (void)taily;
        w10_tri(tx2, ty2, bx + w / 3, by + h - 2, bx + w / 3 + 12, by + h - 2, ink);
        w10_tri(tx2 + (tx2 > bx + w / 3 + 6 ? -1 : 1), ty2 - 3, bx + w / 3 + 2, by + h - 3, bx + w / 3 + 10, by + h - 3, paper); }
    for (k = 0; k < h; k++) w10_span(by + k, bx - (k == 0 || k == h - 1 ? 0 : 1), bx + w + (k == 0 || k == h - 1 ? 0 : 1), k == 0 || k == h - 1 ? ink : paper);
    for (k = 0; k < h; k++) { px(bx - 2, by + k, ink); px(bx + w + 2, by + k, ink); }
    for (k = 0; k < n; k++) {                                    /* each line, word by word; the crossed-out word gets two hard strokes */
        int x = bx + 7, q = 0, y = by + 5 + k * 14;
        char wd[24];
        while (ln[k][q]) {
            int r2 = 0, ww;
            if (ln[k][q] == '~') { strike = !strike; q++; continue; }
            while (ln[k][q] && ln[k][q] != '~' && ln[k][q] != ' ') wd[r2++] = ln[k][q++];
            if (ln[k][q] == ' ') wd[r2++] = ln[k][q++];
            wd[r2] = 0;
            ww = tw(&FONT_S, wd);
            text(x, y + ((int)(kt_hash((uint32_t)(x * 7 + y)) & 1u)), &FONT_S, wd, strike ? RGB565(190, 30, 30) : ink, a);
            if (strike) { w10_raw(x - 2, y + 7, x + ww - 2, y + 3, ink, (uint32_t)x); w10_raw(x - 2, y + 2, x + ww - 2, y + 8, ink, (uint32_t)y); }
            x += ww;
        }
    }
}
static void w10_scope_terrain(int y0, int h, uint16_t c)          /* the sound itself, as a coastline: three colours a pixel apart */
{
    vscope_line(0, y0 - 1, 240, h, 0, RGB565(255, 40, 120), 0);
    vscope_line(0, y0 + 1, 240, h, 1, RGB565(40, 220, 255), 0);
    vscope_line(0, y0, 240, h, 0, c, 1);
}
static void w10_glyph(int e, int v)                               /* the knobs, as pictures */
{
    int x0 = 132, y0 = 158, i;
    uint32_t t = now_ms;
    uint16_t k = RGB565(250, 246, 230);
    if (y0 + 54 < ry0 || y0 - 4 > ry0 + rh) return;
    shade_rect(x0 - 4, y0 - 4, 108, 56, 70);
    switch (e) {
    case 0: for (i = 0; i < 100; i += 2) { int yy = y0 + 24 + ((kt_sine((uint32_t)i * 0x02800000u + t * 200000u) * 18) >> 15); int hard = v / 16; if (hard > 1) yy = y0 + 24 + (yy - y0 - 24) * (1 + hard) / 3; px(x0 + i, clampi(yy, y0, y0 + 48), k); px(x0 + i + 1, clampi(yy, y0, y0 + 48), k); } break;   /* TONE: the wave sharpens */
    case 1: for (i = 0; i < 100; i++) { int env = 20 * (127 - (i * 127 / (6 + v)) > 0 ? 127 - i * 127 / (6 + v) : 0) / 127, yy = y0 + 24 + ((kt_sine((uint32_t)i * 0x0A000000u) * env) >> 15); px(x0 + i, yy, RGB565(255, 220, 120)); } break;   /* PLUCK: how long the string rings */
    case 2: for (i = 0; i < 100; i += 4) { int a = 4 + v / 6, yy = y0 + 24 + ((i / 4) & 1 ? a : -a); w10_line(x0 + i, y0 + 24 + (((i / 4) & 1) ? -a : a), x0 + i + 4, yy, RGB565(255, 90, 60)); } break;   /* BUZZ: the zigzag */
    case 3: { int k2; for (k2 = 0; k2 < 5; k2++) for (i = 0; i < 100; i++) { int hh = (kt_sine((uint32_t)i * (1u << 25) + (uint32_t)k2 * 0x30000000u) * (4 + v / 8)) >> 15; px(x0 + i, y0 + 8 + k2 * 9 + hh, mix565(RGB565(40, 200, 160), RGB565(250, 240, 200), (uint32_t)(k2 * 50))); } } break;   /* TERRAIN: contours */
    case 4: for (i = 1; i <= 1 + v / 18; i++) { int r = i * 6, j; for (j = 0; j < 32; j++) { uint32_t a2 = (uint32_t)j << 27; px(x0 + 50 + ((kt_sine(a2 + 0x40000000u) * r) >> 15), y0 + 8 + i * 4 + ((kt_sine(a2) * r / 4) >> 15), scale565(RGB565(120, 200, 255), (uint32_t)(250 - i * 20))); } } break;   /* DEPTH: rings going down */
    default: { int n = 1 + v / 20, j; for (j = 0; j < n; j++) w10_tri(x0 + 20 + j * 9, y0 + 6 + (j & 1) * 6, x0 + 60 + j * 5, y0 + 10 + j * 3, x0 + 30 + j * 8, y0 + 44 - (j & 1) * 5, j & 1 ? RGB565(230, 170, 50) : RGB565(60, 110, 200)); } break;   /* DIMENSION: planes */
    }
}
static void w10_title(uint32_t a)                                 /* the intro: the name painted in black, yellow underneath, a crown above */
{
    uint32_t t = now_ms;
    int x = (240 - tw(&FONT_L, W_TITLE)) / 2, j = (int)((t / 120u) & 1u);
    text(x + 3, 47 + j, &FONT_L, W_TITLE, RGB565(250, 200, 30), a);
    text(x, 44, &FONT_L, W_TITLE, RGB565(15, 12, 12), a);
    text(x + 1, 44, &FONT_L, W_TITLE, RGB565(15, 12, 12), a);
    if (t > 1300u) w10_crown(120, 40, 22, RGB565(250, 200, 30), t / 300u);
    if (t > 2200u) { text_c(83, &FONT_S, W_SUB, RGB565(15, 12, 12), a); text_c(82, &FONT_S, W_SUB, RGB565(250, 246, 230), a); }
}
static void w_vec(void)
{
    const kt_planet_t *P = &KT_PLANETS[cur_planet & 7];
    int i, k, sc = cur_planet & 7, crown = w10_on(3), scrawl = w10_on(2);
    uint32_t t = now_ms;
    uint16_t ink = RGB565(15, 12, 12), gl = RGB565(P->gl2[0], P->gl2[1], P->gl2[2]);
    if (warp == 2) return;
    if (t < splash_until) {                                     /* the intro: one drop into still water; the rings; the two fish */
        if (t < 900u) w10_ell(120, 40 + (int)(t * 150u / 900u), 3, 5, RGB565(200, 240, 255));
        else for (k = 0; k < 5; k++) { int r = (int)((t - 900u) / 12u) - k * 26; if (r > 2 && r < 160) { int j2; for (j2 = 0; j2 < 64; j2++) { uint32_t a2 = (uint32_t)j2 << 26; px(120 + ((kt_sine(a2 + 0x40000000u) * r) >> 15), 190 + ((kt_sine(a2) * r / 4) >> 15), scale565(RGB565(200, 240, 255), (uint32_t)clampi(256 - r, 40, 256))); } } }
        if (t > 2600u) { int fx = -30 + (int)((t - 2600u) / 12u); w10_fish(fx, 150, 22, 1, RGB565(60, 120, 220), RGB565(240, 200, 60), RGB565(220, 70, 60), RGB565(240, 240, 230)); w10_fish(fx - 52, 172, 18, 1, RGB565(230, 120, 40), RGB565(60, 170, 150), RGB565(40, 60, 140), RGB565(240, 240, 230)); }
        return;
    }
    switch (sc) {
    case 0: {                                                   /* THIS IS WATER: two young fish; now and then an older one swims the other way */
        int fx = (int)((t / 18u) % 380u) - 70, fy = 112 + (kt_sine(t * 150000u) >> 12);
        w10_fish(fx, fy, 26, 1, RGB565(60, 120, 220), RGB565(240, 200, 60), RGB565(220, 70, 60), RGB565(240, 240, 230));
        w10_fish(fx - 62, fy + 34, 22, 1, RGB565(230, 120, 40), RGB565(60, 170, 150), RGB565(40, 60, 140), RGB565(240, 240, 230));
        { int ox = 300 - (int)((t / 11u) % 700u); if (ox > -80 && ox < 320) w10_fish(ox, 70, 34, -1, RGB565(150, 140, 120), RGB565(90, 100, 110), RGB565(200, 180, 140), RGB565(120, 110, 100)); }
        for (k = 0; k < 6; k++) { int bx = (int)(kt_hash((uint32_t)k * 7u) % 230u), by = 200 - (int)((t / 25u + kt_hash((uint32_t)k)) % 190u); w10_ell(bx, by, 2, 2, RGB565(200, 240, 255)); }
        break; }
    case 1: {                                                   /* THE GROCERY LINE: the queue, the carts, the beep, the clutter of one ordinary evening */
        int adv = (int)((t / 4000u) % 6u) * 3;
        for (k = 0; k < 4; k++) {
            int hx = 40 + k * 48 - adv, hy = 150 + ((k & 1) ? 4 : 0);
            uint16_t ca = k == 0 ? RGB565(230, 150, 120) : k == 1 ? RGB565(140, 170, 220) : k == 2 ? RGB565(220, 200, 120) : RGB565(170, 220, 160);
            w10_face(hx, hy, 15, ca, mix565(ca, RGB565(120, 60, 160), 100u), 0, crown);
            w10_line(hx + 8, hy + 30, hx + 36, hy + 30, ink); w10_line(hx + 10, hy + 30, hx + 14, hy + 48, ink); w10_line(hx + 36, hy + 30, hx + 32, hy + 48, ink); w10_line(hx + 14, hy + 48, hx + 32, hy + 48, ink);
            for (i = 0; i < 3; i++) w10_line(hx + 13 + i * 7, hy + 31, hx + 15 + i * 6, hy + 47, ink);
            w10_ell(hx + 15, hy + 52, 2, 2, ink); w10_ell(hx + 31, hy + 52, 2, 2, ink);
            if (!crown) { uint32_t h = kt_hash((uint32_t)k * 3u + t / 300u); w10_raw(hx - 10, hy - 30, hx + 10, hy - 36 - (int)(h & 3u), RGB565(220, 30, 30), h); w10_raw(hx + 10, hy - 36, hx - 6, hy - 40, RGB565(220, 30, 30), h + 1u); }   /* the irritation, a red scribble */
        }
        w10_span(200, 0, 239, ink); w10_tri(200, 200, 239, 200, 239, 240, RGB565(60, 60, 70));
        if (t - w10_beep_t < 250u) for (k = 0; k < 3; k++) w10_line(214, 196 - k, 160, 170 + k * 6, RGB565(255, 30, 30));
        { char pr[12]; uint32_t c2 = 199u + (t / 700u) % 800u; pr[0] = '$'; pr[1] = (char)('0' + c2 / 100u); pr[2] = '.'; pr[3] = (char)('0' + (c2 / 10u) % 10u); pr[4] = (char)('0' + c2 % 10u); pr[5] = 0;
          text(194, 206, &FONT_S, pr, RGB565(80, 255, 120), 256); }
        break; }
    case 2: {                                                   /* NIGHT DRIVE: the road under the stars, the wipers, the radio on */
        int sp = (int)(t / 6u) % 40;
        w10_line(116, 140, 0, 236, RGB565(90, 90, 110)); w10_line(124, 140, 240, 236, RGB565(90, 90, 110));
        for (k = 0; k < 6; k++) { int d = (k * 40 + sp) % 240, y1 = 140 + d * d / 600, y2 = 140 + (d + 12) * (d + 12) / 600; if (y1 < 236) w10_tri(119, y1, 121, y1, 120 + (y2 - y1) / 6, y2 > 236 ? 236 : y2, RGB565(240, 220, 120)); }
        w10_ell(108, 146, 2, 1, RGB565(255, 40, 40)); w10_ell(132, 146, 2, 1, RGB565(255, 40, 40));
        for (k = 0; k < 3; k++) { int d = (int)((t / 9u + (uint32_t)k * 70u) % 210u), xx = 120 + (k & 1 ? d : -d) * 3 / 2, yy = 130 - d / 4; w10_ell(xx, yy, 2 + d / 30, 2 + d / 30, RGB565(255, 190, 80)); }   /* street lights going past */
        for (i = 0; i < 40; i++) { w10p_t *p = &w10p[i]; if (p->on && p->type == 0) { int x = p->x / 8, y = p->y / 8 + 60; w10_ell(x, y, 1, 2, RGB565(200, 220, 255)); } }
        {   int32_t wa = kt_sine(t * 380000u); int wx = 120 + (wa * 110 >> 15), wy = 100 - ((wa < 0 ? -wa : wa) * 40 >> 15);   /* the wiper */
            w10_thick(150, 196, wx, wy, RGB565(70, 70, 80)); w10_line(150, 196, wx, wy, RGB565(140, 140, 150)); }
        w10_tri(0, 196, 240, 196, 240, 240, RGB565(20, 18, 24)); w10_tri(0, 196, 0, 240, 240, 240, RGB565(20, 18, 24));
        for (k = 0; k < 40; k++) { uint32_t a2 = 0x60000000u + (uint32_t)k * (1u << 25); px(50 + ((kt_sine(a2 + 0x40000000u) * 46) >> 15), 236 - ((kt_sine(a2) * 46) >> 15), RGB565(60, 60, 70)); }   /* the wheel */
        shade_rect(150, 204, 84, 26, 200);
        {   char st[12]; int n2 = 0; st[n2++] = 'F'; st[n2++] = 'M'; st[n2++] = ' '; if (w10_station >= 1000) st[n2++] = (char)('0' + w10_station / 1000); st[n2++] = (char)('0' + (w10_station / 100) % 10); st[n2++] = (char)('0' + (w10_station / 10) % 10); st[n2++] = '.'; st[n2++] = (char)('0' + w10_station % 10); st[n2] = 0;
            text(156, 208, &FONT_S, st, (t - w10_radio_t < 600u && ((t / 60u) & 1u)) ? RGB565(255, 255, 255) : RGB565(80, 255, 160), 256); }
        vscope_line(214, 210, 14, 14, 0, RGB565(80, 255, 160), 0);
        break; }
    case 3: {                                                   /* DEFAULT SETTING: a crowned head behind bars that buzz */
        int ox = 120, oy = 118, s = 34;
        w10_face(ox, oy, s, RGB565(240, 240, 235), RGB565(30, 30, 30), w10_lvl / 2, crown);
        for (k = 0; k < 8; k++) { int y2 = oy + s / 2 + 4; w10_span(y2 + (k & 1), ox - 10 + k * 5, ox - 8 + k * 5, RGB565(250, 250, 240)); w10_line(ox - 10 + k * 5, y2 - 2, ox - 10 + k * 5, y2 + 3, ink); }   /* teeth */
        for (k = 0; k < 9; k++) { int x = 40 + k * 20; vscope_line(x - 4, 50, 8, 160, 0, ink, 0); w10_line(x, 50, x, 210, ink); }   /* the bars, buzzing with the sound */
        for (k = 0; k < 4; k++) { int x = 12 + (k & 1) * 170, y = 60 + k * 36; text(x, y, &FONT_S, "ME", ink, 256); w10_raw(x - 2, y + 6, x + 18, y + 4, RGB565(200, 30, 30), (uint32_t)k); }
        break; }
    case 4: {                                                   /* RAIN: the drops, the rings they leave, a high voice under an umbrella */
        w10_face(48, 110, 20, RGB565(250, 210, 200), RGB565(120, 160, 230), w10_lvl, crown);
        w10_tri(16, 82, 80, 82, 48, 58, RGB565(200, 30, 50)); w10_line(48, 82, 48, 132, ink); w10_raw(16, 82, 80, 82, ink, 3u);
        for (k = 0; k < 30; k++) { uint32_t h = kt_hash((uint32_t)k * 101u); int x = (int)(h % 240u), y = (int)((t / 3u + (h >> 8)) % 200u); w10_line(x, y, x - 1, y + 5, RGB565(170, 200, 255)); }
        break; }
    case 5: {                                                   /* THE DEEP END: a low voice, bubbles rising from it */
        w10_face(130, 118, 40, RGB565(200, 160, 110), RGB565(70, 90, 130), w10_lvl, crown);
        for (k = 0; k < 10; k++) { uint32_t h = kt_hash((uint32_t)k * 13u); int r = 2 + (int)(h & 3u), y = 170 - (int)((t / 20u + h) % 160u); w10_ell(150 + (kt_sine(t * 300000u + h) >> 13), y, r, r, RGB565(170, 220, 255)); w10_ell(150 + (kt_sine(t * 300000u + h) >> 13) - 1, y - 1, 1, 1, RGB565(255, 255, 255)); }
        break; }
    case 6: {                                                   /* FLUID GEOMETRY: water folding into shapes and out, the choir under it */
        for (k = 0; k < 5; k++) {
            int n = 3 + (int)((t / 1700u + (uint32_t)k) % 9u), r0 = 22 + k * 15, px0 = 0, py0 = 0;
            uint32_t rot = t * (uint32_t)(40000 + k * 13000) * ((k & 1) ? 1u : 0xFFFFFFFFu), morph = (t % 1700u) * 256u / 1700u;
            for (i = 0; i <= 64; i++) {
                uint32_t a2 = rot + ((uint32_t)(i & 63) << 26);
                int32_t seg = (int32_t)((((uint64_t)a2 * (uint32_t)n) >> 32) & 0xFFFFFFFFu), sgn = kt_sine((uint32_t)(((uint64_t)a2 * (uint32_t)n) & 0xFFFFFFFFu) + 0x40000000u);
                int rr = r0 + ((sgn * (r0 / 6)) >> 15) * (int)morph / 256 + (sc_snap[0][(i * 2) & 127] * (6 + w10_lvl / 16)) / 32768;
                int x = 120 + ((kt_sine(a2 + 0x40000000u) * rr) >> 15), y = 112 + ((kt_sine(a2) * rr) >> 15);
                (void)seg;
                if (i) w10_line(px0, py0, x, y, mix565(RGB565(60, 140, 255), RGB565(230, 255, 255), (uint32_t)(k * 50)));
                px0 = x; py0 = y;
            }
        }
        for (k = 0; k < 3; k++) w10_face(60 + k * 60, 214, 10, RGB565(220, 200, 230), RGB565(110, 140, 220), w10_lvl, crown);
        break; }
    default: {                                                  /* VINTAGE LAGOON: a frog sings into an old microphone; the record crackles */
        int fx = 120, fy = 150;
        w10_ell(60, 196, 30, 8, RGB565(70, 110, 50)); w10_ell(190, 206, 36, 9, RGB565(80, 120, 60));
        w10_tri(fx - 40, fy + 30, fx + 40, fy + 30, fx, fy - 30, RGB565(90, 140, 60)); w10_tri(fx - 40, fy + 30, fx, fy - 30, fx - 30, fy - 10, RGB565(140, 170, 80));
        w10_tri(fx, fy - 30, fx + 40, fy + 30, fx + 34, fy - 6, RGB565(60, 100, 50));
        w10_ell(fx - 14, fy - 34, 10, 10, RGB565(140, 170, 80)); w10_ell(fx + 14, fy - 30, 9, 9, RGB565(90, 140, 60));
        w10_eye(fx - 14, fy - 34, 6, 1, 0); w10_eye(fx + 14, fy - 30, 5, 2, 1);
        w10_ell(fx, fy, 16, 3 + w10_lvl / 20, RGB565(180, 60, 60));
        w10_line(fx + 30, fy, fx + 30, fy + 60, ink); w10_ell(fx + 30, fy - 4, 6, 8, RGB565(160, 160, 170)); for (k = -6; k < 7; k += 3) w10_line(fx + 25, fy - 4 + k, fx + 35, fy - 4 + k, ink);
        for (k = 0; k < 3; k++) { int nx = 170 + k * 18, ny = 80 - (int)((t / 30u + (uint32_t)k * 40u) % 60u); w10_ell(nx, ny, 3, 2, ink); w10_line(nx + 3, ny, nx + 3, ny - 10, ink); }
        for (k = 0; k < 20; k++) { uint32_t h = kt_hash((uint32_t)k * 53u + t / 50u); pxadd((int)(h % 240u), (int)((h >> 8) % 240u), RGB565(120, 110, 90)); }
        break; }
    }
    for (i = 0; i < 40; i++) {                                  /* the falling things: drops, spheres, splinters, rings */
        w10p_t *p = &w10p[i];
        int x, y;
        if (!p->on || sc == 2) continue;
        x = p->x / 8; y = p->y / 8;
        if (y < ry0 - 12 || y > ry0 + rh + 12) continue;
        if (p->type == 0) { w10_tri(x, y - 5, x - 3, y + 1, x + 3, y + 1, RGB565(170, 220, 255)); w10_ell(x, y + 1, 3, 3, RGB565(170, 220, 255)); px(x - 1, y, RGB565(255, 255, 255)); }
        else if (p->type == 1) { w10_ell(x, y, 6, 6, ink); w10_ell(x, y, 5, 5, mix565(RGB565(230, 60, 40), RGB565(250, 200, 40), (uint32_t)(i * 30))); w10_ell(x - 2, y - 2, 1, 1, RGB565(255, 255, 255)); }
        else if (p->type == 2) w10_tri(x, y, x + 4, y - 6, x + 6, y + 2, i & 1 ? RGB565(250, 200, 30) : RGB565(40, 80, 200));
        else { int r = 2 + p->age / 30, j2; for (j2 = 0; j2 < 32; j2++) { uint32_t a2 = (uint32_t)j2 << 27; px(x + ((kt_sine(a2 + 0x40000000u) * r) >> 15), y + ((kt_sine(a2) * r / 3) >> 15), scale565(RGB565(200, 240, 255), 256u - p->age * 256u / p->life)); } }
    }
    if (sc != 2) w10_scope_terrain(sc == 1 ? 188 : 226, sc == 1 ? 12 : 22, gl);
    if (scrawl) {                                               /* SCRAWL: marks on top of everything */
        for (k = 0; k < 6; k++) { uint32_t h = kt_hash((uint32_t)k * 911u + t / 500u); int x = (int)(h % 220u), y = 20 + (int)((h >> 8) % 160u); w10_raw(x, y, x + 20 + (int)(h & 15u), y + (int)((h >> 4) & 15u) - 8, k & 1 ? RGB565(220, 30, 30) : ink, h); }
        text(16, 64, &FONT_S, "WATER", ink, 256); w10_raw(14, 70, 60, 67, RGB565(220, 30, 30), 5u);
        for (k = 0; k < 5; k++) w10_line(200 + k * 4, 70, 200 + k * 4, 84, ink); w10_line(196, 80, 220, 74, ink);
    }
    if (crown && t - w10_crown_t < 1200u) w10_crown(120, 60, 30, RGB565(250, 200, 30), t / 100u);
    else if (t - w10_crown_t < 900u) w10_crown(120, 70, 24, RGB565(250, 200, 30), t / 100u);
    if (t - w10_deep_t < 2000u) { int r = (int)((t - w10_deep_t) / 8u), j2; for (j2 = 0; j2 < 48; j2++) { uint32_t a2 = (uint32_t)j2 * 0x05555555u; pxadd(120 + ((kt_sine(a2 + 0x40000000u) * r) >> 15), 120 + ((kt_sine(a2) * r) >> 15), RGB565(60, 90, 140)); } }
    {   /* the narrator, bottom left, and what he says */
        uint32_t dt2 = t - w10_thought_t, a = dt2 < 300u ? dt2 * 256u / 300u : dt2 > 6500u ? (dt2 > 7300u ? 0u : (7300u - dt2) * 256u / 800u) : 256u;
        int talk = dt2 < 2400u, nx = sc == 2 ? 212 : 26, ny = sc == 2 ? 162 : 200;
        if (!(popup_p >= 0 && now_ms < popup_until) && !help_on) {
            if (sc != 2) w10_narrator(nx, ny, talk);
            static const uint8_t BX[8] = {54, 54, 60, 50, 54, 10, 54, 40}, BB[8] = {150, 104, 136, 200, 196, 100, 150, 96};
            if (a) w10_bubble(BX[sc], BB[sc], W10_SAYS[sc][w10_thought % 3u], a, sc == 2 ? 170 : nx + 12, sc == 2 ? 204 : ny - 24);
        }
    }
    if (popup_p >= 100 && popup_p < 106 && now_ms < popup_until && !help_on) w10_glyph(popup_p - 100, S.p[W_KNOB_P[popup_p - 100]]);
}
#endif
