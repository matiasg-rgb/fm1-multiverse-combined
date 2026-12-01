/* SPDX-License-Identifier: GPL-3.0-only
 * Small, sample-clocked stereo detail voice. No heap, recording or delay buffer.
 */
#ifndef FM1_TEXTURE_H
#define FM1_TEXTURE_H
#include <stdint.h>

typedef enum {
    TX_SLEEP, TX_COO, TX_INK, TX_SERVO, TX_HOWL,
    TX_WATER, TX_GLASS, TX_ORBIT, TX_CHROME
} FM1TextureVoice;

typedef struct {
    uint32_t phase[3], step[3], breath, breath_step, noise;
    int32_t water, crest, gain;
    uint8_t voice;
} FM1Texture;

static inline int32_t fmtx_sine(uint32_t phase)
{
    const int32_t x = (int32_t)(phase >> 16) - 32768;
    const int32_t magnitude=x<0 ? -x : x;
    const int32_t y=(x*(32768-magnitude))>>13;
    const int32_t ay=y<0 ? -y : y;
    return y+((((y*ay)>>15)-y)*7373>>15);
}

static inline void fmtx_init(FM1Texture *s, FM1TextureVoice voice, uint32_t rate)
{
    static const uint16_t frequencies[][4]={
        {550,825,1100,9500}, {1680,2515,3390,4200}, {620,931,1770,5800},
        {1110,1490,3010,3650}, {2670,3310,7050,5900}, {730,1105,1490,7200},
        {1130,1690,4140,2990}, {1310,1970,2630,5100}, {1090,1635,3290,3360}
    };
    *s=(FM1Texture){{0},{0},0,0,0,0,0,0,0};
    s->voice=(uint8_t)voice;
    s->noise=0xc49268c7u;
    for(unsigned i=0;i<3;i++)
        s->step[i]=(uint32_t)(((uint64_t)frequencies[voice][i]<<32)/(rate*10u));
    s->breath_step=(uint32_t)(((uint64_t)1000u<<32)/(rate*frequencies[voice][3]));
}

static inline int32_t fmtx_clip(int32_t value)
{
    return value < -32767 ? -32767 : value > 32767 ? 32767 : value;
}

/* Keep a layer clear of the original voice's highest peaks. */
static inline int32_t fmtx_blend(int32_t dry, int32_t layer)
{
    if (dry > 24576 && layer > 0) {
        layer = dry >= 32767 ? 0 : (layer * (32768 - dry)) >> 13;
    } else if (dry < -24576 && layer < 0) {
        layer = dry <= -32768 ? 0 : -(((-layer) * (32768 + dry)) >> 13);
    }
    if (!layer) return dry;
    return fmtx_clip(dry + layer);
}

static inline int fmtx_level(const FM1Texture *s)
{
    const int32_t value=s->crest >> 18;
    return value > 127 ? 127 : (int)value;
}

static inline void fmtx_mix(FM1Texture *s, unsigned amount, int32_t *left, int32_t *right)
{
    const int32_t target=(int32_t)amount*256;
    if(!target && !s->gain) return;
    if(s->gain<target) s->gain += target-s->gain<2 ? 1 : 2;
    else if(s->gain>target) s->gain -= s->gain-target<3 ? s->gain-target : 3;

    const int32_t swell=(fmtx_sine(s->breath)+32768)>>1;
    s->breath+=s->breath_step;
    int32_t envelope=13000+(swell>>1), bend=(swell-16384)>>6;
    if(s->voice==TX_HOWL || s->voice==TX_COO){
        const int32_t position=(int32_t)(s->breath>>16);
        const int32_t center=s->voice==TX_HOWL?22000:11800;
        const int32_t distance=position>center?position-center:center-position;
        envelope=(s->voice==TX_HOWL?31000:25000)-distance*2;
        if(envelope<0)envelope=0;
        envelope=(envelope*envelope)>>15;
        bend=((position-14000)>>4) + (fmtx_sine(s->breath*31u)>>7);
    }
    if (s->voice == TX_INK) envelope = 8500 + ((swell * swell) >> 15);
    if (s->voice == TX_SERVO) bend += fmtx_sine(s->breath * 8u) >> 8;
    if (s->voice == TX_GLASS) {
        const int32_t strike = 32767 - (int32_t)(s->breath >> 17);
        envelope = 4000 + (((strike * strike) >> 15) * strike >> 16);
    }
    for(unsigned i=0;i<3;i++)
        s->phase[i]+=s->step[i]+(uint32_t)(((int32_t)(s->step[i]>>14))*bend);
    int32_t main=fmtx_sine(s->phase[0]), counter=fmtx_sine(s->phase[1]);
    int32_t tint=fmtx_sine(s->phase[2]);
    s->noise^=s->noise<<13;s->noise^=s->noise>>17;s->noise^=s->noise<<5;
    s->water+=((int32_t)(s->noise>>17)-16384-s->water)>>((s->voice==TX_SLEEP || s->voice==TX_WATER)?6:4);
    if(s->voice==TX_HOWL){
        /* Related partials follow each throat, with a slightly delayed lower answer. */
        main=(main>>1)+(fmtx_sine(s->phase[0]*2u)>>3)+(fmtx_sine(s->phase[0]*3u)>>4);
        counter=(counter>>1)+(fmtx_sine(s->phase[1]*2u)>>3);
    }
    if (s->voice == TX_CHROME) {
        tint += fmtx_sine(s->phase[2] * 2u) >> 1;
        envelope += fmtx_sine(s->breath * 4u) >> 3;
    }
    const int32_t air=(s->water*(4096+(swell>>1)))>>14;
    int32_t l=((main>>2)+(counter>>4)+(tint>>5)+air);
    int32_t r=((counter>>2)+(main>>4)-(tint>>5)+air);
    if (s->voice == TX_ORBIT) {
        l = (l * (32768 - swell / 2)) >> 15;
        r = (r * (16384 + swell / 2)) >> 15;
    }
    l=(((l*envelope)>>15)*s->gain)>>16;
    r=(((r*envelope)>>15)*s->gain)>>16;
    const int32_t a=l<0?-l:l,b=r<0?-r:r;
    const int32_t level=(a+b)*8192;
    s->crest += (level-s->crest)>>(level>s->crest?8:12);
    if(s->voice==TX_SLEEP){
        const int32_t duck=32768-(s->gain*5>>3);
        *left=(*left*duck)>>15; *right=(*right*duck)>>15;
    }
    *left=fmtx_blend(*left,l); *right=fmtx_blend(*right,r);
}
#endif
