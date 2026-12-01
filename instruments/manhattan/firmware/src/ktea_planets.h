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
    {"MIDNIGHT", "the city holds its breath", 41, 4, 0, 0, 4, 1, -2, 0, 220, 1,
     {28,20,45}, {37,62,95}, {118,178,206}, {41,78,113}, {96,183,223}, {159,167,176}, {89,185,228}, {140,172,190}, {208,155,140}, {62,51,19,28,67,51}},
    {"CLOCKWORK", "every gear in time", 48, 1, 2, 1, 5, 0, -1, 3, 223, 2,
     {29,24,50}, {39,70,103}, {126,176,201}, {41,78,113}, {103,181,218}, {167,165,170}, {89,185,228}, {140,172,190}, {208,155,140}, {67,62,26,41,76,59}},
    {"GLASS TOWER", "bells in the windows", 53, 0, 1, 2, 6, 0, 0, 2, 226, 3,
     {30,28,55}, {41,77,112}, {134,174,195}, {41,78,113}, {110,180,213}, {175,163,164}, {89,185,228}, {140,172,190}, {208,155,140}, {72,73,33,54,85,67}},
    {"RIVER LIGHTS", "the city upside down", 38, 2, 7, 3, 7, 1, 1, 1, 229, 4,
     {31,33,60}, {42,84,120}, {141,172,189}, {41,78,113}, {116,178,208}, {183,161,159}, {89,185,228}, {140,172,190}, {208,155,140}, {77,84,40,67,94,75}},
    {"SUBWAY HUM", "trains under the streets", 46, 6, 6, 4, 8, 0, 2, 0, 232, 5,
     {28,20,45}, {37,62,95}, {149,170,184}, {41,78,113}, {123,176,203}, {190,160,153}, {89,185,228}, {140,172,190}, {208,155,140}, {82,95,47,80,103,83}},
    {"ROOFTOP", "above the traffic", 43, 5, 3, 5, 4, 0, -2, 3, 235, 1,
     {29,24,50}, {39,70,103}, {157,168,178}, {41,78,113}, {130,175,198}, {198,158,147}, {89,185,228}, {140,172,190}, {208,155,140}, {87,61,54,93,112,91}},
    {"ORRERY", "planets on brass rails", 50, 1, 4, 6, 5, 1, -1, 2, 238, 2,
     {30,28,55}, {41,77,112}, {165,166,172}, {41,78,113}, {137,173,192}, {206,156,142}, {89,185,228}, {140,172,190}, {208,155,140}, {92,72,61,31,71,99}},
    {"DAWN", "the clock starts over", 36, 7, 7, 7, 6, 0, 0, 1, 241, 3,
     {31,33,60}, {42,84,120}, {172,164,166}, {41,78,113}, {144,171,187}, {214,154,136}, {89,185,228}, {140,172,190}, {208,155,140}, {64,83,68,44,80,107}}
};
#define KT_NPLANETS ((int)(sizeof(KT_PLANETS) / sizeof(KT_PLANETS[0])))
