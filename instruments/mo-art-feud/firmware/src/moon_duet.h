/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef MOON_DUET_H
#define MOON_DUET_H

#include "fm1_texture.h"

enum { MOON_DUET_DEPTH = 114 };
typedef struct {
    FM1Texture lead;
    FM1Texture answer;
    volatile uint32_t amount;
    volatile uint32_t levels;
} MoonDuet;

static inline void moon_duet_init(MoonDuet *duet, uint32_t rate)
{
    fmtx_init(&duet->lead, TX_HOWL, rate);
    fmtx_init(&duet->answer, TX_HOWL, rate);
    duet->answer.breath = 0u - 0x2b000000u;
    for (unsigned i = 0; i < 3; i++) {
        duet->answer.step[i] = (duet->answer.step[i] / 16u) * 13u;
    }
    duet->amount = 0;
    duet->levels = 0;
}

static inline void moon_duet_mix(MoonDuet *duet, int32_t *out, uint32_t frames)
{
    const unsigned amount = duet->amount;
    if (!amount && !duet->lead.gain && !duet->answer.gain) {
        if (duet->levels) duet->levels = 0;
        return;
    }
    for (uint32_t frame = 0; frame < frames; frame++) {
        int32_t lead_l = 0, lead_r = 0, answer_l = 0, answer_r = 0;
        fmtx_mix(&duet->lead, amount, &lead_l, &lead_r);
        fmtx_mix(&duet->answer, amount * 3u / 4u, &answer_l, &answer_r);
        out[2u * frame] = fmtx_blend(out[2u * frame], lead_l + (answer_r >> 1));
        out[2u * frame + 1u] = fmtx_blend(out[2u * frame + 1u], (lead_r >> 1) + answer_l);
    }
    const unsigned lead = duet->lead.gain ? (unsigned)fmtx_level(&duet->lead) : 0;
    const unsigned answer = duet->answer.gain ? (unsigned)fmtx_level(&duet->answer) : 0;
    duet->levels = lead | (answer << 8);
}

/* The caller snapshots levels once per frame before rendering the first strip. */
static inline void moon_duet_draw(uint16_t *buf, unsigned top, unsigned rows,
                                 unsigned scene, unsigned levels, int byte_swapped)
{
    static const uint8_t colors[2][3] = {{30, 46, 14}, {25, 44, 29}};
    for (unsigned side = 0; side < 2; side++) {
        const unsigned level = (levels >> (8u * side)) & 127u;
        for (unsigned i = 0; i < 5; i++) {
            const unsigned x = (side ? 198u : 19u) + i * 5u;
            const unsigned y = 54u + side * 10u + i * (4u - i) * 2u + scene % 3u;
            if (y < top || y - top >= rows) continue;
            uint16_t *pixel = &buf[(y - top) * 240u + x];
            uint16_t rgb = *pixel;
            if (byte_swapped) rgb = (uint16_t)((rgb >> 8) | (rgb << 8));
            const unsigned blend = (i == 2u ? 82u : 44u) + level;
            const unsigned r = ((rgb >> 11) * (256u - blend) + colors[side][0] * blend + 128u) >> 8;
            const unsigned g = (((rgb >> 5) & 63u) * (256u - blend) + colors[side][1] * blend + 128u) >> 8;
            const unsigned b = ((rgb & 31u) * (256u - blend) + colors[side][2] * blend + 128u) >> 8;
            rgb = (uint16_t)((r << 11) | (g << 5) | b);
            *pixel = byte_swapped ? (uint16_t)((rgb >> 8) | (rgb << 8)) : rgb;
        }
    }
}

#endif
