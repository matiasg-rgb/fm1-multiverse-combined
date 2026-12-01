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
/* Wa Tur: eight waters. name, mood, root, scale, kind, tex, sides, ring, wind x/y, trail, spin,
 * sky top, sky bottom, field, body dark/mid/light, light low/mid/high, knob defaults (terrain tone buzz pluck depth dimension). */
static const kt_planet_t KT_PLANETS[] = {
    {"THIS IS WATER", "two fish, one word", 40, 2, 4, 4, 0, 0, 0, -1, 232, 1,
     {10,40,90}, {0,20,50}, {40,120,200}, {10,30,60}, {30,90,170}, {150,210,255}, {40,160,220}, {120,230,255}, {230,250,255}, {40,62,10,78,40,30}},
    {"GROCERY LINE", "it is the end of the day", 43, 5, 6, 4, 0, 0, 0, -1, 228, 1,
     {200,205,190}, {170,176,160}, {230,220,180}, {80,90,70}, {180,190,170}, {250,245,220}, {200,60,60}, {255,220,120}, {255,255,255}, {50,32,10,46,30,40}},
    {"NIGHT DRIVE", "the radio, the road, the stars", 40, 7, 7, 4, 0, 0, 0, -1, 236, 1,
     {10,20,70}, {14,14,22}, {40,80,170}, {10,10,20}, {40,60,140}, {120,160,210}, {255,190,80}, {80,255,160}, {255,220,90}, {60,46,24,96,60,50}},
    {"DEFAULT SETTING", "me, me, me", 45, 4, 5, 4, 0, 0, 0, -1, 232, 2,
     {225,175,50}, {200,40,30}, {250,250,240}, {30,20,20}, {200,60,40}, {250,200,30}, {220,30,30}, {250,200,30}, {255,255,255}, {70,86,70,62,48,60}},
    {"RAIN", "every drop, the whole sky", 38, 1, 4, 4, 0, 0, 0, -1, 236, 1,
     {60,80,110}, {30,40,70}, {120,160,210}, {30,40,60}, {90,120,170}, {200,220,255}, {150,180,240}, {200,230,255}, {255,255,255}, {50,41,20,73,75,47}},
    {"THE DEEP END", "it gets quiet down here", 42, 4, 7, 4, 0, 0, 0, -1, 240, 0,
     {0,20,40}, {0,4,14}, {20,70,120}, {0,10,30}, {20,60,110}, {80,160,230}, {30,100,180}, {80,180,255}, {170,230,255}, {80,72,40,88,81,79}},
    {"FLUID GEOMETRY", "it takes the shape that holds it", 40, 6, 6, 4, 0, 0, 0, -1, 236, 2,
     {0,30,60}, {10,10,40}, {60,140,255}, {0,20,50}, {40,110,220}, {200,240,255}, {60,140,255}, {170,230,255}, {255,255,255}, {105,75,24,37,76,98}},
    {"VINTAGE LAGOON", "an old song, meant", 36, 0, 3, 4, 0, 0, 0, -1, 232, 1,
     {90,70,40}, {50,40,25}, {190,160,110}, {40,30,15}, {150,120,80}, {240,220,180}, {200,160,90}, {240,210,140}, {255,240,200}, {96,54,24,63,90,91}}
};
#define KT_NPLANETS ((int)(sizeof(KT_PLANETS) / sizeof(KT_PLANETS[0])))
