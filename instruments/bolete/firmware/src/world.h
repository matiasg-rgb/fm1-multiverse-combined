/* SPDX-License-Identifier: GPL-3.0-only */
/* ==================================================================================================================
 * WORLD 09 · BoleTE — a little bolete mushroom (grey stem, brown cap, a basket) foraging through psychedelic worlds.
 * Sound:
 *   - a bed that always plays: a tanpura drone (pa, sa, sa, low sa) and slow three-voice chords in the scene's scale;
 *   - white keys: a sitar with a buzzing bridge (a plucked string, Karplus-Strong), or a wobbly tape flute with FLUTE;
 *   - black keys: discoveries, each a mushroom with its own sound, popping up out of the ground and into the basket:
 *     AMANITA (glass bells), CHANTERELLE (warm pluck), MOREL (wood knock), PUFFBALL (a poof of spores),
 *     LIBERTY CAP (a warp), INKY CAP (ink drops). Held, they loop as a groove;
 *   - FX: the SUN (brightness, sitar sustain), MELT (a wavefolder, the sitar's buzz), SWIRL (tape phasing), the CAVE
 *     (an echo that BACKWARDS plays slice by slice in reverse); TRIP: faster phasing, everything goes wild.
 * Picture: the mushroom, its finds, spores, diamonds falling from the sky, a yellow submarine (all original drawings).
 * Knobs: K1 SPORES (P_DENS), K2 GROOVE (P_DRIFT), K3 MELT (P_SCAT), K4 SWIRL (P_SIZE), SEL CAVE (P_SPACE), ALG SUN (P_TONE).
 * Every world variable carries its address in the original WebAssembly build (@orig, bytes): that is how the parts merge.
 * ================================================================================================================== */
#if MV_PART == 1
/* ---------------------------------------------------------------- BoleTE's sound (audio side)
 * - the bed, always playing: a tanpura (four strings plucked in turn, each with its buzzing "jawari" brightness that
 *   fades faster than the string) and three slow chord tones, all low, so computed every second sample;
 * - white keys: a sitar, a plucked Karplus-Strong string whose bridge buzzes (MELT), sustained by the SUN; or with
 *   FLUTE a wobbly tape flute (wow, flutter, breath);
 * - black keys: the discoveries, each mushroom its own sound: AMANITA glass bells, CHANTERELLE a warm pluck, MOREL a
 *   wood knock, PUFFBALL a poof of spores, LIBERTY CAP a warp, INKY CAP ink drops;
 * - FX: MELT folds the waves, the SUN is the cutoff, SWIRL a tape phaser (TRIP: faster), the CAVE an echo that can
 *   play each slice BACKWARDS.
 * @orig: the byte address of each variable in the original BoleTE (bolete.wat / dataat.py). */
