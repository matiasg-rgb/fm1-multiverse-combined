/* SPDX-License-Identifier: GPL-3.0-only */
/* ==================================================================================================================
 * WORLD 20 · MAESTR0 — a classical glitch machine on white paper. Eight eras, each with its instrument, its stick-figure
 * composer in Van Gogh brushstrokes and its theme (public-domain Bach, Vivaldi, Mozart, Beethoven, Debussy; original
 * modern salon, rumba and metal pieces). Cello, double bass, violins, choir, piano, harp, organ, opera voices, nylon
 * guitars, harpsichord, metal cellos; timpani, cymbals, pizzicato, harp glissandi, a choir stab and glitches on the black
 * keys. A reverb, a tape delay, a grain cloud you can see, a Picasso arpeggiator, LEVEL UP mixes, a conductor, and in
 * the opera house a glass that shakes as the pitch climbs and, if it breaks, launches the storm from the Four Seasons.
 * ================================================================================================================== */
#if MV_PART == 1
#define W_OWN_WORLD 1
#define W_NO_GENERIC_GEOM 1
enum { I_CELLO, I_VIOLINS, I_CHOIR, I_PIANO, I_HARP, I_ORGAN, I_GUITAR, I_METAL, I_BASS, I_HARPSI, I_OPERA, I_N };
static volatile int32_t w20_inst = I_CELLO, w20_bow = 64, w20_vib = 40, w20_room = 60, w20_grainamt, w20_glitch, w20_tape, w20_lvlup, w20_scene;
static volatile int32_t w20_cut = 24000;
static volatile uint32_t w20_beat_on, w20_step = 6000u, w20_stut_req, w20_stut_seen;
static volatile int32_t w20_grain_pos[4];                         /* where the grains are reading (the picture shows them) */
static int16_t w20_rv[2800] KT_POOL;                               /* the reverb: four combs and two allpasses */
static int16_t w20_tb[8192] KT_POOL;                               /* the tape delay */
static int16_t w20_gb[8192] KT_POOL;                               /* the grain cloud's memory */
static uint32_t w20_nz = 0x2545F491u, w20_half, w20_lfo, w20_tw, w20_gw, w20_clk, w20_sn, w20_stut_left, w20_stut_pos, w20_stut_len, w20_stut_start;
static int32_t w20_rvo[2], w20_rvin, w20_teo, w20_lp, w20_cl[4];
static uint32_t w20_rvi[6];
static uint32_t w20_gph[4], w20_gstart[4];
typedef struct { uint8_t type, var; } w20rq_t;
static w20rq_t w20_rq[8];
static volatile uint32_t w20_rq_head, w20_rq_tail;
static uint32_t w20_rnd(void) { w20_nz ^= w20_nz << 13; w20_nz ^= w20_nz >> 17; w20_nz ^= w20_nz << 5; return w20_nz; }
static int32_t w20_saw(uint32_t ph) { return (int32_t)(ph >> 17) - 16384; }
static int32_t w20_clip(int32_t x) { int32_t a = x < 0 ? -x : x; return (int32_t)(((int64_t)x * 32768) / (32768 + a)) * 2; }
static int32_t w20_svf(int32_t *lo, int32_t *bp, int32_t in, int32_t f, int32_t q)   /* returns the band; lo keeps the low */
{
    int32_t hi;
    *lo = clampi(*lo + ((f * *bp) >> 15), -70000, 70000); hi = in - *lo - ((q * *bp) >> 15); *bp = clampi(*bp + ((f * hi) >> 15), -70000, 70000);
    return *bp;
}
/* one instrument voice, built from pure partials (no buzz): ph[0] the tone, ph[1] a chorus a breath apart, ph[3] the vibrato */
static int32_t w20_add(uint32_t ph, const uint8_t *a, int n)      /* a sum of harmonics, a[k] the k+1th's level of 255 */
{
    int32_t s = 0; int k;
    for (k = 0; k < n; k++) if (a[k]) s += (kt_sine(ph * (uint32_t)(k + 1)) * a[k]) >> 8;
    return s;
}
static int32_t w20_synth(int inst, uint32_t inc, uint32_t *ph, int32_t *z, uint32_t t)
{
    int32_t s = 0, vib, br = 96 + w20_bow;                          /* BOW: how much of the upper partials */
    ph[3] += 5000u + (uint32_t)w20_vib * 100u;
    vib = t < 11000u ? (kt_sine(ph[3]) * w20_vib * (int32_t)t / 11000) >> 15 : (kt_sine(ph[3]) * w20_vib) >> 15;   /* the vibrato, arriving */
    if (inst == I_CELLO || inst == I_VIOLINS || inst == I_OPERA || inst == I_METAL || inst == I_BASS || inst == I_CHOIR) inc += (uint32_t)((int32_t)(inc >> 12) * vib >> 3);
    switch (inst) {
    case I_CELLO: case I_BASS: case I_METAL: {   /* a bowed string: warm partials, the upper ones with BOW */
        uint8_t A[6] = {150, 96, 62, 40, 26, 16}; int k;
        for (k = 2; k < 6; k++) A[k] = (uint8_t)(A[k] * br >> 8);
        if (inst == I_BASS) { A[3] = A[4] = A[5] = 0; }
        ph[0] += inc; ph[1] += inc + (inc >> 10);
        s = w20_add(ph[0], A, 6) + (w20_add(ph[1], A, 2) >> 2);
        if (inst == I_METAL) { s = w20_clip(s * 3); z[0] += ((s - z[0]) * 9000) >> 15; s = (z[0] * 3) >> 2; }   /* a warm overdrive, filtered */
        break; }
    case I_VIOLINS: {      /* a section: bright partials, and a second desk a breath apart */
        static const uint8_t A[6] = {120, 90, 66, 46, 30, 20};
        ph[0] += inc; ph[1] += inc + (inc >> 9);
        s = (w20_add(ph[0], A, 6) + w20_add(ph[1], A, 4)) * 3 / 5;
        break; }
    case I_CHOIR: case I_OPERA: {   /* voices: an "ah", the second and third partials strong, three singers a breath apart */
        static const uint8_t A[5] = {110, 120, 80, 34, 14};
        ph[0] += inc; ph[1] += inc + (inc >> 10); ph[2] += inc - (inc >> 10);
        s = (w20_add(ph[0], A, 5) + w20_add(ph[1], A, 3) + (inst == I_CHOIR ? w20_add(ph[2], A, 3) : 0)) / (inst == I_CHOIR ? 2 : 1) * 2 / 3;
        break; }
    case I_PIANO: {        /* a felt-and-wire piano: four partials, each fading at its own speed */
        int32_t e1 = 32767 - (int32_t)(t > 120000u ? 32000u : t * 32000u / 120000u), e2 = t > 30000u ? 0 : 32767 - (int32_t)(t * 32767u / 30000u);
        ph[0] += inc; ph[1] += inc * 2u + (inc >> 10); ph[2] += inc * 3u + (inc >> 9);
        s = kt_sine(ph[0]) + ((kt_sine(ph[1]) * e2) >> 16) + ((kt_sine(ph[2]) * e2) >> 17);
        s = (s * (e1 >> 1) >> 14);
        break; }
    case I_HARP: case I_GUITAR: case I_HARPSI: {   /* plucked: the upper partials die first */
        int32_t e, e2;
        if (t == 0u) z[5] = 32767;
        z[5] -= (z[5] >> (inst == I_HARPSI ? 12 : inst == I_GUITAR ? 13 : 14)) + 1; if (z[5] < 0) z[5] = 0; e = z[5];
        e2 = (e * e) >> 15;
        ph[0] += inc;
        s = kt_sine(ph[0]) + ((kt_sine(ph[0] * 2u) * e2) >> 16) + ((kt_sine(ph[0] * 3u) * e2) >> 17) + (inst == I_HARPSI ? ((kt_sine(ph[0] * 4u) * e2) >> 16) + ((kt_sine(ph[0] * 6u) * e2) >> 17) : 0);
        s = (s * e) >> 15;
        if (inst == I_GUITAR) s += (kt_sine(ph[0] >> 1) * (e2 >> 3)) >> 15;   /* the nylon guitar's box */
        break; }
    default: {             /* a warm organ: drawbars 16', 8', 4', 2 2/3' */
        ph[0] += inc; ph[1] += inc >> 1; ph[2] += inc * 2u; z[4] = (int32_t)((uint32_t)z[4] + inc * 3u);
        s = (kt_sine(ph[0]) + (kt_sine(ph[1]) >> 1) + (kt_sine(ph[2]) >> 1) + (kt_sine((uint32_t)z[4]) >> 2)) * 2 / 3;
        break; }
    }
    return s;
}
static int w20_att(int inst) { return inst == I_PIANO || inst == I_HARP || inst == I_GUITAR || inst == I_HARPSI ? 1 : inst == I_ORGAN ? 5 : inst == I_CHOIR ? 9 : 8; }
static int w20_rel(int inst) { return inst == I_PIANO || inst == I_HARP || inst == I_GUITAR ? 13 : inst == I_HARPSI ? 11 : 12; }
static void w_voice(wv_t *v, int32_t *l, int32_t *r)
{
    int32_t s, a, idx = (int32_t)(v - wv);
    int inst = w20_inst;
    v->inc += (uint32_t)(((int32_t)v->tinc - (int32_t)v->inc) >> 6);
    s = w20_synth(inst, v->inc, v->ph, v->z, v->t);
    if (w20_lvlup) {                                              /* LEVEL UP: the era's boss mix doubles every note */
        static const int8_t UP[8] = {I_HARPSI, I_VIOLINS, I_ORGAN, I_VIOLINS, I_CHOIR, I_CHOIR, I_BASS, I_METAL};
        static uint32_t xph[16][4]; static int32_t xz[16][6];
        int k = idx & 15, oct = (w20_scene == 0 || w20_scene == 3 || w20_scene == 7) ? 1 : 0;
        if (v->t == 0u) { xz[k][0] = xz[k][1] = xz[k][2] = xz[k][3] = xz[k][5] = 0; }
        s += w20_synth(UP[w20_scene & 7], oct ? v->inc >> 1 : v->inc << 1, xph[k], xz[k], v->t) >> 1;
    }
    if (v->on) v->amp += (v->tgt - v->amp) >> w20_att(inst);
    else { v->amp -= (v->amp >> w20_rel(inst)) + 1; if (v->amp < 0) v->amp = 0; }
    v->t++;
    a = (clamp16(s) * v->amp) >> 15;
    *l += (a * (idx & 1 ? 13000 : 19000)) >> 15; *r += (a * (idx & 1 ? 19000 : 13000)) >> 15;
}
/* ---- the themes: {note, length in ticks, advance in ticks}; note 0 is a rest. a voice column per event (0 lead, 1 bass, 2 harmony) */
typedef struct { uint8_t note, len, adv, voice; } w20ev_t;
typedef struct { const w20ev_t *ev; uint16_t n; uint8_t bpm, tpb; uint8_t inst[3]; } w20th_t;
#define W20E(n, l, a, v) {n, l, a, v}
static const w20ev_t W20_T_CELLO[] = {   /* Bach, Cello Suite no. 1, the Prelude (public domain) */
#define W20B8(a,b,c,d,e,f,g,h) W20E(a,3,1,0),W20E(b,3,1,0),W20E(c,3,1,0),W20E(d,3,1,0),W20E(e,3,1,0),W20E(f,3,1,0),W20E(g,3,1,0),W20E(h,3,1,0)
    W20B8(43,50,59,57,59,50,59,50), W20B8(43,50,59,57,59,50,59,50), W20B8(43,52,60,59,60,52,60,52), W20B8(43,52,60,59,60,52,60,52),
    W20B8(43,54,60,59,60,54,60,54), W20B8(43,54,60,59,60,54,60,54), W20B8(43,55,59,57,59,55,59,54), W20B8(43,55,59,57,59,55,59,54),
#undef W20B8
};
static const w20ev_t W20_T_TOCCATA[] = {   /* Bach, Toccata in D minor: the opening, for organ (public domain) */
    W20E(81,1,1,0),W20E(79,1,1,0),W20E(81,10,12,0), W20E(79,1,1,0),W20E(77,1,1,0),W20E(76,1,1,0),W20E(74,1,1,0),W20E(73,6,6,0),W20E(74,14,0,0),W20E(62,14,16,1),
    W20E(69,1,1,0),W20E(67,1,1,0),W20E(69,10,12,0), W20E(67,1,1,0),W20E(65,1,1,0),W20E(64,1,1,0),W20E(62,1,1,0),W20E(61,6,6,0),W20E(62,14,0,0),W20E(50,14,16,1),
    W20E(57,1,1,0),W20E(55,1,1,0),W20E(57,10,12,0), W20E(55,1,1,0),W20E(53,1,1,0),W20E(52,1,1,0),W20E(50,1,1,0),W20E(49,6,6,0),W20E(50,16,16,0),
    W20E(38,32,2,1),W20E(61,30,2,0),W20E(64,28,2,2),W20E(67,26,2,0),W20E(70,24,2,2),W20E(73,22,2,0),W20E(76,20,20,2), W20E(74,24,0,0),W20E(65,24,0,2),W20E(50,24,24,1),
};
static const w20ev_t W20_T_SUMMER[] = {   /* Vivaldi, Summer, the Presto: the storm (public domain) */
#define W20TR(a,b) W20E(a,1,0,0),W20E(b,1,1,2)
    W20TR(74,70),W20TR(74,70),W20TR(74,70),W20TR(74,70),W20TR(74,70),W20TR(74,70),W20TR(74,70),W20TR(74,70), W20E(43,8,0,1),
    W20TR(74,70),W20TR(74,70),W20TR(74,70),W20TR(74,70),W20TR(74,70),W20TR(74,70),W20TR(74,70),W20TR(74,70),
    W20E(79,1,1,0),W20E(78,1,1,0),W20E(79,1,1,0),W20E(74,1,1,0),W20E(75,1,1,0),W20E(74,1,1,0),W20E(72,1,1,0),W20E(70,1,1,0),W20E(69,1,1,0),W20E(67,1,1,0),W20E(66,1,1,0),W20E(67,1,1,0),W20E(62,1,1,0),W20E(63,1,1,0),W20E(62,1,1,0),W20E(60,1,1,0),
    W20E(55,1,0,1),W20E(58,1,1,0),W20E(62,1,1,0),W20E(67,1,1,0),W20E(70,1,1,0),W20E(74,1,1,0),W20E(79,1,1,0),W20E(82,4,4,0),W20E(43,4,0,1),W20E(79,4,4,0),
    W20TR(75,72),W20TR(75,72),W20TR(75,72),W20TR(75,72),W20TR(74,70),W20TR(74,70),W20TR(74,69),W20TR(74,69), W20E(50,8,0,1), W20TR(74,66),W20TR(74,66),W20TR(74,66),W20TR(74,66),W20TR(74,70),W20TR(74,70),W20TR(79,74),W20TR(79,74), W20E(43,8,8,1),
#undef W20TR
};
static const w20ev_t W20_T_LACRIMOSA[] = {   /* Mozart, Requiem in D minor, the Lacrimosa (public domain) */
    W20E(50,6,0,1),W20E(69,3,3,0),W20E(70,3,3,0), W20E(45,6,0,1),W20E(69,6,6,0), W20E(46,6,0,1),W20E(69,3,3,0),W20E(74,3,3,0), W20E(43,6,0,1),W20E(73,3,3,0),W20E(74,3,3,0),
    W20E(45,6,0,1),W20E(76,3,3,0),W20E(77,3,3,0), W20E(46,6,0,1),W20E(76,3,3,0),W20E(74,3,3,0), W20E(45,6,0,1),W20E(73,6,6,0), W20E(50,12,0,1),W20E(74,12,0,0),W20E(65,12,12,2),
};
static const w20ev_t W20_T_MOON[] = {   /* Beethoven, the Moonlight Sonata (public domain) */
#define W20T3(a,b,c) W20E(a,4,1,0),W20E(b,4,1,0),W20E(c,4,1,0)
    W20E(37,12,0,1),W20T3(56,61,64),W20T3(56,61,64),W20T3(56,61,64),W20T3(56,61,64),
    W20E(35,12,0,1),W20T3(56,61,64),W20T3(56,61,64),W20T3(56,61,64),W20T3(56,61,64),
    W20E(33,6,0,1),W20T3(57,61,64),W20T3(57,61,64), W20E(30,6,0,1),W20T3(57,62,66),W20T3(57,62,66),
    W20E(32,12,0,1),W20T3(56,60,66),W20T3(56,61,64),W20T3(56,61,63),W20T3(54,60,63),
    W20E(37,12,0,1),W20E(68,9,0,2),W20T3(56,61,64),W20T3(56,61,64),W20T3(56,61,64),W20E(68,3,0,2),W20T3(56,61,64),
#undef W20T3
};
static const w20ev_t W20_T_FIFTH[] = {   /* Beethoven, the Fifth: four notes (public domain) */
    W20E(0,1,1,0),W20E(68,1,0,0),W20E(56,1,1,1),W20E(68,1,0,0),W20E(56,1,1,1),W20E(68,1,0,0),W20E(56,1,1,1),W20E(64,8,0,0),W20E(52,8,10,1),
    W20E(0,1,1,0),W20E(66,1,0,0),W20E(54,1,1,1),W20E(66,1,0,0),W20E(54,1,1,1),W20E(66,1,0,0),W20E(54,1,1,1),W20E(63,10,0,0),W20E(51,10,12,1),
};
static const w20ev_t W20_T_CLAIR[] = {   /* Debussy, Clair de lune: the opening (public domain) */
    W20E(0,3,3,0), W20E(80,6,0,0),W20E(77,6,6,2), W20E(77,3,0,0),W20E(73,3,3,2), W20E(75,2,0,0),W20E(72,2,2,2), W20E(77,1,0,0),W20E(73,1,1,2), W20E(75,6,0,0),W20E(72,6,6,2),
    W20E(73,3,0,0),W20E(70,3,3,2), W20E(72,2,0,0),W20E(68,2,2,2), W20E(73,1,0,0),W20E(70,1,1,2), W20E(72,6,0,0),W20E(68,6,6,2), W20E(70,3,0,0),W20E(66,3,3,2),
    W20E(68,2,0,0),W20E(65,2,2,2), W20E(70,1,0,0),W20E(66,1,1,2), W20E(68,9,0,0),W20E(65,9,0,2),W20E(49,9,9,1),
};
static const w20ev_t W20_T_SALON[] = {   /* a modern salon piece (original): a left hand that rocks, a right hand that waits */
#define W20LH(a,b,c) W20E(a,2,1,1),W20E(b,2,1,1),W20E(c,2,1,1),W20E(b,2,1,1)
    W20E(76,8,0,0),W20LH(48,55,64),W20LH(48,55,64), W20E(74,4,0,0),W20LH(45,52,60),W20E(72,4,0,0),W20LH(45,52,60), W20E(71,8,0,0),W20LH(41,48,57),W20LH(41,48,57), W20E(67,6,0,0),W20LH(43,50,59),W20E(69,2,0,0),W20LH(43,50,59),
    W20E(76,4,0,0),W20LH(48,55,64),W20E(79,4,0,0),W20LH(48,55,64), W20E(77,8,0,0),W20LH(45,52,60),W20LH(45,52,60), W20E(76,4,0,0),W20LH(41,48,57),W20E(74,4,0,0),W20LH(41,48,57), W20E(72,8,0,0),W20LH(43,50,59),W20LH(43,50,55),
#undef W20LH
};
static const w20ev_t W20_T_RUMBA[] = {   /* a rumba (original): one guitar strums Am-G-F-E, the other plays the lead */
#define W20ST(a,b,c,d) W20E(a,3,0,1),W20E(b,3,0,2),W20E(c,3,1,1),W20E(d,2,1,2)
    W20ST(45,57,60,64),W20E(76,2,0,0),W20ST(45,57,60,64),W20E(77,1,1,0),W20E(76,1,1,0),W20ST(43,55,59,62),W20E(74,2,0,0),W20ST(43,55,59,62),W20E(72,1,1,0),W20E(71,1,1,0),
    W20ST(41,53,57,60),W20E(72,1,0,0),W20ST(41,53,57,60),W20E(69,1,1,0),W20E(72,1,1,0),W20ST(40,52,56,59),W20E(71,2,0,0),W20ST(40,52,56,59),W20E(68,1,1,0),W20E(64,1,1,0),
    W20ST(45,57,60,64),W20E(81,1,0,0),W20E(80,1,1,0),W20E(81,1,1,0),W20ST(45,57,60,64),W20E(77,1,0,0),W20E(76,1,1,0),W20E(74,1,1,0),W20ST(43,55,59,62),W20E(72,1,0,0),W20E(71,1,1,0),W20E(69,1,1,0),W20ST(43,55,59,62),
    W20ST(41,53,57,60),W20E(68,1,0,0),W20E(69,1,1,0),W20E(71,1,1,0),W20ST(41,53,57,60),W20E(72,1,1,0),W20ST(40,52,56,59),W20E(71,4,0,0),W20ST(40,52,56,59),
#undef W20ST
};
static const w20ev_t W20_T_METAL[] = {   /* a metal cello riff (original), E minor, galloping */
#define W20GL(a) W20E(a,1,1,0),W20E(a,1,1,0),W20E(a,2,2,0)
    W20GL(40),W20GL(40),W20E(43,2,2,0),W20E(40,2,2,0),W20GL(40),W20GL(40),W20E(45,2,2,0),W20E(43,2,2,0),
    W20GL(40),W20GL(40),W20E(47,2,0,0),W20E(52,2,2,1),W20E(46,2,0,0),W20E(52,2,2,1),W20E(45,4,0,0),W20E(52,4,0,1),W20E(57,4,4,2),W20E(43,4,0,0),W20E(55,4,4,1),
#undef W20GL
};
#undef W20E
static const w20th_t W20_THEMES[] = {
    {W20_T_CELLO, sizeof W20_T_CELLO / sizeof W20_T_CELLO[0], 66, 4, {I_CELLO, I_BASS, I_CELLO}},
    {W20_T_TOCCATA, sizeof W20_T_TOCCATA / sizeof W20_T_TOCCATA[0], 48, 8, {I_ORGAN, I_ORGAN, I_ORGAN}},
    {W20_T_SUMMER, sizeof W20_T_SUMMER / sizeof W20_T_SUMMER[0], 140, 4, {I_VIOLINS, I_BASS, I_VIOLINS}},
    {W20_T_LACRIMOSA, sizeof W20_T_LACRIMOSA / sizeof W20_T_LACRIMOSA[0], 50, 6, {I_CHOIR, I_BASS, I_VIOLINS}},
    {W20_T_MOON, sizeof W20_T_MOON / sizeof W20_T_MOON[0], 52, 3, {I_PIANO, I_PIANO, I_PIANO}},
    {W20_T_FIFTH, sizeof W20_T_FIFTH / sizeof W20_T_FIFTH[0], 108, 2, {I_VIOLINS, I_BASS, I_VIOLINS}},
    {W20_T_CLAIR, sizeof W20_T_CLAIR / sizeof W20_T_CLAIR[0], 44, 3, {I_PIANO, I_HARP, I_HARP}},
    {W20_T_SALON, sizeof W20_T_SALON / sizeof W20_T_SALON[0], 76, 4, {I_PIANO, I_PIANO, I_PIANO}},
    {W20_T_RUMBA, sizeof W20_T_RUMBA / sizeof W20_T_RUMBA[0], 104, 4, {I_GUITAR, I_GUITAR, I_GUITAR}},
    {W20_T_METAL, sizeof W20_T_METAL / sizeof W20_T_METAL[0], 160, 4, {I_METAL, I_METAL, I_METAL}},
};
#define W20_NTHEMES 10
static volatile int32_t w20_theme = -1, w20_theme_req = -2;         /* the main side asks; the audio side plays */
static volatile uint32_t w20_theme_pos;                           /* where it is (the picture follows) */
static uint32_t w20_tick, w20_tick_len, w20_tick_base, w20_ev, w20_wait;
static volatile int32_t w20_tempo_q6 = 64;                       /* TEMPO: the theme's speed (64 = as written) */
#define W20_TV 10
static int8_t w20_tvn[W20_TV]; static uint32_t w20_tvph[W20_TV][4], w20_tvt[W20_TV], w20_tvinc[W20_TV], w20_tvlen[W20_TV]; static int32_t w20_tvz[W20_TV][6], w20_tvamp[W20_TV]; static uint8_t w20_tvinst[W20_TV], w20_tvrole[W20_TV];
static uint32_t w20_note_inc(int n) { return mv_inc(n); }
static void w20_tv_start(int inst, int note, uint32_t len, int role)
{
    int k, best = 0; uint32_t old = 0;
    for (k = 0; k < W20_TV; k++) { if (w20_tvamp[k] < 40 && !w20_tvlen[k]) { best = k; break; } if (w20_tvt[k] > old && w20_tvrole[k] != 0) { old = w20_tvt[k]; best = k; } }
    w20_tvinc[best] = w20_note_inc(note); w20_tvt[best] = 0; w20_tvlen[best] = len; w20_tvinst[best] = (uint8_t)inst; w20_tvrole[best] = (uint8_t)role;
    w20_tvz[best][0] = w20_tvz[best][1] = w20_tvz[best][2] = w20_tvz[best][3] = w20_tvz[best][5] = 0; w20_tvn[best] = (int8_t)note;
}
static void w20_theme_note(const w20th_t *th, const w20ev_t *e)   /* role: 0 the melody, 1 the bass, 2 the inner voices, 3 the pad */
{
    uint32_t len = (uint32_t)e->len * w20_tick_len;
    w20_tv_start(th->inst[e->voice % 3u], e->note, len, e->voice % 3u);
    if (e->note < 48 && th->inst[0] != I_METAL && th->inst[0] != I_GUITAR) {   /* the pad: an octave and a twelfth over the bass, held */
        uint32_t pl = len > w20_tick_len * 8u ? len : w20_tick_len * 8u;
        w20_tv_start(th->inst[0] == I_ORGAN ? I_ORGAN : I_CHOIR, e->note + 12, pl, 3); w20_tv_start(I_VIOLINS, e->note + 19, pl, 3);
    }
}
static int32_t w20_theme_run(void)                                /* the theme player, sample by sample */
{
    int32_t out = 0; int k;
    if (w20_theme_req != -2) {
        w20_theme = w20_theme_req; w20_theme_req = -2; w20_ev = 0; w20_wait = 0; w20_tick = 0;
        if (w20_theme >= 0) { const w20th_t *th = &W20_THEMES[w20_theme]; w20_tick_base = (uint32_t)(KT_FS * 60u / ((uint32_t)th->bpm * th->tpb)); }
    }
    if (w20_theme >= 0) {
        const w20th_t *th = &W20_THEMES[w20_theme];
        if (w20_wait) w20_wait--;
        while (!w20_wait) {
            const w20ev_t *e = &th->ev[w20_ev];
            w20_tick_len = w20_tick_base * 64u / (uint32_t)clampi(w20_tempo_q6, 32, 128);
            if (e->note) w20_theme_note(th, e);
            w20_wait = (uint32_t)e->adv * w20_tick_len; w20_ev++;
            if (w20_ev >= th->n) w20_ev = 0;                      /* it loops until you stop it */
            w20_theme_pos = w20_ev;
            if (!e->adv) continue;
        }
    }
    for (k = 0; k < W20_TV; k++) {
        static const int32_t LV[4] = {24000, 15000, 12000, 5000};   /* the melody sings over the rest */
        int32_t s, tgt;
        if (!w20_tvamp[k] && !w20_tvlen[k]) continue;
        tgt = w20_tvlen[k] ? LV[w20_tvrole[k] & 3u] : 0;
        if (w20_tvlen[k]) w20_tvlen[k]--;
        w20_tvamp[k] += (tgt - w20_tvamp[k]) >> (tgt ? (w20_tvrole[k] == 3 ? 12 : w20_att(w20_tvinst[k])) : w20_rel(w20_tvinst[k]) - (w20_tvrole[k] == 3 ? 0 : 2));
        if (!tgt && w20_tvamp[k] < 30) { w20_tvamp[k] = 0; continue; }
        s = w20_synth(w20_tvinst[k], w20_tvinc[k], w20_tvph[k], w20_tvz[k], w20_tvt[k]); w20_tvt[k]++;
        out += (clamp16(s) * w20_tvamp[k]) >> 16;
    }
    return out;
}
static const uint8_t W20_TONIC[8] = {43, 43, 38, 37, 49, 38, 45, 40}, W20_MINOR[8] = {0, 1, 1, 1, 0, 1, 1, 1};
static void w_hit_init(wh_t *h)
{
    int sc = w20_scene & 7, ton = W20_TONIC[sc], third = W20_MINOR[sc] ? 3 : 4, n;
    static const uint8_t PZ[4] = {0, 7, 12, 16};
    switch (h->type % 10u) {
    case 0: n = ton - 12; break;                                  /* timpani: the tonic, low */
    case 1: n = ton + 31; break;                                  /* a bell: the fifth, high */
    case 2: n = ton + 12 + (PZ[h->var & 3u] == 16 ? 12 + third : PZ[h->var & 3u]); break;   /* pizzicato: a chord tone */
    case 6: n = 57; break;                                        /* the intro: A */
    case 7: n = 45; break; case 8: n = 52; break;
    default: n = ton + 12; break;
    }
    h->inc = mv_inc(clampi(n, 12, 108)); h->inc2 = h->inc;
}
static void w_hit(wh_t *h, int32_t *l, int32_t *r)
{
    int32_t s = 0, e = h->env, n = (int32_t)(w20_rnd() >> 17) - 16384;
    uint32_t t = h->t;
    int sc = w20_scene & 7, third = W20_MINOR[sc] ? 3 : 4;
    switch (h->type) {
    case 0: case 7:   /* TIMPANI: tuned to the page's key, a soft head (flamenco: a conga) */
        h->ph += h->inc + (uint32_t)(((uint64_t)h->inc * (uint32_t)e) >> 18); h->z1 += ((n - h->z1) * 700) >> 15;
        s = kt_sine(h->ph) + (kt_sine(h->ph * 2u) >> 3) + (t < 600u ? h->z1 >> 1 : 0); e -= (e >> (h->type == 7 ? 10 : 12)) + 2;
        break;
    case 1:           /* BELL: a celesta, the fifth */
        h->ph += h->inc; s = kt_sine(h->ph) + (kt_sine(h->ph * 4u) * (e >> 2) >> 15); e -= (e >> 12) + 1;
        break;
    case 2: {         /* PIZZICATO: a chord tone, plucked */
        int32_t d = t > 9000u ? 0 : 32767 - (int32_t)(t * 32767u / 9000u);
        h->ph += h->inc; s = (kt_sine(h->ph) + (kt_sine(h->ph * 2u) >> 2)) * d >> 15; if (t > 9000u) e = 0;
        break; }
    case 3: {         /* HARP RUN: up the page's scale */
        uint32_t k = t / 1300u; static const uint8_t MA[7] = {0, 2, 4, 7, 9, 12, 14}, MI[7] = {0, 3, 5, 7, 10, 12, 15};
        int st = (W20_MINOR[sc] ? MI : MA)[k % 7u] + 12 * (int)(k / 7u);
        if (t % 1300u == 0u) { h->inc2 = mv_inc(clampi(W20_TONIC[sc] + 24 + st, 30, 100)); }
        h->ph += h->inc2; s = (kt_sine(h->ph) * (int32_t)(1300u - t % 1300u)) / 1300; if (t > 1300u * 14u) e -= (e >> 9) + 10;
        break; }
    case 4: {         /* CHOIR: the page's chord, sung "ah" */
        h->ph += h->inc; h->ph2 += (uint32_t)(((uint64_t)h->inc * (uint32_t)(KT_SEMI_Q16[60 + third] >> 4)) >> 12); h->z3 = (int32_t)((uint32_t)h->z3 + (uint32_t)(((uint64_t)h->inc * (uint32_t)(KT_SEMI_Q16[67] >> 4)) >> 12));
        s = (kt_sine(h->ph) + kt_sine(h->ph2) + kt_sine((uint32_t)h->z3) + (kt_sine(h->ph * 2u) >> 1)) / 3;
        s = (s * (t < 4000u ? (int32_t)t * 8 : 32000)) >> 15; if (t > 30000u) e -= (e >> 10) + 3;
        break; }
    case 5: {         /* SWELL: the strings rise on the page's chord and fall away */
        int32_t g = t < 40000u ? (int32_t)(t * 32000u / 40000u) : 32000 - (int32_t)((t - 40000u) * 32000u / 50000u);
        if (g < 0) g = 0;
        h->ph += h->inc; h->ph2 += (uint32_t)(((uint64_t)h->inc * (uint32_t)(KT_SEMI_Q16[60 + third] >> 4)) >> 12); h->z3 = (int32_t)((uint32_t)h->z3 + (uint32_t)(((uint64_t)h->inc * (uint32_t)(KT_SEMI_Q16[67] >> 4)) >> 12));
        s = ((kt_sine(h->ph) + (kt_sine(h->ph * 2u) >> 1) + kt_sine(h->ph2) + kt_sine((uint32_t)h->z3)) / 3 * g) >> 15;
        if (t > 90000u) e = 0;
        break; }
    case 6: {         /* the intro: the orchestra tunes to A, softly */
        int32_t g = t < 50000u ? (int32_t)(t * 26000u / 50000u) : 26000 - (int32_t)((t - 50000u) / 3u);
        if (g < 0) g = 0;
        h->ph += h->inc; h->ph2 += h->inc * 2u + 900u; h->z3 = (int32_t)((uint32_t)h->z3 + (h->inc >> 1) - 600u);
        s = ((kt_sine(h->ph) + (kt_sine(h->ph * 2u) >> 1) + (kt_sine(h->ph2) >> 1) + kt_sine((uint32_t)h->z3)) / 2 * g) >> 15;
        if (t > 140000u) e = 0;
        break; }
    case 8:           /* a cajón slap (flamenco), a tight drum (metal) */
        h->ph += h->inc; h->z1 += ((n - h->z1) * 9000) >> 15; s = (kt_sine(h->ph) * (t < 2500u ? 1 : 0) >> 1) + ((n - h->z1) >> 1); e -= (e >> 9) + 8;
        break;
    default:          /* a soft shaker */
        h->z1 += ((n - h->z1) * 26000) >> 15; s = (n - h->z1) >> 2; e -= (e >> 6) + 60;
        break;
    }
    if (e < 0) e = 0;
    h->env = e;
    if (!e && h->t > 64u) { h->on = 0; return; }
    s = (clamp16(s) * e) >> 15;
    *l += (s * (24 + (h->var & 3))) >> 5; *r += (s * (30 - (h->var & 3))) >> 5;
}
static void w_fx(int32_t *x, int32_t *y)
{
    int32_t L = *x, R = *y, m, k;
    static const uint16_t CL[4] = {557, 593, 641, 691}, CO[4] = {0, 557, 1150, 1791};
    if (w20_rq_head != w20_rq_tail) { uint32_t i = w20_rq_tail & 7u; mv_hit_start(w20_rq[i].type, w20_rq[i].var); w20_rq_tail++; }
    if (w20_beat_on && ++w20_clk >= w20_step) {                    /* the era's beat (metal, flamenco, the conductor's timpani) */
        static const uint16_t P[8][3] = {{0x0001, 0, 0}, {0x0101, 0, 0x4444}, {0x0001, 0, 0}, {0x0001, 0, 0}, {0, 0, 0}, {0x0101, 0, 0}, {0x0909, 0x1010, 0x4444}, {0x5555, 0x1010, 0x4444}};
        const uint16_t *p = P[w20_scene & 7];
        w20_clk = 0; w20_sn = (w20_sn + 1u) & 15u;
        for (k = 0; k < 3; k++) if (p[k] >> w20_sn & 1u) mv_hit_start(7u + (uint32_t)k, w20_sn);
        if (w20_glitch > 90 && (w20_rnd() & 127u) < (uint32_t)(w20_glitch - 90)) w20_stut_req++;
    }
    m = w20_theme_run(); L += m; R += m;
    if ((w20_half ^= 1u) != 0u) w20_lfo += 900u;
    /* the grain cloud: four grains read the recent past, each windowed, pitched by GRAIN */
    w20_gb[w20_gw & 8191u] = (int16_t)clamp16((L + R) >> 1); w20_gw++;
    if (w20_grainamt) {
        int32_t g = 0;
        for (k = 0; k < 4; k++) {
            uint32_t p = w20_gph[k] >> 8, len = 2400u;
            int32_t win, smp;
            if (p >= len) { w20_gph[k] = 0; p = 0; w20_gstart[k] = w20_gw - 1200u - (w20_rnd() % 6000u); }
            win = kt_sine(p * (0x80000000u / len)) ; if (win < 0) win = -win;
            smp = w20_gb[(w20_gstart[k] + p) & 8191u];
            g += (smp * win) >> 16;
            w20_gph[k] += 192u + (uint32_t)(k * 32) + (uint32_t)w20_grainamt;
            w20_grain_pos[k] = (int32_t)((w20_gw - w20_gstart[k]) & 8191u);
        }
        L += g; R += g;
    }
    /* glitch: the sound stutters, and with GLITCH up, the bits fall away */
    if (w20_stut_req != w20_stut_seen) { w20_stut_seen = w20_stut_req; w20_stut_len = 700u + (w20_rnd() % 2200u); w20_stut_start = w20_gw - w20_stut_len; w20_stut_left = 7000u + (w20_rnd() % 9000u); w20_stut_pos = 0; }
    if (w20_stut_left) { w20_stut_left--; L = R = w20_gb[(w20_stut_start + (w20_stut_pos++ % w20_stut_len)) & 8191u]; }
    if (w20_glitch > 100) { int b = (w20_glitch - 100) / 8; L = (L >> b) << b; R = (R >> b) << b; }
    w20_lp += (((L + R) >> 1) - w20_lp) * w20_cut >> 15;
    /* the tape delay: it wows */
    if (w20_tape) {
        int32_t d = 5200 + (kt_sine(w20_lfo * 3u) >> 6), o = w20_tb[(w20_tw - (uint32_t)d) & 8191u];
        w20_teo += (o - w20_teo) >> 2;
        w20_tb[w20_tw & 8191u] = (int16_t)clamp16(((L + R) >> 1) + ((w20_teo * 15000) >> 15)); w20_tw++;
        L += (w20_teo * 12000) >> 15; R += (w20_teo * 9000) >> 15;
    }
    /* the hall: four combs and two allpasses, at half rate */
    if (w20_half) {
        int32_t in = (L + R) >> 2, acc = 0, fb = 22000 + w20_room * 70, ap;
        for (k = 0; k < 4; k++) {
            int16_t *c = w20_rv + CO[k]; uint32_t i = w20_rvi[k] % CL[k];
            int32_t o = c[i]; w20_cl[k] += ((o - w20_cl[k]) * 12000) >> 15;
            c[i] = (int16_t)clamp16(in + ((w20_cl[k] * fb) >> 15)); w20_rvi[k] = i + 1u; acc += o;
        }
        acc >>= 2;
        {   int16_t *a1 = w20_rv + 2482, *a2 = w20_rv + 2595; uint32_t i1 = w20_rvi[4] % 113u, i2 = w20_rvi[5] % 205u;
            ap = a1[i1]; a1[i1] = (int16_t)clamp16(acc + (ap >> 1)); acc = ap - (acc >> 1); w20_rvi[4] = i1 + 1u;
            ap = a2[i2]; a2[i2] = (int16_t)clamp16(acc + (ap >> 1)); acc = ap - (acc >> 1); w20_rvi[5] = i2 + 1u; }
        w20_rvo[0] = acc; w20_rvo[1] = -acc;
    }
    {   int32_t wet = 4000 + w20_room * 150; L += (w20_rvo[0] * wet) >> 15; R += (w20_rvo[0] * wet) >> 15; }
    *x = clamp16(L); *y = clamp16(R);
}
#elif MV_PART == 2
static const char W_TITLE[] = "MAESTR0", W_SUB[] = "THE GREAT THEMES, DRAWN AS THEY PLAY";
static const uint8_t W_BTN[14] = {A_OCT_DN, A_OCT_UP, A_W1, A_W2, A_W3, A_W5, A_PATCH, A_SAY, A_HELP, A_SAVE, A_W6, A_W0, A_W4, A_HOLD};
static const char *const W_ACT_NAME[A_N] = {"DOWN", "UP", "SHIMMER", "WIRING", "SWELL", "BANK", "FOCUS", "GLOW",
    "HOW IT WORKS", "SAVED", "PULSE", "DRUMS", "DRIFT", "SUSTAIN", "BRAVO!", "THEME", "GLITCH", "ENSEMBLE", "TAPE", "FROM THE TOP", "VJ", "PICASSO", ""};
