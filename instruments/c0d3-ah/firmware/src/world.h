/* SPDX-License-Identifier: GPL-3.0-only */
/* ==================================================================================================================
 * WORLD 08 · CO DA — a sperm-whale coda groovebox and a blue-whale choir, under the sea (original design; it was Abyss).
 * Sound:
 *   - an ocean bed that always plays: a slow three-voice pad in the scene's scale, a deep drone, surf and swell, distant
 *     whale calls and clicks (gulls on the surface);
 *   - white keys: a blue-whale song (a slow, gliding moan through a moving formant). TOP HAT turns it into an a cappella
 *     choir; TEARS makes it sag and cry; LOVE CALL adds a second singer a fifth above; the octopus dance makes it angelic;
 *   - black keys: the coda kit, a groove when held: CLICK (multi-pulse), CODA (real coda rhythms: 1+1+3, 5R, 4+1, 3R),
 *     CREAK (an accelerating echolocation buzz), SONAR ping, BLOW (inhale, then the spout), BUBBLES;
 *   - FX: the TIDE (underwater cutoff + bed level), the CURRENT (phaser + flanger), the ABYSS (a deep ping-pong echo),
 *     and EN SI: a sweeping resonant cutoff with deep flange.
 * Picture (full resolution, 240x240): shaded 3D whales built from cross-sections, with neon rims and rings that turn,
 * oversized eyes, singing jaws; a background of slowly rotating "four-dimensional" interference fields per scene;
 * every click is a sonar ring shaped by the live waveform; bubbles wobble with it; the surface line is the waveform.
 * ================================================================================================================== */
#if MV_PART == 1
#define W_OWN_WORLD 1
#define W_NO_GENERIC_GEOM 1
#define W_KNOB_GLYPH 1
static volatile int32_t w8_f1 = 500, w8_f2 = 900, w8_song = 60, w8_click_hz = 2000;
static volatile int32_t w8_tophat, w8_tears, w8_love, w8_angel, w8_ensi;
static volatile int32_t w8_ph_rate = 9000, w8_ph_mix = 8000, w8_fl_depth = 0, w8_fl_fb = 0;
static volatile int32_t w8_e_d = 3000, w8_e_fb = 9000, w8_e_wet = 8000;
static volatile int32_t w8_bed_lvl = 16000, w8_lpk = 12000, w8_mud = 14000, w8_surf_f = 3000, w8_surf_amp = 12000;
static volatile uint32_t w8_bed_inc[3], w8_drone_inc;
static volatile int32_t w8_bed_tgt[3], w8_drone_amp;
typedef struct { uint8_t type, var; } w8rq_t;
static w8rq_t w8_rq[8];
static volatile uint32_t w8_rq_head, w8_rq_tail;
static int16_t w8_eb[2][8192] KT_POOL;                         /* the ABYSS echo, written every second sample */
static int16_t w8_fl[2][512];
static uint32_t w8_ew, w8_fw, w8_dec, w8_lfo, w8_lfo2, w8_swell, w8_nz = 0x2545F491u, w8_fc_t;
static uint32_t b_ph[4], b_ph2[3], w8_bed_half;
static int32_t w8_bed[2];
static int32_t b_amp[3], b_s1, b_s2, b_s3, b_s4, w8_lp[2], w8_apx[2][4], w8_apy[2][4], w8_eo[2], w8_elp[2], w8_sv[2][2], w8_fcf = 8000;
static void w_voice(wv_t *v, int32_t *l, int32_t *r)
{
    int32_t s, a, sr, f1, f2, diff;
    uint32_t inc;
    diff = (int32_t)(v->tinc - v->inc);
    v->inc = (uint32_t)((int32_t)v->inc + (diff >> 12));                                   /* the downward sweep settles */
    if (w8_tears && v->t > 8000u && (v->t & 63u) == 0u) v->inc -= v->inc >> 12;           /* TEARS: the pitch sags */
    v->ph[1] += w8_tears ? 230000u : 470000u;                                              /* vibrato (slower when sad) */
    inc = v->inc + (uint32_t)(((int64_t)(int32_t)(v->inc >> 6) * kt_sine(v->ph[1]) * (w8_tears ? 6 : 2)) >> 18);
    v->ph[0] += inc;
    if (w8_tophat) {                                                                       /* a cappella: three saws, two vowels */
        v->ph[2] += inc + (inc >> 8); v->ph[3] += w8_love ? inc + (inc >> 1) : inc - (inc >> 8);
        s = (((int32_t)(v->ph[0] >> 17) - 16384) + ((int32_t)(v->ph[2] >> 17) - 16384) + ((int32_t)(v->ph[3] >> 17) - 16384)) / 3;
        { int32_t vow = (kt_sine(v->ph[1] >> 3) + 32768) >> 1;                             /* ah <-> oo */
          f1 = 2 * kt_sine((uint32_t)(320 + (vow * 420 >> 15)) * 48696u); f2 = 2 * kt_sine((uint32_t)(860 + (vow * 340 >> 15)) * 48696u); }
    } else {
        s = (kt_sine(v->ph[0]) >> 1) + (kt_sine(v->ph[0] << 1) / 6) + (kt_sine(v->ph[0] * 3u) / 12);
        if (w8_angel) { v->ph[2] += inc << 1; s += kt_sine(v->ph[2]) >> 2; }
        f1 = 2 * kt_sine((uint32_t)clampi(w8_f1, 150, 2400) * 48696u); f2 = 2 * kt_sine((uint32_t)clampi(w8_f2, 400, 3600) * 48696u);
    }
    v->z[0] = clampi(v->z[0] + ((f1 * v->z[1]) >> 15), -60000, 60000);
    v->z[1] = clampi(v->z[1] + ((f1 * (s - v->z[0] - ((7000 * v->z[1]) >> 15))) >> 15), -60000, 60000);
    v->z[2] = clampi(v->z[2] + ((f2 * v->z[3]) >> 15), -60000, 60000);
    v->z[3] = clampi(v->z[3] + ((f2 * (s - v->z[2] - ((8000 * v->z[3]) >> 15))) >> 15), -60000, 60000);
    if (w8_tophat) s = (v->z[1] + (v->z[3] >> 1)) * 3 / 4;
    else s = (s * (90 - w8_song / 2) + ((v->z[1] + (v->z[3] >> 1)) * (30 + w8_song / 2))) / 120;
    sr = s;
    if (w8_love && !w8_tophat) { v->ph[3] += inc + (inc >> 1) + 900u; sr = (s + (kt_sine(v->ph[3]) >> 1)) * 3 / 4; s = (s * 3) >> 2; }   /* two singers */
    if (v->on) v->amp += (v->tgt - v->amp) >> 12; else { v->amp -= (v->amp >> 14) + 1; if (v->amp < 0) v->amp = 0; }
    v->t++;
    a = (clamp16(s) * v->amp) >> 15; sr = (clamp16(sr) * v->amp) >> 15;
    *l += a; *r += sr;
}
static const uint16_t W8_CODA[4][6] = {                         /* coda rhythms, in samples: 1+1+3, 5R, 4+1, 3R */
    {0, 9700, 19400, 23400, 27400, 0xFFFFu}, {0, 6600, 13200, 19800, 26400, 0xFFFFu},
    {0, 4900, 9800, 14700, 27000, 0xFFFFu},  {0, 11000, 22000, 0xFFFFu, 0xFFFFu, 0xFFFFu} };