#define W_OWN_WORLD 1
#define W_NO_GENERIC_GEOM 1
#define W_KNOB_GLYPH 1
static volatile int32_t w9_flute;                              /* @orig 377960  FLUTE: white keys play the tape flute */
static int16_t w9_str[NWV][512];                               /* @orig 377968  each sitar voice's string (a delay line) */
static uint32_t w9_nz = 0x51A2B3C4u;                           /* @orig 43868   the flute's breath noise */
static volatile int32_t w9_sus = 32500, w9_buzz = 12;          /* @orig 43872, 43876  SUN: sitar sustain; MELT: bridge buzz */
static volatile int32_t w9_tan_lvl = 9000, w9_bed_lvl = 16000; /* @orig 43884, 43888  the tanpura in the bed; SPORES: the bed */
static volatile int32_t w9_lpk = 20000;                        /* @orig 43892   SUN: the cutoff */
static volatile int32_t w9_ph_rate = 8000, w9_ph_mix = 8000;   /* @orig 43896, 43900  SWIRL: phasing speed and depth */
static volatile int32_t w9_e_d = 6000, w9_e_fb = 9000, w9_e_wet = 6000;   /* @orig 43904, 43908, 43912  CAVE: echo time, feedback, level */
static volatile int32_t w9_melt, w9_trip, w9_back;             /* @orig 384312, 384324, 400804  wavefolder amount; TRIP; BACKWARDS */
static volatile uint32_t w9_tan_inc[4], w9_ch_inc[3];          /* @orig 384224, 384256  tanpura strings, chord tones (set by w_update) */
static volatile int32_t w9_ch_tgt[3];                          /* @orig 384280  chord tone levels (set by w_update) */
typedef struct { uint8_t type, var; } w9rq_t;
static w9rq_t w9_rq[8];                                        /* @orig 384160  sounds asked for by the main side */
static volatile uint32_t w9_rq_head, w9_rq_tail;               /* @orig 384144, 384148 */
static uint32_t w9_half, w9_tan_clock, w9_tan_next;            /* @orig 384176, 384180, 384184 */
static int32_t w9_tan_env[4], w9_tan_jaw[4];                   /* @orig 384192, 384208  each string's level and its buzz */
static uint32_t w9_tan_ph[4], w9_ch_ph[3];                     /* @orig 384240, 384268 */
static int32_t w9_ch_amp[3], w9_bed[2];                        /* @orig 384292, 384304 */
static int32_t w9_lp[2];                                       /* @orig 384316 */
static uint32_t w9_lfo;                                        /* @orig 384328 */
static int32_t w9_apx[2][4], w9_apy[2][4], w9_eo;              /* @orig 384336, 384368, 384400 */
static int16_t w9_eb[8192];                                    /* @orig 384416  the CAVE, mono */
static uint32_t w9_ew, w9_slice;                               /* @orig 400800, 400808 */
static void w_voice(wv_t *v, int32_t *l, int32_t *r)
{
    int32_t s, a, odd = (int32_t)(v - wv) & 1;
    if (w9_flute) {                                                                        /* FLUTE: a tape flute */
        v->ph[1] += 300000u; v->ph[2] += 21000u;                                           /* flutter and wow */
        w9_nz ^= w9_nz << 13; w9_nz ^= w9_nz >> 17; w9_nz ^= w9_nz << 5;
        v->z[0] += ((((int32_t)(w9_nz >> 17) - 16384) - v->z[0]) * 6000) >> 15;           /* the breath */
        v->ph[0] += v->inc + (uint32_t)(((int64_t)(kt_sine(v->ph[1]) + (kt_sine(v->ph[2]) >> 1)) * (v->inc >> 7)) >> 16);   /* the tape wobbles */
        s = kt_sine(v->ph[0]) * 3 / 4 + (kt_sine(v->ph[0] << 1) >> 4) + (v->z[0] >> 2);
    } else {                                                                               /* the sitar: a plucked string */
        int16_t *str = w9_str[v - wv];
        uint32_t n = (uint32_t)clampi(v->z[5], 16, 511), p = v->ph[0]++ % n, q = p + 1u < n ? p + 1u : 0u;   /* ph[0]: the read head */
        int32_t x = str[p], y = (((x + str[q]) >> 1) * w9_sus) >> 15, bz = (((y * y) >> 15) * w9_buzz) >> 7;   /* damped; the buzz */
        v->z[2] += (x - v->z[2]) >> 8;                                                     /* the DC, taken out */
        v->z[1] += ((x - v->z[1]) * 22000) >> 15;                                         /* a little of the top, added */
        str[p] = (int16_t)clamp16(y > 0 ? y - bz : y + bz);                                /* the bridge buzzes */
        s = x - v->z[2] + ((x - v->z[1]) >> 1);
    }
    if (v->on) v->amp += (v->tgt - v->amp) >> (w9_flute ? 11 : 5);                       /* the flute breathes in slowly */
    else { v->amp -= (v->amp >> (w9_flute ? 12 : 13)) + 1; if (v->amp < 0) v->amp = 0; }
    v->t++;
    a = (clamp16(s) * v->amp) >> 15;
    *l += a / 4 + a * (2 + odd) / 4; *r += a / 4 + a * (3 - odd) / 4;                     /* voices alternate a little left, right */
}
static const uint16_t W9_HIT_HZ[8] = {1568, 392, 520, 0, 300, 880, 110, 0};   /* @orig 4080  each find's pitch (Hz); 6: the intro */
static void w_hit_init(wh_t *h)
{
    uint32_t hz = W9_HIT_HZ[h->type] + (h->var & 127u) * 37u;                            /* each variant a little higher */
    h->inc = hz * 97391u;
    h->inc2 = h->inc * 3u / 2u;                                                           /* a fifth above */
    if (h->type == 6) h->inc = 55u * 97391u;                                              /* the intro: an octave below */
}
static void w_hit(wh_t *h, int32_t *l, int32_t *r)
{
    int32_t s = 0, e = h->env, n;
    uint32_t t = h->t;
    n = (int32_t)(a_hrand() >> 17) - 16384;
    switch (h->type) {
    case 0:     /* AMANITA: glass bells, struck again a third higher */
        h->ph += h->inc; h->ph2 += h->inc2 + (h->inc2 >> 3);
        s = (kt_sine(h->ph) + (kt_sine(h->ph2) >> 1) + (kt_sine(h->ph2 + (h->ph << 2)) >> 2)) >> 1;   /* glassy partials */
        e -= (e >> 13) + 1;
        if (t == 5000u || t == 10000u) { e = 26000; h->inc += h->inc >> 2; }                    /* ding, ding */
        break;
    case 1:     /* CHANTERELLE: a warm pluck */
        if (t < 2000u) h->inc += h->inc >> 12;                                           /* the string settles sharp */
        h->ph += h->inc;
        s = kt_sine(h->ph) + (kt_sine(h->ph << 1) >> 2) + (kt_sine(h->ph * 3u) >> 3);
        e -= (e >> 11) + 1;
        break;
    case 2:     /* MOREL: a wood knock */
        h->ph += h->inc; h->ph2 += (h->inc << 2) + (h->inc >> 1);
        s = kt_sine(h->ph) + ((kt_sine(h->ph2) * (e >> 8)) >> 7);
        e -= (e >> 9) + 2;
        break;
    case 3:     /* PUFFBALL: a poof of spores */
        h->z1 += ((n - h->z1) * (t < 3000u ? 12000 : 4000)) >> 15;                       /* filtered noise, darkening */
        if (t < 1500u) e = (int32_t)t * 20; else e -= (e >> 11) + 1;                    /* a soft swell, then it drifts away */
        if (e > 32767) e = 32767;
        s = h->z1 * 2;
        break;
    case 4:     /* LIBERTY CAP: a warp, wobbling faster and faster, sinking */
        h->ph2 += (t << 3) + 200000u;                                                   /* the wobble speeds up */
        h->ph += h->inc + (uint32_t)(kt_sine(h->ph2) * (int32_t)(t / 64u > 400u ? 400u : t / 64u));   /* ever deeper */
        s = kt_sine(h->ph) + (kt_sine(h->ph * 3u) >> 2);
        if (t <= 20000u) e -= (e >> 13) + 1;                                             /* it rings, ... */
        else {                                                                           /* ... then sinks, and is gone */
            h->inc -= h->inc >> 11;
            if (t > 60000u) e = 0; else e -= (e >> 13) + 1;
        }
        break;
    case 5:     /* INKY CAP: ink drops, each a little lower */
        if (t % 4400u == 0u) { h->inc = (uint32_t)(900 + (h->var & 7) * 90 - (int32_t)(t / 400u)) * 97391u; h->z2 = 26000; }
        h->inc += h->inc >> 11; h->ph += h->inc;                                         /* each drop chirps upward */
        s = (kt_sine(h->ph) * h->z2) >> 15;
        h->z2 -= (h->z2 >> 8) + 1; if (h->z2 < 0) h->z2 = 0;
        if (t > 22000u) e = 0;
        break;
    case 6:     /* the intro (asked for once at power-on): a deep Sa, ringing */
        h->ph += h->inc; h->ph2 += h->inc * 3u + 7000u;
        s = kt_sine(h->ph) + (kt_sine(h->ph2) >> 2) + (kt_sine(h->ph2 + h->ph * 5u) >> 3);
        e -= (e >> 15) + 1;
        break;
    default: e = 0; break;
    }
    if (e < 0) e = 0;
    h->env = e;
    if (!e && h->t > 64u) { h->on = 0; return; }
    s = (clamp16(s) * e) >> 15;
    *l += (s * (20 + (h->var & 7) * 2)) >> 5; *r += (s * (34 - (h->var & 7) * 2)) >> 5;
}
static void w_fx(int32_t *x, int32_t *y)
{
    int32_t L = *x, R = *y, k;
    if (w9_rq_head != w9_rq_tail) { uint32_t i = w9_rq_tail & 7u; mv_hit_start(w9_rq[i].type, w9_rq[i].var); w9_rq_tail++; }
    if ((w9_half ^= 1u) != 0u) {   /* ---- the bed (tanpura, chords): all low, so computed every second sample */
        int32_t tl = 0, tr = 0, ch = 0;
        if (++w9_tan_clock >= 13000u) {                                                    /* the next string is plucked */
            uint32_t i = w9_tan_next++ & 3u;
            w9_tan_env[i] = 26000; w9_tan_jaw[i] = 32000; w9_tan_clock = 0;
        }
        for (k = 0; k < 4; k++) {                                                          /* the tanpura: Pa, Sa, Sa, Sa */
            int32_t e = w9_tan_env[k], j = w9_tan_jaw[k], o;
            uint32_t ph = w9_tan_ph[k] += w9_tan_inc[k] << 1;
            w9_tan_env[k] = e - (e >> 14); w9_tan_jaw[k] = j - (j >> 12);
            o = kt_sine(ph) + ((j * kt_sine(ph << 1)) >> 16) + ((j * kt_sine(ph * 3u)) >> 17) + ((j * kt_sine(ph * 5u)) >> 18);
            o = (o * (e + 6000)) >> 16;                                                    /* the jawari: buzzing partials that fade first */
            if (k & 1) tr += o; else tl += o;
        }
        for (k = 0; k < 3; k++) {                                                          /* the slow chords */
            w9_ch_ph[k] += w9_ch_inc[k] << 1;
            w9_ch_amp[k] += (w9_ch_tgt[k] - w9_ch_amp[k]) >> 13;
            ch += (kt_sine(w9_ch_ph[k]) * w9_ch_amp[k]) >> 15;
        }
        w9_bed[0] = ((ch + ((w9_tan_lvl * ((tl * 3 + tr) >> 2)) >> 15)) * w9_bed_lvl) >> 15;
        w9_bed[1] = ((ch + ((w9_tan_lvl * ((tr * 3 + tl) >> 2)) >> 15)) * w9_bed_lvl) >> 15;
    }
    L += w9_bed[0]; R += w9_bed[1];
    /* ---- MELT: a wavefolder */
    if (w9_melt) {
        int32_t g = 16384 + w9_melt * 200;
        L = (L * g) >> 14; if (L > 20000) L = 40000 - L; else if (L < -20000) L = -40000 - L;
        R = (R * g) >> 14; if (R > 20000) R = 40000 - R; else if (R < -20000) R = -40000 - R;
    }
    /* ---- the SUN: the cutoff */
    L = w9_lp[0] += ((L - w9_lp[0]) * w9_lpk) >> 15; R = w9_lp[1] += ((R - w9_lp[1]) * w9_lpk) >> 15;
    /* ---- SWIRL: tape phasing, the two sides in opposite phase (TRIP: faster) */
    w9_lfo += (uint32_t)w9_ph_rate * (w9_trip ? 3u : 1u);
    if (w9_ph_mix) {
        int32_t c;
        for (c = 0; c < 2; c++) {
            int32_t in = c ? R : L, st, a = ((kt_sine(w9_lfo + (c ? 0x80000000u : 0u)) * 14000) >> 15) - 15000;
            for (st = 0; st < 4; st++) {
                int32_t o = ((-a * in) >> 15) + w9_apx[c][st] + ((a * w9_apy[c][st]) >> 15);
                o = clampi(o, -60000, 60000);
                w9_apx[c][st] = in; w9_apy[c][st] = o; in = o;
            }
            if (c) R += (in * w9_ph_mix) >> 15; else L += (in * w9_ph_mix) >> 15;
        }
    }
    /* ---- the CAVE: an echo; BACKWARDS plays each slice of it in reverse, with soft edges */
    {
        uint32_t d = (uint32_t)w9_e_d;
        int32_t fb = (w9_eo * w9_e_fb) >> 15;
        uint32_t w = w9_ew;
        w9_eb[w & 8191u] = (int16_t)clamp16(fb + ((L + R) >> 1));
        if (w9_back) {
            uint32_t p = w9_slice++ % d, rd = (w - p * 2u) & 8191u;                             /* going back through the slice */
            uint32_t g = p < 256u ? p << 7 : d - p < 256u ? (d - p) << 7 : 32767u;             /* its edges fade */
            w9_eo = ((int32_t)g * w9_eb[rd]) >> 15;
        } else w9_eo = w9_eb[(w - d) & 8191u];
        w9_ew = w + 1u;
    }
    *x = clamp16(L + ((w9_eo * w9_e_wet) >> 15)); *y = clamp16(R + ((w9_eo * w9_e_wet) >> 15));
}

