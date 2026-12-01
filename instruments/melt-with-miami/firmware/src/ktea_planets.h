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
/* Track-derived color worlds for Melt with Miami. */
static const kt_planet_t KT_PLANETS[] = {
    {"CHEAP THOUGHTS", "ambient tape shadows", 44, 7, 5, 0, 4, 0, -2, 1, 224, 1,
     {7,8,16}, {32,42,53}, {173,189,204}, {17,17,29}, {95,100,127}, {231,239,249}, {68,79,104}, {161,168,192}, {249,249,248}, {57,64,47,40,96,48}},
    {"CRUSH", "liquid neon", 42, 2, 4, 7, 5, 1, -1, 2, 226, 2,
     {21,4,37}, {55,10,71}, {236,35,148}, {28,7,52}, {135,36,128}, {252,116,197}, {88,15,125}, {255,35,169}, {120,235,245}, {76,86,56,62,86,58}},
    {"FRIDAY", "electric coastal highway", 48, 3, 2, 2, 6, 0, 0, 3, 228, 3,
     {5,18,47}, {19,35,65}, {60,209,247}, {9,19,48}, {22,105,180}, {111,231,251}, {16,60,121}, {45,161,244}, {247,73,202}, {61,105,45,94,83,66}},
    {"LEVEL UP", "arcade acceleration", 40, 1, 5, 3, 7, 1, -2, 4, 230, 1,
     {36,7,29}, {85,24,43}, {250,139,33}, {28,14,34}, {169,63,61}, {255,195,80}, {112,28,39}, {250,102,44}, {255,225,103}, {71,114,76,112,59,91}},
    {"MODERN VINTAGE", "retro-wave refracted", 43, 4, 6, 4, 4, 0, -1, 1, 232, 2,
     {3,14,46}, {13,48,76}, {86,225,243}, {9,26,57}, {70,95,175}, {164,245,242}, {14,62,130}, {46,200,240}, {178,95,226}, {52,79,81,35,102,80}},
    {"WEDNESDAY", "noir midnight chords", 45, 5, 1, 5, 5, 1, 0, 2, 234, 3,
     {10,6,24}, {47,26,53}, {171,52,157}, {20,9,31}, {102,45,105}, {233,163,222}, {39,12,55}, {147,62,186}, {244,144,211}, {69,81,32,52,103,48}},
    {"MIAMI MELT", "pink ocean dusk", 38, 6, 0, 6, 6, 0, -2, 3, 236, 1,
     {25,8,50}, {65,24,88}, {254,57,166}, {33,20,61}, {143,41,154}, {245,93,219}, {106,22,144}, {255,55,158}, {46,236,236}, {81,99,61,80,117,61}},
    {"NEW NOIR", "orange noir horizon", 36, 0, 7, 1, 7, 1, -1, 4, 238, 2,
     {25,13,14}, {82,39,13}, {249,137,23}, {48,24,9}, {147,76,25}, {254,192,92}, {112,36,12}, {255,127,27}, {255,223,121}, {88,73,58,87,60,42}}
};
#define KT_NPLANETS ((int)(sizeof(KT_PLANETS) / sizeof(KT_PLANETS[0])))
