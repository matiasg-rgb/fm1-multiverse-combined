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
static const kt_planet_t KT_PLANETS[] = {
    {"NEON DINER", "neon typography + luminous diner", 48, 1, 2, 0, 4, 1, -2, 0, 220, 1,
     {16,24,44}, {28,72,87}, {116,208,187}, {32,89,103}, {93,212,200}, {158,201,162}, {86,213,204}, {139,204,174}, {207,194,134}, {62,51,19,28,67,51}},
    {"KOI DREAM", "iridescent koi and underwater orbit", 43, 5, 4, 1, 5, 0, -1, 3, 223, 2,
     {17,28,48}, {30,80,94}, {124,207,182}, {32,89,103}, {100,211,196}, {166,200,158}, {86,213,204}, {139,204,174}, {207,194,134}, {67,62,26,41,76,59}},
    {"COSMIC EGG", "energy emerging from cosmic shell", 50, 6, 7, 2, 6, 0, 0, 2, 226, 3,
     {18,33,52}, {32,88,102}, {132,206,178}, {32,89,103}, {107,210,192}, {174,199,153}, {86,213,204}, {139,204,174}, {207,194,134}, {72,73,33,54,85,67}},
    {"SNOW BRIDGE", "snow bridge and seasonal memory", 45, 4, 1, 3, 7, 1, 1, 1, 229, 4,
     {19,38,57}, {34,97,109}, {140,204,173}, {32,89,103}, {114,208,188}, {182,198,149}, {86,213,204}, {139,204,174}, {207,194,134}, {77,84,40,67,94,75}},
    {"CAMPFIRE", "night campfire and animal companions", 41, 0, 0, 4, 8, 0, 2, 0, 232, 5,
     {16,24,44}, {28,72,87}, {148,203,169}, {32,89,103}, {121,207,184}, {190,196,144}, {86,213,204}, {139,204,174}, {207,194,134}, {82,95,47,80,103,83}},
    {"MATH CHAMBER", "chalkboard symbols and geometric notation", 55, 3, 5, 5, 4, 0, -2, 3, 235, 1,
     {17,28,48}, {30,80,94}, {155,202,164}, {32,89,103}, {128,206,180}, {197,195,139}, {86,213,204}, {139,204,174}, {207,194,134}, {87,61,54,93,112,91}},
    {"INFINITY", "ink infinity and time topology", 38, 7, 7, 6, 5, 1, -1, 2, 238, 2,
     {18,33,52}, {32,88,102}, {163,201,159}, {32,89,103}, {135,205,176}, {205,194,135}, {86,213,204}, {139,204,174}, {207,194,134}, {92,72,61,31,71,99}},
    {"QUIET ROOM", "blue chamber, dialogue, perception", 46, 2, 3, 7, 6, 0, 0, 1, 241, 3,
     {19,38,57}, {34,97,109}, {171,199,155}, {32,89,103}, {142,204,172}, {213,193,130}, {86,213,204}, {139,204,174}, {207,194,134}, {64,83,68,44,80,107}}
};
#define KT_NPLANETS ((int)(sizeof(KT_PLANETS) / sizeof(KT_PLANETS[0])))