#elif MV_PART == 2
static const char W_TITLE[] = "BoleTE", W_SUB[] = "A MUSHROOM'S TRIP";
static const uint8_t W_BTN[14] = {A_OCT_DN, A_OCT_UP, A_W0, A_W4, A_W1, A_W2, A_PATCH, A_SAY, A_HELP, A_SAVE, A_W6, A_W3, A_W5, A_HOLD};
static const char *const W_ACT_NAME[A_N] = {"DOWN", "UP", "SHIMMER", "WIRING", "SWELL", "BANK", "FOCUS", "GLOW",
    "FIELD GUIDE", "SAVED", "PULSE", "DRUMS", "DRIFT", "SUSTAIN", "BoleTE!", "TRIP", "FLUTE", "BACKWARDS", "SUBMARINE",
    "TUNE IN", "GROW", "DIAMONDS", ""};
static const uint8_t W_KNOB_P[6] = {P_DENS, P_DRIFT, P_SCAT, P_SIZE, P_SPACE, P_TONE};
static const char *const W_KNOB_NAME[6] = {"SPORES", "GROOVE", "MELT", "SWIRL", "CAVE", "SUN"};
static const char *const W_HELP[10] = {"K1 SPORES  K2 GROOVE", "K3 MELT    K4 SWIRL", "SEL CAVE   ALG SUN", "PRESETS: 8 TRIPS",
    "BLACK KEYS: FORAGE", "FX TRIP    SCL TUNE IN", "ENV FLUTE  LFO BACKWARDS", "ARP DIAMONDS SEQ SUB", "PLAY GROW  REC SUSTAIN",
    "GLO SAYS BOLETE"};
static const vx_seg_t W9_SAY[] = {   /* "Bo-le-TE": a saw choir, a round low "bo", a quick "le", then "TE" up high and held */
    {  40,  300,  700, 2200,  80, 40, 20,  80, 60, 0,  0 }, { 260,  450,  800, 2400, 255,170, 60, 255,  0, 0,  0 },
    {  50,  350, 1300, 2500, 200,120, 60, 150,  0, 1,  4 }, { 220,  550, 1800, 2500, 255,200,100, 255,  0, 1,  4 },
    {  40, 1500, 2600, 3300,  30, 60, 90,   0,200, 2,  7 }, { 520,  450, 2000, 2700, 255,200,120, 255,  0, 2,  7 },
    { 260,  400, 1900, 2700,  60, 40, 20,  40,  0, 2, 12 },
};
static int8_t w9_flag[8] = {0, 0, 0, 0, 0, 0, 0, -1};          /* @orig 43916  TRIP, FLUTE, BACKWARDS, SUBMARINE, TUNE IN, GROW, DIAMONDS */
static int w_transpose(void) { return 0; }
static void w_note_on(wv_t *v)                                  /* pluck: the string is filled with one period of noise */
{
    int per = (int)(0xFFFFFFFFu / (v->tinc > 1u ? v->tinc : 1u)), k;
    while (per > 511) per >>= 1;                                 /* the string's length, folded into the buffer */
    v->z[5] = per; v->ph[0] = 0; v->z[1] = 0; v->z[2] = 0;  /* z[5]: the period; ph[0]: where the string is read */
    if (!w9_flute) {                                             /* the flute is not plucked */
        int16_t *s = w9_str[v - wv];
        for (k = 0; k < 512; k++) {
            int32_t n = ((int32_t)(kt_hash(now_ms + (uint32_t)k * 0x9E3779B1u) >> 17) - 16384) * 3 / 2;
            s[k] = (int16_t)(k < per ? n : 0);
        }
    }
}
static void w_phrase(int which) { (void)which; ap_vx_tab = W9_SAY; ap_vx_n = sizeof W9_SAY / sizeof W9_SAY[0]; ap_vx_style = 1; ap_vx_fs = 256; ap_vx_base = 55; ap_vx_harm = 1; }
static uint16_t w_bk_pattern(uint32_t b) { static const uint16_t P[6] = {0x0101, 0x0404, 0x1111, 0x0001, 0x0010, 0x0041}; return P[b % 6u]; }
static void w9_req(int type, int var) { uint32_t h = w9_rq_head; if (h - w9_rq_tail < 8u) { w9_rq[h & 7u].type = (uint8_t)type; w9_rq[h & 7u].var = (uint8_t)var; w9_rq_head = h + 1u; } }
static int w9_on(int i)                                          /* a flag, or the scene that implies it */
{
    int sc = cur_planet < 0 ? 0 : cur_planet;
    if (i == 3 && sc == 3) return 1;                             /* DOWN BELOW: in the submarine */
    if (i == 4 && sc == 4) return 1;                             /* TUNE IN */
    if (i == 6 && sc == 2) return 1;                             /* DIAMOND SKY */
    if (i == 0 && sc == 7) return 1;                             /* DROP OUT: the whole trip */
    return w9_flag[i] > 0;
}
static void w_action(int i) { if (i < 7) w9_flag[i] = (int8_t)!w9_flag[i]; }
static int w_action_state(int i) { return i < 7 ? w9_on(i) : -1; }
static void w_params(void)
{
    int32_t spores = S.p[P_DENS], groove = S.p[P_DRIFT], melt = S.p[P_SCAT], swirl = S.p[P_SIZE], cave = S.p[P_SPACE], sun = S.p[P_TONE];
    w9_flute = w9_on(1); w9_trip = w9_on(0); w9_back = w9_on(2);
    w9_melt = melt > 20 ? melt - 20 : 0;
    w9_lpk = 3000 + clampi(sun * 230, 0, 29000);
    w9_ph_rate = 1200 + swirl * 260; w9_ph_mix = 4000 + swirl * 150;
    w9_e_d = 2400 + cave * 40; w9_e_fb = 3000 + cave * 170; w9_e_wet = 1500 + cave * 160;
    w9_sus = 32500 + sun * 2; w9_buzz = 6 + melt / 8;
    w9_bed_lvl = 9000 + spores * 90;
    ap_bk_period = (uint32_t)(KT_FS * 60u / (4u * (76u + (uint32_t)groove / 2u)));
    ap_bk_types = 6u; ap_wv_gain = w9_flute ? 20000 : 24000; ap_hit_gain = 22000;
}

