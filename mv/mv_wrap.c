/* SPDX-License-Identifier: GPL-3.0-only */
/* One instrument, exactly as it is (its own ktea.c and engine), plus the entry the launcher calls. */
#include "ktea.c"
#include "mv_app.h"
#ifdef LCD_IDLE
static void mv_idle_thunk(void) { LCD_IDLE(); }
#define MV_IDLE mv_idle_thunk
#else
#define MV_IDLE 0
#endif
const mv_app_t MV_APP_SYM = { app_main, app_audio, MV_IDLE };
