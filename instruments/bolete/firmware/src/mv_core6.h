/* SPDX-License-Identifier: GPL-3.0-only */
/* ==================================================================================================================
 * MV-CORE-6: the shared base of the Multiverse instruments (identical in every project). Each instrument's own
 * character lives in its world.h; this file only carries what they all have, done once:
 *   - a formant singer that sings the instrument's name at power-on (each world gives its phrase, voice style, register);
 *   - a live oscilloscope feed (the real stereo output, decimated) for each world's own scope drawing;
 *   - black-key triggers: a press fires the world's sound at once, and while held it repeats in a varied 16-step
 *     pattern on an audio-rate clock; every hit heard is reported to the picture;
 *   - a six-voice synth layer played by the white keys and MIDI, rendered by the world's own voice function;
 *   - control dispatch: every button and knob goes through the world's own map (SAVE and HOME stay put).
 * Included three times: MV_PART 1 (audio side, before kt_audio), 2 (main-side helpers), 3 (dispatch), 4 (full-res
 * vector drawing, before kt_render). Integer only, no allocation, nothing in the audio path waits.
 * ================================================================================================================== */
#if MV_PART == 1
/* ---------------------------------------------------------------- audio side */
#define NWV 6
typedef struct { uint8_t on, note, key, vel; uint32_t inc, tinc, t; int32_t amp, tgt; uint32_t ph[4]; int32_t z[6]; } wv_t;
static wv_t wv[NWV];
#define NHIT 8
typedef struct { uint8_t on, type, var; uint32_t t, ph, ph2, inc, inc2; int32_t env, z1, z2, z3, z4; } wh_t;
static wh_t wh[NHIT];
typedef struct { uint8_t type, var, amp; } whev_t;
static whev_t whev[32];
static volatile uint32_t whev_head;
static volatile uint32_t ap_bk_mask, ap_bk_period = 5512u, ap_bk_shot, ap_bk_shot_k, ap_bk_types = 6u;
static volatile uint16_t ap_bk_pat[11];
static uint32_t a_bk_shot_seen, a_bk_clock, a_bk_step, a_hrng = 0x6D2B79F5u;
static int16_t sc_ring[2][512];
static volatile uint32_t sc_w;
static uint32_t sc_div;
static volatile int32_t ap_wv_gain = 20000, ap_hit_gain = 22000;
static volatile int32_t ao_wv_env, ao_hit_env;
static uint32_t a_hrand(void) { a_hrng ^= a_hrng << 13; a_hrng ^= a_hrng >> 17; a_hrng ^= a_hrng << 5; return a_hrng; }

/* the world's own sound (world.h, MV_PART 1) */
static void w_voice(wv_t *v, int32_t *l, int32_t *r);
static void w_hit_init(wh_t *h);
static void w_hit(wh_t *h, int32_t *l, int32_t *r);
static void w_fx(int32_t *x, int32_t *y);

