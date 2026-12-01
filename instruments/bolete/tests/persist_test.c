/* SPDX-License-Identifier: GPL-3.0-only */
/* Cycle 5: the patch matrix in flash (ABI v3), tested on the very code the firmware runs: firmware/src/store_io.h
 * (moved out of platform.c unchanged) and firmware/src/mv_persist.h, over a simulated NOR flash (erase -> 0xFF, a
 * write can only clear bits) that can lose power after any number of byte operations, or flip bits at rest.
 *   cc -O1 -Ifirmware/hal -Ifirmware/src -Ifirmware/gen -I../engine -o build/host/persist_test tests/persist_test.c */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define KT_API
#include "../../engine/ktea_engine.c"
#include "store.h"

/* ---- the simulated flash: only the store's window (settings + blobs) is backed */
#define FBASE BLOBS_AT
#define FSIZE (SETTINGS_AT + 0x1000u - BLOBS_AT)
static uint8_t flash[FSIZE];
static long budget = -1;                         /* byte operations left before the power goes (-1: never) */
static int cut;
static uint8_t flash_ok = 1;
static void fm1_wdt_feed(void) {}
static int op(void) { if (budget < 0) return 1; if (budget == 0) { cut = 1; return 0; } budget--; return 1; }
static int st_read(uint32_t off, void *dst, uint32_t n) { if (off < FBASE || off + n > FBASE + FSIZE) return -1; memcpy(dst, flash + off - FBASE, n); return 0; }
static int fl_erase4k(uint32_t off, uint32_t *took) { uint32_t i; (void)took; if (off < FBASE || off + 0x1000u > FBASE + FSIZE) return -1;
    for (i = 0; i < 0x1000u; i++) { if (!op()) return -5; flash[off - FBASE + i] = 0xFF; } return 0; }
static int fl_write(uint32_t off, const uint8_t *p, uint32_t n) { uint32_t i; if (off < FBASE || off + n > FBASE + FSIZE) return -1;
    for (i = 0; i < n; i++) { if (!op()) return -5; flash[off - FBASE + i] &= p[i]; } return 0; }
#include "store_io.h"
#include "mv_persist.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static void boot(void) { kt_init(777); }         /* a power cycle: the engine starts from its defaults */
static void edit(uint32_t seed)                  /* change every route of every scene to something seed-specific */
{
    int s, b, i;
    for (s = 0; s < AV_SCENES; s++) for (b = 0; b < AV_BANKS; b++) for (i = 0; i < AV_SLOTS; i++) {
        uint32_t h = kt_hash(seed * 977u + (uint32_t)(s * 97 + b * 13 + i));
        kt_mod_set_scene(s, b, i, 0, (int)(h % AV_NSRC)); kt_mod_set_scene(s, b, i, 1, (int)((h >> 8) % AV_NDST));
        kt_mod_set_scene(s, b, i, 2, (int)((h >> 16) % 127u) - 63); kt_mod_set_scene(s, b, i, 3, (int)((h >> 24) % 128u));
    }
}
static uint32_t matrix_sum(void) { av_persist_t r; kt_patch_export(&r, 0); return r.sum; }

