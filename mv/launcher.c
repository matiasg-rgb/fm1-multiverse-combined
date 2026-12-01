/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 Multiverse: several instruments in one firmware. At power-on a short picker lists them; press an
 * instrument's key (or turn a knob and press PLAY), or wait and the last one starts by itself. To change,
 * switch the FM-1 off and on. Each instrument runs exactly as its own firmware does: its RAM is its own
 * (overlaid, app.ld), its settings and patches have their own sectors (store_io.h), and the platform under it
 * is Dinghy / Felucca's (Leo Kuroshita, Hügelton Instruments; zvenson), shared. */
#define MVS
#define STORE_MAGIC 0x314C564Du                 /* "MVL1": the launcher's own setting (which instrument was last) */
#define CV_MAX (240u * 120u)
static void mv_lcd_idle(void);
#define LCD_IDLE mv_lcd_idle
#include "mv_list.h"                            /* MV_COUNT, MV_TITLE, MV_LIST(X) and APP_NAME (generated) */
#include "platform.c"
#include "mv_app.h"

#define X(id, name, colour) extern const mv_app_t mv_app_##id;
MV_LIST(X)
#undef X
#define X(id, name, colour) &mv_app_##id,
static const mv_app_t *const MV_APPS[] = { MV_LIST(X) };
#undef X
#define X(id, name, colour) name,
static const char *const MV_NAMES[] = { MV_LIST(X) };
#undef X
#define X(id, name, colour) (uint16_t)(colour),
static const uint16_t MV_COLOURS[] = { MV_LIST(X) };
#undef X

uint32_t mv_cur;                                /* store_io.h: whose sectors the settings and patches use */
static const mv_app_t *volatile mv_run;

static void app_audio(int32_t *out, uint32_t n)
{
    const mv_app_t *a = mv_run;
    if (a)
        a->audio(out, n);
}
static void mv_lcd_idle(void)
{
    const mv_app_t *a = mv_run;
    if (a && a->idle)
        a->idle();
}

typedef struct { uint32_t ver, sel; } mv_pick_t;

static void mv_draw(uint32_t sel, int32_t secs)
{
    char b[24];
    uint32_t i, y0 = MV_COUNT > 8u ? 58u : 64u, dy = MV_COUNT > 9u ? 15u : MV_COUNT > 8u ? 17u : 18u;
    draw_text_box(0, 14, 240, &FONT_S, "FM-1 MULTIVERSE", RGB(240, 196, 120), 1);
    draw_text_box(0, 34, 240, &FONT_S, MV_TITLE, RGB(150, 150, 170), 1);
    for (i = 0; i < MV_COUNT; i++) {
        const char *s = MV_NAMES[i];
        uint32_t k = 0;
        b[k++] = i == sel ? '>' : ' ';
        b[k++] = ' ';
        if (i >= 9u) { b[k++] = (char)('0' + (i + 1u) / 10u); b[k++] = (char)('0' + (i + 1u) % 10u); }
        else b[k++] = (char)('1' + i);
        b[k++] = ' ';
        while (*s && k < sizeof b - 1u) b[k++] = *s++;
        b[k] = 0;
        draw_text_box(20, y0 + i * dy, 200, &FONT_S, b, i == sel ? MV_COLOURS[i] : RGB(110, 110, 120), 0);
    }
    if (secs >= 0) {
        b[0] = 'S'; b[1] = 'T'; b[2] = 'A'; b[3] = 'R'; b[4] = 'T'; b[5] = 'S'; b[6] = ' '; b[7] = 'I'; b[8] = 'N';
        b[9] = ' '; b[10] = (char)('0' + secs); b[11] = 0;
        draw_text_box(0, 212, 240, &FONT_S, b, RGB(150, 150, 170), 1);
    } else {
        draw_text_box(0, 212, 240, &FONT_S, "KEY OR PLAY TO START", RGB(150, 150, 170), 1);
    }
}

static void app_main(void)
{
    mv_pick_t pk;
    uint32_t sel = 0, k, b, prev_keys, t_end, moved = 0, go = 0;
    int32_t secs = -2, e;
    if (sector_load(SETTINGS_AT, &pk, sizeof pk) == 0 && pk.ver == 1u && pk.sel < MV_COUNT)
        sel = pk.sel;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    (void)fm1_input_edges(0);
    for (k = 0; k < 7u; k++) (void)fm1_enc_take(k);
    prev_keys = fm1_in.notes;
    t_end = fm1_ms + 4000u;
    while (!go) {
        int32_t s = moved ? -1 : (int32_t)((t_end - fm1_ms + 999u) / 1000u);
        platform_poll();
        if (!moved && (int32_t)(t_end - fm1_ms) <= 0)
            break;
        if (s != secs) { secs = s; mv_draw(sel, secs); }
        {
            uint32_t keys = fm1_in.notes, down = keys & ~prev_keys;
            prev_keys = keys;
            for (k = 0; k < MV_COUNT; k++)
                if (down >> k & 1u) { sel = k; go = 1; }
        }
        b = fm1_input_edges(0);
        if (b & (1u << BTN_PLAY)) go = 1;
        for (k = 0; k < 7u; k++) {
            if ((e = fm1_enc_take(k)) != 0) {
                sel = (sel + MV_COUNT + (e > 0 ? 1u : MV_COUNT - 1u)) % MV_COUNT;
                moved = 1; secs = -2;
            }
        }
        if (b & (1u << BTN_OCT_UP)) { sel = (sel + 1u) % MV_COUNT; moved = 1; secs = -2; }
        if (b & (1u << BTN_OCT_DOWN)) { sel = (sel + MV_COUNT - 1u) % MV_COUNT; moved = 1; secs = -2; }
    }
    mv_draw(sel, -1);
    if (!(sector_load(SETTINGS_AT, &pk, sizeof pk) == 0 && pk.ver == 1u && pk.sel == sel)) {
        pk.ver = 1u; pk.sel = sel;
        (void)area_save(SETTINGS_AT, 1u, STORE_MAGIC, &pk, sizeof pk);
    }
    for (t_end = fm1_ms + 2000u; fm1_in.notes && (int32_t)(t_end - fm1_ms) > 0;)
        platform_poll();                        /* let go of the key that picked: the instrument starts clean */
    (void)fm1_input_edges(0);
    for (k = 0; k < 7u; k++) (void)fm1_enc_take(k);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    mv_cur = sel;
    mv_run = MV_APPS[sel];
    MV_APPS[sel]->main();
    for (;;)
        platform_poll();
}