/* ---- the singer: a carrier through three gliding formant band-passes (from Maradonna's vocoder), per-world style */
typedef struct { uint16_t ms, f1, f2, f3; uint8_t a1, a2, a3, voiced, noise, syl; int8_t st; } vx_seg_t;
static const vx_seg_t *volatile ap_vx_tab;
static volatile uint32_t ap_vx_n, ap_say, ap_vx_root = 60, ap_vx_style, ap_vx_harm, ap_vx_fs = 256, ap_vx_base = 60;
static const vx_seg_t *vx_tab;
static int vx_n, vx_seg = -1;
static uint32_t a_say_seen, vx_t, vx_seg_end, vx_ph0, vx_ph1, vx_ph2, vx_ph3, vx_ph4, vx_inc, vx_vib, vx_noise = 0x9E3779B9u, vx_style, vx_harm, vx_crush;
static int32_t vx_f[3], vx_fa[3], vx_amp, vx_nz, vx_lo[3], vx_bp[3], vx_env_f, vx_bf[3], vx_hold;
static volatile int32_t ao_vx_env, ao_vx_syl = -1;
static volatile uint32_t ao_vx_count;
static const int32_t VX_Q[3] = {5200, 3300, 2600};
static uint32_t mv_inc(int note)                                /* phase increment per sample for a MIDI note */
{
    int n = clampi(note, 12, 120) - 60, oct = 0;
    uint32_t inc;
    while (n > 24) { n -= 12; oct++; }
    while (n < -48) { n += 12; oct--; }
    inc = (uint32_t)(((uint64_t)25480013u * KT_SEMI_Q16[60 + clampi(n, -60, 60)]) >> 16);
    return oct > 0 ? inc << oct : inc;
}
static uint32_t vx_inc_for(int st) { return mv_inc((int)ap_vx_base + (int)(ap_vx_root % 12u) + st); }
static void vx_block(uint32_t m)
{
    const vx_seg_t *s;
    int k;
    if (ap_say != a_say_seen && ap_vx_tab) {
        a_say_seen = ap_say;
        vx_tab = ap_vx_tab; vx_n = (int)ap_vx_n; vx_style = ap_vx_style; vx_harm = ap_vx_harm;
        vx_seg = 0; vx_t = 0; vx_seg_end = (uint32_t)vx_tab[0].ms * 441u / 10u;
        vx_inc = vx_inc_for(vx_tab[0].st);
        for (k = 0; k < 3; k++) { vx_f[k] = (int32_t)(&vx_tab[0].f1)[k] * (int32_t)ap_vx_fs >> 8; vx_fa[k] = 0; vx_lo[k] = vx_bp[k] = 0; }
        vx_amp = 0; vx_nz = 0; vx_vib = 0;
        ao_vx_count++;
    }
    if (vx_seg < 0) return;
    vx_t += m;
    while (vx_seg >= 0 && vx_t >= vx_seg_end) {
        if (++vx_seg >= vx_n) { vx_seg = -1; break; }
        vx_seg_end += (uint32_t)vx_tab[vx_seg].ms * 441u / 10u;
        if (vx_style == 2) vx_inc = vx_inc_for(vx_tab[vx_seg].st);          /* robot: the pitch jumps */
    }
    if (vx_seg < 0) { ao_vx_syl = -1; return; }
    s = &vx_tab[vx_seg];
    for (k = 0; k < 3; k++) {
        int32_t tf = (int32_t)(&s->f1)[k] * (int32_t)ap_vx_fs >> 8, ta = (int32_t)(&s->a1)[k] << 7;
        vx_f[k] += (tf - vx_f[k]) >> (vx_style == 2 ? 2 : 4);
        vx_fa[k] += (ta - vx_fa[k]) >> 3;
        vx_bf[k] = 2 * kt_sine((uint32_t)clampi(vx_f[k], 80, 4200) * 48696u);
    }
    vx_amp += (((int32_t)s->voiced << 7) - vx_amp) >> 3;
    vx_nz += (((int32_t)s->noise << 7) - vx_nz) >> 2;
    if (vx_style != 2) {
        uint32_t tgt = vx_inc_for(s->st);
        vx_inc = (uint32_t)((int32_t)vx_inc + (((int32_t)tgt - (int32_t)vx_inc) >> (vx_style == 4 ? 6 : 4)));   /* howl: slow glide */
    }
    ao_vx_syl = s->syl;
}
static void vx_sample(int32_t *l, int32_t *r)                  /* adds the singer (only while singing) */
{
    int32_t car, carR, nz, k, inc, sl = 0, sr = 0, mid;
    vx_vib += vx_style == 4 ? 520000u : 584000u;
    inc = (int32_t)vx_inc;
    if (vx_style == 4 || vx_seg >= vx_n - 2) inc += (int32_t)(((int64_t)inc * kt_sine(vx_vib)) >> (vx_style == 4 ? 19 : 21));
    vx_ph0 += (uint32_t)inc; vx_ph1 += (uint32_t)inc + ((uint32_t)inc >> 1); vx_ph2 += ((uint32_t)inc << 1) + ((uint32_t)inc >> 8); vx_ph3 += (uint32_t)inc << 1;
    switch (vx_style) {
    case 1:  car = (int32_t)(vx_ph0 >> 17) - 16384 + (((int32_t)(vx_ph1 >> 18) - 8192) >> 1); carR = (int32_t)((vx_ph0 + 0x30000000u) >> 17) - 16384; break;   /* saw choir */
    case 2:  car = vx_ph0 < 0x80000000u ? 9000 : -9000; carR = vx_ph3 < 0x80000000u ? 4000 : -4000; carR += car; break;                                     /* robot square */
    case 3:  car = (int32_t)((vx_ph0 >> 31) ? ~vx_ph0 : vx_ph0) >> 16; car = car - 16384; carR = car; break;                                               /* breathy triangle */
    case 4:  car = kt_sine(vx_ph0) >> 1; car += kt_sine(vx_ph3) >> 3; carR = kt_sine(vx_ph0 + (1u << 27)) >> 1; break;                                   /* howl sine */
    case 5:  car = vx_ph0 < 0x60000000u ? 9000 : -5000; carR = car; break;                                                                                  /* crushed pulse */
    default: car = (vx_ph0 < 0x40000000u ? 9000 : -3000) + (vx_ph1 < 0x80000000u ? 1400 : -1400); carR = (vx_ph0 < 0x40000000u ? 9000 : -3000) + (vx_ph2 < 0x60000000u ? 1500 : -900); break;
    }
    if (vx_style == 0) { int32_t rm = kt_sine(vx_ph0 * 3u + vx_vib * 40u); car = (car * (16384 + (rm >> 1))) >> 15; carR = (carR * (16384 - (rm >> 1))) >> 15; }  /* ring squawk */
    if (vx_harm) { vx_ph4 += (uint32_t)inc + ((uint32_t)inc >> 2); carR += vx_style == 4 ? kt_sine(vx_ph4) >> 1 : (vx_ph4 < 0x40000000u ? 9000 : -3000); }
    car = (car * vx_amp) >> 15; carR = (carR * vx_amp) >> 15;
    vx_noise ^= vx_noise << 13; vx_noise ^= vx_noise >> 17; vx_noise ^= vx_noise << 5;
    nz = (((int32_t)(vx_noise >> 17) - 16384) * vx_nz) >> 15;
    if (vx_style == 3) nz += (((int32_t)(vx_noise >> 18) - 8192) * vx_amp) >> 16;      /* the breath under the voice */
    car += nz; carR += nz;
    mid = (car + carR) >> 1;
    for (k = 0; k < 3; k++) {
        int32_t hi, b, f = vx_bf[k];
        vx_lo[k] = clampi(vx_lo[k] + ((f * vx_bp[k]) >> 15), -60000, 60000);
        hi = mid - vx_lo[k] - ((VX_Q[k] * vx_bp[k]) >> 15);
        vx_bp[k] = clampi(vx_bp[k] + ((f * hi) >> 15), -60000, 60000);
        b = ((vx_bp[k] * vx_fa[k]) >> 15) * VX_Q[k] >> 15;
        sl += b; sr += b;
    }
    sl += (car - mid) >> 2; sr += (carR - mid) >> 2;
    sl = clamp16(sl * 2); sr = clamp16(sr * 2);
    if (vx_style == 5) { if ((vx_crush++ & 3u) == 0u) vx_hold = sl; sl = sr = (vx_hold >> 10) << 10; }   /* 6-bit, 11 kHz */
    {   int32_t a = sl < 0 ? -sl : sl; vx_env_f = a > vx_env_f ? a : vx_env_f - (vx_env_f >> 9) - 1; if (vx_env_f < 0) vx_env_f = 0; }
    *l += sl; *r += sr;
}

