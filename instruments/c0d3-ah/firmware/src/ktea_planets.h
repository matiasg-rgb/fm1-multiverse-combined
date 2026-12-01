/* SPDX-License-Identifier: GPL-3.0-only */
/* K-Tea: the planets. Each is a sound recipe, a scale, a palette and a geometry.
 * Adding a planet costs a few hundred bytes: the sound is generated when you travel there. */
#pragma once
#include <stdint.h>

enum { KIND_KTEA, KIND_CRYSTAL, KIND_AMBER, KIND_MOSS, KIND_TIDE, KIND_EMBER, KIND_AURORA, KIND_NEBULA };
enum { TEX_SOFT, TEX_FACET, TEX_BANDS, TEX_MOSS, TEX_OCEAN, TEX_LAVA, TEX_ICE, TEX_SWIRL };

typedef struct { uint8_t len; int8_t st[7]; } kt_scale_t;
static const kt_scale_t KT_SCALES[] = {
    {5, {0, 2, 4, 7, 9}},              /* 0 major pentatonic */
    {7, {0, 2, 4, 6, 7, 9, 11}},       /* 1 lydian */
    {7, {0, 2, 3, 5, 7, 9, 10}},       /* 2 dorian */
    {7, {0, 2, 4, 5, 7, 9, 10}},       /* 3 mixolydian */
    {7, {0, 2, 3, 5, 7, 8, 10}},       /* 4 aeolian */
    {7, {0, 1, 3, 5, 7, 8, 10}},       /* 5 phrygian */
    {7, {0, 2, 4, 5, 7, 9, 11}},       /* 6 ionian */
    {5, {0, 3, 5, 7, 10}},             /* 7 minor pentatonic */
};

typedef struct {
    const char *name, *mood;
    uint8_t root;                      /* MIDI note of the lowest key's degree */
    uint8_t scale, kind, tex;
    uint8_t sides;                     /* seed polygon: 0 circle, 3.. sides; 7 draws a star */
    uint8_t ring;                      /* planetary ring */
    int8_t wind_x, wind_y;             /* particle drift, 1/16 px per frame (low-res) */
    uint8_t trail;                     /* glow memory, 200..250: higher = longer trails */
    uint8_t spin;                      /* planet rotation speed */
    uint8_t sky0[3], sky1[3], neb[3];  /* sky top, sky bottom, nebula */
    uint8_t pl0[3], pl1[3], pl2[3];    /* planet: dark, mid, light */
    uint8_t gl0[3], gl1[3], gl2[3];    /* glow: low, mid, high pitch */
    uint8_t def[6];                    /* size, density, scatter, drift, space, tone */
} kt_planet_t;

/* Each pigeon is a complete voice / scale / motion / colour theme.
 * Name strings are intentionally short enough for the FM-1 screen. */
/* Co Da: eight oceans. name, mood, root, scale, kind, tex, sides, ring, wind x/y, trail, spin,
 * sky top, sky bottom, field, body dark/mid/light, light low/mid/high, knob defaults (song pod sonar current abyss tide). */
static const kt_planet_t KT_PLANETS[] = {
    {"THE ABYSS", "the pod sleeps upright", 50, 4, 7, 4, 0, 0, 0, -1, 240, 0,
     {0,0,2}, {0,4,14}, {10,60,110}, {0,0,0}, {10,30,50}, {90,200,255}, {0,60,120}, {30,140,220}, {120,230,255}, {56,52,40,30,44,40}},
    {"CODA CLUB", "the clicks become a groove", 53, 2, 4, 4, 0, 0, 1, -1, 232, 1,
     {0,20,50}, {0,6,24}, {20,110,190}, {4,10,24}, {30,80,140}, {110,220,255}, {20,100,200}, {80,200,255}, {170,240,255}, {50,70,60,40,46,56}},
    {"BLUE CHOIR", "the blue whales sing", 55, 1, 6, 4, 0, 0, 0, -1, 236, 1,
     {20,90,150}, {0,30,80}, {80,200,255}, {10,40,80}, {60,150,220}, {170,240,255}, {40,160,240}, {120,230,255}, {210,250,255}, {80,50,40,46,60,70}},
    {"SQUID HUNT", "sonar in the dark", 52, 5, 7, 4, 0, 0, -1, 0, 236, 2,
     {4,8,24}, {10,0,24}, {90,40,160}, {10,0,20}, {80,40,140}, {200,120,255}, {80,20,140}, {160,90,255}, {255,140,200}, {50,56,90,50,50,44}},
    {"SURFACE", "breathe in, the gulls sing", 57, 0, 4, 4, 0, 0, 1, 0, 228, 1,
     {40,120,170}, {0,40,90}, {120,210,240}, {20,60,90}, {80,170,220}, {210,250,255}, {90,190,240}, {170,240,255}, {255,240,200}, {60,40,40,50,36,84}},
    {"LONELY CALL", "one voice, far away", 48, 7, 7, 4, 0, 0, 0, -1, 244, 0,
     {2,4,20}, {0,0,8}, {40,50,120}, {0,0,10}, {40,50,110}, {130,150,255}, {30,40,120}, {90,110,230}, {170,190,255}, {70,30,30,30,80,36}},
    {"LOVE CALL", "two songs become one", 56, 3, 6, 4, 0, 0, 0, -1, 236, 1,
     {40,0,10}, {10,0,6}, {255,60,100}, {20,0,6}, {150,20,50}, {255,120,150}, {160,20,60}, {255,70,110}, {255,170,190}, {70,40,40,40,60,56}},
    {"THE ZONE", "follow the octopus", 54, 1, 1, 4, 0, 0, 0, -1, 240, 3,
     {20,0,40}, {0,20,40}, {255,60,220}, {20,0,40}, {130,50,200}, {120,255,240}, {200,40,255}, {80,255,230}, {255,240,140}, {60,50,70,70,56,60}}
};
#define KT_NPLANETS ((int)(sizeof(KT_PLANETS) / sizeof(KT_PLANETS[0])))