static const uint8_t W_KNOB_P[6] = {P_TONE, P_DRIFT, P_SPACE, P_SIZE, P_DENS, P_SCAT};
static const char *const W_KNOB_NAME[6] = {"BOW", "VIBRATO", "ROOM", "GRAIN", "TEMPO", "GLITCH"};
static const char *const W_HELP[10] = {"K1 BOW     K2 VIBRATO", "K3 ROOM    K4 GRAIN", "SEL TEMPO  ALG GLITCH", "PRESETS: 8 COMPOSERS",
    "BLACK: TIMPANI BELL PIZZ", " HARP RUN, CHOIR, SWELL", "SEQ THEME  PLAY FROM THE TOP", "SCL ENSEMBLE  FX GLITCH", "ENV TAPE  LFO VJ  ARP PICASSO",
    "EACH PAGE: ITS COMPOSER'S THEME"};
static const vx_seg_t W20_SAY[] = {   /* "MA-ES-TRO", sung */
    {  80,  260, 1000, 2400, 140, 40, 20, 220,  0, 0, 0 }, { 300,  750, 1250, 2500, 255,200, 90, 255,  0, 0, 0 },
    { 260,  450, 1900, 2600, 255,170, 90, 255,  0, 1, 4 }, {  60, 1800, 2900, 3400,  40, 60, 90,   0,200, 1, 4 },
    {  60,  450, 1200, 1700, 200,140, 90, 255,  0, 2, 7 }, { 520,  500,  880, 2400, 255,180, 70, 255,  0, 2, 12 },
};
static const int8_t W20_SCENE_THEMES[8][2] = {{0, -1}, {2, -1}, {3, -1}, {4, 5}, {6, -1}, {1, -1}, {8, -1}, {9, -1}};
static const char *const W20_THEME_NAME[W20_NTHEMES] = {"CELLO SUITE NO. 1", "TOCCATA IN D MINOR", "THE FOUR SEASONS: SUMMER", "REQUIEM: LACRIMOSA",
    "MOONLIGHT SONATA", "SYMPHONY NO. 5", "CLAIR DE LUNE", "A SALON PIECE", "A RUMBA FOR TWO GUITARS", "A METAL CELLO RIFF"};