static void w_hit_init(wh_t *h)
{
    uint32_t v = h->var & 127u;
    switch (h->type) {
    case 0: h->inc = (uint32_t)(w8_click_hz + (int32_t)v * 140) * 97391u; h->inc2 = 120u * 97391u; h->z3 = 150 + (int32_t)v * 14; break;
    case 1: h->inc = (uint32_t)(w8_click_hz + 300 + (int32_t)v * 90) * 97391u; h->inc2 = 105u * 97391u; h->z3 = (int32_t)(v & 3u); break;
    case 2: h->inc = (uint32_t)(w8_click_hz + 900 + (int32_t)v * 60) * 97391u; h->z3 = 0; h->z4 = 1900; break;
    case 3: h->inc = (uint32_t)(560 + v * 40u) * 97391u; h->inc2 = 7u * 97391u; break;
    case 4: h->inc2 = 4000; break;
    case 5: h->z3 = 0; h->z4 = 0; h->inc = (uint32_t)(420 + v * 70u) * 97391u; break;
    case 6: h->inc = 64u * 97391u; break;                                                    /* intro: the deep boom */
    case 7: h->inc = (uint32_t)(170 + v * 9u) * 97391u; h->inc2 = 5u * 97391u; break;       /* a blue whale's moan */
    case 8: h->inc = 160u * 97391u; h->inc2 = 61u * 97391u; break;                          /* the laser */
    default: h->inc = (uint32_t)(1900 + v * 90u) * 97391u; h->inc2 = 23u * 97391u; break;   /* a gull */
    }
}
static void w_hit(wh_t *h, int32_t *l, int32_t *r)
{
    int32_t s = 0, e = h->env, n;
    uint32_t t = h->t;
    n = (int32_t)(a_hrand() >> 17) - 16384;
    switch (h->type) {
    case 0: {   /* CLICK: one sperm-whale click = a pulse and its fading repeats inside the head, with a low thud */
        uint32_t ipi = (uint32_t)h->z3, k = t / ipi;
        if (t - k * ipi == 0u && k < 4u) { static const int16_t A[4] = {32767, 15000, 7000, 3000}; h->z1 = A[k]; if (!k) h->z2 = 24000; }
        h->ph += h->inc; h->ph2 += h->inc2;
        s = ((kt_sine(h->ph) * h->z1) >> 15) + ((n * h->z1) >> 16) + ((kt_sine(h->ph2) * h->z2) >> 15);
        h->z1 -= h->z1 >> 6; h->z2 -= h->z2 >> 9;
        if (t > ipi * 4u + 3000u) e = 0;
    } break;
    case 1: {   /* CODA: a whole rhythm of clicks */
        const uint16_t *P = W8_CODA[h->z3 & 3];
        int k;
        for (k = 0; k < 6 && P[k] != 0xFFFFu; k++) { if (t == P[k]) { h->z1 = 30000; h->z2 = 16000; } if (t == (uint32_t)P[k] + 170u) h->z1 += 12000; }
        h->ph += h->inc; h->ph2 += h->inc2;
        s = ((kt_sine(h->ph) * h->z1) >> 15) + ((n * h->z1) >> 16) + ((kt_sine(h->ph2) * h->z2) >> 15);
        h->z1 -= h->z1 >> 6; h->z2 -= h->z2 >> 9;
        if (t > 31000u) e = 0;
    } break;
    case 2:     /* CREAK: clicks closing in, faster and faster */
        if ((int32_t)t >= h->z3) { h->z1 = 20000; h->z3 += h->z4; h->z4 -= h->z4 / 7; if (h->z4 < 150) h->z4 = 150; }
        h->ph += h->inc; s = ((kt_sine(h->ph) * h->z1) >> 15) + ((n * h->z1) >> 15); h->z1 -= h->z1 >> 5;
        if (t > 30000u) e -= (e >> 9) + 1;
        break;
    case 3:     /* SONAR: a ping and its echoes off the deep */
        h->inc -= h->inc >> 14; h->ph2 += h->inc2; h->ph += h->inc + (uint32_t)(kt_sine(h->ph2) * 24); s = kt_sine(h->ph) >> 1;
        e = (int32_t)((32767u * (uint32_t)KT_EXPDEC[clampi((int32_t)(t % 12000u) >> 5, 0, 254)] >> 15) >> (t / 12000u)); if (t > 47000u) e = 0;
        break;
    case 4: {   /* BLOW: breathe in (soft, opening), then the spout */
        int32_t f;
        if ((t & 31u) == 0u) { int32_t hz = t < 22000u ? 300 + (int32_t)(t / 12u) : 3300 - (int32_t)((t - 22000u) / 16u); h->inc2 = (uint32_t)(2 * kt_sine((uint32_t)clampi(hz, 220, 4000) * 48696u)); }
        f = (int32_t)h->inc2;
        h->z1 = clampi(h->z1 + ((f * h->z2) >> 15), -60000, 60000);
        h->z2 = clampi(h->z2 + ((f * (n - h->z1 - ((9000 * h->z2) >> 15))) >> 15), -60000, 60000);
        s = h->z2 + (h->z1 >> 2);
        if (t < 22000u) e = (int32_t)((t * 27u) >> 6); else { if (t == 22000u) e = 32767; e -= (e >> 12) + 1; }
    } break;
    case 5:     /* BUBBLES: a few rising chirps */
        if ((int32_t)t >= h->z3 && h->z4 < 6) { h->z4++; h->z3 += 2100 + (int32_t)(a_hrand() & 2047u); h->inc2 = h->inc + (a_hrand() & 0x1FFFFFu) * 8u; h->z1 = 26000; }
        h->inc2 += h->inc2 >> 10; h->ph += h->inc2; s = (kt_sine(h->ph) * h->z1) >> 15; h->z1 -= (h->z1 >> 8) + 1; if (h->z1 < 0) h->z1 = 0;
        if (h->z4 >= 6 && h->z1 == 0) e = 0;
        break;
    case 6:     /* BOOM */
        h->inc -= h->inc >> 15; h->ph += h->inc; h->z1 += ((n - h->z1) * 600) >> 15;
        s = kt_sine(h->ph) + (kt_sine(h->ph << 1) >> 3) + h->z1 * 2; e -= (e >> 15) + 1;
        break;
    case 7:     /* MOAN: a long downsweep, a slow wobble */
        h->inc -= h->inc >> 16; h->ph2 += h->inc2; h->ph += h->inc + (uint32_t)(kt_sine(h->ph2) * 6);
        s = (kt_sine(h->ph) >> 1) + (kt_sine(h->ph << 1) >> 2) + (kt_sine(h->ph * 3u) >> 4);
        if (t < 9000u) e = (int32_t)(t * 3u + 5000u) > 32767 ? 32767 : (int32_t)(t * 3u + 5000u); else e -= (e >> 15) + 1;
        if (t > 150000u) e = 0;
        break;
    case 8:     /* LASER: sound waves that tighten into a beam */
        if (h->inc < 3000u * 97391u) h->inc += h->inc >> 12;
        h->ph2 += h->inc2; h->ph += h->inc + (uint32_t)(kt_sine(h->ph2) * 90); s = kt_sine(h->ph) + (kt_sine(h->ph * 3u) >> 2);
        if (t > 36000u) e -= (e >> 11) + 1;
        break;
    default:    /* GULL: kee-ow */
        if (t < 2600u) h->inc += h->inc >> 11; else h->inc -= h->inc >> 12;
        h->ph2 += h->inc2; h->ph += h->inc + (uint32_t)(kt_sine(h->ph2) * 40);
        s = kt_sine(h->ph) + (kt_sine(h->ph << 1) >> 1); e -= (e >> 12) + 1;
        break;
    }
    if (e < 0) e = 0;
    h->env = e;
    if (!e && h->t > 64u) { h->on = 0; return; }
    s = (clamp16(s) * e) >> 15;
    if (h->var & 128u) s >>= 2;                                  /* a distant one */
    *l += (s * (20 + (h->var & 7) * 2)) >> 5; *r += (s * (34 - (h->var & 7) * 2)) >> 5;
}
static void w_fx(int32_t *x, int32_t *y)
{
    int32_t L = *x, R = *y, k;
    if (w8_rq_head != w8_rq_tail) { uint32_t i = w8_rq_tail & 7u; mv_hit_start(w8_rq[i].type, w8_rq[i].var); w8_rq_tail++; }
    if ((w8_bed_half ^= 1u) != 0u) {   /* ---- the ocean bed (pad, drone, surf): all low, so computed every second sample */
        int32_t pl = 0, pr = 0, d, surf, nz;
        for (k = 0; k < 3; k++) {
            int32_t o;
            b_ph[k] += w8_bed_inc[k] << 1; b_ph2[k] += (w8_bed_inc[k] + (w8_bed_inc[k] >> 9)) << 1;
            b_amp[k] += (w8_bed_tgt[k] - b_amp[k]) >> 13;
            o = ((kt_sine(b_ph[k]) + kt_sine(b_ph2[k])) >> 1) + (kt_sine(b_ph[k] << 1) >> 3);
            o = (o * b_amp[k]) >> 15;
            if (k == 0) { pl += o; pr += o >> 1; } else if (k == 1) { pl += o >> 1; pr += o; } else { pl += (o * 3) >> 2; pr += (o * 3) >> 2; }
        }
        b_ph[3] += w8_drone_inc << 1; d = ((kt_sine(b_ph[3]) + (kt_sine(b_ph[3] << 1) >> 1) + (kt_sine(b_ph[3] * 3u) >> 2)) * w8_drone_amp) >> 15;
        w8_nz ^= w8_nz << 13; w8_nz ^= w8_nz >> 17; w8_nz ^= w8_nz << 5;
        nz = (int32_t)(w8_nz >> 17) - 16384;
        b_s1 += ((nz - b_s1) * w8_surf_f) >> 14; b_s2 += ((b_s1 - b_s2) * w8_surf_f) >> 14;
        b_s3 += ((((int32_t)(w8_nz & 0xFFFFu) - 32768) - b_s3) * w8_surf_f) >> 14; b_s4 += ((b_s3 - b_s4) * w8_surf_f) >> 14;
        w8_swell += 15600u;
        surf = (((kt_sine(w8_swell) + 32767) >> 1) * w8_surf_amp) >> 15;
        w8_bed[0] = (((pl + d) * w8_bed_lvl) >> 15) + ((((b_s2 * surf) >> 13) * w8_bed_lvl) >> 15);
        w8_bed[1] = (((pr + d) * w8_bed_lvl) >> 15) + ((((b_s4 * surf) >> 13) * w8_bed_lvl) >> 15);
    }
    L += w8_bed[0]; R += w8_bed[1];
    /* ---- the TIDE: underwater, the top is muffled */
    w8_lp[0] += ((L - w8_lp[0]) * w8_lpk) >> 15; w8_lp[1] += ((R - w8_lp[1]) * w8_lpk) >> 15;
    L = (w8_lp[0] * w8_mud + L * (32767 - w8_mud)) >> 15; R = (w8_lp[1] * w8_mud + R * (32767 - w8_mud)) >> 15;
    /* ---- EN SI: a resonant cutoff that sweeps with the light */
    if (w8_ensi) {
        if ((w8_fc_t++ & 31u) == 0u) w8_fcf = 2 * kt_sine((uint32_t)(500 + ((kt_sine(w8_lfo2 >> 1) + 32768) >> 4)) * 48696u);
        for (k = 0; k < 2; k++) {
            int32_t in = k ? R : L, hp;
            w8_sv[k][0] = clampi(w8_sv[k][0] + ((w8_fcf * w8_sv[k][1]) >> 15), -60000, 60000);
            hp = in - w8_sv[k][0] - ((5000 * w8_sv[k][1]) >> 15);
            w8_sv[k][1] = clampi(w8_sv[k][1] + ((w8_fcf * hp) >> 15), -60000, 60000);
            if (k) R = (R + w8_sv[k][0] + w8_sv[k][1]) >> 1; else L = (L + w8_sv[k][0] + w8_sv[k][1]) >> 1;
        }
    }
    /* ---- the CURRENT: a four-stage phaser and a flanger */
    w8_lfo += (uint32_t)w8_ph_rate; w8_lfo2 += (uint32_t)w8_ph_rate * 3u / 5u;
    if (w8_ph_mix) {
        int32_t a = -16000 + ((kt_sine(w8_lfo) * 13000) >> 15), c;
        for (c = 0; c < 2; c++) {
            int32_t in = c ? R : L, st;
            for (st = 0; st < 4; st++) {
                int32_t o = ((-a * in) >> 15) + w8_apx[c][st] + ((a * w8_apy[c][st]) >> 15);
                o = clampi(o, -60000, 60000);
                w8_apx[c][st] = in; w8_apy[c][st] = o; in = o;
            }
            if (c) R = R + ((in * w8_ph_mix) >> 15); else L = L + ((in * w8_ph_mix) >> 15);
        }
    }
    if (w8_fl_depth) {
        uint32_t d = 24u + (uint32_t)((((kt_sine(w8_lfo2) + 32768) >> 1) * w8_fl_depth) >> 15), rd = (w8_fw - d) & 511u;
        int32_t a0 = w8_fl[0][rd], a1 = w8_fl[1][(rd + 37u) & 511u];
        w8_fl[0][w8_fw & 511u] = (int16_t)clamp16(L + ((a0 * w8_fl_fb) >> 15));
        w8_fl[1][w8_fw & 511u] = (int16_t)clamp16(R + ((a1 * w8_fl_fb) >> 15));
        w8_fw++;
        L = (L + a0) * 3 / 4; R = (R + a1) * 3 / 4;
    }
    /* ---- the ABYSS: a deep ping-pong echo, darker each time */
    if ((w8_dec ^= 1u) != 0u) {
        uint32_t rd = (w8_ew - (uint32_t)w8_e_d) & 8191u;
        int32_t el = w8_eb[1][rd], er = w8_eb[0][rd];
        w8_elp[0] += ((el - w8_elp[0]) * 11000) >> 15; w8_elp[1] += ((er - w8_elp[1]) * 11000) >> 15;
        w8_eo[0] = w8_elp[0]; w8_eo[1] = w8_elp[1];
        w8_eb[0][w8_ew & 8191u] = (int16_t)clamp16(((L + R) >> 2) + ((w8_elp[0] * w8_e_fb) >> 15));
        w8_eb[1][w8_ew & 8191u] = (int16_t)clamp16((w8_elp[1] * w8_e_fb) >> 15);
        w8_ew++;
    }
    L += (w8_eo[0] * w8_e_wet) >> 15; R += (w8_eo[1] * w8_e_wet) >> 15;
    *x = clamp16(L); *y = clamp16(R);
}