/* ---- black-key hits */
static void mv_hit_start(uint32_t type, uint32_t var)
{
    uint32_t i, k = 0, best = 0;
    for (i = 0; i < NHIT; i++) { if (!wh[i].on) { k = i; break; } if (wh[i].t > best) { best = wh[i].t; k = i; } }
    wh[k].on = 1; wh[k].type = (uint8_t)type; wh[k].var = (uint8_t)var; wh[k].t = 0; wh[k].ph = wh[k].ph2 = 0;
    wh[k].env = 32767; wh[k].z1 = wh[k].z2 = wh[k].z3 = wh[k].z4 = 0;
    w_hit_init(&wh[k]);
    { uint32_t h = whev_head; whev[h & 31u].type = (uint8_t)type; whev[h & 31u].var = (uint8_t)var; whev[h & 31u].amp = 200; whev_head = h + 1u; }
}
static void mv_bk_fire_key(uint32_t bk) { mv_hit_start(bk % ap_bk_types, bk / ap_bk_types + (a_hrand() & 3u) * 2u); }
static void mv_block(uint32_t m)                                /* once per audio block */
{
    if (ap_bk_shot != a_bk_shot_seen) { a_bk_shot_seen = ap_bk_shot; mv_bk_fire_key(ap_bk_shot_k); }
    vx_block(m);
}
static void mv_sample(int32_t *x, int32_t *y)                   /* once per sample, after the scene effect */
{
    int32_t l = 0, r = 0, hl = 0, hr = 0, i;
    if (ap_bk_mask && ++a_bk_clock >= ap_bk_period) {             /* the 16th-note clock of the held black keys */
        uint32_t mask = ap_bk_mask, b;
        a_bk_clock = 0; a_bk_step = (a_bk_step + 1u) & 15u;
        for (b = 0; b < 11u; b++) if ((mask >> b & 1u) && (ap_bk_pat[b] >> a_bk_step & 1u)) mv_bk_fire_key(b);
    }
    for (i = 0; i < NWV; i++) if (wv[i].on || wv[i].amp) w_voice(&wv[i], &l, &r);
    for (i = 0; i < NHIT; i++) if (wh[i].on) { w_hit(&wh[i], &hl, &hr); wh[i].t++; }
    l = (l * ap_wv_gain) >> 15; r = (r * ap_wv_gain) >> 15;
    hl = (hl * ap_hit_gain) >> 15; hr = (hr * ap_hit_gain) >> 15;
    { int32_t a = (l < 0 ? -l : l), b = (hl < 0 ? -hl : hl);
      ao_wv_env = a > ao_wv_env ? a : ao_wv_env - (ao_wv_env >> 10);
      ao_hit_env = b > ao_hit_env ? b : ao_hit_env - (ao_hit_env >> 10); }
    l += hl; r += hr;
    if (vx_seg >= 0) vx_sample(&l, &r);
    *x = clamp16(*x + l); *y = clamp16(*y + r);
    w_fx(x, y);
}
static void mv_scope_push(int32_t x, int32_t y)                 /* the real output, every second sample */
{
    if (++sc_div & 1u) return;
    { uint32_t w = sc_w; sc_ring[0][w & 511u] = (int16_t)x; sc_ring[1][w & 511u] = (int16_t)y; sc_w = w + 1u; }
}
static void mv_block_end(void) { ao_vx_env = vx_env_f; }