static const char *const W20_WHO[8] = {"J. S. BACH", "A. VIVALDI", "W. A. MOZART", "L. VAN BEETHOVEN", "C. DEBUSSY", "J. S. BACH", "TWO GUITARS", "METAL CELLOS"};
static uint8_t w20_flag[7];                                       /* (THEME) GLITCH ENSEMBLE TAPE (FROM THE TOP) (VJ) PICASSO */
static const char *const W20_VJ[6] = {"PAPER", "WASH", "INK", "LIGHT LINES", "CHALK", "PRISM"};
static int w20_vj; static uint32_t w20_vj_t;
#define W20_ND 10
static int16_t w20_dx[W20_ND], w20_dy[W20_ND]; static uint8_t w20_dn[W20_ND]; static uint32_t w20_dt[W20_ND]; static int w20_di, w20_lastlead = -1;   /* ink drops, one per melody note */
static int w20_tidx = -1, w20_auto = 1;                           /* which of the page's themes is playing; the page starts its theme by itself */
static uint32_t w20_scene_t, w20_morph_t = 0xFFFF0000u, w20_theme_t, w20_start_at;
static int w20_morph_k = -1, w20_last_note = 60, w20_lvl, w20_vlvl, w20_prev_pl = -2;
static uint8_t w20_prevp[6];
static uint8_t w20_held[8]; static int w20_nheld;
static int w_transpose(void) { int sc = cur_planet < 0 ? 0 : cur_planet; return sc == 0 || sc == 7 ? -12 : 0; }
static void w_note_on(wv_t *v) { int k; for (k = 0; k < 6; k++) v->z[k] = 0; w20_last_note = v->note; }
static void w_phrase(int which) { (void)which; ap_vx_tab = W20_SAY; ap_vx_n = sizeof W20_SAY / sizeof W20_SAY[0]; ap_vx_style = 1; ap_vx_fs = 256; ap_vx_base = 55; ap_vx_harm = 1; }
static uint16_t w_bk_pattern(uint32_t b) { static const uint16_t P[6] = {0x0101, 0x0001, 0x1010, 0x0400, 0x0040, 0x2000}; return P[b % 6u]; }
static void w20_req(int type, int var) { uint32_t h = w20_rq_head; if (h - w20_rq_tail < 8u) { w20_rq[h & 7u].type = (uint8_t)type; w20_rq[h & 7u].var = (uint8_t)var; w20_rq_head = h + 1u; } }
static void w20_play_theme(int th) { w20_theme_req = th; w20_theme_t = now_ms; }
static void w_action(int i)
{
    int sc = cur_planet < 0 ? 0 : cur_planet;
    if (i == 0) {                                                 /* THEME: the page's theme, its other theme (if any), then quiet */
        w20_tidx++; w20_start_at = 0;
        if (w20_tidx > 1 || W20_SCENE_THEMES[sc][w20_tidx] < 0) { w20_tidx = -1; w20_play_theme(-1); w20_auto = 0; }
        else { w20_play_theme(W20_SCENE_THEMES[sc][w20_tidx]); w20_auto = 1; }
        return;
    }
    if (i == 4) { w20_scene_t = now_ms; w20_tidx = 0; w20_auto = 1; w20_play_theme(-1); w20_start_at = now_ms + 1500u; return; }   /* FROM THE TOP: the page is drawn again, and the theme begins */
    if (i == 5) { w20_vj = (w20_vj + 1) % 6; w20_vj_t = now_ms; return; }   /* VJ: the page changes colour and texture */
    if (i < 7) w20_flag[i] ^= 1u;
}
static int w_action_state(int i) { return i == 0 ? w20_theme >= 0 : i == 4 || i == 5 ? -1 : i < 7 ? w20_flag[i] : -1; }
static void w_params(void)
{
    int sc = cur_planet < 0 ? 0 : cur_planet;
    static const int8_t INST[8] = {I_CELLO, I_VIOLINS, I_CHOIR, I_PIANO, I_HARP, I_ORGAN, I_GUITAR, I_METAL};
    uint32_t bpm = (uint32_t)(60 + S.p[P_DENS]);
    w20_scene = sc; w20_inst = INST[sc];
    w20_bow = S.p[P_TONE]; w20_vib = S.p[P_DRIFT] / 2; w20_room = S.p[P_SPACE];
    w20_grainamt = S.p[P_SIZE] > 16 ? (S.p[P_SIZE] - 16) * 3 : 0; w20_tempo_q6 = 40 + S.p[P_DENS] * 48 / 127; w20_glitch = S.p[P_SCAT] + (w20_flag[1] ? 50 : 0);
    w20_tape = w20_flag[3]; w20_lvlup = w20_flag[2];
    w20_cut = clampi(9000 + S.p[P_TONE] * 180, 9000, 32767);
    w20_beat_on = (sc == 6 || sc == 7) ? 1u : 0u;
    w20_step = (uint32_t)(KT_FS * 60u / (4u * (sc == 7 ? bpm + 50u : bpm)));
    ap_bk_period = 0x7FFFFFFFu;                                   /* the black keys play once: no patterns */
    ap_bk_types = 6u; ap_wv_gain = 15000; ap_hit_gain = 21000;
}
static void w_update(uint32_t dt)
{
    int type, var, amp, k, sc = cur_planet < 0 ? 0 : cur_planet;
    uint32_t t = now_ms;
    static int intro;
    if (!intro && t > 100u) { w20_req(6, 0); intro = 1; for (k = 0; k < 6; k++) w20_prevp[k] = S.p[W_KNOB_P[k]]; }
    if (mv_say_at == 900u) mv_say_at = 0;
    if (sc != w20_prev_pl) {                                      /* a new page: it draws itself, then its composer's theme begins */
        w20_prev_pl = sc; w20_scene_t = t; w20_tidx = 0; w20_play_theme(-1); w20_start_at = w20_auto ? t + 1800u : 0u;
        for (k = 0; k < 6; k++) w20_prevp[k] = S.p[W_KNOB_P[k]];
    }
    if (w20_start_at && t >= w20_start_at) { w20_start_at = 0; w20_play_theme(W20_SCENE_THEMES[sc][w20_tidx < 0 ? 0 : w20_tidx]); }
    for (k = 0; k < 6; k++) if (S.p[W_KNOB_P[k]] != w20_prevp[k]) { w20_prevp[k] = S.p[W_KNOB_P[k]]; w20_morph_k = k; w20_morph_t = t; }   /* every knob: its own touch on the page */
    w20_nheld = 0;
    for (k = 0; k < NWV; k++) if (wv[k].on && w20_nheld < 8) w20_held[w20_nheld++] = wv[k].note;
    while (mv_take_event(&type, &var, &amp)) { }
    /* each new melody note leaves an ink drop (the INK page shows them; the PRISM page bends with them) */
    {   int lead = -1, j; uint32_t best = 0xFFFFFFFFu;
        for (j = 0; j < W20_TV; j++) if (w20_tvrole[j] == 0 && w20_tvlen[j] && w20_tvt[j] < best) { best = w20_tvt[j]; lead = j; }
        if (lead >= 0 && best < (uint32_t)w20_lastlead) {
            int n = w20_tvn[lead];
            w20_di = (w20_di + 1) % W20_ND; w20_dn[w20_di] = (uint8_t)n; w20_dt[w20_di] = t;
            w20_dx[w20_di] = (int16_t)(12 + ((n * 37) % 96)); w20_dy[w20_di] = (int16_t)(clampi(100 - (n - 36) * 2, 10, 110));
            w20_last_note = n;
        }
        w20_lastlead = lead < 0 ? -1 : (int)best; }
    w20_lvl = clampi(mv_wv_level() + mv_hit_level(), 0, 255);
    w20_vlvl = mv_wv_level();
    /* PICASSO: the theme voices play the held keys in jumps */
    if (w20_flag[6] && w20_nheld && w20_theme < 0) {
        static uint32_t at; static int step;
        if (t - at > 60000u / (uint32_t)(60 + S.p[P_DENS]) / 4u) {
            static const int8_t JUMP[8] = {0, 12, 7, -5, 19, 2, 24, 5};
            at = t; step++;
            {   int n = w20_held[(step * 3) % w20_nheld] + JUMP[step & 7] - (w20_held[0] > 72 ? 12 : 0);
                static w20ev_t ev; static w20th_t th = {&ev, 1, 120, 4, {I_HARPSI, I_HARPSI, I_HARPSI}};
                ev.note = (uint8_t)clampi(n, 30, 100); ev.len = 1; ev.adv = 1; ev.voice = 0; th.inst[0] = sc == 4 ? I_HARP : sc == 6 ? I_GUITAR : I_HARPSI;
                w20_tick_len = (uint32_t)KT_FS / 8u; w20_theme_note(&th, &ev); }
        }
    }
    (void)var; (void)amp; (void)dt;
}
/* the page (low-res): white space, and the VJ modes: PAPER (a notebook page, washes drifting), WASH (the washes swell with the
   music, their hue on the melody), INK (a drop of colour for every melody note), LIGHT LINES (bands that breathe with the sound),
   CHALK (a night-blue board), PRISM (a light leak sweeping, bent by the notes). ROOM spreads the washes; BOW deepens the colour. */