int main(void)
{
    int k, i; uint32_t want[400], defaults, prev, now; long total;
    memset(flash, 0xFF, sizeof flash);
    printf("record %d bytes, store magic %08X\n", kt_patch_record_size(), STORE_MAGIC);

    /* 1. a fresh device (or one with only a v2 settings save): no record, the defaults stay, settings untouched */
    boot(); defaults = matrix_sum();
    { kt_settings_t set; kt_get_settings(&set); set.p[0] = 99; CHECK(settings_save(&set, sizeof set) == 0, "v2 settings save");
      boot(); CHECK(mv_patch_boot() == -1, "fresh: no record expected"); CHECK(matrix_sum() == defaults, "fresh: defaults kept");
      CHECK(settings_load(&set, sizeof set) == 0 && set.p[0] == 99 && set.ver == 2, "v2 settings still load next to v3"); }

    /* 2. save, power cycle, load: identical; then 300 more saves alternate A/B, each loads back exactly */
    for (k = 0; k < 300; k++) {
        edit((uint32_t)k + 1u); want[k] = matrix_sum();
        CHECK(mv_patch_save() == 0, "save %d", k);
        boot(); CHECK(mv_patch_boot() == 0 && matrix_sum() == want[k], "round trip %d", k);
        CHECK(mv_patch_slot == (k & 1), "save %d went to blob %d, expected the other one", k, mv_patch_slot);
    }
    printf("round trips: 300 saves, seq %u, newest in blob %d\n", mv_patch_seq, mv_patch_slot);

    /* 3. power cuts: at every 97th byte operation through a whole save (erase 4096 + record + header), the device
     * must boot with either the previous record or the new one, never anything else and never the defaults */
    { long ops; budget = -1; edit(9001u); prev = matrix_sum(); mv_patch_save(); boot(); mv_patch_boot();
      budget = 1L << 30; edit(9002u); mv_patch_save(); ops = (1L << 30) - budget; budget = -1;   /* measure one save */
      boot(); mv_patch_boot(); prev = matrix_sum();
      total = 0;
      for (i = 0; i < ops + 50; i += 7) {
          uint8_t snap[FSIZE]; uint32_t seq0 = mv_patch_seq; int slot0 = mv_patch_slot, r;
          memcpy(snap, flash, sizeof flash);
          edit(20000u + (uint32_t)i); now = matrix_sum();
          budget = i; cut = 0; r = mv_patch_save(); budget = -1;
          boot(); mv_patch_boot();
          CHECK(matrix_sum() == prev || (matrix_sum() == now && !cut && r == 0) || (matrix_sum() == now && cut),
                "cut after %d ops: neither the old nor the new matrix", i);
          CHECK(matrix_sum() != defaults, "cut after %d ops: fell back to the defaults", i);
          total++;
          memcpy(flash, snap, sizeof flash); mv_patch_seq = seq0; mv_patch_slot = slot0; boot(); mv_patch_boot();   /* undo */
      }
      printf("power cuts: %ld points across a %ld-operation save, every boot had the old or the new matrix\n", total, ops); }

    /* 4. bit rot: flip random bits in the newest blob; the other blob's (older) record must load instead */
    { int bad = 0, t; boot(); mv_patch_boot(); edit(31337u); mv_patch_save(); prev = matrix_sum(); edit(31338u); mv_patch_save(); now = matrix_sum();
      int newest = mv_patch_slot; uint32_t seq0 = mv_patch_seq;
      for (t = 0; t < 200; t++) {
          uint8_t snap[FSIZE]; uint32_t at = BLOBS_AT + (uint32_t)newest * 0x1000u - FBASE, off = (uint32_t)(rand() % (12 + (int)sizeof(av_persist_t)));
          memcpy(snap, flash, sizeof flash); flash[at + off] ^= (uint8_t)(1u << (rand() & 7));
          boot(); mv_patch_boot(); if (matrix_sum() != prev) bad++;
          memcpy(flash, snap, sizeof flash); mv_patch_slot = newest; mv_patch_seq = seq0;
      }
      CHECK(bad == 0, "bit rot: %d of 200 flips did not fall back to the older record", bad);
      printf("bit rot: %d of 200 single-bit flips in the newest record fell back to the older good record\n", 200 - bad);
      boot(); CHECK(mv_patch_boot() == 0 && matrix_sum() == now, "intact again"); }

    /* 5. both blobs ruined: the defaults, never garbage */
    { uint8_t snap[FSIZE]; memcpy(snap, flash, sizeof flash);
      flash[BLOBS_AT - FBASE + 40] ^= 1; flash[BLOBS_AT + 0x1000u - FBASE + 40] ^= 1;
      boot(); CHECK(mv_patch_boot() == -1 && matrix_sum() == defaults, "both bad: defaults"); memcpy(flash, snap, sizeof flash); }

    /* 6. a record that passes the CRC but is out of range, or another instrument's, or another magic: refused */
    { av_persist_t r; int t;
      kt_patch_export(&r, 5u); r.e[3][2][1].dest = 200; r.sum = av_persist_sum(&r); CHECK(kt_patch_import(&r) == -1, "out-of-range dest accepted");
      kt_patch_export(&r, 5u); r.profile = (uint8_t)(KT_PROFILE % 6 + 1); r.sum = av_persist_sum(&r); CHECK(kt_patch_import(&r) == -1, "another instrument's record accepted");
      kt_patch_export(&r, 5u); r.ver = 2; r.sum = av_persist_sum(&r); CHECK(kt_patch_import(&r) == -1, "wrong version accepted");
      { uint8_t snap[FSIZE]; uint32_t h[3]; memcpy(snap, flash, sizeof flash);
        for (t = 0; t < 2; t++) { st_read(BLOBS_AT + (uint32_t)t * 0x1000u, h, 12); h[0] ^= 0x01000000u; memcpy(flash + BLOBS_AT + (uint32_t)t * 0x1000u - FBASE, h, 4); }
        boot(); CHECK(mv_patch_boot() == -1, "another magic accepted"); memcpy(flash, snap, sizeof flash); } }

    /* 7. sequence wrap: 0xFFFFFFFF then 0 still picks the newer */
    { boot(); mv_patch_seq = 0xFFFFFFFEu; edit(5u); mv_patch_save(); edit(6u); now = matrix_sum(); mv_patch_save();
      boot(); CHECK(mv_patch_boot() == 0 && matrix_sum() == now && mv_patch_seq == 0u, "sequence wrap"); }

    printf(fails ? "FAIL persist (%d)\n" : "PASS persist\n", fails);
    return fails != 0;
}
