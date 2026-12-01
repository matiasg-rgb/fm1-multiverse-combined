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
/* BoleTE: eight trips. name, mood, root, scale, kind, tex, sides, ring, wind x/y, trail, spin,
 * sky top, sky bottom, field, ground dark/mid/light, light low/mid/high, knob defaults (drive grains melt pulse space tone,
 * i.e. SWIRL SPORES MELT GROOVE CAVE SUN). */
static const kt_planet_t KT_PLANETS[] = {
    {"MOSSY FLOOR", "forage the forest floor", 50, 2, 3, 3, 0, 0, 0, -1, 232, 1,
     {20,40,30}, {50,70,40}, {120,200,90}, {20,30,10}, {90,140,60}, {200,240,150}, {200,120,60}, {255,200,90}, {180,120,255}, {50,40,30,60,40,70}},
    {"FAIRY RING", "a circle of friends", 53, 0, 6, 3, 0, 0, 0, -1, 232, 2,
     {40,10,60}, {80,30,90}, {255,120,200}, {30,10,40}, {150,60,160}, {255,200,240}, {255,90,180}, {255,220,90}, {120,255,220}, {60,50,30,70,46,70}},
    {"DIAMOND SKY", "the sky turns to diamonds", 55, 1, 1, 6, 0, 0, 0, -1, 236, 1,
     {10,0,60}, {120,40,160}, {150,220,255}, {30,10,60}, {140,100,220}, {240,230,255}, {120,200,255}, {255,180,255}, {255,255,200}, {70,40,30,50,70,80}},
    {"DOWN BELOW", "where the water glows", 48, 4, 4, 4, 0, 0, 0, -1, 238, 1,
     {0,60,80}, {0,20,50}, {40,200,180}, {0,30,40}, {40,150,140}, {150,255,230}, {255,220,40}, {80,255,220}, {200,255,255}, {50,30,30,40,70,56}},
    {"TUNE IN", "turn on, tune in, drop out", 52, 3, 5, 7, 0, 0, 0, -1, 234, 2,
     {60,0,40}, {20,0,60}, {255,80,40}, {40,0,30}, {200,60,120}, {255,220,120}, {255,60,160}, {60,255,120}, {255,240,60}, {60,46,50,64,50,64}},
    {"SPORE STORM", "spores like stars", 50, 7, 7, 7, 0, 0, 0, -1, 240, 1,
     {10,20,10}, {40,30,10}, {200,220,120}, {20,20,10}, {150,150,80}, {250,250,200}, {160,220,90}, {250,250,160}, {255,200,120}, {50,100,30,40,60,60}},
    {"MYCELIUM", "the network hums", 47, 5, 7, 3, 0, 0, 0, -1, 240, 0,
     {6,4,2}, {20,14,10}, {80,200,120}, {10,6,4}, {60,120,80}, {180,255,200}, {60,200,120}, {140,255,180}, {220,255,230}, {44,50,40,40,60,40}},
    {"DROP OUT", "melt into the colours", 54, 1, 1, 7, 0, 0, 0, -1, 240, 3,
     {60,0,80}, {0,40,80}, {255,0,200}, {40,0,60}, {200,0,255}, {255,180,255}, {0,255,200}, {255,255,0}, {255,0,120}, {80,60,90,70,60,70}}
};
#define KT_NPLANETS ((int)(sizeof(KT_PLANETS) / sizeof(KT_PLANETS[0])))