#elif MV_PART == 2
/* ---------------------------------------------------------------- main side: helpers for the worlds */
enum { A_OCT_DN, A_OCT_UP, A_SHIMMER, A_PATCH, A_SWELL, A_BANK, A_LENS, A_BLOOM, A_HELP, A_SAVE, A_PULSE, A_DRUMS, A_AUTO, A_HOLD,
       A_SAY, A_W0, A_W1, A_W2, A_W3, A_W4, A_W5, A_W6, A_W7, A_N };
static int16_t sc_snap[2][128];                                  /* this frame's scope, aligned to a rising zero crossing */
static uint32_t mv_say_at = 900u, mv_bk_held;
static uint32_t mv_ev_tail;
static int key_black(int k) { int s = (k + 5) % 12; return s == 1 || s == 3 || s == 6 || s == 8 || s == 10; }
static int key_white_index(int k) { int i, n = 0; for (i = 0; i < k; i++) n += !key_black(i); return n; }
static int key_black_index(int k) { int i, n = 0; for (i = 0; i < k; i++) n += key_black(i); return n; }
static void mv_scope_take(void)
{
    uint32_t w = sc_w, s = w - 128u - 200u, i, best = s;
    for (i = 0; i < 200u; i++) {                                   /* a rising zero crossing in the older part: a steady trace */
        int32_t a = sc_ring[0][(s + i) & 511u], b = sc_ring[0][(s + i + 1u) & 511u];
        if (a < 0 && b >= 0) { best = s + i; break; }
    }
    for (i = 0; i < 128u; i++) { sc_snap[0][i] = sc_ring[0][(best + i) & 511u]; sc_snap[1][i] = sc_ring[1][(best + i) & 511u]; }
}
static int mv_take_event(int *type, int *var, int *amp)
{
    if (mv_ev_tail == whev_head) return 0;
    if (whev_head - mv_ev_tail > 32u) mv_ev_tail = whev_head - 32u;
    *type = whev[mv_ev_tail & 31u].type; *var = whev[mv_ev_tail & 31u].var; *amp = whev[mv_ev_tail & 31u].amp; mv_ev_tail++;
    return 1;
}
static int mv_wv_level(void) { return clampi(ao_wv_env >> 7, 0, 255); }
static int mv_hit_level(void) { return clampi(ao_hit_env >> 7, 0, 255); }
static int mv_vx_level(void) { return clampi(ao_vx_env >> 7, 0, 255); }
static void mv_note_on(int note, int key, int vel);
static void mv_note_off(int key);

