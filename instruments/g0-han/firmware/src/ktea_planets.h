/* SPDX-License-Identifier: GPL-3.0-only */
/* K-Tea: the planets. Each is a sound recipe, a scale, a palette and a geometry.
 * Adding a planet costs a few hundred bytes: the sound is generated when you travel there. */
#pragma once
#include <stdint.h>

enum { KIND_KTEA, KIND_CRYSTAL, KIND_AMBER, KIND_MOSS, KIND_TIDE, KIND_EMBER, KIND_AURORA, KIND_NEBULA };
enum { TEX_SOFT, TEX_FACET, TEX_BANDS, TEX_MOSS, TEX_OCEAN, TEX_LAVA, TEX_ICE, TEX_SWIRL };

typedef struct { uint8_t len; int8_t st[7]; } kt_scale_t;
static const kt_scale_t KT_SCALES[] = {     /* OCU: friendly scales */
    {5, {0, 2, 4, 7, 9}},              /* 0 major pentatonic */
    {7, {0, 2, 3, 5, 7, 9, 10}},       /* 1 dorian (funk) */
    {7, {0, 2, 4, 6, 7, 9, 11}},       /* 2 lydian (space) */
    {6, {0, 2, 4, 5, 7, 9}},           /* 3 major hexatonic */
    {7, {0, 2, 3, 5, 7, 8, 10}},       /* 4 aeolian (lofi) */
    {5, {0, 3, 5, 7, 10}},             /* 5 minor pentatonic (deep) */
    {7, {0, 2, 4, 5, 7, 9, 11}},       /* 6 major (hyper) */
    {5, {0, 2, 4, 7, 9}},              /* 7 major pentatonic (fruity) */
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
/* OCU: eight worlds. sky top, sky bottom, -, accent A, accent B, -, -, -, name colour, knob defaults (gravity, tempo, glitch, tape, echo, warmth). */
static const kt_planet_t KT_PLANETS[] = {
    {"THE ROBOT", "a little robot with a camera eye", 60, 0, 0, 1, 0, 0, 0, -1, 232, 1,
     {250,250,248}, {236,238,242}, {0,0,0}, {30,62,128}, {214,136,76}, {0,0,0}, {0,0,0}, {0,0,0}, {70,72,82}, {64,60,30,40,40,70}},
    {"COOL POSE", "its special pose", 57, 1, 1, 1, 0, 0, 0, -1, 232, 1,
     {255,236,214}, {255,196,170}, {0,0,0}, {240,90,80}, {80,140,230}, {0,0,0}, {0,0,0}, {0,0,0}, {70,72,82}, {64,70,40,40,40,80}},
    {"SPACE TRAVEL", "the pod, between the stars", 55, 2, 2, 1, 0, 0, 0, -1, 232, 1,
     {4,6,20}, {18,20,50}, {0,0,0}, {120,220,255}, {255,200,120}, {0,0,0}, {0,0,0}, {0,0,0}, {70,72,82}, {50,50,30,50,70,60}},
    {"POD OPENS", "the sphere comes apart into machines", 58, 3, 3, 1, 0, 0, 0, -1, 232, 1,
     {230,232,236}, {200,206,214}, {0,0,0}, {240,140,60}, {70,90,120}, {0,0,0}, {0,0,0}, {0,0,0}, {70,72,82}, {64,75,40,40,40,70}},
    {"LOFI ROOM", "rain on the window, glitching tape", 53, 4, 4, 1, 0, 0, 0, -1, 232, 1,
     {40,34,52}, {80,62,70}, {0,0,0}, {255,190,110}, {140,170,220}, {0,0,0}, {0,0,0}, {0,0,0}, {70,72,82}, {64,40,70,80,60,50}},
    {"DEEP GRAVITY", "the tank: heavy, slow, underwater", 50, 5, 5, 1, 0, 0, 0, -1, 232, 1,
     {6,40,60}, {2,16,30}, {0,0,0}, {90,220,230}, {200,255,255}, {0,0,0}, {0,0,0}, {0,0,0}, {70,72,82}, {10,30,20,110,90,40}},
    {"RED HYPER", "super fast, flying", 62, 6, 6, 1, 0, 0, 0, -1, 232, 1,
     {120,0,10}, {255,60,40}, {0,0,0}, {255,230,120}, {255,255,255}, {0,0,0}, {0,0,0}, {0,0,0}, {70,72,82}, {127,110,50,20,30,90}},
    {"FRUITY PLANET", "zero gravity, glossy buttons", 60, 7, 7, 1, 0, 0, 0, -1, 232, 1,
     {120,200,255}, {200,240,255}, {0,0,0}, {120,210,80}, {255,226,90}, {0,0,0}, {0,0,0}, {0,0,0}, {70,72,82}, {30,60,20,30,50,80}}
};
#define KT_NPLANETS ((int)(sizeof(KT_PLANETS) / sizeof(KT_PLANETS[0])))