/* ---------------------------------------------------------------- the finds, the spores, the bed's music (main side) */
typedef struct { uint8_t on, type; uint16_t age; int16_t x; } w9f_t;
static w9f_t w9_find[8];                                         /* @orig 404896  the mushrooms found, growing out of the ground */
static uint32_t w9_nfind;                                        /* @orig 404884  how many found so far (the next slot) */
static int32_t w9_last_find = -1;                                /* @orig 43928   the last one found ("FOUND: ..."), -1 none yet */
static uint32_t w9_find_t;                                       /* @orig 404944  when */
typedef struct { int16_t x, y, vx, vy; uint16_t age, life; uint8_t on, type; } w9p_t;   /* 1/8 px */
static w9p_t w9p[48];                                            /* @orig 404960  spores (0), poofs (1), earth (2), diamonds (3), bubbles (4) */
static uint32_t w9_t_chord, w9_chord_i;                          /* @orig 404948, 404952 */
static uint8_t w9_intro;                                         /* @orig 404880  the first sound has been asked for */
static int w9_lvl;                                               /* @orig 405632  how loud the sitar and the singer are, 0..255 */
static void w9_part(int type, int x, int y, int vx, int vy, int life)
{
    int i;
    for (i = 0; i < 48; i++) if (!w9p[i].on) break;
    if (i == 48) i = (int)(m_rand() % 48u);
    w9p[i].on = 1; w9p[i].type = (uint8_t)type; w9p[i].x = (int16_t)(x * 8); w9p[i].y = (int16_t)(y * 8);
    w9p[i].vx = (int16_t)vx; w9p[i].vy = (int16_t)vy; w9p[i].age = 0; w9p[i].life = (uint16_t)life;
}
static void w_update(uint32_t dt)
{
    int type, var, amp, i, sc = cur_planet < 0 ? 0 : cur_planet;
    uint32_t t = now_ms;
    const kt_planet_t *P = &KT_PLANETS[sc];
    const kt_scale_t *scl = &KT_SCALES[P->scale];
    if (mv_say_at == 900u) mv_say_at = 1800u;                    /* the intro: a first sound, then "BoleTE" */
    if (!w9_intro && t > 100u) { w9_req(6, 0); w9_intro = 1; }
    while (mv_take_event(&type, &var, &amp)) {                 /* a black key: a mushroom pops up out of the ground */
        if (type >= 6) continue;                                 /* only the six discoveries (not the intro's sound) */
        {
            w9f_t *f = &w9_find[w9_nfind & 7u];
            int k;
            w9_find_t = t; w9_last_find = type; w9_nfind++;
            f->on = 1; f->type = (uint8_t)type; f->age = 0; f->x = (int16_t)(130 + (int)(m_rand() % 7u) * 15);
            for (k = 0; k < 6; k++) {                            /* and the earth flies (a PUFFBALL: a poof of spores) */
                int r1 = (int)(m_rand() % 21u), r2 = (int)(m_rand() % 20u);
                w9_part(type == 3 ? 1 : 2, f->x, 196, r1 - 10, -10 - r2, 900);
            }
        }
    }
    for (i = 0; i < 8; i++) if (w9_find[i].on && w9_find[i].age < 60000u) w9_find[i].age = (uint16_t)(w9_find[i].age + dt < 60000u ? w9_find[i].age + dt : 60000u);
    /* the bed's music: a chord every eight seconds, in this scene's scale, over the tanpura */
    if (t >= w9_t_chord) {
        static const uint8_t PROG[8] = {0, 3, 4, 0, 5, 3, 1, 4};
        int deg = PROG[w9_chord_i++ & 7u], k;
        for (k = 0; k < 3; k++) {
            int dd = deg + k * 2, note = (int)P->root + 12 + scl->st[dd % scl->len] + 12 * (dd / scl->len);
            w9_ch_inc[k] = mv_inc(note); w9_ch_tgt[k] = 5000 - k * 900;
        }
        w9_tan_inc[0] = mv_inc((int)P->root - 5); w9_tan_inc[1] = mv_inc((int)P->root); w9_tan_inc[2] = mv_inc((int)P->root);
        w9_tan_inc[3] = mv_inc((int)P->root - 12);
        w9_t_chord = t + 8000u;
    }
    if ((int)(m_rand() % 100u) < S.p[P_DENS] / 8 + 4) {          /* spores rise from the forest floor */
        int r1 = (int)(m_rand() % 240u), r2 = (int)(m_rand() % 7u);
        w9_part(0, r1, 230, r2 - 3, -6 - S.p[P_DENS] / 16, 4000);
    }
    if (w9_on(6) && (m_rand() & 3u) == 0u) { int r1 = (int)(m_rand() % 240u), r2 = (int)(m_rand() % 5u); w9_part(3, r1, -4, r2 - 2, 12, 2600); }   /* diamonds */
    if (w9_on(3) && (m_rand() & 15u) == 0u) { int r1 = (int)(m_rand() % 30u); w9_part(4, 40 + r1, 150, 0, -14, 2000); }   /* the submarine's bubbles */
    for (i = 0; i < 48; i++) {
        w9p_t *p = &w9p[i];
        if (!p->on) continue;
        p->age = (uint16_t)(p->age + dt);
        if (p->age >= p->life) { p->on = 0; continue; }
        if (p->type == 2) p->vy += 2;                            /* the earth falls back */
        p->y = (int16_t)(p->y + p->vy * (int32_t)dt / 16);
        p->x = (int16_t)(p->x + p->vx * (int32_t)dt / 16 + ((kt_sine(t * 250000u + (uint32_t)i * 0x9E3779B9u) * S.p[P_SIZE]) >> 21));   /* SWIRL: the air swirls */
    }
    w9_lvl = clampi(mv_wv_level() + mv_vx_level() * 2, 0, 255);
}
static void w_paint(void)                                       /* low-res: the forest floor, and the trip above it */
{
    const kt_planet_t *P = &KT_PLANETS[cur_planet & 7];
    int sc = cur_planet & 7, x, y, trip = w9_on(0);
    uint32_t t = now_ms;
    uint32_t w4 = t * (trip ? 70000u : 26000u);
    int wild = (trip ? 240 : 120) + (sc == 7 ? 100 : 0);           /* TRIP: the field goes wild */
    uint16_t top = RGB565(P->sky0[0], P->sky0[1], P->sky0[2]), bot = RGB565(P->sky1[0], P->sky1[1], P->sky1[2]);
    uint16_t neb = RGB565(P->neb[0], P->neb[1], P->neb[2]), lo = RGB565(P->gl0[0], P->gl0[1], P->gl0[2]), hi = RGB565(P->gl2[0], P->gl2[1], P->gl2[2]);
    int ground = (sc == 2 || sc == 3) ? 999 : 98;                   /* in the sky and under the water there is no floor */
    int melt = S.p[P_SCAT];
    for (y = 0; y < LH; y++) {
        uint16_t row = mix565(top, bot, (uint32_t)(y * 2 + 10));
        int wx = (kt_sine((uint32_t)y * 0x05000000u + t * 90000u) * (1 + melt / 12)) >> 15;   /* MELT: the colours ripple */
        int32_t sy = kt_sine((uint32_t)y * 33000000u + w4);
        for (x = 0; x < LW; x++) {
            uint16_t c;
            int X = x + wx;
            if (y >= ground) {                                      /* the forest floor: earth, a tuft of moss here and there */
                uint32_t h = kt_hash((uint32_t)(y * 977 + x * 31));
                c = mix565(RGB565(40, 70, 30), RGB565(64, 44, 30), (h & 31u) + (uint32_t)(y - ground) * 12u);
                if ((h & 15u) == 0u) c = RGB565(90, 140, 60);
            } else {
                int32_t f1 = kt_sine((uint32_t)X * 41000000u + t * 60000u + (uint32_t)sy * 4096u);
                int32_t f2 = kt_sine((uint32_t)X * 39000000u + (uint32_t)y * 26000000u - t * 47000u + w4);
                int band = (((f1 + f2) >> 1) + 32768) >> 8;
                if (sc == 3) c = mix565(row, neb, (uint32_t)(band * wild >> 9));          /* DOWN BELOW: the water glows */
                else if (sc == 6) c = RGB565(10, 6, 2);                                   /* MYCELIUM: under the floor, dark */
                else {
                    c = band < 128 ? mix565(neb, hi, (uint32_t)(band * 2)) : mix565(hi, lo, (uint32_t)(band * 2 - 256));
                    c = mix565(row, c, (uint32_t)clampi((f2 >> 9) + wild, 0, 256));
                    if (sc == 2 && (kt_hash((uint32_t)(x * 7 + y * 131)) & 255u) == 3u) c = RGB565(255, 255, 255);   /* DIAMOND SKY: it glints */
                }
            }
            kt_frame[y * LW + x] = c;
        }
    }
}
static void w_overlay(void) { }