static uint16_t w20_hue(int h, int sat)                            /* a soft colour from a hue (0..359) */
{
    int r, g, b, x = h % 60 * 255 / 60;
    switch ((h / 60) % 6) { case 0: r = 255; g = x; b = 0; break; case 1: r = 255 - x; g = 255; b = 0; break; case 2: r = 0; g = 255; b = x; break;
    case 3: r = 0; g = 255 - x; b = 255; break; case 4: r = x; g = 0; b = 255; break; default: r = 255; g = 0; b = 255 - x; break; }
    return mix565(RGB565(250, 248, 244), RGB565(r, g, b), (uint32_t)sat);
}
static void w_paint(void)
{
    int x, y, sc = cur_planet & 7, k, vj = w20_vj, lv = w20_lvl, room = S.p[P_SPACE], sat = 50 + S.p[P_TONE] / 2;
    uint32_t t = now_ms;
    static const uint8_t WC[8][3][3] = {
        {{214, 160, 110}, {240, 210, 150}, {170, 190, 210}}, {{120, 180, 230}, {250, 210, 120}, {240, 150, 120}}, {{150, 140, 200}, {210, 190, 230}, {190, 200, 220}},
        {{110, 130, 190}, {230, 220, 170}, {150, 170, 210}}, {{140, 200, 220}, {220, 200, 240}, {180, 220, 200}}, {{220, 180, 120}, {190, 150, 120}, {240, 220, 170}},
        {{240, 150, 100}, {240, 200, 120}, {200, 120, 110}}, {{150, 150, 160}, {220, 120, 110}, {190, 190, 200}}};
    int bx[3], by[3], br[3], hue = (w20_last_note % 12) * 30;
    for (k = 0; k < 3; k++) {
        bx[k] = 60 + (kt_sine(t * (90000u + (uint32_t)k * 40000u) + (uint32_t)k * 0x55555555u) * 30 >> 15) - 30 + k * 30; by[k] = 55 + (kt_sine(t * (70000u + (uint32_t)k * 30000u) + (uint32_t)k * 0x30000000u) * 25 >> 15) + (k - 1) * 10;
        br[k] = (600 + k * 300) * (40 + room) / 100 + (vj == 1 ? lv * 12 : 0);
    }
    for (y = 0; y < LH; y++) {
        uint16_t *f = kt_frame + y * LW, row;
        if (vj == 4) row = mix565(RGB565(30, 40, 66), RGB565(18, 24, 44), (uint32_t)clampi(y * 2, 0, 256));
        else row = mix565(RGB565(252, 250, 246), RGB565(244, 240, 232), (uint32_t)clampi(y * 2, 0, 256));
        for (x = 0; x < LW; x++) {
            uint16_t c = row;
            switch (vj) {
            case 0:                                                /* PAPER */
                if ((y % 9) == 4) c = mix565(c, RGB565(150, 180, 220), 50u);
                if (x == 14) c = mix565(c, RGB565(230, 120, 120), 80u);
                for (k = 0; k < 3; k++) { int dx = x - bx[k], dy = y - by[k], d2 = dx * dx + dy * dy; if (d2 < br[k]) c = mix565(c, RGB565(WC[sc][k][0], WC[sc][k][1], WC[sc][k][2]), (uint32_t)((70 - d2 * 70 / br[k]) * sat / 100)); }
                break;
            case 1:                                                /* WASH: the colour swells with the music */
                for (k = 0; k < 3; k++) { int dx = x - bx[k], dy = y - by[k], d2 = dx * dx + dy * dy; if (d2 < br[k]) c = mix565(c, w20_hue(hue + k * 40, 200), (uint32_t)((90 - d2 * 90 / br[k]) * sat / 100)); }
                break;
            case 2:                                                /* INK: drops of colour, one per melody note, spreading and fading */
                for (k = 0; k < W20_ND; k++) { uint32_t age = t - w20_dt[k]; int r, dx, dy, d2; if (!w20_dt[k] || age > 6000u) continue; r = 4 + (int)(age / 90u) * (40 + room) / 100; dx = x - w20_dx[k]; dy = y - w20_dy[k]; d2 = dx * dx + dy * dy;
                    if (d2 < r * r) c = mix565(c, w20_hue((w20_dn[k] % 12) * 30, 220), (uint32_t)((6000u - age) * (uint32_t)sat / 9000u * (uint32_t)(r * r - d2) / (uint32_t)(r * r) + ((d2 > (r - 2) * (r - 2)) ? 40u : 0u))); }
                break;
            case 3: {                                              /* LIGHT LINES: bands that breathe with the sound */
                int band = (y + (int)(t / 60u)) % 12, w = 1 + lv / 60;
                if (band < w) c = mix565(c, w20_hue(hue + y * 2, 200), (uint32_t)(60 + lv / 3));
                break; }
            case 4:                                                /* CHALK: a board at night, dust */
                if ((kt_hash((uint32_t)(x * 131 + y * 977)) & 63u) == 0u) c = mix565(c, RGB565(200, 210, 230), 60u);
                break;
            default: {                                             /* PRISM: a light leak sweeping across, bent by the notes */
                int d = x + y / 2 - (int)((t / 40u) % 200u) + (kt_sine((uint32_t)y * 50000000u + (uint32_t)w20_last_note * 300000000u) >> 12);
                if (d > -30 && d < 30) c = mix565(c, w20_hue((d + 30) * 6 + hue, 230), (uint32_t)((30 - (d < 0 ? -d : d)) * 5 * sat / 100));
                break; }
            }
            f[x] = c;
        }
    }
}
static void w_overlay(void) { }

