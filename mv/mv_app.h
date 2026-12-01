/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 Multiverse combined build: what each instrument hands the launcher. Every instrument is its own
 * translation unit, compiled from its unchanged ktea.c and engine; only the launcher owns the platform. */
#pragma once
#include <stdint.h>
typedef struct {
    void (*main)(void);                         /* the instrument's app_main: never returns */
    void (*audio)(int32_t *out, uint32_t n);    /* its app_audio (the audio interrupt) */
    void (*idle)(void);                         /* its LCD_IDLE, or 0 */
} mv_app_t;