#elif MV_PART == 4
/* ---------------------------------------------------------------- full resolution: BoleTE, his finds, the trip (w_vec)
 * World state read here (declared and set in part 2 / by w_update and w_action):
 *   w9_flag[8]    @orig 43916   TRIP, FLUTE, BACKWARDS, SUBMARINE, TUNE IN, GROW, DIAMONDS (through w9_on)
 *   w9_find[8]    @orig 404896  the finds in the ground {on +0, type +1, age +2, x +4}
 *   w9_nfind      @orig 404884  how many found: (w9_nfind - 1) % 6 is the one in the basket
 *   w9_last_find  @orig 43928   the last find, -1 none ("FOUND: ...")      w9_find_t  @orig 404944  when
 *   w9p[48]       @orig 404960  particles, 1/8 px {x +0, y +2, vx +4, vy +6, age +8, life +10, on +12, type +13}
 *   w9_lvl        @orig 405632  how loud, 0..255 (BoleTE's mouth, pupils, waving arm)
 * Framework: cur_planet @orig 43800, now_ms 200648, warp 176200, popup_p 43816, S.p[] 176410, av_low/av_high 176448/176456,
 *   sc_snap[0][] 404368, rb/ry0/rh 200660/200664/200668. */
/* ---------------------------------------------------------------- full resolution: BoleTE, his finds, the trip */
static uint16_t w9_rainbow(uint32_t h)                           /* the colour wheel at full brightness: 256 steps a sixth */
{
    uint32_t f = h & 255u;
    switch ((h >> 8) % 6u) {
    case 0: return RGB565(255, f, 0);
    case 1: return RGB565(255 - f, 255, 0);
    case 2: return RGB565(0, 255, f);
    case 3: return RGB565(0, 255 - f, 255);
    case 4: return RGB565(f, 0, 255);
    default: return RGB565(255, 0, 255 - f);
    }
}
/* ---------------------------------------------------------------- BoleTE (world 09) drawing helpers: the forest floor */
/* They read only framework state (ktea_engine.c / mv_core6.h), nothing of their own:
 *   rb  the strip being drawn   @orig 200660      ry0  its first row   @orig 200664      rh  its height   @orig 200668
 *   sc_snap[0][]  this frame's scope (w9_ring)   @orig 404368 */
