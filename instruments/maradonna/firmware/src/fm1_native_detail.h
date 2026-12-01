/* SPDX-License-Identifier: GPL-3.0-only */
#include "fm1_texture.h"

static FM1Texture detail_voice;
static volatile unsigned detail_amount;
static volatile unsigned detail_signal;
static unsigned detail_samples;

KT_API int kt_detail_amount(void) { return (int)detail_amount; }
KT_API int kt_detail_level(void) { return (int)detail_signal; }
KT_API void kt_detail_set(int amount)
{
    detail_amount=(unsigned)(amount<0 ? 0 : amount>127 ? 127 : amount);
}

static void detail_reset(void)
{
    fmtx_init(&detail_voice, DETAIL_VOICE, KT_FS);
    detail_amount=detail_signal=detail_samples=0;
}

static inline void detail_mix(int32_t *left, int32_t *right)
{
    if(!detail_amount && !detail_voice.gain){
        if(detail_signal) detail_signal=0;
        return;
    }
    fmtx_mix(&detail_voice,detail_amount,left,right);
    if((++detail_samples&127u)==0) detail_signal=(unsigned)fmtx_level(&detail_voice);
}
