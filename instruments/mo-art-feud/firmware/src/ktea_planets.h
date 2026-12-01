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
    {"BED DREAM", "sleeping on the bed · soft breath and cloud pads", 45, 0, 1, 0, 4, 1, -2, 0, 220, 1,
     {25,35,57}, {61,78,97}, {189,205,202}, {73,94,112}, {180,207,209}, {205,202,187}, {177,208,212}, {198,203,194}, {224,198,170}, {62,51,19,28,67,51}},
    {"COUCH NAP", "sleeping on the couch · felt piano and slow chorus", 50, 1, 0, 1, 5, 0, -1, 3, 223, 2,
     {28,39,61}, {67,86,104}, {192,205,199}, {73,94,112}, {183,207,207}, {208,201,184}, {177,208,212}, {198,203,194}, {224,198,170}, {67,62,26,41,76,59}},
    {"SNIFF WALK", "outside smelling · nose-driven particulate textures", 48, 5, 3, 2, 6, 0, 0, 2, 226, 3,
     {32,44,65}, {73,93,111}, {195,204,196}, {73,94,112}, {186,206,205}, {211,201,182}, {177,208,212}, {198,203,194}, {224,198,170}, {72,73,33,54,85,67}},
    {"MOON HOWL", "howling at the moon · two-part singing voices", 41, 4, 6, 3, 7, 1, 1, 1, 229, 4,
     {36,48,69}, {79,101,118}, {198,203,193}, {73,94,112}, {188,205,202}, {214,200,179}, {177,208,212}, {198,203,194}, {224,198,170}, {77,84,40,67,94,75}},
    {"TREATS", "wanting treats · warm bells and eager whines", 53, 2, 4, 4, 8, 0, 2, 0, 232, 5,
     {25,35,57}, {61,78,97}, {201,203,191}, {73,94,112}, {191,205,200}, {217,199,176}, {177,208,212}, {198,203,194}, {224,198,170}, {82,95,47,80,103,83}},
    {"CUDDLES", "cuddles · enveloping duet drones", 46, 0, 2, 5, 4, 0, -2, 3, 235, 1,
     {28,39,61}, {67,86,104}, {204,202,188}, {73,94,112}, {194,204,197}, {221,199,174}, {177,208,212}, {198,203,194}, {224,198,170}, {87,61,54,93,112,91}},
    {"WINDOW", "window watching · distant bell and flutter", 43, 6, 5, 6, 5, 1, -1, 2, 238, 2,
     {32,44,65}, {73,93,111}, {207,202,185}, {73,94,112}, {196,204,195}, {224,198,171}, {177,208,212}, {198,203,194}, {224,198,170}, {92,72,61,31,71,99}},
    {"DREAM PACK", "dream chorus · howls dissolve into ambient stardust", 38, 7, 7, 7, 6, 0, 0, 1, 241, 3,
     {36,48,69}, {79,101,118}, {210,201,183}, {73,94,112}, {199,203,193}, {227,198,168}, {177,208,212}, {198,203,194}, {224,198,170}, {64,83,68,44,80,107}}
};
#define KT_NPLANETS ((int)(sizeof(KT_PLANETS) / sizeof(KT_PLANETS[0])))