static int w9_isqrt(int v) { int r = 0, b = 1 << 14; if (v <= 0) return 0; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return r; }
static void w9_span(int y, int x0, int x1, uint16_t c)
{
    int yy = y - ry0;
    uint16_t *p;
    if ((uint32_t)yy >= (uint32_t)rh) return;
    if (x0 < 0) x0 = 0;
    if (x1 > 239) x1 = 239;
    p = rb + yy * 240;
    for (; x0 <= x1; x0++) p[x0] = c;
}
static void w9_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c)
{
    int t, y, ya, yb;
    if (y0 > y1) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    if (y1 > y2) { t = x1; x1 = x2; x2 = t; t = y1; y1 = y2; y2 = t; }
    if (y0 > y1) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    ya = y0 < ry0 ? ry0 : y0; yb = y2 > ry0 + rh - 1 ? ry0 + rh - 1 : y2;
    for (y = ya; y <= yb; y++) {
        int xa = y2 == y0 ? x0 : x0 + (x2 - x0) * (y - y0) / (y2 - y0), xb;
        if (y < y1) xb = y1 == y0 ? x1 : x0 + (x1 - x0) * (y - y0) / (y1 - y0); else xb = y2 == y1 ? x1 : x1 + (x2 - x1) * (y - y1) / (y2 - y1);
        if (xa > xb) { t = xa; xa = xb; xb = t; }
        w9_span(y, xa, xb, c);
    }
}
static void w9_ell(int cx, int cy, int rx, int ry, uint16_t top, uint16_t bot)   /* a filled ellipse, lit from above */
{
    int y, y0 = cy - ry, y1 = cy + ry;
    if (rx < 1 || ry < 1 || cx + rx < 0 || cx - rx > 239) return;
    if (y0 < ry0) y0 = ry0;
    if (y1 > ry0 + rh - 1) y1 = ry0 + rh - 1;
    for (y = y0; y <= y1; y++) { int dy = y - cy, w = w9_isqrt(ry * ry - dy * dy) * rx / ry; w9_span(y, cx - w, cx + w, mix565(top, bot, (uint32_t)((dy + ry) * 128 / ry))); }
}
static void w9_dome(int cx, int cy, int rx, int ry, uint16_t top, uint16_t bot)   /* the top half of an ellipse: a cap, shaded down to its rim */
{
    int y, y0 = cy - ry, y1 = cy;
    if (y0 < ry0) y0 = ry0;
    if (y1 > ry0 + rh - 1) y1 = ry0 + rh - 1;
    for (y = y0; y <= y1; y++) { int dy = y - cy, w = w9_isqrt(ry * ry - dy * dy) * rx / ry; w9_span(y, cx - w, cx + w, mix565(top, bot, (uint32_t)((dy + ry) * 256 / (ry + 1)))); }
}
static void w9_ring(int cx, int cy, int r0, int depth, uint16_t c)   /* an echo ring, its edge shaken by the live sound */
{
    int i, px0 = 0, py0 = 0, n = 40;
    if (cy + r0 + depth < ry0 || cy - r0 - depth > ry0 + rh || r0 < 1) return;
    for (i = 0; i <= n; i++) {
        uint32_t a = (uint32_t)(i % n) * (0xFFFFFFFFu / (uint32_t)n);
        int32_t rr = r0 + (sc_snap[0][i * 3] * depth) / 32768, x, y;
        x = cx + ((kt_sine(a + 0x40000000u) * rr) >> 15); y = cy + ((kt_sine(a) * rr) >> 15);
        if (i) line(px0, py0, x, y, c);
        px0 = x; py0 = y;
    }
}
static void w9_eye(int cx, int cy, uint16_t iris, int look, int dilate, int closed)   /* the bolete's eye: white, iris, a pupil that opens with the sound */
{
    if (cy + 11 < ry0 || cy - 11 > ry0 + rh) return;
    if (closed) { w9_span(cy, cx - 8, cx + 8, RGB565(40, 30, 30)); w9_span(cy + 1, cx - 7, cx + 7, RGB565(40, 30, 30)); return; }
    w9_ell(cx, cy, 9, 10, RGB565(30, 25, 30), RGB565(30, 25, 30));
    w9_ell(cx, cy, 8, 9, RGB565(255, 255, 255), RGB565(210, 220, 230));
    w9_ell(cx + look, cy + 1, 5, 6, scale565(iris, 120u), iris);
    w9_ell(cx + look, cy + 1, dilate / 8 + 2, dilate / 8 + 2, RGB565(10, 10, 10), RGB565(0, 0, 0));
    w9_ell(cx + look - 2, cy - 2, 3, 3, RGB565(255, 255, 255), RGB565(255, 255, 255));
    w9_ell(cx + look + 2, cy + 2, 2, 2, RGB565(240, 240, 255), RGB565(240, 240, 255));
}
static void w9_shroom(int kind, int x, int y, int s)            /* the other mushrooms of the wood, standing on (x, y), s tall-ish */
{
    int i;
    switch (kind) {
    case 0:                                                     /* fly agaric: red dome, white warts */
        w9_ell(x, y - s, s / 5 + 1, s, RGB565(255, 250, 240), RGB565(200, 200, 190));
        w9_dome(x, y - s, s, s * 2 / 3, RGB565(240, 40, 30), RGB565(170, 10, 10));
        w9_ell(x - s / 2, y - s - s / 3, s / 6 + 1, s / 6 + 1, RGB565(255, 255, 255), RGB565(255, 255, 255));
        w9_ell(x + s / 3, y - s - s / 2, s / 6 + 1, s / 6 + 1, RGB565(255, 255, 255), RGB565(255, 255, 255));
        w9_ell(x, y - s - s / 6, s / 7 + 1, s / 7 + 1, RGB565(255, 255, 255), RGB565(255, 255, 255));
        break;
    case 1:                                                     /* chanterelle: a golden funnel */
        w9_ell(x, y - s / 2, s / 5 + 1, s / 2, RGB565(255, 180, 50), RGB565(220, 140, 30));
        w9_tri(x - s, y - s - 2, x + s, y - s - 2, x, y - s / 3, RGB565(255, 190, 60));
        w9_ell(x, y - s - 2, s, s / 4 + 1, RGB565(255, 210, 100), RGB565(230, 160, 50));
        break;
    case 2:                                                     /* morel: a tall honeycomb */
        w9_ell(x, y - s / 3, s / 4 + 1, s / 3, RGB565(240, 230, 210), RGB565(200, 190, 170));
        w9_ell(x, y - s - s / 3, s * 2 / 3, s, RGB565(170, 130, 80), RGB565(110, 80, 40));
        for (i = 0; i < 6; i++) w9_span(y - s * 2 + i * s / 3, x - s / 3, x + s / 3, RGB565(70, 50, 30));
        break;
    case 3:                                                     /* puffball */
        w9_ell(x, y - s * 2 / 3, s, s * 3 / 4, RGB565(255, 255, 255), RGB565(200, 200, 190));
        px(x - s / 3, y - s, RGB565(220, 220, 210));
        break;
    case 4:                                                     /* liberty cap: a thin stem, a pointed cap with a nipple */
        w9_ell(x, y - s / 2, s / 7 + 1, s * 2 / 3, RGB565(230, 220, 190), RGB565(200, 180, 150));
        w9_tri(x - s / 2, y - s, x + s / 2, y - s, x, y - s * 2, RGB565(190, 150, 90));
        w9_ell(x, y - s * 2, 2, 2, RGB565(140, 100, 60), RGB565(140, 100, 60));
        break;
    default:                                                    /* shaggy ink cap, dripping */
        w9_ell(x, y - s / 2, s / 6 + 1, s / 2, RGB565(240, 240, 240), RGB565(210, 210, 210));
        w9_ell(x, y - s - s / 3, s * 2 / 3, s, RGB565(255, 250, 240), RGB565(180, 180, 180));
        w9_span(y - s / 3, x - s * 2 / 3, x + s * 2 / 3, RGB565(20, 20, 30));
        w9_ell(x - s / 3, y - s / 5, 1, 2, RGB565(20, 20, 30), RGB565(20, 20, 30));
        break;
    }
}