#elif MV_PART == 3
/* ---------------------------------------------------------------- main side: notes, the name, controls */
static void mv_note_on(int note, int key, int vel)
{
    int i, k = -1;
    uint32_t oldest = 0;
    for (i = 0; i < NWV; i++) if (!wv[i].on && wv[i].amp < 64) { k = i; break; }
    if (k < 0) for (i = 0; i < NWV; i++) if (wv[i].t >= oldest) { oldest = wv[i].t; k = i; }
    wv[k].note = (uint8_t)note; wv[k].key = (uint8_t)key; wv[k].vel = (uint8_t)vel;
    wv[k].tinc = mv_inc(note + w_transpose());
    if (!wv[k].amp) { wv[k].inc = wv[k].tinc; wv[k].ph[0] = wv[k].ph[1] = wv[k].ph[2] = wv[k].ph[3] = 0; { int z; for (z = 0; z < 6; z++) wv[k].z[z] = 0; } }
    wv[k].t = 0;
    w_note_on(&wv[k]);
    wv[k].tgt = 8000 + vel * 190;
    wv[k].on = 1;
}
static void mv_note_off(int key) { int i; for (i = 0; i < NWV; i++) if (wv[i].on == 1 && wv[i].key == key) { if (S.hold) wv[i].on = 2; else { wv[i].on = 0; wv[i].tgt = 0; } } }
static void mv_sing(int which)
{
    ap_vx_root = KT_PLANETS[cur_planet < 0 ? 0 : cur_planet].root;
    w_phrase(which);
    ap_say++;
}
static int mv_key(int k, int down)                              /* 1: handled here (a black key) */
{
    if (!key_black(k)) return 0;
    {
        uint32_t b = (uint32_t)key_black_index(k), bit = 1u << b;
        if (down) {
            ap_bk_pat[b] = (uint16_t)(w_bk_pattern(b) ^ (m_rand() & m_rand() & m_rand() & 0xFFFFu));
            if (!ap_bk_pat[b]) ap_bk_pat[b] = 0x1111u;
            ap_bk_shot_k = b; ap_bk_shot++;
            mv_bk_held |= bit;
        } else if (!S.hold) mv_bk_held &= ~bit;
        ap_bk_mask = mv_bk_held;
    }
    return 1;
}
static void mv_do(int a)
{
    int i;
    switch (a) {
    case A_OCT_DN: if (S.octave > -2) S.octave--; break;
    case A_OCT_UP: if (S.octave < 2) S.octave++; break;
    case A_SHIMMER: S.shimmer ^= 1u; break;
    case A_PATCH: av_edit ^= 1u; popup(21); return;
    case A_SWELL: S.swell ^= 1u; break;
    case A_BANK: S.pal = (uint8_t)((S.pal + 1u) & 3u); glut_build(cur_planet); break;
    case A_LENS: if (av_edit) { av_focus = (uint8_t)((av_focus + 1u) % 6u); popup(21); return; } S.lens = (uint8_t)((S.lens + 1u) % 3u); break;
    case A_BLOOM: ap_bloom++; flash_until = now_ms + 700u; break;
    case A_HELP: help_on ^= 1; return;
    case A_SAVE: save_req = 1; break;
    case A_PULSE: S.pulse ^= 1u; break;
    case A_DRUMS: S.perc ^= 1u; break;
    case A_AUTO: S.autoplay ^= 1u; if (!S.autoplay) for (i = 0; i < NSEED; i++) if (sm[i].autos) seed_stop(i); break;
    case A_HOLD: S.hold ^= 1u;
        if (!S.hold) { for (i = 0; i < NSEED; i++) if (sm[i].latched) seed_stop(i); for (i = 0; i < NWV; i++) if (wv[i].on == 2) { wv[i].on = 0; wv[i].tgt = 0; } mv_bk_held = 0; ap_bk_mask = 0; }
        break;
    case A_SAY: mv_sing(0); break;
    default: if (a >= A_W0 && a < A_N) w_action(a - A_W0); break;
    }
    popup(200 + a);
}
static int mv_state(int a)                                      /* 1: lit */
{
    switch (a) {
    case A_SHIMMER: return S.shimmer; case A_PATCH: return av_edit; case A_SWELL: return S.swell; case A_PULSE: return S.pulse;
    case A_DRUMS: return S.perc; case A_AUTO: return S.autoplay; case A_HOLD: return S.hold; case A_BLOOM: return now_ms < flash_until;
    case A_HELP: return help_on; case A_SAY: return vx_seg >= 0;
    case A_OCT_DN: return S.octave < 0; case A_OCT_UP: return S.octave > 0;
    default: return a >= A_W0 && a < A_N ? w_action_state(a - A_W0) > 0 : 0;
    }
}
static int mv_toggles(int a)                                    /* shows ON/OFF in its label */
{
    if (a == A_SHIMMER || a == A_SWELL || a == A_PULSE || a == A_DRUMS || a == A_AUTO || a == A_HOLD || a == A_PATCH) return 1;
    return a >= A_W0 && a < A_N && w_action_state(a - A_W0) >= 0;
}
static void mv_button(int b) { if (b >= 0 && b < 14) mv_do(W_BTN[b]); }
static void mv_encoder(int e, int steps)
{
    int p = W_KNOB_P[e];
    S.p[p] = (uint8_t)clampi(S.p[p] + steps * 3, 0, 127);
    popup(100 + e);
}
static void mv_update(uint32_t dt)
{
    if (mv_say_at && now_ms >= mv_say_at && !warp) { mv_say_at = 0; mv_sing(0); }
    mv_scope_take();
    w_update(dt);
}
static char mv_lbl[24];
static const char *mv_param_name(int p) { int e; for (e = 0; e < 6; e++) if (W_KNOB_P[e] == p) return W_KNOB_NAME[e]; return P_NAME[p]; }
static void mv_popup_label(int p, const char **nm, int *v)
{
    if (p >= 200) {
        int a = p - 200, n = 0; const char *s = W_ACT_NAME[a], *t = 0;
        while (s[n] && n < 16) { mv_lbl[n] = s[n]; n++; }
        if (a == A_OCT_DN || a == A_OCT_UP) { mv_lbl[n++] = ' '; mv_lbl[n++] = S.octave < 0 ? '-' : '+'; mv_lbl[n++] = (char)('0' + (S.octave < 0 ? -S.octave : S.octave)); }
        else if (mv_toggles(a)) t = mv_state(a) ? " ON" : " OFF";
        while (t && *t && n < 23) mv_lbl[n++] = *t++;
        mv_lbl[n] = 0; *nm = mv_lbl;
    } else { int e = p - 100; *nm = W_KNOB_NAME[e];
#ifdef W_KNOB_GLYPH
        *v = -1;                                                 /* this world draws the knob as a picture (w_vec) */
#else
        *v = S.p[W_KNOB_P[e]];
#endif
    }
}
KT_API void kt_action(int a) { if (a >= 0 && a < A_N) mv_do(a); }
KT_API void kt_say(void) { mv_sing(0); }
KT_API int kt_btn_action(int b) { return b >= 0 && b < 14 ? (int)W_BTN[b] : -1; }
KT_API int kt_knob_param(int e) { return e >= 0 && e < 6 ? (int)W_KNOB_P[e] : -1; }
KT_API const char *kt_ctl_name(int i)                           /* 0..13 buttons, 14..19 knobs, 20 title, 21 subtitle, 22.. help */
{
    if (i >= 0 && i < 14) return W_ACT_NAME[W_BTN[i]];
    if (i >= 14 && i < 20) return W_KNOB_NAME[i - 14];
    if (i == 20) return W_TITLE;
    if (i == 21) return W_SUB;
    if (i >= 22 && i < 32) return W_HELP[i - 22];
    if (i >= 100 && i < 100 + A_N) return W_ACT_NAME[i - 100];
    return "";
}
KT_API uint32_t kt_visual_say(void) { return (uint32_t)mv_vx_level(); }
KT_API uint32_t kt_visual_say_count(void) { return ao_vx_count; }
KT_API uint32_t kt_visual_hits(void) { return whev_head; }
KT_API uint32_t kt_visual_voice_level(void) { return (uint32_t)mv_wv_level(); }