#elif MV_PART == 2
static const char W_TITLE[] = "CO DA", W_SUB[] = "THE SPERM WHALE POD";
static const uint8_t W_BTN[14] = {A_OCT_DN, A_OCT_UP, A_W4, A_W0, A_W2, A_W3, A_PATCH, A_SAY, A_HELP, A_SAVE, A_W5, A_W6, A_W1, A_HOLD};
static const char *const W_ACT_NAME[A_N] = {"DIVE", "RISE", "SHIMMER", "WIRING", "SWELL", "BANK", "FOCUS", "GLOW",
    "CONTROLS", "SAVED", "PULSE", "DRUMS", "DRIFT", "SUSTAIN", "CO DA!", "TOP HAT", "WHALE POV", "TEARS", "LOVE CALL", "EN SI", "SQUID", "OCTOPUS", ""};
static const uint8_t W_KNOB_P[6] = {P_SIZE, P_DENS, P_SCAT, P_DRIFT, P_SPACE, P_TONE};
static const char *const W_KNOB_NAME[6] = {"SONG", "POD", "SONAR", "CURRENT", "ABYSS", "TIDE"};
static const char *const W_HELP[10] = {"K1 SONG    K2 POD", "K3 SONAR   K4 CURRENT", "SEL ABYSS  ALG TIDE", "PRESETS: 8 OCEANS",
    "BLACK KEYS: CODA KIT", "FX EN SI   SCL TOP HAT", "ENV TEARS  LFO LOVE", "ARP SQUID  SEQ OCTOPUS", "PLAY POV   REC SUSTAIN",
    "GLO SAYS CO DA"};
static const vx_seg_t W8_CODA_SAY[] = {   /* "CO-DA": a talkbox, a long low "co", a short "da", then the echo takes it */
    {  35,  300, 1800, 2600,  30, 40, 60,   0,200, 0, 0 }, {  90,  520,  900, 2400, 255,200, 80, 210,  0, 0, 0 },
    { 560,  450,  800, 2450, 255,190, 70, 255,  0, 0, 0 }, { 100,  420,  760, 2400, 170,110, 40, 140,  0, 0, 0 },
    {  70,  300, 1700, 2600,   0,  0,  0,   0,  0, 0, 0 }, {  20,  300, 1700, 2600,  60, 60, 60,  60,170, 1,-5 },
    { 150,  760, 1220, 2500, 255,220,110, 255,  0, 1,-5 }, { 110,  700, 1150, 2450,  70, 50, 30,  50,  0, 1,-5 },
};
static int8_t w8_flag[8] = {0, 0, 0, 0, 0, 0, 0, -1};          /* TOP HAT, POV, TEARS, LOVE, EN SI, SQUID, OCTOPUS */
static int w_transpose(void) { return 0; }
static void w_note_on(wv_t *v) { v->inc = v->tinc + (v->tinc >> 4) + (v->tinc >> 6) * (uint32_t)(w8_song >> 3); }   /* blue-whale songs fall into the note */
static void w_phrase(int which) { (void)which; ap_vx_tab = W8_CODA_SAY; ap_vx_n = sizeof W8_CODA_SAY / sizeof W8_CODA_SAY[0]; ap_vx_style = 2; ap_vx_fs = 230; ap_vx_base = 43; ap_vx_harm = 0; }
static uint16_t w_bk_pattern(uint32_t b) { static const uint16_t P[6] = {0x1111, 0x0101, 0x0010, 0x0001, 0x0001, 0x2424}; return P[b % 6u]; }
static void w8_req(int type, int var) { uint32_t h = w8_rq_head; if (h - w8_rq_tail < 8u) { w8_rq[h & 7u].type = (uint8_t)type; w8_rq[h & 7u].var = (uint8_t)var; w8_rq_head = h + 1u; } }
static int w8_on(int i)                                          /* a flag, or the scene that implies it */
{
    int sc = cur_planet < 0 ? 0 : cur_planet;
    if (i == 3 && sc == 6) return 1;
    if (i == 5 && sc == 3) return 1;
    if (i == 6 && sc == 7) return 1;
    return w8_flag[i] > 0;
}
static void w_action(int i) { if (i < 7) w8_flag[i] = (int8_t)!w8_flag[i]; }
static int w_action_state(int i) { return i < 7 ? w8_on(i) : -1; }
static void w_params(void)
{
    int32_t song = S.p[P_SIZE], pod = S.p[P_DENS], sonar = S.p[P_SCAT], cur = S.p[P_DRIFT], aby = S.p[P_SPACE], tide = S.p[P_TONE];
    int sc = cur_planet < 0 ? 0 : cur_planet, surf = sc == 4;
    w8_song = song;
    w8_f1 = 260 + song * 5 + (sc == 2 ? 140 : 0) + av_dest_mod(5) * 6;
    w8_f2 = 720 + song * 9 + (sc & 3) * 90;
    w8_click_hz = 900 + sonar * 25;
    w8_tophat = w8_on(0); w8_tears = w8_on(2); w8_love = w8_on(3); w8_ensi = w8_on(4);
    w8_ph_rate = (1500 + cur * 700) * (w8_ensi ? 3 : 1); w8_ph_mix = cur * 190;
    w8_fl_depth = w8_ensi ? 360 : (cur > 64 ? (cur - 64) * 3 : 0); w8_fl_fb = w8_ensi ? 21000 : (cur > 64 ? (cur - 64) * 180 : 0);
    w8_e_d = 1400 + aby * 40; w8_e_fb = 4000 + aby * 165; w8_e_wet = 2500 + aby * 150;
    if (now_ms < 6500u) { w8_e_d = 5200; w8_e_fb = 22000; w8_e_wet = 20000; }   /* the intro: "da" rings out into the deep */
    w8_bed_lvl = 7000 + tide * 160; w8_lpk = 1400 + tide * 240 + (surf ? 6000 : 0); w8_mud = clampi(27000 - tide * 180 - (surf ? 9000 : 0), 2000, 30000);
    w8_surf_f = surf ? 14000 : 4200 + sc * 300; w8_surf_amp = surf ? 30000 : 9000 + (sc == 0 ? 6000 : 0);
    ap_bk_period = (uint32_t)(KT_FS * 60u / (4u * (70u + (uint32_t)pod / 2u)));
    ap_bk_types = 6u; ap_wv_gain = 22000; ap_hit_gain = 25000;
}