#elif MV_PART == 4
static int w20_cx0 = 0, w20_cx1 = 239;                         /* a column window: the morph reveals a figure strip by strip */
static void w20_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)   /* a solid line (the shared one adds light; ink must cover) */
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
static int w20_isqrt(int v) { int r = 0, b = 1 << 14; if (v <= 0) return 0; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return r; }
static void w20_span(int y, int x0, int x1, uint16_t c)
{
    int yy = y - ry0; uint16_t *p;
    if ((uint32_t)yy >= (uint32_t)rh || x1 < w20_cx0 || x0 > w20_cx1) return;
    if (x0 < w20_cx0) x0 = w20_cx0;
    if (x1 > w20_cx1) x1 = w20_cx1;
    p = rb + yy * 240; for (; x0 <= x1; x0++) p[x0] = c;
}
static void w20_ell(int cx, int cy, int rx, int ry, uint16_t c)
{
    int y, y0 = cy - ry, y1 = cy + ry;
    if (rx < 1 || ry < 1 || cx + rx < 0 || cx - rx > 239) return;
    if (y0 < ry0) y0 = ry0;
    if (y1 > ry0 + rh - 1) y1 = ry0 + rh - 1;
    for (y = y0; y <= y1; y++) { int dy = y - cy, w = w20_isqrt(ry * ry - dy * dy) * rx / ry; w20_span(y, cx - w, cx + w, c); }
}
static void w20_ellh(int cx, int cy, int rx, int ry, uint16_t cl, uint16_t cr)   /* an oval painted in two halves: one face, two sides */
{
    int y, y0 = cy - ry, y1 = cy + ry;
    if (rx < 1 || ry < 1) return;
    if (y0 < ry0) y0 = ry0;
    if (y1 > ry0 + rh - 1) y1 = ry0 + rh - 1;
    for (y = y0; y <= y1; y++) { int dy = y - cy, w = w20_isqrt(ry * ry - dy * dy) * rx / ry, sk = dy / 4; w20_span(y, cx - w, cx + sk, cl); w20_span(y, cx + sk + 1, cx + w, cr); }
}
static void w20_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c)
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
        w20_span(y, xa, xb, c);
    }
}
static void w20_thick(int x0, int y0, int x1, int y1, uint16_t c) { w20_line(x0, y0, x1, y1, c); w20_line(x0 + 1, y0, x1 + 1, y1, c); w20_line(x0, y0 + 1, x1, y1 + 1, c); }
static void w20_raw(int x0, int y0, int x1, int y1, uint16_t c, uint32_t seed)   /* a hand-drawn stroke: it wavers */
{
    int k, px0 = x0, py0 = y0, n = 6;
    for (k = 1; k <= n; k++) {
        uint32_t h = kt_hash(seed + (uint32_t)k * 77u);
        int xx = x0 + (x1 - x0) * k / n + (k < n ? (int)(h & 3u) - 1 : 0), yy = y0 + (y1 - y0) * k / n + (k < n ? (int)((h >> 3) & 3u) - 1 : 0);
        w20_thick(px0, py0, xx, yy, c);
        px0 = xx; py0 = yy;
    }
}
/* ---- the doodle: every line is a pencil stroke. A page draws itself stroke by stroke when you open it, and the lines
   "boil" a little, redrawn by hand twelve times a second, as in a rotoscoped film. Colour is laid in washes, slightly
   off the lines. */
