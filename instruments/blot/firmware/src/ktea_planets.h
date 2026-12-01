/* SPDX-License-Identifier: GPL-3.0-only */
/* K-Tea: the planets. Each is a sound recipe, a scale, a palette and a geometry.
 * Adding a planet costs a few hundred bytes: the sound is generated when you travel there. */
#pragma once
#include <stdint.h>

enum { KIND_KTEA, KIND_CRYSTAL, KIND_AMBER, KIND_MOSS, KIND_TIDE, KIND_EMBER, KIND_AURORA, KIND_NEBULA };
enum { TEX_SOFT, TEX_FACET, TEX_BANDS, TEX_MOSS, TEX_OCEAN, TEX_LAVA, TEX_ICE, TEX_SWIRL };

typedef struct { uint8_t len; int8_t st[7]; } kt_scale_t;
static const kt_scale_t KT_SCALES[] = {     /* Blot: open, drifting scales */
    {5, {0, 2, 5, 7, 9}},              /* 0 pentatonic, open */
    {7, {0, 2, 3, 5, 7, 9, 10}},       /* 1 dorian */
    {6, {0, 2, 4, 6, 8, 10}},          /* 2 whole tone */
    {5, {0, 3, 5, 7, 10}},             /* 3 minor pentatonic */
    {7, {0, 2, 4, 6, 7, 9, 11}},       /* 4 lydian */
    {5, {0, 1, 5, 7, 8}},              /* 5 in (a little cold) */
    {7, {0, 1, 3, 5, 7, 8, 10}},       /* 6 phrygian */
    {7, {0, 2, 3, 5, 7, 8, 10}},       /* 7 aeolian */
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
/* Blot: eight plates. paper, ink, -, pixel accent, -, -, -, -, name colour, knob defaults (pixels morph vibration echo static tone). */
static const kt_planet_t KT_PLANETS[] = {
    {"TWO FACES", "what do you see?", 45, 0, 0, 1, 0, 0, 0, -1, 232, 1,
     {244,240,232}, {12,12,16}, {0,0,0}, {40,80,150}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {20,20,30}, {70,40,40,60,20,70}},
    {"THE EYE", "it looks back", 50, 1, 1, 1, 0, 0, 0, -1, 232, 1,
     {236,230,214}, {20,14,10}, {0,0,0}, {200,120,60}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {60,30,20}, {60,36,30,70,16,80}},
    {"THE DANCER", "white fire on black", 43, 2, 0, 1, 0, 0, 0, -1, 232, 1,
     {10,10,14}, {240,236,226}, {0,0,0}, {220,150,80}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {240,236,226}, {90,56,60,50,24,70}},
    {"THE OCTOPUS", "blue ink, deep water", 38, 3, 2, 1, 0, 0, 0, -1, 232, 1,
     {236,238,240}, {18,40,96}, {0,0,0}, {60,110,190}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {18,40,96}, {80,30,50,80,14,50}},
    {"THE RING", "a circle that will not close", 52, 4, 1, 1, 0, 0, 0, -1, 232, 1,
     {242,240,236}, {14,14,14}, {0,0,0}, {40,80,150}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {14,14,14}, {60,44,24,60,50,80}},
    {"THE BIRD", "sepia, an old letter", 47, 5, 3, 1, 0, 0, 0, -1, 232, 1,
     {240,228,200}, {70,40,20}, {0,0,0}, {150,90,40}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {90,50,24}, {50,40,30,90,30,60}},
    {"STATIC", "ink made of snow", 40, 6, 2, 1, 0, 0, 0, -1, 232, 1,
     {6,6,8}, {200,200,200}, {0,0,0}, {120,160,230}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {220,220,230}, {70,60,70,60,90,60}},
    {"TABULA", "the field of tiny pixels", 48, 7, 3, 1, 0, 0, 0, -1, 232, 1,
     {250,250,252}, {200,206,216}, {0,0,0}, {30,70,140}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0}, {30,70,140}, {127,30,40,60,10,70}}
};
#define KT_NPLANETS ((int)(sizeof(KT_PLANETS) / sizeof(KT_PLANETS[0])))
