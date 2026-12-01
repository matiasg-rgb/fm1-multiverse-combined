/* SPDX-License-Identifier: GPL-3.0-only */
/* K-Tea: the planets. Each is a sound recipe, a scale, a palette, a field and a cycle of shapes.
 * Adding a planet costs a few hundred bytes: the sound is generated when you travel there. */
#pragma once
#include <stdint.h>

enum { KIND_KTEA, KIND_CRYSTAL, KIND_AMBER, KIND_MOSS, KIND_TIDE, KIND_EMBER, KIND_AURORA, KIND_NEBULA,
       KIND_XENO, KIND_RAID, KIND_NUMERIA, KIND_SKYWAY, KIND_SCONE };
enum { TEX_SOFT, TEX_FACET, TEX_BANDS, TEX_MOSS, TEX_OCEAN, TEX_LAVA, TEX_ICE, TEX_SWIRL, TEX_CELLS, TEX_CRATER, TEX_CHECK, TEX_CIRCUIT };
enum { FIELD_SKY, FIELD_ROAD, FIELD_GRID, FIELD_DITHER };
/* the body's shapes: a mesh of 80 facets whose radius follows one of these, morphing from one to the next */
enum { SH_ORB, SH_CUBE, SH_OCTA, SH_STAR, SH_GEM, SH_WOBBLE, SH_TETRA, SH_TWIST, SH_N };
/* what the seeds look like: 0 circle, 3.. polygon sides (7 a star), and these */
#define SEED_HEART 1
#define SEED_SAUCER 2
#define SEED_NUMBER 9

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
    {6, {0, 2, 4, 6, 8, 10}},          /* 8 whole tone */
    {7, {0, 1, 4, 5, 7, 8, 10}},       /* 9 phrygian dominant */
};

typedef struct {
    const char *name, *mood;
    uint8_t root;                      /* MIDI note of the lowest key's degree */
    uint8_t scale, kind, tex;
    uint8_t sides;                     /* seeds: see SEED_* */
    uint8_t ring;                      /* planetary ring */
    int8_t wind_x, wind_y;             /* particle drift */
    uint8_t trail;                     /* glow memory, 200..250: higher = longer trails */
    uint8_t spin;                      /* rotation speed */
    uint8_t sky0[3], sky1[3], neb[3];  /* sky top, sky bottom, nebula */
    uint8_t pl0[3], pl1[3], pl2[3];    /* body: dark, mid, light */
    uint8_t gl0[3], gl1[3], gl2[3];    /* glow: low, mid, high pitch */
    uint8_t def[6];                    /* size, density, scatter, drift, space, tone */
    uint8_t field, synth;              /* the ground under the sky; the lead synth on arrival */
    uint8_t shapes[4];                 /* the body's cycle */
} kt_planet_t;