/* ---------------------------------------------------------------- the creatures, the bubbles, the chase (main side) */
#define W8N 12
typedef struct { int16_t x[W8N], y[W8N], r[W8N]; int32_t dx, dy, ux, uy; int16_t len, open, kind, hue, sleep, look, hx, hy, bx, by, ex, ey, er; } w8wh_t;
static w8wh_t w8wh[6];
static int w8nwh;
static const uint8_t W8_RS[W8N] = {24, 28, 29, 29, 27, 23, 19, 15, 11, 7, 5, 4};    /* sperm whale: the great square head */
static const uint8_t W8_RB[W8N] = {10, 13, 15, 16, 16, 15, 13, 11, 8, 6, 4, 3};     /* blue whale: long and slender */
typedef struct { uint8_t on, type, var, wh; uint16_t age; int16_t x, y; } w8o_t;
static w8o_t w8o[16];
typedef struct { int32_t x, y, vx, vy; uint16_t life, age; uint8_t type, on; } w8p_t;   /* 1/16 px */
static w8p_t w8p[64];
static uint32_t w8_t_chord, w8_t_call, w8_t_gull, w8_t_blow, w8_t_melody, w8_intro_step, w8_chord_i;
static int32_t w8_sqx = 160, w8_sqy = 150, w8_ocx = 180, w8_ocy = 80, w8_charge, w8_laser, w8_dance, w8_caught, w8_blinkw;
static int w8_open_l;
static void w8_part(int type, int32_t x, int32_t y, int32_t vx, int32_t vy, int life)
{
    int i;
    for (i = 0; i < 64; i++) if (!w8p[i].on) break;
    if (i == 64) i = (int)(m_rand() & 63u);
    w8p[i].on = 1; w8p[i].type = (uint8_t)type; w8p[i].x = x * 16; w8p[i].y = y * 16; w8p[i].vx = vx; w8p[i].vy = vy; w8p[i].life = (uint16_t)life; w8p[i].age = 0;
}
static void w8_spine(w8wh_t *w, int cx, int cy, uint32_t ang, int len, uint32_t swim)
{
    int32_t dx = kt_sine(ang + 0x40000000u), dy = kt_sine(ang);
    int k;
    const uint8_t *R = w->kind ? W8_RB : W8_RS;
    w->dx = dx; w->dy = dy;
    if (dx >= 0) { w->ux = dy; w->uy = -dx; } else { w->ux = -dy; w->uy = dx; }   /* "up" is the whale's back */
    w->len = (int16_t)len;
    for (k = 0; k < W8N; k++) {
        int32_t along = len * 2 / 5 - len * k / (W8N - 1);
        int32_t wave = (kt_sine(swim - (uint32_t)k * 0x0C000000u) * (len * k / (W8N * 11))) >> 15;
        w->x[k] = (int16_t)(cx + ((dx * along) >> 15) + ((w->ux * wave) >> 15));
        w->y[k] = (int16_t)(cy + ((dy * along) >> 15) + ((w->uy * wave) >> 15));
        w->r[k] = (int16_t)(len * R[k] / 100);
    }
    w->hx = (int16_t)(w->x[0] + ((dx * w->r[0]) >> 15)); w->hy = (int16_t)(w->y[0] + ((dy * w->r[0]) >> 15));       /* the nose */
    w->bx = (int16_t)(w->x[1] + ((w->ux * w->r[1]) >> 15)); w->by = (int16_t)(w->y[1] + ((w->uy * w->r[1]) >> 15));  /* the blowhole */
    {   int k2 = w->kind ? 2 : 3;                                                            /* the eye: oversized */
        w->ex = (int16_t)(w->x[k2] - ((w->ux * w->r[k2] * 18 / 100) >> 15)); w->ey = (int16_t)(w->y[k2] - ((w->uy * w->r[k2] * 18 / 100) >> 15));
        w->er = (int16_t)clampi(len * (w->kind ? 8 : 9) / 100, 4, 40); }
}
static void w_update(uint32_t dt)
{
    int type, var, amp, i, n, sc = cur_planet < 0 ? 0 : cur_planet;
    int lvl = clampi(mv_wv_level() + mv_vx_level() * 2, 0, 255);
    uint32_t t = now_ms;
    const kt_planet_t *P = &KT_PLANETS[sc];
    const kt_scale_t *scl = &KT_SCALES[P->scale];
    if (mv_say_at == 900u) mv_say_at = 2700u;                    /* the intro: the boom, the whale, then "CO DA" */
    if (w8_intro_step == 0 && t >= 150u) { w8_req(6, 0); w8_intro_step = 1; }
    if (w8_intro_step == 1 && t >= 700u) { w8_req(7, 2); w8_intro_step = 2; }
    if (w8_intro_step == 2 && t >= 3900u) { w8_req(5, 3); w8_intro_step = 3; }
    while (mv_take_event(&type, &var, &amp)) {                 /* every hit heard becomes something seen */
        for (i = 0; i < 16; i++) if (!w8o[i].on) break;
        if (i == 16) i = (int)(m_rand() % 16u);
        w8o[i].on = 1; w8o[i].type = (uint8_t)type; w8o[i].var = (uint8_t)var; w8o[i].age = 0; w8o[i].wh = (uint8_t)(w8nwh ? m_rand() % (uint32_t)w8nwh : 0);
        if (w8nwh) { w8o[i].x = w8wh[w8o[i].wh].hx; w8o[i].y = w8wh[w8o[i].wh].hy; }
        if ((type <= 2) && w8_on(6) && !w8_dance && !w8_laser) w8_charge += type == 1 ? 3 : 1;
        if (type == 4 && w8nwh) { int k; for (k = 0; k < 14; k++) { int rx = (int)(m_rand() % 50u), ry = (int)(m_rand() % 30u); w8_part(1, w8wh[0].bx + rx - 25, w8wh[0].by - 40 - ry, 0, 0, 1300); } }
        if (type == 5 && w8nwh) { int k; w8wh_t *w = &w8wh[w8o[i].wh]; for (k = 0; k < 5; k++) { int r1 = (int)(m_rand() % 12u), r2 = (int)(m_rand() % 9u), r3 = (int)(m_rand() % 14u); w8_part(3, w->hx + r1, w->hy, r2 - 4, -18 - r3, 2600); } }
    }
    for (i = 0; i < 16; i++) if (w8o[i].on && (w8o[i].age += (uint16_t)dt) > 1400u) w8o[i].on = 0;
    /* the ocean bed's music: a chord every few seconds, in this scene's scale */
    if (t >= w8_t_chord) {
        static const uint8_t PROG[8] = {0, 5, 3, 4, 0, 2, 5, 4};
        int deg = PROG[w8_chord_i++ & 7u], k;
        for (k = 0; k < 3; k++) {
            int dd = deg + k * 2, note = (int)P->root + 12 + scl->st[dd % scl->len] + 12 * (dd / scl->len);
            w8_bed_inc[k] = mv_inc(note + (k == 2 ? 12 : 0)); w8_bed_tgt[k] = sc == 4 ? 8000 : 10000 - k * 1500;
        }
        w8_drone_inc = mv_inc((int)P->root); w8_drone_amp = sc == 4 ? 1500 : 3000;   /* felt more than heard: the small speaker */
        w8_t_chord = t + (sc == 5 ? 9500u : 7000u);
    }
    if (t > 6000u && t >= w8_t_call) {                          /* far away: other whales */
        if (sc == 1 || sc == 0) w8_req(1, 128 + (int)(m_rand() & 3u) * 2);
        else if (sc != 4) w8_req(7, 128 + (int)(m_rand() & 7u));
        w8_t_call = t + 9000u + m_rand() % 9000u;
    }
    if (sc == 4 && t >= w8_t_gull) { w8_req(9, (int)(m_rand() & 7u)); w8_t_gull = t + 1800u + m_rand() % 4200u; }
    if (sc == 4 && t >= w8_t_blow && t > 6000u) { w8_req(4, 0); w8_t_blow = t + 11000u + m_rand() % 6000u; }
    /* the pod: how many, where, which way */
    {
        int pod = 1 + S.p[P_DENS] / 26, len;
        uint32_t sw = t * 520000u;
        n = sc == 0 || sc == 1 ? clampi(pod, 1, 5) : sc == 6 ? 2 : sc == 2 ? clampi(1 + pod / 2, 1, 3) : sc == 4 ? clampi(pod / 2, 1, 2) : 1;
        if (t < 5200u) n = 1;
        len = n >= 4 ? 70 : n == 3 ? 84 : n == 2 ? 104 : 124;
        if (sc == 5) len = 92;
        for (i = 0; i < n; i++) {
            w8wh_t *w = &w8wh[i];
            int cx, cy;
            uint32_t ang;
            w->kind = (int16_t)(sc == 2 || t < 5200u); w->hue = (int16_t)i;
            if (t < 5200u) {                                       /* the intro: a blue whale glides in out of the dark */
                cx = -60 + (int)(t * 180u / 5200u); cy = 132 + (kt_sine(t * 300000u) >> 12); ang = 0x01000000u; len = 150;
            } else if (sc == 0) {                                  /* the pod sleeps, standing upright */
                cx = 240 * (i + 1) / (n + 1) + (kt_sine(t * 90000u + (uint32_t)i * 0x31000000u) >> 12); cy = 124 + (i & 1) * 14 + (kt_sine(t * 70000u + (uint32_t)i * 0x22000000u) >> 12);
                ang = 0xC0000000u + (uint32_t)(kt_sine(t * 60000u + (uint32_t)i * 0x40000000u) << 11);
            } else if (sc == 6) {                                  /* two, face to face */
                cx = i ? 172 : 68; cy = 128 + (kt_sine(t * 160000u + (uint32_t)i * 0x60000000u) >> 11); ang = i ? 0x80000000u - 0x04000000u : 0x04000000u;
                ang += (uint32_t)(kt_sine(t * 120000u) << 12);
            } else if (sc == 3) {                                  /* diving after the squid */
                int32_t ddx = w8_sqx - 80, ddy = w8_sqy - 90;
                cx = 80 + (kt_sine(t * 110000u) >> 11); cy = 90 + (kt_sine(t * 80000u) >> 11);
                ang = ddx >= 0 ? (uint32_t)(clampi(ddy * 64 / (ddx + 1), -60, 60) << 24) : 0x80000000u - (uint32_t)(clampi(ddy * 64 / (-ddx + 1), -60, 60) << 24);
            } else if (sc == 4) {                                  /* logging at the surface */
                cx = 240 * (i + 1) / (n + 1) + (kt_sine(t * 50000u + (uint32_t)i * 0x50000000u) >> 11); cy = 114 + i * 26; ang = (i & 1) ? 0x80000000u : 0u;
                ang += (uint32_t)(kt_sine(t * 90000u) << 10);
            } else {                                               /* swimming in formation */
                cx = 120 + (kt_sine(t * 60000u + (uint32_t)i * 0x2A000000u) >> 10) + (i - n / 2) * 36; cy = 110 + (i - n / 2) * 30 + (kt_sine(t * 130000u + (uint32_t)i * 0x45000000u) >> 11);
                if (sc == 5) { cx = 120 + (kt_sine(t * 40000u) >> 10); cy = 118; }
                ang = (uint32_t)(kt_sine(t * 100000u + (uint32_t)i * 0x30000000u) << 11) + ((sc == 2 && (i & 1)) ? 0x80000000u : 0u);
            }
            if (w8_dance && i == 0) { cx = 120 + (kt_sine(t * 400000u) >> 9); cy = 118 + (kt_sine(t * 400000u + 0x40000000u) >> 10); ang = t * 400000u + 0x40000000u; }
            w8_spine(w, cx, cy, ang, len, sw + (uint32_t)i * 0x37000000u);
            w->open = (int16_t)clampi(lvl * (i == 0 || sc == 6 ? 2 : 1) + (i == (int)(w8_chord_i % (uint32_t)n) ? 20 : 0), 0, 255);
            w->sleep = (int16_t)(sc == 0 && lvl < 30 && mv_hit_level() < 40);
            w->look = (int16_t)clampi((av_high - av_low) / 3 + (av_lfo - 64) / 8, -20, 20);
        }
        w8nwh = n;
    }
    /* the squid and the octopus */
    w8_sqx = 150 + (kt_sine(t * 70000u) >> 10); w8_sqy = 160 + (kt_sine(t * 110000u + 0x30000000u) >> 11);
    if (w8_on(6)) {
        if (!w8_dance) {
            w8_ocx += ((150 + (kt_sine(t * 230000u) >> 9) + (kt_sine(t * 610000u) >> 11)) - w8_ocx) / 6;
            w8_ocy += ((80 + (kt_sine(t * 170000u + 0x50000000u) >> 9)) - w8_ocy) / 6;
            if (w8_charge >= 12 && !w8_laser) { w8_laser = 1100; w8_charge = 0; w8_req(8, 0); w8_caught = (m_rand() % 10u) < 6u + (uint32_t)S.p[P_SCAT] / 32u; }
            if (w8_laser) { w8_laser -= (int32_t)dt; if (w8_laser <= 0) { w8_laser = 0; if (w8_caught) { w8_dance = 16000; w8_t_melody = t; } } }
        } else {
            static const int8_t MEL[16] = {0, 2, 4, 4, 7, 4, 2, 0, 5, 4, 2, 4, 0, -1, 0, 2};   /* an original waltz, in the scene's scale */
            if (w8nwh) { w8_ocx = w8wh[0].x[3]; w8_ocy = w8wh[0].y[3]; }
            if (t >= w8_t_melody) {
                int m = (int)((16000 - w8_dance) / 750) & 15, d = MEL[m] < 0 ? 0 : MEL[m], note = (int)P->root + 12 + scl->st[d % scl->len] + 12 * (d / scl->len);
                mv_note_off(120); mv_note_on(note, 120, 90); w8_t_melody = t + 740u;
            }
            w8_dance -= (int32_t)dt; if (w8_dance <= 0) { w8_dance = 0; mv_note_off(120); w8_ocx = 230; }
        }
    } else { w8_dance = 0; w8_laser = 0; w8_charge = 0; }
    w8_angel = w8_dance > 0;
    /* particles: spouts, breath, tears, bubbles, hearts */
    if (w8nwh && (sc == 4 || w8_on(3)) && (m_rand() & 15u) == 0u) {
        w8wh_t *w = &w8wh[m_rand() % (uint32_t)w8nwh];
        if (w8_on(3)) w8_part(4, (w8wh[0].hx + w8wh[w8nwh - 1].hx) / 2, (w8wh[0].hy + w8wh[w8nwh - 1].hy) / 2, (int)(m_rand() % 9u) - 4, -10, 2200);
        else { int r1 = (int)(m_rand() % 13u), r2 = (int)(m_rand() % 20u); w8_part(0, w->bx, w->by, r1 - 6, -40 - r2, 900); }
    }
    if (w8nwh && (w8_on(2)) && (m_rand() & 7u) == 0u) { w8wh_t *w = &w8wh[m_rand() % (uint32_t)w8nwh]; w8_part(2, w->ex, w->ey + w->er, (int)(m_rand() % 5u) - 2, 6, 1500); }
    if (w8nwh && sc == 0 && w8wh[0].sleep && (m_rand() & 31u) == 0u) { w8wh_t *w = &w8wh[m_rand() % (uint32_t)w8nwh]; w8_part(3, w->bx, w->by, 0, -12, 3000); }
    if ((m_rand() & 31u) == 0u) { int r1 = (int)(m_rand() % 240u), r2 = (int)(m_rand() % 5u); w8_part(3, r1, 244, r2 - 2, -8 - S.p[P_TONE] / 12, 5000); }   /* the sea breathes */
    for (i = 0; i < 64; i++) {
        w8p_t *p = &w8p[i];
        if (!p->on) continue;
        p->age = (uint16_t)(p->age + dt);
        if (p->age >= p->life) { p->on = 0; continue; }
        if (p->type == 1) { p->vx = ((w8nwh ? (w8wh[0].bx << 4) : p->x) - p->x) / 12; p->vy = ((w8nwh ? (w8wh[0].by << 4) : p->y) - p->y) / 12; }   /* oxygen is drawn in */
        if (p->type == 0) p->vy += 2;                                /* the spout falls back as mist */
        if (p->type == 2) p->vy += 1;
        p->x += p->vx * (int32_t)dt / 16 + ((kt_sine(t * 300000u + (uint32_t)i * 0x9E3779B9u) * S.p[P_DRIFT]) >> 21);
        p->y += p->vy * (int32_t)dt / 16;
    }
    w8_blinkw = (int)((t / 4100u) % 7u);
    w8_open_l = lvl;
    if (t % 4100u > 130u) w8_blinkw = -1;
}
static void w_paint(void)                                       /* low-res: the sea itself, a slowly turning 4-D field */
{
    const kt_planet_t *P = &KT_PLANETS[cur_planet & 7];
    int sc = cur_planet & 7, x, y;
    uint32_t t = now_ms;
    int aby = S.p[P_SPACE], tide = S.p[P_TONE], cur = S.p[P_DRIFT];
    uint16_t top = RGB565(P->sky0[0], P->sky0[1], P->sky0[2]), bot = RGB565(P->sky1[0], P->sky1[1], P->sky1[2]);
    uint16_t neb = RGB565(P->neb[0], P->neb[1], P->neb[2]), ray = RGB565(P->gl1[0], P->gl1[1], P->gl1[2]), hi = RGB565(P->gl2[0], P->gl2[1], P->gl2[2]);
    uint32_t w4 = t * 23000u, depth = (uint32_t)clampi(256 - aby * 3 / 2 + (t < 3000u ? -120 : 0), 50, 256);
    int field = sc == 7 ? 230 : sc == 0 ? 50 : sc == 6 ? 160 : 110;
    int surface = sc == 4 ? 26 : -1;
    if (t < 5200u) { top = 0; bot = RGB565(0, 10, 30); field = 40; }
    for (y = 0; y < LH; y++) {
        uint16_t row = mix565(top, bot, (uint32_t)(y * 2 + 16));
        int wx = (kt_sine((uint32_t)y * 0x03000000u + t * (uint32_t)(40000 + cur * 2500)) * (2 + cur / 9)) >> 15;
        uint32_t ry = (uint32_t)y * 29000000u + t * 41000u;
        int32_t sy = kt_sine(ry) >> 3;
        for (x = 0; x < LW; x++) {
            uint16_t c = row;
            int X = x + wx;
            if (y < surface) {                                     /* SURFACE: the sky at dawn, the sun */
                int dx = x - 86, dy = y - 14;
                c = mix565(RGB565(40, 30, 90), RGB565(255, 150, 120), (uint32_t)(y * 9));
                if (dx * dx + dy * dy < 60) c = RGB565(255, 230, 170); else if (dx * dx + dy * dy < 120) c = mix565(c, RGB565(255, 210, 160), 140u);
                kt_frame[y * LW + x] = c; continue;
            }
            {
                int32_t f1 = kt_sine((uint32_t)X * 37000000u + t * 52000u + (uint32_t)sy * 4096u);
                int32_t f2 = kt_sine((uint32_t)(X + y) * 23000000u - t * 33000u + w4);
                int32_t f3 = kt_sine((uint32_t)(X - y) * 17000000u + (uint32_t)(kt_sine(w4 >> 1) * 3000) + t * 19000u);
                int32_t f = (f1 + f2 + f3) / 3, band = 256 - clampi((f < 0 ? -f : f) >> 6, 0, 256);
                if (sc == 6) {                                    /* LOVE: two sources, their ripples meet */
                    int ax = x - 36, ay = y - 64, bx2 = x - 84, d1 = ax * ax + ay * ay, d2 = bx2 * bx2 + ay * ay;
                    band = (kt_sine((uint32_t)d1 * 3000000u - t * 900000u) + kt_sine((uint32_t)d2 * 3000000u - t * 900000u)) >> 8;
                    band = clampi(band, 0, 256);
                }
                if (sc == 7) c = mix565(c, mix565(neb, hi, (uint32_t)((f2 + 32768) >> 8)), (uint32_t)(band * field >> 8));
                else c = mix565(c, neb, (uint32_t)(band * field >> 9));
            }
            if (sc != 0 && sc != 5) {                              /* light from above, swaying */
                int32_t rs = kt_sine((uint32_t)(x * 2 + y) * 60000000u + t * 30000u);
                if (rs > 26000 - tide * 40 && y < 90) c = add565(c, scale565(ray, (uint32_t)clampi((rs - 24000) / 40 * (90 - y) / 90, 0, 120)));
            }
            {   uint32_t h = kt_hash((uint32_t)(x * 7919) ^ (uint32_t)((y + (int)(t / 90u)) * 104729));   /* marine snow, rising */
                if ((h & 511u) < 2u) {
                    uint16_t snow = RGB565(200, 230, 255);
                    if (sc == 0 || sc == 5) {
                        static const uint16_t deep_snow[] = {RGB565(57, 142, 205), RGB565(83, 184, 165), RGB565(110, 104, 180), RGB565(60, 200, 255)};
                        snow = deep_snow[(h >> 13) & 3u];
                    }
                    c = add565(c, scale565(snow, 90u + (h >> 24) / 2u));
                }
            }
            if (surface > 0 && y < surface + 3) c = mix565(c, RGB565(200, 240, 255), (uint32_t)(80 - (y - surface) * 20));
            kt_frame[y * LW + x] = scale565(c, depth);
        }
    }
    if (w8_on(4)) {                                              /* EN SI: the sea folds into a kaleidoscope */
        for (y = 0; y < LH; y++) for (x = LW / 2; x < LW; x++) kt_frame[y * LW + x] = kt_frame[y * LW + (LW - 1 - x)];
        for (y = LH / 2; y < LH; y++) for (x = 0; x < LW; x++) kt_frame[y * LW + x] = add565(kt_frame[y * LW + x], scale565(kt_frame[(LH - 1 - y) * LW + x], 110u));
    }
}
static void w_overlay(void) { }

