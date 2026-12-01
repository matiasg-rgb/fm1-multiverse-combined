/* SPDX-License-Identifier: GPL-3.0-only */
/* Cycle 5: the patch matrix on the FM-1's flash (ABI v3). Blobs 0 and 1 hold the record in turn (A/B):
 *   boot: read both, keep each that passes the store's CRC32 *and* kt_patch_valid(), take the newer sequence;
 *   save: write the next sequence number into the blob that does NOT hold the newest good record.
 * A power cut during a save can only spoil the blob being written; the other one still loads. The v2 settings
 * sector is untouched by this, so a v2 save from Cycle 4 keeps loading, with the default matrix.
 * Needs: blob_load/blob_save (store_io.h) and the engine's kt_patch_* (av_patch_matrix.h). */
#pragma once
#define MV_PATCH_BLOB_A 0u
#define MV_PATCH_BLOB_B 1u
static uint32_t mv_patch_seq;                   /* the newest good record's sequence (0: none yet) */
static int mv_patch_slot = -1;                  /* which blob holds it (-1: none) */
static av_persist_t mv_patch_buf;
static int mv_patch_read(uint32_t blob, uint32_t *seq)   /* 1: a good record, now in mv_patch_buf */
{
    if (blob_load(blob, &mv_patch_buf, sizeof mv_patch_buf) != 0 || !kt_patch_valid(&mv_patch_buf)) return 0;
    *seq = mv_patch_buf.seq;
    return 1;
}
static int mv_patch_boot(void)                  /* 0: a saved matrix is loaded; -1: none, the defaults stay */
{
    uint32_t sa = 0, sb = 0;
    int a = mv_patch_read(MV_PATCH_BLOB_A, &sa), b = mv_patch_read(MV_PATCH_BLOB_B, &sb), pick;
    if (!a && !b) { mv_patch_seq = 0; mv_patch_slot = -1; return -1; }
    pick = (a && b) ? ((int32_t)(sb - sa) > 0 ? 1 : 0) : (b ? 1 : 0);
    if (!mv_patch_read(pick ? MV_PATCH_BLOB_B : MV_PATCH_BLOB_A, &mv_patch_seq)) return -1;   /* (re-read the winner) */
    mv_patch_slot = pick;
    return kt_patch_import(&mv_patch_buf);
}
static int mv_patch_save(void)                  /* 0: saved; on any failure the previous good record still stands */
{
    int to = mv_patch_slot == 0 ? 1 : 0, rc;
    kt_patch_export(&mv_patch_buf, mv_patch_seq + 1u);
    rc = blob_save(to ? MV_PATCH_BLOB_B : MV_PATCH_BLOB_A, &mv_patch_buf, sizeof mv_patch_buf);
    if (rc == 0) { mv_patch_seq++; mv_patch_slot = to; }
    return rc;
}