static const kt_planet_t KT_PLANETS[] = {
    {"K-TEA", "warm chimes, rose and tea", 48, 0, KIND_KTEA, TEX_SOFT, SEED_HEART, 0, 0, -3, 236, 3,
     {26, 8, 30}, {92, 34, 58}, {150, 70, 90},
     {70, 30, 40}, {200, 120, 110}, {255, 214, 170},
     {255, 120, 150}, {255, 196, 110}, {150, 230, 160},
     {70, 82, 40, 60, 96, 70}, FIELD_SKY, 0, {SH_ORB, SH_WOBBLE, SH_GEM, SH_TWIST}},
    {"CRYSTAL", "glass bells in cold light", 50, 1, KIND_CRYSTAL, TEX_FACET, 3, 0, 0, 0, 230, 2,
     {0, 4, 18}, {10, 30, 70}, {60, 90, 160},
     {30, 60, 110}, {120, 190, 240}, {235, 250, 255},
     {120, 140, 255}, {90, 230, 255}, {255, 255, 255},
     {50, 74, 60, 50, 110, 112}, FIELD_SKY, 0, {SH_GEM, SH_OCTA, SH_STAR, SH_TETRA}},
    {"AMBER", "a slow gas giant", 45, 2, KIND_AMBER, TEX_BANDS, 4, 1, 4, 0, 240, 2,
     {16, 6, 0}, {80, 40, 8}, {140, 80, 30},
     {90, 40, 10}, {210, 120, 40}, {255, 220, 150},
     {255, 100, 30}, {255, 180, 60}, {255, 245, 200},
     {84, 84, 38, 50, 90, 64}, FIELD_SKY, 0, {SH_ORB, SH_TWIST, SH_CUBE, SH_WOBBLE}},
    {"MOSS", "breath and spores", 47, 3, KIND_MOSS, TEX_MOSS, 6, 0, 1, -2, 232, 2,
     {0, 14, 8}, {16, 60, 40}, {60, 120, 70},
     {20, 50, 20}, {70, 140, 60}, {200, 230, 120},
     {60, 200, 90}, {170, 240, 80}, {255, 250, 160},
     {64, 86, 50, 64, 80, 70}, FIELD_SKY, 0, {SH_WOBBLE, SH_ORB, SH_STAR, SH_TWIST}},
    {"TIDE", "whale song under deep water", 43, 4, KIND_TIDE, TEX_OCEAN, 0, 0, 5, 1, 244, 1,
     {0, 4, 20}, {0, 30, 60}, {20, 70, 120},
     {0, 30, 80}, {20, 110, 170}, {150, 230, 255},
     {40, 90, 255}, {40, 210, 220}, {200, 120, 255},
     {90, 70, 44, 60, 104, 60}, FIELD_GRID, 0, {SH_ORB, SH_TWIST, SH_WOBBLE, SH_GEM}},
    {"EMBER", "a slow fire, rising sparks", 41, 5, KIND_EMBER, TEX_LAVA, 4, 0, 0, -10, 226, 4,
     {12, 0, 2}, {60, 8, 6}, {120, 30, 10},
     {40, 6, 4}, {200, 50, 10}, {255, 200, 60},
     {255, 40, 20}, {255, 120, 20}, {255, 230, 90},
     {58, 90, 56, 56, 76, 56}, FIELD_SKY, 0, {SH_TETRA, SH_STAR, SH_CUBE, SH_OCTA}},
    {"AURORA", "a choir in the polar sky", 48, 6, KIND_AURORA, TEX_ICE, 8, 0, 0, -1, 246, 1,
     {0, 4, 14}, {6, 24, 40}, {30, 90, 80},
     {60, 80, 100}, {170, 210, 230}, {245, 255, 255},
     {40, 255, 140}, {60, 200, 255}, {230, 80, 255},
     {96, 80, 40, 62, 100, 74}, FIELD_SKY, 0, {SH_GEM, SH_ORB, SH_OCTA, SH_TWIST}},
    {"NEBULA", "a dark star nursery", 40, 7, KIND_NEBULA, TEX_SWIRL, 7, 1, -2, 0, 248, 1,
     {6, 0, 14}, {34, 6, 50}, {120, 30, 130},
     {30, 6, 50}, {110, 40, 150}, {230, 160, 255},
     {120, 60, 255}, {255, 70, 200}, {130, 200, 255},
     {110, 72, 66, 70, 112, 66}, FIELD_SKY, 0, {SH_STAR, SH_WOBBLE, SH_TETRA, SH_ORB}},
    {"XENO", "a neon green world, an envoy of light", 46, 8, KIND_XENO, TEX_CELLS, 6, 0, 0, -2, 242, 2,
     {0, 8, 2}, {4, 34, 14}, {30, 120, 40},
     {6, 40, 10}, {40, 200, 60}, {200, 255, 120},
     {60, 255, 80}, {170, 255, 40}, {80, 255, 230},
     {80, 78, 70, 66, 104, 82}, FIELD_GRID, 1, {SH_WOBBLE, SH_STAR, SH_TWIST, SH_GEM}},
    {"RED HARBOUR", "little star-sailors drift over red dust", 45, 9, KIND_RAID, TEX_CRATER, SEED_SAUCER, 1, 6, 0, 230, 3,
     {10, 0, 6}, {70, 14, 20}, {150, 40, 30},
     {70, 18, 10}, {200, 70, 40}, {255, 190, 120},
     {120, 255, 90}, {255, 90, 60}, {255, 240, 120},
     {62, 84, 72, 58, 92, 88}, FIELD_SKY, 1, {SH_ORB, SH_CUBE, SH_STAR, SH_OCTA}},
    {"NUMERIA", "a 90s maths lab: answer on the keys", 48, 6, KIND_NUMERIA, TEX_CHECK, SEED_NUMBER, 0, 0, -4, 220, 2,
     {0, 0, 80}, {170, 0, 170}, {0, 170, 170},
     {0, 0, 120}, {0, 170, 255}, {255, 255, 85},
     {255, 85, 255}, {85, 255, 255}, {255, 255, 85},
     {56, 76, 44, 50, 70, 96}, FIELD_DITHER, 0, {SH_CUBE, SH_OCTA, SH_TETRA, SH_GEM}},
    {"SKYWAY", "neon roads across the void", 45, 2, KIND_SKYWAY, TEX_CIRCUIT, 4, 0, 0, 3, 236, 2,
     {0, 0, 16}, {30, 0, 60}, {80, 20, 140},
     {20, 10, 60}, {120, 40, 220}, {255, 120, 255},
     {255, 60, 200}, {60, 220, 255}, {255, 230, 120},
     {66, 88, 48, 70, 92, 84}, FIELD_ROAD, 1, {SH_OCTA, SH_CUBE, SH_GEM, SH_TETRA}},
    {"PETITE VANILLA SCONE", "plush friends, warm vanilla", 53, 0, KIND_SCONE, TEX_CRATER, SEED_HEART, 0, 0, -2, 232, 2,
     {58, 34, 44}, {170, 118, 116}, {255, 214, 180},
     {120, 72, 36}, {226, 170, 100}, {255, 236, 190},
     {120, 170, 255}, {255, 150, 190}, {255, 236, 160},
     {24, 70, 40, 50, 92, 70}, FIELD_SKY, 0, {SH_WOBBLE, SH_ORB, SH_WOBBLE, SH_GEM}},
};
#define KT_NPLANETS ((int)(sizeof(KT_PLANETS) / sizeof(KT_PLANETS[0])))
