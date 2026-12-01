/* SPDX-License-Identifier: GPL-3.0-only */
/* K-Tea: the planets. Each is a sound recipe, a scale, a palette and a geometry.
 * Adding a planet costs a few hundred bytes: the sound is generated when you travel there. */
#pragma once
#include <stdint.h>

enum { KIND_KTEA, KIND_CRYSTAL, KIND_AMBER, KIND_MOSS, KIND_TIDE, KIND_EMBER, KIND_AURORA, KIND_NEBULA };
enum { TEX_SOFT, TEX_FACET, TEX_BANDS, TEX_MOSS, TEX_OCEAN, TEX_LAVA, TEX_ICE, TEX_SWIRL };

typedef struct { uint8_t len; int8_t st[7]; } kt_scale_t;
static const kt_scale_t KT_SCALES[] = {     /* Maestr0: the scales of the eras */
    {7, {0, 2, 4, 5, 7, 9, 11}},       /* 0 major (baroque) */
    {7, {0, 2, 3, 5, 7, 8, 10}},       /* 1 minor (vivaldi) */
    {7, {0, 2, 3, 5, 7, 8, 11}},       /* 2 harmonic minor (requiem) */
    {7, {0, 2, 3, 5, 7, 8, 11}},       /* 3 harmonic minor (romantic) */
    {6, {0, 2, 4, 6, 8, 10}},          /* 4 whole tone (impressionist) */
    {7, {0, 2, 4, 5, 7, 9, 11}},       /* 5 major (opera) */
    {7, {0, 1, 4, 5, 7, 8, 10}},       /* 6 phrygian dominant (flamenco) */
    {7, {0, 2, 3, 5, 7, 8, 10}},       /* 7 minor (metal) */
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
/* Maestr0: eight eras on white paper. paper top, paper bottom, -, swirl A, swirl B, -, -, -, name colour, knob defaults (grain, tempo, glitch, vibrato, room, bow). */
static const kt_planet_t KT_PLANETS[] = {
    {"CELLO", "bach: the cello suite", 43, 0, 0, 1, 0, 0, 0, -1, 232, 1,
     {253,252,247}, {244,240,228}, {0,0,0}, {40,70,150}, {230,180,50}, {0,0,0}, {0,0,0}, {0,0,0}, {70,64,84}, {10,64,0,50,70,64}},
    {"VIOLIN", "vivaldi: the four seasons", 55, 1, 1, 1, 0, 0, 0, -1, 232, 1,
     {253,252,247}, {242,240,232}, {0,0,0}, {30,100,170}, {240,170,40}, {0,0,0}, {0,0,0}, {0,0,0}, {70,64,84}, {10,64,0,50,70,64}},
    {"CHOIR", "mozart: the requiem", 50, 2, 2, 1, 0, 0, 0, -1, 232, 1,
     {250,250,250}, {232,232,240}, {0,0,0}, {60,60,110}, {200,160,90}, {0,0,0}, {0,0,0}, {0,0,0}, {70,64,84}, {10,64,0,50,70,64}},
    {"PIANO", "beethoven: moonlight", 49, 3, 3, 1, 0, 0, 0, -1, 232, 1,
     {250,250,252}, {226,230,240}, {0,0,0}, {30,50,110}, {240,220,140}, {0,0,0}, {0,0,0}, {0,0,0}, {70,64,84}, {10,64,0,50,70,64}},
    {"HARP", "debussy: clair de lune", 61, 0, 4, 1, 0, 0, 0, -1, 232, 1,
     {252,252,255}, {232,240,250}, {0,0,0}, {70,120,190}, {220,200,120}, {0,0,0}, {0,0,0}, {0,0,0}, {70,64,84}, {10,64,0,50,70,64}},
    {"ORGAN", "bach: the toccata", 50, 2, 5, 1, 0, 0, 0, -1, 232, 1,
     {255,252,246}, {246,232,220}, {0,0,0}, {170,40,50}, {230,180,60}, {0,0,0}, {0,0,0}, {0,0,0}, {70,64,84}, {10,64,0,50,70,64}},
    {"GUITARS", "two guitars, a rumba", 57, 1, 6, 1, 0, 0, 0, -1, 232, 1,
     {255,250,240}, {250,226,200}, {0,0,0}, {200,60,40}, {240,170,50}, {0,0,0}, {0,0,0}, {0,0,0}, {70,64,84}, {10,64,0,50,70,64}},
    {"METAL CELLOS", "leather, shades, distortion", 40, 7, 7, 1, 0, 0, 0, -1, 232, 1,
     {248,248,248}, {220,220,224}, {0,0,0}, {40,40,40}, {200,40,40}, {0,0,0}, {0,0,0}, {0,0,0}, {70,64,84}, {10,64,0,50,70,64}}
};
#define KT_NPLANETS ((int)(sizeof(KT_PLANETS) / sizeof(KT_PLANETS[0])))