static void w9_diamond(int x, int y, uint32_t hue)              /* a falling diamond, its edges in the colour of the moment */
{
    line(x, y - 5, x + 4, y, w9_rainbow(hue)); line(x + 4, y, x, y + 5, w9_rainbow(hue));
    line(x, y + 5, x - 4, y, w9_rainbow(hue)); line(x - 4, y, x, y - 5, w9_rainbow(hue));
    px(x, y, RGB565(255, 255, 255));
}
static void w9_sub(int x, int y)                                 /* SUBMARINE: BoleTE dives in a yellow submarine */
{
    int k, f = kt_sine(now_ms * 900000u) >> 13;
    if (y + 40 < ry0 || y - 50 > ry0 + rh) return;
    w9_ell(x, y, 56, 22, RGB565(255, 220, 40), RGB565(200, 150, 10));             /* the hull */
    w9_ell(x + 6, y - 22, 16, 10, RGB565(255, 220, 40), RGB565(210, 160, 20));    /* the tower */
    line(x + 12, y - 32, x + 12, y - 46, RGB565(120, 120, 128));                  /* the periscope */
    line(x + 12, y - 46, x + 20, y - 46, RGB565(120, 120, 128));
    w9_tri(x - 56, y, x - 70, y - 10 + f, x - 70, y + 10 - f, RGB565(160, 160, 170));      /* the propeller */
    for (k = 0; k < 3; k++) {                                                      /* portholes */
        w9_ell(x - 26 + k * 26, y - 2, 9, 9, RGB565(90, 90, 100), RGB565(56, 60, 64));
        w9_ell(x - 26 + k * 26, y - 2, 7, 7, RGB565(120, 200, 230), RGB565(40, 120, 180));
    }
    w9_dome(x, y - 3, 6, 5, RGB565(150, 90, 40), RGB565(90, 50, 20));              /* and BoleTE at the middle one */
    w9_ell(x - 2, y, 1, 1, 0, 0); w9_ell(x + 2, y, 1, 1, 0, 0);
}
static void w9_bolete(int x, int y, int sc)                            /* BoleTE: a grey stem, a brown cap, a basket on his arm */
{
    uint32_t t = now_ms;
    int bob = kt_sine(t * 280000u) >> 13, look = clampi((av_high - av_low) / 10, -4, 4), mo = 2 + w9_lvl * 14 / 256, sway = kt_sine(t * 140000u) >> 12, bx, i;
    uint16_t top, bot;
    if (w9_on(0)) { top = w9_rainbow(t / 3u); bot = w9_rainbow(t / 3u + 500u); }   /* TRIP: the cap turns rainbow */
    else { top = RGB565(150, 90, 40); bot = RGB565(84, 44, 20); }
    y += bob;
    if (y + 10 < ry0 || y - 130 > ry0 + rh) return;
    bx = x + sway + 38;
    w9_ell(x - 12, y - 3, 10, 4, RGB565(90, 90, 90), RGB565(50, 50, 50));          /* feet */
    w9_ell(x + 12, y - 3, 10, 4, RGB565(90, 90, 90), RGB565(50, 50, 50));
    w9_ell(x, y - 26, 25, 24, RGB565(200, 200, 195), RGB565(120, 120, 120));       /* the stem: a fat grey body */
    w9_ell(x, y - 56, 20, 22, RGB565(200, 200, 195), RGB565(160, 160, 155));
    for (i = 0; i < 12; i++) {                                                     /* the net on a bolete's stem */
        int yy = y - 66 + i * 5, o = (i & 1) * 4;
        line(x - 14 + o, yy, x - 10 + o, yy + 3, RGB565(165, 165, 165));
        line(x + 6 + o, yy, x + 10 + o, yy + 3, RGB565(165, 165, 165));
    }
    line(x + 20, y - 46, bx - 4, y - 30, RGB565(120, 120, 120));                   /* an arm, and the basket on it */
    line(x + 20, y - 45, bx - 4, y - 29, RGB565(120, 120, 120));
    w9_tri(bx - 12, y - 30, bx + 12, y - 30, bx + 8, y - 14, RGB565(150, 100, 50));
    w9_tri(bx - 12, y - 30, bx - 8, y - 14, bx + 8, y - 14, RGB565(150, 100, 50));
    for (i = 0; i < 3; i++) w9_span(y - 26 + i * 5, bx - 10 + i, bx + 10 - i, RGB565(110, 70, 30));
    if (w9_nfind) w9_shroom((w9_nfind - 1) % 6, bx, y - 30, 6);                   /* the last find, in the basket */
    line(x - 20, y - 46, x - 34 - sway, y - 60 - w9_lvl / 20, RGB565(120, 120, 120));   /* the other arm waves with the song */
    line(x - 20, y - 45, x - 34 - sway, y - 59 - w9_lvl / 20, RGB565(120, 120, 120));
    w9_ell(x - 35 - sway, y - 61 - w9_lvl / 20, 4, 4, RGB565(200, 200, 195), RGB565(120, 120, 120));
    w9_ell(x, y - 78, 46, 9, RGB565(210, 190, 90), RGB565(160, 140, 60));          /* the cap: pores underneath, a dome */
    w9_dome(x, y - 80, 50, 36, top, bot);
    w9_ell(x - 18, y - 100, 8, 4, scale565(top, 256u), mix565(top, RGB565(255, 230, 200), 90u));   /* a shine on the cap (scale565(.., 256): the cap colour itself) */
    w9_eye(x - 9, y - 54, sc == 6 ? RGB565(120, 255, 160) : RGB565(190, 120, 60), look, w9_lvl / 12, t % 4300u < 120u);
    w9_eye(x + 9, y - 54, sc == 6 ? RGB565(120, 255, 160) : RGB565(190, 120, 60), look, w9_lvl / 12, t % 4300u < 120u);
    w9_ell(x - 16, y - 44, 3, 2, RGB565(255, 150, 160), RGB565(240, 120, 140));   /* cheeks */
    w9_ell(x + 16, y - 44, 3, 2, RGB565(255, 150, 160), RGB565(240, 120, 140));
    if (mo > 3) {                                                                  /* singing */
        w9_ell(x, y - 40 + mo / 2, 6, mo / 2, RGB565(110, 30, 40), RGB565(60, 10, 20));
        w9_ell(x, y - 38 + mo * 3 / 4, 4, mo / 4 + 1, RGB565(240, 120, 140), RGB565(200, 80, 100));
    } else { line(x - 5, y - 40, x, y - 38, RGB565(60, 30, 30)); line(x, y - 38, x + 5, y - 40, RGB565(60, 30, 30)); }
}
static const char *const W9_TUNE[3] = {"TURN ON", "TUNE IN", "DROP OUT"};
static const char *const W9_FIND_NAME[6] = {"AMANITA!", "CHANTERELLE!", "MOREL!", "PUFFBALL!", "LIBERTY CAP!", "INKY CAP!"};
static void w9_glyph(int e, int v)                                /* a knob is a picture, not a number */
{
    int x0 = 132, y0 = 158, i;
    uint32_t t = now_ms;
    if (y0 + 54 < ry0 || y0 - 4 > ry0 + rh) return;
    shade_rect(x0 - 4, y0 - 4, 108, 56, 70);
    switch (e) {
    case 0: for (i = 0; i < 2 + v / 5; i++) {                                     /* SPORES: rising */
            uint32_t h = kt_hash((uint32_t)i * 77u);
            int x = x0 + (int)(h % 100u), y = y0 + 46 - (int)((h + t / 20u) % 46u);
            pxadd(x, y, RGB565(230, 255, 200)); pxadd(x + 1, y, RGB565(150, 200, 120));
        }
        break;
    case 1: for (i = 0; i < 8; i++) {                                             /* GROOVE: bouncing bars */
            int y = y0 + 42 - (kt_sine(t * (uint32_t)(200000 + v * 6000) + (uint32_t)i * 0x20000000u) + 32768) * (10 + v / 4) / 65536;
            w9_span(y, x0 + i * 12, x0 + i * 12 + 8, w9_rainbow((uint32_t)i * 190u));
        }
        break;
    case 2: for (i = 0; i < 100; i += 2) {                                        /* MELT: the colours run */
            int y = y0 + 10 + ((kt_sine((uint32_t)i * 0x03000000u + t * 100000u) * (2 + v / 8)) >> 15), k, drip = i % 20 ? 0 : v / 5;
            w9_span(y, x0 + i, x0 + i + 1, RGB565(255, 120, 200));
            for (k = 0; k != drip; k++) w9_span(y + k, x0 + i, x0 + i + 1, RGB565(220, 80, 180));
        }
        break;
    case 3: { int px0 = 0, py0 = 0;                                               /* SWIRL */
            for (i = 0; i < 90; i++) {
                uint32_t a = t * (uint32_t)(100000 + v * 9000) + (uint32_t)i * 0x06000000u;
                int r = i * 24 / 90, x = x0 + 50 + ((kt_sine(a + 0x40000000u) * r) >> 15), y = y0 + 24 + ((kt_sine(a) * r) >> 15);
                if (i) line(px0, py0, x, y, w9_rainbow((uint32_t)i * 17u));
                px0 = x; py0 = y;
            } }
        break;
    case 4: for (i = 0; i <= v / 20; i++) w9_ring(x0 + 20, y0 + 24, 7 + i * 7, 0, scale565(RGB565(150, 220, 255), (uint32_t)(240 / (i + 1))));   /* CAVE: echoes */
        break;
    default: w9_ell(x0 + 50, y0 + 24, 6 + v / 10, 6 + v / 10, RGB565(255, 240, 120), RGB565(255, 170, 40));   /* SUN */
        for (i = 0; i < 12; i++) {
            uint32_t a = t * 50000u + (uint32_t)i * 0x15555555u;
            int32_t c = kt_sine(a + 0x40000000u), s = kt_sine(a);
            line(x0 + 50 + ((c * (9 + v / 10)) >> 15), y0 + 24 + ((s * (9 + v / 10)) >> 15), x0 + 50 + ((c * (15 + v / 10)) >> 15), y0 + 24 + ((s * (15 + v / 10)) >> 15), RGB565(255, 220, 90));
        }
        break;
    }
}
static void w_vec(void)
{
    int i, sc = cur_planet & 7;
    uint32_t t = now_ms;
    if (warp == 2) return;
    if (sc == 6) for (i = 0; i < 14; i++) {                        /* MYCELIUM: threads under the floor, a spark running along each */
        uint32_t h1 = kt_hash((uint32_t)i * 0x85EBCA77u), h2 = kt_hash((uint32_t)(i + 5) * 0xC2B2AE3Du);
        int x1 = (int)(h1 % 240u), y1 = 20 + (int)((h1 >> 8) % 180u), x2 = (int)(h2 % 240u), y2 = 20 + (int)((h2 >> 8) % 180u), f = (int)((h1 + t / 8u) % 100u);
        line(x1, y1, x2, y2, RGB565(60, 120, 80));
        w9_ell(x1 + (x2 - x1) * f / 100, y1 + (y2 - y1) * f / 100, 2, 2, RGB565(180, 255, 200), RGB565(80, 255, 140));
    }
    else if (sc == 1) for (i = 0; i < 8; i++) {                    /* FAIRY RING: mushrooms dancing round */
        uint32_t a = t * 120000u + (uint32_t)i * 0x20000000u;
        w9_shroom(i % 6, 120 + ((kt_sine(a + 0x40000000u) * 100) >> 15), 196 + ((kt_sine(a) * 14) >> 15) - ((kt_sine(t * 600000u + (uint32_t)i * 0x30000000u) + 32768) >> 13), 9);
    }
    for (i = 0; i < 8; i++) {                                     /* the finds, growing out of the ground */
        const w9f_t *f = &w9_find[i];
        if (!f->on || sc == 2 || sc == 3) continue;
        w9_shroom(f->type, f->x, 206, clampi(3 + f->age / 40, 3, w9_on(5) ? 16 : 10));   /* GROW: they grow tall */
    }
    for (i = 0; i < 48; i++) {                                    /* spores, diamonds, bubbles */
        const w9p_t *p = &w9p[i];
        uint32_t fade;
        int x, y;
        uint16_t c = RGB565(240, 240, 220);
        if (!p->on) continue;
        fade = (uint32_t)p->age * 256u / p->life;
        x = p->x / 8; y = p->y / 8;
        if (y < ry0 - 8 || y > ry0 + rh + 8) continue;
        if (p->type == 3) { w9_diamond(x, y, t + (uint32_t)i * 99u); continue; }      /* DIAMONDS from the sky */
        if (p->type == 4) { w9_ring(x, y, 3, 1, RGB565(200, 240, 255)); continue; }   /* a bubble, down below */
        if (p->type != 1) c = p->type == 2 ? RGB565(255, 230, 120) : w9_rainbow((uint32_t)i * 140u);   /* earth thrown up, or spores in every colour (1: a puffball's poof) */
        pxadd(x, y, scale565(c, 256u - fade));
    }
    if (w9_on(3)) w9_sub(120 + (kt_sine(t * 90000u) >> 10), 150 + (kt_sine(t * 150000u) >> 12));
    else w9_bolete(70 + (kt_sine(t * 60000u) >> 11), sc == 2 ? 190 + (kt_sine(t * 120000u) >> 11) : 214, sc);   /* DIAMOND SKY: he floats */
    {   int x, p0 = 0, q0 = 0;                                     /* the song along the floor, in all the colours */
        for (x = 0; x < 128; x++) { int xx = x * 240 / 127, yy = 226 + sc_snap[0][x] / 4096; if (x) line(p0, q0, xx, yy, w9_rainbow(t / 2u + (uint32_t)x * 12u)); p0 = xx; q0 = yy; }
    }
    if (w9_on(4)) {                                               /* TUNE IN */
        const char *s = W9_TUNE[(t / 1400u) % 3u];
        int y = 110 + (kt_sine(t * 700000u) >> 13);
        text_c(y + 2, &FONT_L, s, RGB565(20, 0, 30), 200);
        text_c(y, &FONT_L, s, w9_rainbow(t * 2u), 256);
    }
    if (w9_last_find >= 0 && t - w9_find_t < 1500u) {                /* a find pops into the basket: its name */
        uint32_t a = 256u - (t - w9_find_t) * 256u / 1500u;
        text(112, 120 - (int)((t - w9_find_t) / 60u), &FONT_S, "FOUND:", scale565(RGB565(255, 255, 255), a), a);
        text(112, 134 - (int)((t - w9_find_t) / 60u), &FONT_S, W9_FIND_NAME[w9_last_find], w9_rainbow(t), a);
    }
    if (popup_p >= 100 && popup_p < 106 && now_ms < popup_until && !help_on) w9_glyph(popup_p - 100, S.p[W_KNOB_P[popup_p - 100]]);
}
#endif