static uint16_t w20_pen = RGB565(44, 40, 52), w20_pen2 = RGB565(120, 112, 128), w20_paper = RGB565(250, 246, 238);
static int w20_jit = 1;                                            /* VIBRATO: how much the lines boil */
#define W20_PEN w20_pen
#define W20_PEN2 w20_pen2
static int w20_sound(int lo, int hi)                               /* how loudly anything in [lo, hi] is sounding: the theme's voices and your keys */
{
    int k, a = 0;
    for (k = 0; k < W20_TV; k++) if (w20_tvn[k] >= lo && w20_tvn[k] <= hi && w20_tvamp[k] > a) a = w20_tvamp[k];
    for (k = 0; k < NWV; k++) if (wv[k].on && wv[k].note >= lo && wv[k].note <= hi && wv[k].amp > a) a = wv[k].amp;
    return a;
}
static int w20_sound_pc(int pc) { int o, a = 0; for (o = 2; o < 9; o++) { int v = w20_sound(o * 12 + pc, o * 12 + pc); if (v > a) a = v; } return a; }
static int w20_si, w20_rev, w20_revf;                              /* the stroke counter, how many are drawn, the fraction of the next */
static uint32_t w20_boil;
static void w20_dl(int x0, int y0, int x1, int y1, uint16_t c)    /* one pencil stroke */
{
    int i = w20_si++, j0, j1, j2, j3; uint32_t h;
    if (i > w20_rev) return;
    if (i == w20_rev) { x1 = x0 + (x1 - x0) * w20_revf / 256; y1 = y0 + (y1 - y0) * w20_revf / 256; }
    h = kt_hash((uint32_t)i * 2654435761u + w20_boil);
    j0 = (int)((h & 7u) % (uint32_t)(2 * w20_jit + 1)) - w20_jit; j1 = (int)(((h >> 3) & 7u) % (uint32_t)(2 * w20_jit + 1)) - w20_jit; j2 = (int)(((h >> 6) & 7u) % (uint32_t)(2 * w20_jit + 1)) - w20_jit; j3 = (int)(((h >> 12) & 7u) % (uint32_t)(2 * w20_jit + 1)) - w20_jit;
    w20_line(x0 + j0, y0 + j1, x1 + j2, y1 + j3, c);
    if ((h >> 9) & 1u) w20_line(x0 + j0 + 1, y0 + j1, x1 + j2 + 1, y1 + j3, mix565(c, w20_paper, 140u));   /* the pencil goes over it twice, now and then */
}
static void w20_dell(int cx, int cy, int rx, int ry, uint32_t a0, uint32_t a1, int n, uint32_t rot, uint16_t c)   /* an oval (or an arc of one), turned */
{
    int k, px0 = 0, py0 = 0; int32_t cs = kt_sine(rot + 0x40000000u), sn = kt_sine(rot);
    for (k = 0; k <= n; k++) {
        uint32_t a = a0 + (uint32_t)(((uint64_t)(a1 - a0) * (uint32_t)k) / (uint32_t)n);
        int ex = kt_sine(a + 0x40000000u) * rx >> 15, ey = kt_sine(a) * ry >> 15, x = cx + ((ex * cs - ey * sn) >> 15), y = cy + ((ex * sn + ey * cs) >> 15);
        if (k) w20_dl(px0, py0, x, y, c);
        px0 = x; py0 = y;
    }
}
static void w20_circ(int cx, int cy, int r, uint16_t c) { w20_dell(cx, cy, r, r, 0u, 0xFFFFFFFFu, 12, 0u, c); }
static void w20_wash(int cx, int cy, int rx, int ry, uint32_t rot, uint16_t c, int alpha)   /* a wash of colour, laid a little off the lines */
{
    int R = rx > ry ? rx : ry, y, x, y0, y1; int32_t cs = kt_sine(rot + 0x40000000u), sn = kt_sine(rot), rr = (int32_t)rx * rx * ry * ry, rx2 = (int32_t)rx * rx, ry2 = (int32_t)ry * ry;
    if (w20_si > w20_rev || rx <= 0 || ry <= 0) return;           /* the paint comes after the lines around it */
    cx += 2; cy -= 1; y0 = cy - R; y1 = cy + R;
    if (y0 < ry0) y0 = ry0; if (y1 > ry0 + rh - 1) y1 = ry0 + rh - 1;
    for (y = y0; y <= y1; y++) { uint16_t *p = rb + (y - ry0) * 240; int dy = y - cy, xa = clampi(cx - R, 0, 239), xb = clampi(cx + R, 0, 239);
        for (x = xa; x <= xb; x++) { int dx = x - cx; int32_t u = (dx * cs + dy * sn) >> 15, v = (-dx * sn + dy * cs) >> 15; if (u * u * ry2 + v * v * rx2 <= rr) p[x] = mix565(p[x], c, (uint32_t)alpha); } }
}
/* a person, drawn: head turned a little, closed eyes, shoulders, arms to where the hands must be */
static void w20_person(int x, int y, int s, int lhx, int lhy, int rhx, int rhy, int mouth, int hair, uint16_t coat)
{
    int k, sh = s * 3 / 4, nk = y + s * 13 / 10, sy = nk + s / 3;
    w20_wash(x, sy + s, sh + 4, s + s / 2, 0u, coat, 90);
    w20_dell(x, y, s * 3 / 4, s, 0u, 0xFFFFFFFFu, 14, 0u, W20_PEN);                                   /* the head */
    w20_wash(x, y, s * 3 / 4, s, 0u, RGB565(240, 200, 170), 70);
    w20_dell(x - s / 3, y - s / 8, s / 6, s / 10, 0x00000000u, 0x80000000u, 3, 0u, W20_PEN); w20_dell(x + s / 3, y - s / 8, s / 6, s / 10, 0x00000000u, 0x80000000u, 3, 0u, W20_PEN);   /* eyes, closed */
    w20_dl(x, y, x - s / 8, y + s / 3, W20_PEN2);
    if (mouth > 2) w20_dell(x, y + s / 2 + mouth / 4, s / 6 + mouth / 8, mouth / 4 + 1, 0u, 0xFFFFFFFFu, 8, 0u, W20_PEN); else w20_dl(x - s / 6, y + s / 2, x + s / 6, y + s / 2, W20_PEN);
    switch (hair) {                                                                                      /* hair: a wig, curls, wild, a beard, slicked, spikes */
    case 0: for (k = 0; k < 5; k++) { w20_circ(x - s + 2, y - s / 3 + k * s / 3, s / 5, W20_PEN2); w20_circ(x + s - 2, y - s / 3 + k * s / 3, s / 5, W20_PEN2); } w20_dell(x, y - s / 3, s * 4 / 5, s * 3 / 4, 0x80000000u, 0xFFFFFFFFu, 8, 0u, W20_PEN2); break;
    case 1: for (k = 0; k < 7; k++) { uint32_t a = 0x90000000u + (uint32_t)k * 0x0D000000u; w20_circ(x + (kt_sine(a + 0x40000000u) * s >> 15), y + (kt_sine(a) * s >> 15), s / 4, RGB565(200, 80, 50)); } break;
    case 2: for (k = -4; k <= 4; k++) w20_dl(x + k * s / 5, y - s * 3 / 4, x + k * s / 3 + ((k & 1) ? 4 : -4), y - s - s / 2 - (k & 1) * 4, W20_PEN); break;
    case 3: w20_dell(x, y - s / 2, s * 3 / 4, s / 2, 0x80000000u, 0xFFFFFFFFu, 6, 0u, W20_PEN); for (k = -2; k <= 2; k++) w20_dl(x + k * s / 5, y + s * 2 / 3, x + k * s / 4, y + s + s / 3, W20_PEN2); break;
    case 4: w20_dell(x, y - s / 3, s * 4 / 5, s * 4 / 5, 0x80000000u, 0xFFFFFFFFu, 8, 0u, W20_PEN); w20_dl(x - s * 4 / 5, y - s / 3, x + s / 2, y - s, W20_PEN); break;
    default: for (k = -3; k <= 3; k++) w20_dl(x + k * s / 4, y - s * 3 / 4, x + k * s / 3, y - s - s / 2, W20_PEN); w20_dl(x - s / 2, y - s / 8, x + s / 2, y - s / 8, W20_PEN); w20_dl(x - s / 2, y - s / 8 + 1, x + s / 2, y - s / 8 + 1, W20_PEN); break;   /* spikes and shades */
    }
    w20_dl(x - s / 4, y + s, x - s / 4, nk, W20_PEN); w20_dl(x + s / 4, y + s, x + s / 4, nk, W20_PEN);                                   /* the neck */
    w20_dl(x - s / 4, nk, x - sh, sy, W20_PEN); w20_dl(x + s / 4, nk, x + sh, sy, W20_PEN);                                               /* the shoulders */
    w20_dl(x - sh, sy, x - sh - 2, sy + s * 2, W20_PEN); w20_dl(x + sh, sy, x + sh + 2, sy + s * 2, W20_PEN);                             /* the body */
    {   int ex = (x - sh + lhx) / 2 - s / 3, ey = (sy + lhy) / 2 + s / 3; w20_dl(x - sh, sy + 2, ex, ey, W20_PEN); w20_dl(ex, ey, lhx, lhy, W20_PEN); w20_circ(lhx, lhy, s / 5, W20_PEN); }
    {   int ex = (x + sh + rhx) / 2 + s / 3, ey = (sy + rhy) / 2 + s / 3; w20_dl(x + sh, sy + 2, ex, ey, W20_PEN); w20_dl(ex, ey, rhx, rhy, W20_PEN); w20_circ(rhx, rhy, s / 5, W20_PEN); }
}
static void w20_cello(int x, int y, int s, uint32_t tilt, uint16_t wood, int vib)   /* a cello (s: its half-height), its strings trembling with the note */
{
    int32_t cs = kt_sine(tilt + 0x40000000u), sn = kt_sine(tilt); int k;
#define W20P(lx, ly, ox, oy) do { int _x = (lx), _y = (ly); ox = x + ((_x * cs - _y * sn) >> 15); oy = y + ((_x * sn + _y * cs) >> 15); } while (0)
    int ax, ay, bx2, by2;
    W20P(0, -s / 4, ax, ay); w20_dell(ax, ay, s * 2 / 5, s * 2 / 5, 0u, 0xFFFFFFFFu, 14, tilt, W20_PEN); w20_wash(ax, ay, s * 2 / 5, s * 2 / 5, tilt, wood, 150);
    W20P(0, s / 3, ax, ay); w20_dell(ax, ay, s / 2, s / 2, 0u, 0xFFFFFFFFu, 16, tilt, W20_PEN); w20_wash(ax, ay, s / 2, s / 2, tilt, wood, 160);
    W20P(-s / 6, s / 4, ax, ay); W20P(-s / 6 + 2, s / 2, bx2, by2); w20_dl(ax, ay, bx2, by2, W20_PEN);   /* f-holes */
    W20P(s / 6, s / 4, ax, ay); W20P(s / 6 - 2, s / 2, bx2, by2); w20_dl(ax, ay, bx2, by2, W20_PEN);
    W20P(-3, -s / 2 - 2, ax, ay); W20P(-2, -s - s / 3, bx2, by2); w20_dl(ax, ay, bx2, by2, W20_PEN);   /* the neck */
    W20P(3, -s / 2 - 2, ax, ay); W20P(2, -s - s / 3, bx2, by2); w20_dl(ax, ay, bx2, by2, W20_PEN);
    W20P(0, -s - s / 3 - 4, ax, ay); w20_circ(ax, ay, 4, W20_PEN);                                       /* the scroll */
    for (k = -2; k <= 1; k++) { int w = vib ? (int)(kt_hash(now_ms / 30u + (uint32_t)k) % 3u) - 1 : 0; W20P(k * 2 + 1, -s - s / 4, ax, ay); W20P(k * 3 + 2 + w, s * 2 / 3, bx2, by2); w20_dl(ax, ay, bx2, by2, W20_PEN2); }   /* strings */
    W20P(-s / 6, s / 2 + 4, ax, ay); W20P(s / 6, s / 2 + 4, bx2, by2); w20_dl(ax, ay, bx2, by2, W20_PEN);   /* the bridge */
    W20P(0, s * 5 / 6, ax, ay); W20P(0, s + s / 4, bx2, by2); w20_dl(ax, ay, bx2, by2, W20_PEN);         /* the endpin */
#undef W20P
}
static void w20_note_glyph(int x, int y, uint16_t c) { w20_dell(x, y, 4, 3, 0u, 0xFFFFFFFFu, 6, 0xE0000000u, c); w20_dl(x + 4, y, x + 4, y - 12, c); w20_dl(x + 4, y - 12, x + 8, y - 8, c); }
static void w20_title(uint32_t a)                                  /* MAESTR0: written in pencil, letter by letter */
{
    uint32_t t = now_ms;
    char buf[8]; int i, n = t < 900u ? 0 : (int)((t - 900u) / 160u), x;
    if (n > 7) n = 7;
    for (i = 0; i < n; i++) buf[i] = W_TITLE[i]; buf[n] = 0;
    x = (240 - tw(&FONT_L, W_TITLE)) / 2;
    if (n) text(x, 18, &FONT_L, buf, W20_PEN, a);
    if (n < 7 && t > 900u) { int qx = x + tw(&FONT_L, buf) + 4; w20_line(qx, 34, qx + 12, 12, RGB565(200, 160, 60)); w20_line(qx + 1, 34, qx + 13, 12, RGB565(200, 160, 60)); w20_tri(qx, 34, qx + 3, 34, qx - 1, 38, W20_PEN); }   /* a pencil */
}
static void w_vec(void)
{
    int k, sc = cur_planet & 7, lv = w20_lvl, play = w20_theme >= 0, sing = clampi(w20_sound(55, 90) / 500 + w20_vlvl / 6, 0, 60);
    uint32_t t = now_ms, st = t - w20_scene_t, mk = t - w20_morph_t;
    int morph = mk < 1200u ? w20_morph_k : -1, bowx = (play || lv > 20) ? (kt_sine(t * (700000u + (uint32_t)S.p[P_DENS] * 4000u)) * (8 + S.p[P_TONE] / 10)) >> 15 : 0;
    int vib = w20_sound(24, 100) > 3000 || morph == 1;
    {   int j, lead = -1; uint32_t b = 0xFFFFFFFFu; for (j = 0; j < W20_TV; j++) if (w20_tvrole[j] == 0 && w20_tvamp[j] > 2000 && w20_tvt[j] < b) { b = w20_tvt[j]; lead = j; }
        if (lead >= 0) bowx = ((w20_tvn[lead] & 1) ? 1 : -1) * (clampi((int)(b / 300u), 0, 24) - 12); }   /* the bow turns on each note of the melody */
    if (warp == 2) return;
    {   int bw = S.p[P_TONE];
        if (w20_vj == 4) { w20_pen = mix565(RGB565(236, 236, 228), RGB565(255, 230, 160), (uint32_t)bw); w20_pen2 = RGB565(160, 170, 196); w20_paper = RGB565(26, 34, 58); }
        else { w20_pen = mix565(RGB565(56, 52, 60), RGB565(30, 50, 140), (uint32_t)(bw * 2)); w20_pen2 = mix565(RGB565(130, 122, 136), RGB565(110, 130, 200), (uint32_t)bw); w20_paper = RGB565(250, 246, 238); }
        w20_jit = 1 + S.p[P_DRIFT] / 45; }
    w20_si = 0; w20_boil = (t / (uint32_t)(140 - S.p[P_DENS] / 2)) * 2654435761u; w20_rev = (int)(st / 12u); w20_revf = (int)((st % 12u) * 256u / 12u);
    if (st > 20000u) w20_rev = 100000;
    /* the scribbles in the corners (already on the page) */
    {   int r = w20_rev; w20_rev = 100000;
        for (k = 0; k < 7; k++) { uint32_t h = kt_hash((uint32_t)(k + sc * 7) * 977u); int x = (k & 1) ? 196 + (int)(h % 30u) : 18 + (int)(h % 26u), y = 182 + (int)((h >> 8) % 34u); w20_dl(x, y, x + (int)((h >> 16) % 13u) - 6, y + (int)((h >> 20) % 9u) - 4, mix565(w20_pen2, w20_paper, 140u)); }
        w20_rev = r; }
    w20_si = 0;
    switch (sc) {
    case 0: {                                                     /* BACH: a cello, the cellist bowing */
        w20_person(84, 64, 16, 122, 72, 92 + bowx, 140, 0, 0, RGB565(120, 90, 160));
        w20_cello(126, 128, 54, 0x08000000u, RGB565(190, 110, 60), vib);
        w20_dl(92 + bowx - 14, 140, 170 + bowx, 132, RGB565(150, 110, 70)); w20_dl(92 + bowx - 14, 141, 170 + bowx, 133, W20_PEN2);   /* the bow */
        break; }
    case 1: {                                                     /* VIVALDI: the violinist, the violin under the chin */
        int vx = 112, vy = 118;
        w20_person(132, 70, 18, vx - 40, vy - 10, 150 + bowx, 128, 0, 1, RGB565(90, 140, 200));
        w20_dell(vx, vy, 30, 14, 0u, 0xFFFFFFFFu, 16, 0xF0000000u, W20_PEN); w20_wash(vx, vy, 30, 14, 0xF0000000u, RGB565(200, 110, 50), 160);
        w20_dl(vx - 26, vy + 10, vx - 64, vy + 20, W20_PEN); w20_dl(vx - 26, vy + 14, vx - 64, vy + 24, W20_PEN); w20_circ(vx - 68, vy + 23, 4, W20_PEN);   /* neck, scroll */
        for (k = 0; k < 3; k++) w20_dl(vx + 24, vy - 6 + k * 3 + (vib ? (int)(kt_hash(t / 30u + (uint32_t)k) % 3u) - 1 : 0), vx - 60, vy + 18 + k * 3, W20_PEN2);
        w20_dl(150 + bowx, 128, 80 + bowx, 104, RGB565(150, 110, 70));   /* the bow across */
        break; }
    case 2: {                                                     /* MOZART: three singers, the Lacrimosa */
        for (k = 0; k < 3; k++) { int x = 60 + k * 60, y = 82 + (k & 1) * 8, m = clampi(sing + (int)(kt_hash(t / 300u + (uint32_t)k) % 10u), 0, 60);
            w20_person(x, y, 15, x - 12, y + 52, x + 12, y + 52, m, 4 + (k == 1 ? -1 : 0) * 0 + (k == 2 ? -2 : 0), k == 1 ? RGB565(60, 60, 90) : RGB565(150, 140, 190));
            w20_dl(x - 16, y + 50, x + 16, y + 50, W20_PEN); w20_dl(x - 16, y + 50, x - 14, y + 62, W20_PEN); w20_dl(x + 16, y + 50, x + 14, y + 62, W20_PEN); w20_wash(x, y + 56, 15, 6, 0u, RGB565(70, 60, 50), 120); }   /* the folders */
        for (k = 0; k < 4; k++) { int x = 40 + k * 54, fl = (int)(kt_hash(t / 90u + (uint32_t)k) % 3u); w20_dl(x, 214, x, 196, W20_PEN); w20_wash(x, 191 - fl, 3, 5 + fl, 0u, RGB565(250, 190, 80), 200); }   /* candles */
        break; }
    case 3: {                                                     /* BEETHOVEN: the piano by the moon */
        int hx = 70 + clampi(w20_last_note - 37, 0, 35) * 4;
        w20_circ(196, 42, 14, W20_PEN2); w20_wash(196, 42, 14, 14, 0u, RGB565(250, 240, 190), 160);
        w20_dl(70, 120, 214, 120, W20_PEN); w20_dl(70, 136, 214, 136, W20_PEN); w20_dl(214, 120, 214, 136, W20_PEN);
        w20_dell(176, 120, 40, 18, 0x80000000u, 0xFFFFFFFFu, 8, 0u, W20_PEN); w20_wash(160, 128, 56, 9, 0u, RGB565(40, 36, 50), 180);
        w20_dl(96, 120, 200, 80, W20_PEN); w20_dl(150, 102, 150, 120, W20_PEN2);                      /* the lid, propped */
        for (k = 0; k < 36; k++) { int n = 37 + k, x = 70 + k * 4, a = w20_sound(n, n), blk = (0x54A >> (n % 12)) & 1;   /* the keys go down by themselves */
            if (a > 3000) w20_wash(x + 1, 125, 2, 4, 0u, w20_hue((n % 12) * 30, 230), 200);
            w20_dl(x, 120 + (a > 3000 ? 2 : 0), x, blk ? 126 : 135, blk ? W20_PEN : W20_PEN2); }
        w20_dl(80, 136, 80, 190, W20_PEN); w20_dl(200, 136, 200, 190, W20_PEN); w20_dl(30, 160, 58, 160, W20_PEN);   /* legs, the bench */
        w20_person(44, 76, 15, hx - 18, 120, hx + 4, 120, 0, 2, RGB565(60, 60, 80));
        break; }
    case 4: {                                                     /* DEBUSSY: the harp, its strings singing */
        int nstr = 12, j;
        w20_dl(160, 34, 160, 200, W20_PEN); w20_dl(164, 34, 164, 200, W20_PEN);                        /* the column */
        w20_dell(124, 46, 40, 16, 0x80000000u, 0xFFFFFFFFu, 8, 0u, W20_PEN);                           /* the neck */
        w20_dl(86, 50, 150, 196, W20_PEN); w20_dl(94, 48, 158, 194, W20_PEN); w20_wash(124, 124, 8, 80, 0xF0000000u, RGB565(200, 160, 90), 120);   /* the soundbox */
        for (j = 0; j < nstr; j++) { int sx = 92 + j * 6, top = 50 - (j < 6 ? j : 12 - j), bot = 52 + j * 12, lit = w20_sound_pc(j) > 3000, w = lit ? (int)(kt_hash(t / 30u + (uint32_t)j) % 3u) - 1 : 0;
            w20_dl(sx, top, sx + w + (bot - 52) * 6 / 12 / 6, bot, lit ? w20_hue(j * 30, 255) : W20_PEN2); if (lit) w20_dl(sx + 1, top, sx + 1 + w, bot, w20_hue(j * 30, 200)); }
        w20_person(48, 92, 15, 96, 120, 104 + (bowx >> 1), 100, 0, 3, RGB565(100, 150, 140));
        break; }
    case 5: {                                                     /* BACH: the organ, its pipes */
        for (k = 0; k < 13; k++) { int d = k < 6 ? 6 - k : k - 6, h = 120 - d * 12, x = 48 + k * 12, on = k < 12 ? w20_sound_pc(k) > 3000 : w20_sound(24, 40) > 3000;
            w20_dl(x - 4, 140, x - 4, 140 - h, W20_PEN); w20_dl(x + 4, 140, x + 4, 140 - h, W20_PEN); w20_dell(x, 140 - h, 4, 2, 0u, 0xFFFFFFFFu, 6, 0u, W20_PEN);
            w20_dl(x - 3, 126, x + 3, 126, W20_PEN); w20_wash(x, 140 - h / 2, 3, h / 2, 0u, on ? w20_hue(k * 30, 255) : RGB565(200, 180, 140), on ? 220 : 110); }
        w20_dl(60, 150, 180, 150, W20_PEN); w20_dl(60, 164, 180, 164, W20_PEN); w20_dl(60, 150, 60, 200, W20_PEN); w20_dl(180, 150, 180, 200, W20_PEN);   /* the console */
        w20_wash(120, 176, 58, 22, 0u, RGB565(130, 90, 60), 120);
        w20_person(120, 170, 14, 100 - (bowx >> 1), 150, 140 + (bowx >> 1), 150, 0, 0, RGB565(80, 70, 110));
        break; }
    case 6: {                                                     /* two guitars: one leads, one strums */
        int strum = w20_sound(50, 64) > 6000 ? (int)((t / 60u) & 1u) * 8 : 0;
        w20_person(60, 70, 15, 96, 118, 62 + (bowx >> 1), 138, 0, 4, RGB565(200, 90, 70));
        w20_dell(70, 140, 22, 16, 0u, 0xFFFFFFFFu, 14, 0xF8000000u, W20_PEN); w20_wash(70, 140, 22, 16, 0xF8000000u, RGB565(220, 160, 90), 160); w20_circ(72, 140, 5, W20_PEN); w20_dl(90, 134, 124, 118, W20_PEN);
        w20_person(180, 70, 15, 146, 118, 176, 132 + strum, 0, 2, RGB565(220, 150, 70));
        w20_dell(168, 140, 22, 16, 0u, 0xFFFFFFFFu, 14, 0x08000000u, W20_PEN); w20_wash(168, 140, 22, 16, 0x08000000u, RGB565(220, 160, 90), 160); w20_circ(166, 140, 5, W20_PEN); w20_dl(148, 134, 114, 118, W20_PEN);
        break; }
    default: {                                                    /* METAL CELLOS: leather, shades, a cigarette, the head banging */
        int bang = (int)((t / 160u) & 1u) * 4;
        w20_person(80, 60 + bang, 16, 122, 72, 92 + bowx, 140, 0, 5, RGB565(30, 30, 34));
        w20_dl(86, 72 + bang, 100, 74 + bang, W20_PEN); w20_wash(101, 74 + bang, 1, 1, 0u, RGB565(250, 90, 40), 255);   /* the cigarette */
        for (k = 0; k < 4; k++) w20_dl(102 + (kt_sine(t * 200000u + (uint32_t)k * 600000000u) >> 13), 70 + bang - k * 6, 103 + (kt_sine(t * 200000u + (uint32_t)(k + 1) * 600000000u) >> 13), 64 + bang - k * 6, RGB565(170, 170, 176));
        w20_cello(126, 128, 54, 0x08000000u, RGB565(120, 50, 40), 1);
        w20_dl(92 + bowx - 14, 140, 170 + bowx, 132, W20_PEN);
        break; }
    }
    /* notes, drawn, drifting up from the instrument while it plays */
    if (w20_sound(24, 100) > 3000) for (k = 0; k < 4; k++) { uint32_t h = kt_hash((uint32_t)k * 31u + t / 1400u); int y = 150 - (int)((t / 14u + h) % 120u); w20_note_glyph(100 + (int)(h % 100u), y, mix565(w20_hue((int)(h % 12u) * 30, 255), w20_pen, 110u)); }
    /* the names, in pencil */
    if (st > 600u) text_c(214, &FONT_S, W20_WHO[sc], W20_PEN, 230);
    if (w20_theme >= 0 && t - w20_theme_t < 4000u) text_c(t < 4500u ? 44 : 28, &FONT_S, W20_THEME_NAME[w20_theme], W20_PEN2, 220);
    if (t - w20_vj_t < 1500u && w20_vj_t) text_c(198, &FONT_S, W20_VJ[w20_vj], W20_PEN, 230);
    /* the buttons and knobs, each with its own touch on the page */
    if (w20_flag[2]) { int r = w20_rev; w20_rev = 100000; w20_si = 0; for (k = 0; k < 2; k++) w20_dell(40 + k * 160, 120, 16, 40, 0u, 0xFFFFFFFFu, 10, 0u, RGB565(200, 196, 210)); w20_rev = r; }   /* ENSEMBLE: more players, faint at the edges */
    if (w20_grainamt || morph == 3) for (k = 0; k < 4; k++) { int gx = 20 + (w20_grain_pos[k] % 8192) * 200 / 8192, j; for (j = 0; j < 8; j++) { uint32_t h = kt_hash((uint32_t)(k * 31 + j) + t / 70u); px(gx + (int)(h % 21u) - 10, 60 + k * 30 + (int)((h >> 8) % 21u) - 10, W20_PEN2); } }   /* GRAIN: pencil dots where the grains read */
    if (w20_flag[6]) for (k = 0; k < 3; k++) { uint32_t h = kt_hash((uint32_t)k * 77u + t / 400u); int x = 30 + (int)(h % 180u), y = 50 + (int)((h >> 8) % 120u); w20_tri(x, y, x + 16, y + 4, x + 6, y + 18, k == 0 ? RGB565(200, 210, 240) : k == 1 ? RGB565(250, 220, 190) : RGB565(240, 200, 210)); }   /* PICASSO: a few soft shards */
    if (morph == 2 || S.p[P_SPACE] > 110) { int r = w20_rev; w20_rev = 100000; for (k = 0; k < 2; k++) w20_dell(40 + k * 160, 100, 30, 60, 0x80000000u, 0xFFFFFFFFu, 8, 0u, RGB565(210, 206, 216)); w20_rev = r; }   /* ROOM: the hall's arches, faint */
    if (morph == 4) { int sw = kt_sine(t * 4000000u) * 20 >> 15; w20_line(222, 210, 222 + sw, 176, W20_PEN); w20_tri(214, 212, 230, 212, 222, 170, RGB565(220, 200, 170)); }   /* TEMPO: a metronome */
    if (w20_flag[3]) { int y; for (y = ry0; y < ry0 + rh; y++) { uint16_t *p = rb + (y - ry0) * 240; int x; for (x = 0; x < 240; x += 2) p[x] = mix565(p[x], RGB565(190, 150, 100), 40u); } }   /* TAPE: the page yellows */
    if ((S.p[P_SCAT] > 60 || w20_flag[1] || morph == 5) && (kt_hash(t / 80u) & 7u) < (uint32_t)(1 + S.p[P_SCAT] / 40)) {                  /* GLITCH: the page slips, now and then */
        int g0 = (int)(kt_hash(t / 80u + 1u) % 200u), g1 = g0 + 3 + (int)(kt_hash(t) % 8u), sh = (int)(kt_hash(t / 80u + 2u) % 13u) - 6, y;
        for (y = (g0 > ry0 ? g0 : ry0); y < g1 && y < ry0 + rh; y++) { uint16_t *p = rb + (y - ry0) * 240, tmp[240]; int x; for (x = 0; x < 240; x++) tmp[x] = p[x]; for (x = 0; x < 240; x++) p[x] = tmp[clampi(x - sh, 0, 239)]; }
    }
}
#endif