#elif MV_PART == 4
/* ---------------------------------------------------------------- full-resolution drawing helpers (inside kt_render) */
static void vline(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c, int add)
{
    int32_t dx = x1 - x0, dy = y1 - y0, n = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy), i;
    if (n == 0) n = 1;
    for (i = 0; i <= n; i++) { int32_t x = x0 + dx * i / n, y = y0 + dy * i / n; if (add) pxadd(x, y, c); else px(x, y, c); }
}
static void vscope_line(int32_t x0, int32_t y0, int32_t w, int32_t h, int ch, uint16_t c, int thick)   /* a waveform across a box */
{
    int i; int32_t px0 = x0, py0 = y0 + h / 2;
    for (i = 0; i < 128; i++) {
        int32_t x = x0 + i * w / 127, y = y0 + h / 2 - (sc_snap[ch][i] * (h / 2)) / 32768;
        if (i) { vline(px0, py0, x, y, c, 1); if (thick) vline(px0, py0 + 1, x, y + 1, c, 1); }
        px0 = x; py0 = y;
    }
}
static void vscope_xy(int32_t cx, int32_t cy, int32_t r, uint16_t c)  /* L against R: a Lissajous figure */
{
    int i; int32_t px0 = cx, py0 = cy;
    for (i = 0; i < 128; i++) {
        int32_t x = cx + (sc_snap[0][i] * r) / 32768, y = cy - (sc_snap[1][i] * r) / 32768;
        if (i) vline(px0, py0, x, y, c, 1);
        px0 = x; py0 = y;
    }
}
static void vscope_polar(int32_t cx, int32_t cy, int32_t r0, int32_t depth, uint32_t rot, uint16_t c)   /* wrapped around a circle */
{
    int i; int32_t px0 = 0, py0 = 0, fx = 0, fy = 0;
    for (i = 0; i <= 128; i++) {
        uint32_t a = rot + ((uint32_t)(i & 127) << 25);
        int32_t rr = r0 + (sc_snap[0][i & 127] * depth) / 32768;
        int32_t x = cx + ((kt_sine(a + 0x40000000u) * rr) >> 15), y = cy + ((kt_sine(a) * rr) >> 15);
        if (i) vline(px0, py0, x, y, c, 1); else { fx = x; fy = y; }
        px0 = x; py0 = y;
    }
    (void)fx; (void)fy;
}
#endif
