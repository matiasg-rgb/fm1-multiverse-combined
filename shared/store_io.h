/* SPDX-License-Identifier: GPL-3.0-only */
/* The store's read/write layer, moved out of platform.c unchanged (Cycle 5) so tests/persist_test.c runs the very same
 * code over a simulated flash. Needs flash_ok, st_read, fl_erase4k, fl_write, fm1_wdt_feed and store.h. */
#pragma once
MVS uint32_t crc32(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu, k;
    while (n--) {
        c ^= *p++;
        for (k = 0; k < 8u; k++)
            c = c & 1u ? (c >> 1) ^ 0xEDB88320u : c >> 1;
    }
    return ~c;
}
MVS int area_load(uint32_t at, uint32_t max, uint32_t magic, void *p, uint32_t n)   /* reads straight into p */
{
    uint32_t h[3];
    if (!flash_ok || n > max || st_read(at, h, sizeof h) || h[0] != magic || h[1] != n || st_read(at + sizeof h, p, n))
        return -1;
    return crc32(p, n) == h[2] ? 0 : -1;
}
MVS int area_save(uint32_t at, uint32_t sectors, uint32_t magic, const void *p, uint32_t n)   /* p in RAM */
{
    uint32_t h[3] = {magic, n, 0}, k, took;
    int rc;
    if (!flash_ok || n > sectors * 0x1000u - sizeof h)
        return -1;
    h[2] = crc32(p, n);
    for (k = 0; k < sectors; k++) {
        fm1_wdt_feed();                         /* (~50 ms an erase) */
        if ((rc = fl_erase4k(at + k * 0x1000u, &took)) != 0)
            return rc;
    }
    if ((rc = fl_write(at + sizeof h, p, n)) != 0)
        return rc;
    return fl_write(at, (const uint8_t *)h, sizeof h);   /* the header last: a cut save stays invalid */
}
/* one sector each, up to SECTOR_MAX bytes; 0: done. A load that fails leaves p as it was (a copy first) */
MVS int sector_load(uint32_t at, void *p, uint32_t n)
{
    static uint8_t buf[SECTOR_MAX];
    if (n > sizeof buf || area_load(at, SECTOR_MAX, STORE_MAGIC, buf, n))
        return -1;
    memcpy(p, buf, n);
    return 0;
}
/* FM-1 Multiverse combined build: each instrument keeps its own settings and two patch blobs, in three sectors of the
 * slots area (0x97000..0xB6FFF), so no instrument ever reads or overwrites another's saves. */
extern uint32_t mv_cur;                         /* the running instrument (launcher.c) */
#define MV_SECT(k) (SLOTS_AT + (mv_cur * 3u + (k)) * 0x1000u)
MVS int settings_load(void *p, uint32_t n) { return sector_load(MV_SECT(0u), p, n); }
MVS int settings_save(const void *p, uint32_t n) { return area_save(MV_SECT(0u), 1u, STORE_MAGIC, p, n); }
MVS int blob_load(uint32_t i, void *p, uint32_t n) { return i < 2u ? sector_load(MV_SECT(1u + i), p, n) : -1; }
MVS int blob_save(uint32_t i, const void *p, uint32_t n) { return i < 2u ? area_save(MV_SECT(1u + i), 1u, STORE_MAGIC, p, n) : -1; }
/* slot i: SLOT_SECT sectors, up to SLOT_MAX bytes. slot_load reads straight into p (no buffer that big): on -1 p holds
 * rubbish, start afresh */
#define SLOT_MAGIC 0x544F4C53u                  /* "SLOT" */
MVS int slot_load(uint32_t i, void *p, uint32_t n) { (void)i; (void)p; (void)n; return -1; }   /* (combined build: the slots hold the instruments' saves) */
MVS int slot_save(uint32_t i, const void *p, uint32_t n) { (void)i; (void)p; (void)n; return -1; }