#elif MV_PART == 4
/* ---------------------------------------------------------------- full resolution: smooth bodies, neon, sonar */
static int w8_isqrt(int v) { int r = 0, b = 1 << 14; if (v <= 0) return 0; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return r; }
static void w8_span(int y, int x0, int x1, uint16_t c)
{
    int yy = y - ry0;
    uint16_t *p;
    if ((uint32_t)yy >= (uint32_t)rh) return;
    if (x0 < 0) x0 = 0;
    if (x1 > 239) x1 = 239;
    p = rb + yy * 240;
    for (; x0 <= x1; x0++) p[x0] = c;
}
static void w8_ell(int cx, int cy, int rx, int ry, uint16_t top, uint16_t bot)   /* a filled ellipse, lit from above */
{
    int y, y0 = cy - ry, y1 = cy + ry;
    if (rx < 1 || ry < 1 || cx + rx < 0 || cx - rx > 239) return;
    if (y0 < ry0) y0 = ry0;
    if (y1 > ry0 + rh - 1) y1 = ry0 + rh - 1;
    for (y = y0; y <= y1; y++) { int dy = y - cy, w = w8_isqrt(ry * ry - dy * dy) * rx / ry; w8_span(y, cx - w, cx + w, mix565(top, bot, (uint32_t)((dy + ry) * 128 / ry))); }
}
static void w8_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c)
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
        w8_span(y, xa, xb, c);
    }
}
static void w8_line2(int x0, int y0, int x1, int y1, uint16_t c) { line(x0, y0, x1, y1, c); line(x0 + 1, y0, x1 + 1, y1, scale565(c, 100u)); }
static void w8_polar(int cx, int cy, int r0, int depth, uint32_t rot, int sides, uint16_t c)   /* a ring shaped by the live sound */
{
    int i, px0 = 0, py0 = 0, n = 48;
    if (cy + r0 + depth < ry0 || cy - r0 - depth > ry0 + rh || r0 < 1) return;
    for (i = 0; i <= n; i++) {
        uint32_t a = rot + (uint32_t)(i % n) * (0xFFFFFFFFu / (uint32_t)n);
        int32_t rr = r0 + (sc_snap[0][(i * 128 / n) & 127] * depth) / 32768, x, y;
        if (sides) rr = rr * (28 + (kt_sine(a * (uint32_t)sides - rot * (uint32_t)sides) >> 13)) / 32;
        x = cx + ((kt_sine(a + 0x40000000u) * rr) >> 15); y = cy + ((kt_sine(a) * rr) >> 15);
        if (i) line(px0, py0, x, y, c);
        px0 = x; py0 = y;
    }
}
static uint16_t w8_neon(int i)
{
    static const uint8_t N[6][3] = {{90, 225, 255}, {60, 255, 220}, {170, 130, 255}, {255, 120, 210}, {255, 215, 100}, {150, 255, 130}};
    if (w8_on(3)) return i & 1 ? RGB565(255, 90, 120) : RGB565(255, 60, 70);
    return RGB565(N[i % 6][0], N[i % 6][1], N[i % 6][2]);
}
static void w8_eye(int cx, int cy, int r, uint16_t iris, int look, int sad, int closed, int dirx)
{
    int lk = look * r / 40, i;
    if (cy + r * 2 < ry0 || cy - r * 2 > ry0 + rh) return;
    if (closed) { for (i = -r; i < r; i++) px(cx + i, cy + (r * r - i * i) / (3 * r + 1), RGB565(200, 230, 255)); return; }
    w8_ell(cx, cy, r, r, RGB565(250, 252, 255), RGB565(190, 210, 235));
    w8_ell(cx + lk, cy + r / 6 + (sad ? r / 8 : 0), r * 64 / 100, r * 70 / 100, scale565(iris, 230u), scale565(iris, 90u));
    w8_ell(cx + lk, cy + r / 6 + (sad ? r / 8 : 0), r * 32 / 100 + w8_open_l / 90, r * 36 / 100 + w8_open_l / 90, RGB565(5, 10, 20), RGB565(0, 0, 0));
    w8_ell(cx + lk - r / 3, cy - r / 5, r / 5 + 1, r / 5 + 1, RGB565(255, 255, 255), RGB565(255, 255, 255));
    px(cx + lk + r / 4, cy + r / 3, RGB565(255, 255, 255)); px(cx + lk + r / 4 + 1, cy + r / 3, RGB565(255, 255, 255));
    if (sad) {                                                  /* the lid droops, the brow lifts toward the nose */
        w8_tri(cx - r - 1, cy - r - 1, cx + r + 1, cy - r - 1, dirx > 0 ? cx - r - 1 : cx + r + 1, cy - r / 4, RGB565(14, 18, 30));
        w8_line2(cx - r, cy - r - r / 2 + (dirx > 0 ? r / 3 : -r / 3), cx + r, cy - r - r / 2 - (dirx > 0 ? r / 3 : -r / 3), RGB565(160, 200, 255));
    } else line(cx - r, cy - r - 2, cx + r, cy - r - 4, scale565(iris, 120u));
}
static void w8_whale(const w8wh_t *w, int i)
{
    int k, sc = cur_planet & 7, love = w8_on(3);
    uint16_t neon = w8_neon(w->hue), top, bot, dim = scale565(neon, 110u);
    int ghost = w8_on(4) ? (kt_sine(w8_lfo2) >> 12) : 0;
    if (w->kind) { top = RGB565(90, 140, 190); bot = RGB565(20, 40, 80); }
    else if (love) { top = RGB565(90, 20, 36); bot = RGB565(14, 0, 6); }
    else if (sc == 0) { top = RGB565(26, 32, 46); bot = RGB565(0, 0, 0); }
    else { top = RGB565(54, 62, 82); bot = RGB565(6, 8, 14); }
    {   int ys = w->y[0], ye = ys, ks;                           /* skip this whale in strips it does not touch */
        for (ks = 0; ks < W8N; ks++) { if (w->y[ks] - w->r[ks] < ys) ys = w->y[ks] - w->r[ks]; if (w->y[ks] + w->r[ks] > ye) ye = w->y[ks] + w->r[ks]; }
        if (ye + w->len / 4 < ry0 || ys - w->len / 4 - (w8_flag[0] > 0 ? w->len / 3 : 0) > ry0 + rh) return; }
    {   /* the flukes */
        int ex = w->x[W8N - 1], ey = w->y[W8N - 1], f = w->len * 22 / 100;
        int tx = ex - (int)((w->dx * (f / 3)) >> 15), ty = ey - (int)((w->dy * (f / 3)) >> 15);
        int ux = (int)((w->ux * f) >> 15), uy = (int)((w->uy * f) >> 15), nx = ex - (int)((w->dx * (f / 7)) >> 15), ny = ey - (int)((w->dy * (f / 7)) >> 15);
        int flap = kt_sine(now_ms * 520000u + (uint32_t)i * 0x37000000u - 0x60000000u) >> 13;
        w8_tri(w->x[W8N - 2], w->y[W8N - 2], tx + ux + flap, ty + uy, nx, ny, bot);
        w8_tri(w->x[W8N - 2], w->y[W8N - 2], tx - ux + flap, ty - uy, nx, ny, bot);
        w8_line2(w->x[W8N - 2], w->y[W8N - 2], tx + ux + flap, ty + uy, neon); w8_line2(tx + ux + flap, ty + uy, nx, ny, neon);
        w8_line2(w->x[W8N - 2], w->y[W8N - 2], tx - ux + flap, ty - uy, neon); w8_line2(tx - ux + flap, ty - uy, nx, ny, neon);
    }
    for (k = W8N - 1; k >= 0; k--) w8_ell(w->x[k], w->y[k], w->r[k], w->r[k], top, bot);   /* the body, cross-section by cross-section */
    for (k = 0; k < W8N - 1; k++) {                             /* the neon rims along the back and the belly */
        int ax = w->x[k] + (int)((w->ux * w->r[k]) >> 15), ay = w->y[k] + (int)((w->uy * w->r[k]) >> 15);
        int bx = w->x[k + 1] + (int)((w->ux * w->r[k + 1]) >> 15), by = w->y[k + 1] + (int)((w->uy * w->r[k + 1]) >> 15);
        w8_line2(ax + ghost, ay, bx + ghost, by, neon);
        ax = w->x[k] - (int)((w->ux * w->r[k]) >> 15); ay = w->y[k] - (int)((w->uy * w->r[k]) >> 15);
        bx = w->x[k + 1] - (int)((w->ux * w->r[k + 1]) >> 15); by = w->y[k + 1] - (int)((w->uy * w->r[k + 1]) >> 15);
        line(ax - ghost, ay, bx - ghost, by, dim);
    }
    for (k = 1; k < W8N - 1; k += 2) {                          /* turning cross-section rings: the body is round */
        int r = w->r[k], bul = (r * kt_sine(now_ms * 260000u + (uint32_t)k * 0x1C000000u)) >> 17;
        int ax = w->x[k] + (int)((w->ux * r) >> 15), ay = w->y[k] + (int)((w->uy * r) >> 15);
        int mx = w->x[k] + (int)((w->dx * bul) >> 15), my = w->y[k] + (int)((w->dy * bul) >> 15);
        int bx = w->x[k] - (int)((w->ux * r) >> 15), by = w->y[k] - (int)((w->uy * r) >> 15);
        line(ax, ay, mx, my, scale565(neon, 70u)); line(mx, my, bx, by, scale565(neon, 70u));
    }
    {   /* the blunt nose */
        int r = w->r[0], fx = w->x[0] + (int)((w->dx * r) >> 15), fy = w->y[0] + (int)((w->dy * r) >> 15);
        int ux = (int)((w->ux * r) >> 15), uy = (int)((w->uy * r) >> 15);
        w8_line2(w->x[0] + ux, w->y[0] + uy, fx + ux * 3 / 4, fy + uy * 3 / 4, neon);
        w8_line2(fx + ux * 3 / 4, fy + uy * 3 / 4, fx - ux / 2, fy - uy / 2, neon);
    }
    {   /* the jaw: it opens to sing */
        int k2 = w->kind ? 4 : 3, r0 = w->r[0], open = w->open * w->len / 900;
        int hx = w->x[k2] - (int)((w->ux * w->r[k2] * 70 / 100) >> 15), hy = w->y[k2] - (int)((w->uy * w->r[k2] * 70 / 100) >> 15);
        int fx = w->x[0] + (int)((w->dx * r0 * 80 / 100) >> 15) - (int)((w->ux * r0 * 70 / 100) >> 15);
        int fy = w->y[0] + (int)((w->dy * r0 * 80 / 100) >> 15) - (int)((w->uy * r0 * 70 / 100) >> 15);
        int jx = fx - (int)((w->ux * open) >> 15) - (int)((w->dx * open / 3) >> 15), jy = fy - (int)((w->uy * open) >> 15) - (int)((w->dy * open / 3) >> 15);
        if (open > 1) { w8_tri(hx, hy, fx, fy, jx, jy, RGB565(70, 8, 30)); w8_tri(hx, hy, (fx + jx) / 2, (fy + jy) / 2, jx, jy, RGB565(150, 40, 70)); }
        w8_line2(hx, hy, jx, jy, RGB565(220, 230, 240));
        for (k = 1; k < 5 && !w->kind; k++) { int tx = hx + (jx - hx) * k / 5, ty = hy + (jy - hy) * k / 5; line(tx, ty, tx + (int)((w->ux * 3) >> 15), ty + (int)((w->uy * 3) >> 15), RGB565(255, 255, 255)); }
        if (w->kind) for (k = 0; k < 4; k++) line(hx + (int)((w->dx * k * 4) >> 15) - (int)((w->ux * 4) >> 15), hy - (int)((w->uy * 4) >> 15), w->x[6] - (int)((w->ux * w->r[6] * (60 - k * 10) / 100) >> 15), w->y[6] - (int)((w->uy * w->r[6] * (60 - k * 10) / 100) >> 15), scale565(neon, 60u));   /* throat pleats */
    }
    w8_eye(w->ex, w->ey, w->er, neon, w->look, w8_on(2) || sc == 5, w->sleep || (w8_blinkw == i), w->dx >= 0 ? 1 : -1);
    if (w8_on(2)) w8_ell(w->ex + (w->dx >= 0 ? -w->er / 2 : w->er / 2), w->ey + w->er + 2, 2, 3, RGB565(120, 220, 255), RGB565(40, 140, 255));
    if (w8_on(0)) {                                             /* TOP HAT: and they sing a cappella */
        int bx = w->x[1] + (int)((w->ux * (w->r[1] - 2)) >> 15), by = w->y[1] + (int)((w->uy * (w->r[1] - 2)) >> 15);
        int hw = w->len / 6, hh = w->len * 3 / 10, ux = (int)((w->ux * hh) >> 15), uy = (int)((w->uy * hh) >> 15), dx = (int)((w->dx * hw) >> 15), dy = (int)((w->dy * hw) >> 15);
        int bdx = dx * 8 / 5, bdy = dy * 8 / 5;
        w8_tri(bx - dx, by - dy, bx + dx, by + dy, bx + dx + ux, by + dy + uy, RGB565(10, 10, 14));
        w8_tri(bx - dx, by - dy, bx - dx + ux, by - dy + uy, bx + dx + ux, by + dy + uy, RGB565(10, 10, 14));
        w8_line2(bx - bdx, by - bdy, bx + bdx, by + bdy, RGB565(40, 40, 50));
        w8_line2(bx - dx + ux / 4, by - dy + uy / 4, bx + dx + ux / 4, by + dy + uy / 4, neon);
        line(bx - dx + ux, by - dy + uy, bx + dx + ux, by + dy + uy, scale565(neon, 150u));
    }
}
static void w8_squid(int cx, int cy)                            /* the giant squid: mantle, fins, eight arms, two long tentacles */
{
    int k, i;
    uint16_t neon = RGB565(255, 110, 70), body = RGB565(170, 36, 46), dark = RGB565(40, 0, 12);
    uint32_t t = now_ms;
    if (cy + 110 < ry0 || cy - 110 > ry0 + rh) return;
    for (k = 0; k < 10; k++) {
        int len = k >= 8 ? 120 : 60, px0 = cx - 16, py0 = cy, s;
        for (s = 1; s <= 8; s++) {
            uint32_t a = (uint32_t)(k * 0x07000000) + 0x60000000u + (uint32_t)(kt_sine(t * 300000u + (uint32_t)k * 0x23000000u + (uint32_t)s * 0x18000000u) << 13) * (uint32_t)s / 4u;
            int x1 = px0 + ((kt_sine(a + 0x40000000u) * len / 8) >> 15) - len / 10, y1 = py0 + ((kt_sine(a) * len / 8) >> 15) / 2;
            w8_line2(px0, py0, x1, y1, scale565(neon, (uint32_t)(230 - s * 18)));
            if (k >= 8 && s == 8) w8_ell(x1, y1, 5, 4, neon, body);
            px0 = x1; py0 = y1;
        }
    }
    for (i = 0; i < 6; i++) w8_ell(cx + i * 13, cy - i * 2, 18 - i * 2, 15 - i * 2, body, dark);   /* the mantle */
    w8_tri(cx + 62, cy - 10, cx + 84, cy - 30, cx + 82, cy + 10, body);
    w8_line2(cx + 62, cy - 10, cx + 84, cy - 30, neon); w8_line2(cx + 84, cy - 30, cx + 82, cy + 10, neon);
    w8_line2(cx - 16, cy - 15, cx + 62, cy - 22, neon);
    w8_eye(cx - 2, cy - 3, 10, RGB565(255, 200, 80), 8, 0, 0, -1);
}
static void w8_octopus(int cx, int cy, int hug)
{
    int k, s;
    uint16_t neon = RGB565(255, 90, 255), body = RGB565(140, 40, 170), dark = RGB565(30, 0, 50);
    uint32_t t = now_ms;
    if (cy + 70 < ry0 || cy - 70 > ry0 + rh) return;
    for (k = 0; k < 8; k++) {
        int px0 = cx, py0 = cy + 10, len = hug ? 70 : 54;
        uint32_t base = (uint32_t)k * 0x20000000u + (hug ? t * 300000u : 0x10000000u);
        for (s = 1; s <= 9; s++) {
            uint32_t a = base + (uint32_t)s * (hug ? 0x16000000u : 0x08000000u) + (uint32_t)(kt_sine(t * 450000u + (uint32_t)k * 0x2F000000u + (uint32_t)s * 0x10000000u) << 12);
            int x1 = px0 + ((kt_sine(a + 0x40000000u) * len / 9) >> 15), y1 = py0 + ((kt_sine(a) * len / 9) >> 15) + (hug ? 0 : 2);
            w8_line2(px0, py0, x1, y1, scale565(neon, (uint32_t)(240 - s * 16)));
            px0 = x1; py0 = y1;
        }
    }
    w8_ell(cx, cy - 8, 19, 22, body, dark);
    w8_eye(cx - 8, cy - 5, 7, RGB565(255, 240, 120), 4, 0, 0, 1);
    w8_eye(cx + 8, cy - 5, 7, RGB565(255, 240, 120), -4, 0, 0, -1);
}
static void w8_pov(void)                                         /* the whale's face, close: big eyes, a mouth that sings */
{
    int sad = w8_on(2) || (cur_planet & 7) == 5, love = w8_on(3), i;
    uint16_t neon = w8_neon(0), top = love ? RGB565(110, 24, 44) : RGB565(60, 70, 96), bot = love ? RGB565(20, 0, 8) : RGB565(4, 6, 12);
    int open = 4 + w8_open_l * 34 / 256, lk = clampi((av_high - av_low) / 3, -12, 12);
    for (i = 0; i < 3; i++) w8_polar(120, 128, 112 - i * 20, 6 + w8_open_l / 20, now_ms * (uint32_t)(40000 + i * 25000), 4 + i * 2, scale565(neon, (uint32_t)(70 + i * 30)));
    w8_ell(120, 126, 104, 92, top, bot);
    w8_ell(120, 70, 96, 40, top, mix565(top, bot, 90u));
    for (i = 0; i < 6; i++) line(30 + i * 36, 40 + (i == 0 || i == 5 ? 30 : 0), 40 + i * 32, 210, scale565(neon, 50u));   /* the geometry of the head */
    w8_line2(20, 100, 120, 34, neon); w8_line2(120, 34, 220, 100, neon);
    w8_eye(52, 124, 30, neon, lk, sad, w8_blinkw == 0, 1);
    w8_eye(188, 124, 30, neon, lk, sad, w8_blinkw == 0, -1);
    w8_ell(120, 186, 54, open, RGB565(120, 20, 50), RGB565(40, 0, 16));
    if (open > 8) w8_ell(120, 186 + open / 2, 30, open / 3 + 1, RGB565(230, 90, 120), RGB565(140, 30, 70));
    for (i = 0; i < 9; i++) w8_span(186 + open - 3, 76 + i * 10, 80 + i * 10, RGB565(250, 250, 255)), w8_span(186 + open - 2, 77 + i * 10, 79 + i * 10, RGB565(250, 250, 255));
    w8_line2(66, 186, 174, 186, neon);
    if (love) { w8_ell(40, 160, 12, 6, RGB565(255, 90, 120), RGB565(200, 40, 80)); w8_ell(200, 160, 12, 6, RGB565(255, 90, 120), RGB565(200, 40, 80)); }
    if (w8_on(0)) {
        w8_tri(80, 4, 160, 4, 160, 40, RGB565(10, 10, 14)); w8_tri(80, 4, 80, 40, 160, 40, RGB565(10, 10, 14));
        w8_span(40, 58, 182, RGB565(40, 40, 50)); w8_span(41, 58, 182, RGB565(40, 40, 50)); w8_line2(80, 32, 160, 32, neon);
    }
    {   int x, px0 = 66, py0 = 186;                              /* the song leaves the mouth as a wave */
        for (x = 0; x < 64; x++) { int xx = 66 + x * 108 / 63, yy = 186 + open + 14 + (sc_snap[0][x * 2] * (8 + open)) / 32768; if (x) line(px0, py0, xx, yy, RGB565(160, 240, 255)); px0 = xx; py0 = yy; } }
}
static void w8_glyph(int e, int v)                                /* a knob is a picture, not a number */
{
    int x0 = 132, y0 = 158, i;
    uint16_t c = RGB565(110, 230, 255), d = RGB565(30, 70, 110);
    uint32_t t = now_ms;
    if (y0 + 54 < ry0 || y0 - 4 > ry0 + rh) return;
    shade_rect(x0 - 4, y0 - 4, 108, 56, 70);
    switch (e) {
    case 0: w8_ell(x0 + 22, y0 + 24, 16, 2 + v / 8, RGB565(180, 40, 80), RGB565(60, 0, 20));       /* SONG: the mouth opens */
        for (i = 0; i < 3; i++) { int x, p0 = 0, q0 = 0; for (x = 0; x < 50; x++) { int yy = y0 + 24 + ((kt_sine((uint32_t)x * 0x08000000u - t * 900000u + (uint32_t)i * 0x30000000u) * (1 + v / 9 - i * 2)) >> 15) - 8 + i * 8; if (x) line(p0, q0, x0 + 46 + x, yy, scale565(c, (uint32_t)(240 - i * 70))); p0 = x0 + 46 + x; q0 = yy; } }
        break;
    case 1: for (i = 0; i < 1 + v / 26; i++) { int xx = x0 + 10 + i * 19, yy = y0 + 24 + ((i & 1) ? 6 : -6); w8_ell(xx, yy, 8, 5, RGB565(70, 80, 100), RGB565(10, 12, 20)); w8_tri(xx - 8, yy, xx - 14, yy - 4, xx - 14, yy + 4, RGB565(40, 50, 70)); px(xx + 4, yy, RGB565(255, 255, 255)); }   /* POD: how many */
        break;
    case 2: for (i = 0; i < 1 + v / 18; i++) { int r = 6 + i * (4 + v / 32) + (int)((t / 30u) % 6u); w8_polar(x0 + 8, y0 + 24, r, 2, 0, 0, scale565(c, (uint32_t)clampi(250 - i * 28, 40, 250))); }   /* SONAR: how far */
        break;
    case 3: for (i = 0; i < 4; i++) { int x, p0 = 0, q0 = 0; for (x = 0; x < 100; x += 2) { int yy = y0 + 8 + i * 12 + ((kt_sine((uint32_t)x * (uint32_t)(0x01000000 + v * 0x00100000) + t * (uint32_t)(200000 + v * 9000) + (uint32_t)i * 0x40000000u) * (1 + v / 14)) >> 15); if (x) line(p0, q0, x0 + x, yy, scale565(c, 200u)); p0 = x0 + x; q0 = yy; } }   /* CURRENT */
        break;
    case 4: for (i = 0; i < 48; i++) w8_span(y0 + i, x0 + 40, x0 + 60, mix565(RGB565(60, 170, 230), RGB565(0, 0, 8), (uint32_t)(i * 5)));   /* ABYSS: how deep, how long the echo */
        { int yy = y0 + 2 + v * 42 / 127; w8_ell(x0 + 50, yy, 7, 4, RGB565(90, 100, 120), RGB565(20, 20, 30)); for (i = 1; i <= v / 25; i++) w8_polar(x0 + 50, yy, 9 + i * 7, 0, 0, 0, scale565(c, (uint32_t)(200 / i))); }
        break;
    default: { int x, p0 = 0, q0 = 0, hgt = 2 + v / 7; for (x = 0; x < 100; x += 2) { int yy = y0 + 30 - ((kt_sine((uint32_t)x * 0x03000000u + t * 300000u) + 32768) * hgt >> 16); if (x) line(p0, q0, x0 + x, yy, c); p0 = x0 + x; q0 = yy; }   /* TIDE */
        for (i = 0; i < v / 16; i++) { int bx = x0 + 6 + (i * 37) % 92, by = y0 + 46 - (int)((t / 20u + (uint32_t)i * 13u) % 14u); w8_polar(bx, by, 2 + (i & 1), 0, 0, 0, d); } }
        break;
    }
}
static void w_vec(void)
{
    int i, sc = cur_planet & 7;
    uint16_t neon = w8_neon(0);
    if (warp == 2) return;
    {   /* the song as a wave: in the deep a line of light, on the surface the surface itself */
        int x, p0 = 0, q0 = 0, yb = sc == 4 ? 54 : 214, amp = sc == 4 ? 10 : 6 + w8_open_l / 12;
        for (x = 0; x < 128; x++) { int xx = x * 240 / 127, yy = yb + (sc_snap[0][x] * amp) / 32768 + (sc == 4 ? (kt_sine((uint32_t)x * 0x04000000u + now_ms * 200000u) >> 13) : 0); if (x) w8_line2(p0, q0, xx, yy, sc == 4 ? RGB565(220, 245, 255) : scale565(neon, 150u)); p0 = xx; q0 = yy; }
    }
    if (sc == 4) for (i = 0; i < 5; i++) {                      /* the gull choir */
        int gx = (int)((now_ms / (30u + (uint32_t)i * 7u) + (uint32_t)i * 53u) % 280u) - 20, gy = 18 + i * 6 + (kt_sine(now_ms * 90000u + (uint32_t)i * 0x33000000u) >> 13);
        int f = kt_sine(now_ms * (uint32_t)(900000 + i * 70000)) >> 13;
        line(gx - 8, gy - f, gx, gy, RGB565(250, 250, 255)); line(gx, gy, gx + 8, gy - f, RGB565(250, 250, 255));
    }
    if (w8_on(5)) w8_squid(w8_sqx, w8_sqy);
    if (w8_flag[1] > 0 && now_ms > 5200u) w8_pov();
    else for (i = w8nwh - 1; i >= 0; i--) w8_whale(&w8wh[i], i);
    if (w8_on(6)) {
        if (w8_laser && w8nwh) {                                /* the codas tighten into a beam */
            int hx = w8wh[0].hx, hy = w8wh[0].hy, k, p0 = hx, q0 = hy, dx = w8_ocx - hx, dy = w8_ocy - hy;
            for (k = 1; k <= 48; k++) { int off = (sc_snap[0][(k * 2) & 127] * 6) / 32768, xx = hx + dx * k / 48 - dy * off / 120, yy = hy + dy * k / 48 + dx * off / 120; w8_line2(p0, q0, xx, yy, RGB565(255, 120, 255)); line(p0, q0 + 1, xx, yy + 1, RGB565(255, 255, 255)); p0 = xx; q0 = yy; }
        }
        w8_octopus(w8_ocx, w8_ocy, w8_dance > 0);
        if (!w8_dance && w8nwh) for (i = 0; i < w8_charge; i++) w8_polar(w8wh[0].hx, w8wh[0].hy, 4 + i * 3, 1, (uint32_t)i * 0x10000000u, 0, scale565(RGB565(255, 120, 255), (uint32_t)(80 + i * 12)));
    }
    if (w8_on(3) && w8nwh >= 2) vscope_xy(120, 110, 26, RGB565(255, 120, 150));   /* LOVE: their two songs, L against R */
    for (i = 0; i < 16; i++) {                                  /* every hit, seen */
        w8o_t *o = &w8o[i];
        uint32_t a = 256u - (uint32_t)o->age * 256u / 1400u;
        int r = o->age / 7;
        uint16_t c = scale565(neon, a);
        if (!o->on) continue;
        switch (o->type) {
        case 0: w8_polar(o->x, o->y, 3 + r / 2, 3, now_ms * 3000u, w8_on(4) ? 6 : 0, c); break;
        case 1: w8_polar(o->x, o->y, 3 + r / 2, 4, 0, w8_on(4) ? 6 : 0, c); { int k; for (k = 0; k < 5; k++) w8_ell(o->x + (int)((w8wh[o->wh].dx * (r / 3 + k * 6)) >> 15), o->y + (int)((w8wh[o->wh].dy * (r / 3 + k * 6)) >> 15), 2, 2, c, c); } break;
        case 2: { int k; for (k = 0; k < 6; k++) w8_polar(o->x + (int)((w8wh[o->wh].dx * (k * 9 + r / 4)) >> 15), o->y + (int)((w8wh[o->wh].dy * (k * 9 + r / 4)) >> 15), 2 + k, 1, 0, 0, scale565(c, (uint32_t)(250 - k * 30))); } break;
        case 3: case 7: w8_polar(o->x, o->y, 4 + r, 10 + S.p[P_SCAT] / 10, now_ms * 9000u, w8_on(4) ? 6 : 0, c); if (r > 24) w8_polar(o->x, o->y, r - 20, 6, 0, 0, scale565(c, 120u)); break;
        case 6: w8_polar(120, 128, 10 + r, 18, 0, 0, scale565(RGB565(60, 140, 255), a)); break;
        case 8: break;
        case 9: text(96 + (o->var & 7) * 14, 26 - o->age / 60, &FONT_S, "~", scale565(RGB565(255, 255, 255), a), a); break;
        default: break;
        }
    }
    for (i = 0; i < 64; i++) {                                  /* bubbles shaped by the sound, breath, tears, hearts */
        w8p_t *p = &w8p[i];
        int x, y, a;
        if (!p->on) continue;
        x = p->x >> 4; y = p->y >> 4; a = 256 - p->age * 256 / p->life;
        if (y < ry0 - 12 || y > ry0 + rh + 12) continue;
        switch (p->type) {
        case 0: pxadd(x, y, scale565(RGB565(230, 240, 255), (uint32_t)a)); pxadd(x + 1, y, scale565(RGB565(230, 240, 255), (uint32_t)a / 2u)); break;
        case 1: w8_polar(x, y, 2, 0, 0, 0, scale565(RGB565(90, 200, 255), (uint32_t)a)); break;
        case 2: w8_ell(x, y, 2, 3, RGB565(150, 230, 255), RGB565(40, 140, 255)); break;
        case 3: w8_polar(x, y, 3 + (i % 4), 1 + (i % 3), (uint32_t)i << 26, 0, scale565(RGB565(170, 230, 255), (uint32_t)(a * 3 / 4))); pxadd(x - 1, y - 1, RGB565(120, 140, 160)); break;
        default: w8_ell(x - 2, y, 3, 3, RGB565(255, 80, 120), RGB565(200, 20, 70)); w8_ell(x + 2, y, 3, 3, RGB565(255, 80, 120), RGB565(200, 20, 70)); w8_tri(x - 5, y + 1, x + 5, y + 1, x, y + 7, RGB565(210, 30, 80)); break;
        }
    }
    if (w8_on(4)) text(196, 8, &FONT_S, "EN SI", RGB565(255, 140, 255), 230);
    if (popup_p >= 100 && popup_p < 106 && now_ms < popup_until && !help_on) w8_glyph(popup_p - 100, S.p[W_KNOB_P[popup_p - 100]]);
}
#endif
