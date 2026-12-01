/* SPDX-License-Identifier: GPL-3.0-only */
/* CYCLE 4: native/audio-domain modulation patch bay.
 * This module lives in the common FM-1 engine (not a Web-only mock-up).
 * Eight independent scene presets; 4 banks x 6 editable edges per scene.
 * Every edge has selectable source, destination, bipolar depth, slew.
 * Source measurements are read on MAIN thread from atomics/scalars produced
 * by the real AUDIO thread. Destinations are applied only on MAIN thread
 * before audio parameter publication; never allocate or edit in audio ISR.
 * Cycle 5: edits persist on the device (ABI v3 patch record, A/B blobs; see the end of this file).
 */
#define AV_NSRC 10
#define AV_NDST 12
#define AV_BANKS 4
#define AV_SLOTS 6
#define AV_SCENES 8

typedef struct { uint8_t source,dest,slew; int8_t amount; } av_edge_t;
static av_edge_t av_patch[AV_SCENES][AV_BANKS][AV_SLOTS];
static uint8_t av_patch_ready[AV_SCENES];
static int32_t av_route_smoothed[AV_SLOTS];
static int16_t av_destinations[AV_NDST];
static const char *const av_source_names[AV_NSRC]={"LFO  ","AMP  ","LOW  ","MID  ","HIGH ","GRAIN","DRUM ","CLOUD","SLOW ","MOTION"};
static const char *const av_target_names[AV_NDST]={"SIZE ","DENS ","SCATR","DRIFT","SPACE","TONE ","SHIMR","WARP ","FORM ","HUE  ","MOUTH","MOTES"};
static int32_t av_dest_mod(int dst){return (unsigned)dst<AV_NDST?av_destinations[dst]:0;}
static av_edge_t *av_edge(int bank,int slot){return &av_patch[cur_planet%AV_SCENES][bank&3][slot%AV_SLOTS];}
static void av_patch_defaults(int scene){
    static const uint8_t sources[6][6]={
        {0,1,5,2,4,6},{8,1,2,5,0,4},{0,4,5,1,7,6},
        {8,1,2,0,5,4},{1,0,5,2,6,4},{5,1,2,4,8,0}};
    static const uint8_t targets[6][6]={
        {2,4,1,8,10,9},{0,4,5,8,7,9},{2,6,1,9,10,8},
        {5,4,0,8,9,11},{0,4,1,10,8,9},{1,4,0,7,9,11}};
    int b,i,profile=KT_PROFILE-1;
    if(profile<0||profile>5)profile=0;
    scene%=AV_SCENES;
    if(!av_patch_ready[scene]){
      for(b=0;b<AV_BANKS;b++)for(i=0;i<AV_SLOTS;i++){
        av_edge_t *e=&av_patch[scene][b][i];
        e->source=(sources[profile][i]+(b==1?2:(b==2?4:0))+(scene%3))%AV_NSRC;
        e->dest=targets[profile][i];
        if(b==1 && i==3)e->dest=7;
        if(b==2 && i==4)e->dest=11;
        if(b==3 && i==1)e->dest=6;
        e->amount=(int8_t)((i==1||i==3?-1:1)*(20+(i*5+scene*3+b*4)%28));
        e->slew=(uint8_t)(28+((scene+b+i*3)%6)*12);
      }
      av_patch_ready[scene]=1;
    }
}
static void av_patch_scene(int scene){
    int i;
    av_patch_defaults(scene);
    for(i=0;i<AV_SLOTS;i++)av_route_smoothed[i]=0;
    for(i=0;i<AV_NDST;i++)av_destinations[i]=0;
}
static int av_source_read(int id){
  switch(id){
    case 0: return av_lfo-64;
    case 1: return av_env/2;
    case 2: return av_low/2;
    case 3: return av_mid/2;
    case 4: return av_high/2;
    case 5: return av_burst/2;
    case 6: return av_drum/2;
    case 7: return clampi((int32_t)ao_grain_count*2,0,64);
    case 8: return kt_sine(now_ms*(46000u+S.p[P_DRIFT]*4000u))>>9;
    case 9: return (S.p[P_DRIFT]-63)/2;
    default:return 0;
  }
}
static void av_matrix_step(uint32_t dt){
  int i,s,src,dst,raw,diff,delta,rate;
  av_edge_t *e;
  for(i=0;i<AV_NDST;i++)av_destinations[i]=0;
  if(dt<1u)dt=1u;if(dt>80u)dt=80u;
  for(i=0;i<AV_SLOTS;i++){
    e=av_edge(S.pal,i);src=av_source_read(e->source);
    raw=(src*(int)e->amount)/64;
    /* user-controlled smoothing, 0=fast and 127=slow */
    rate=130-(int)e->slew;
    diff=raw-(int)av_route_smoothed[i];
    delta=(diff*(int32_t)dt*rate)/650;
    if(delta==0&&diff)delta=(diff>0?1:-1);
    if(diff>0&&delta>diff)delta=diff;
    if(diff<0&&delta<diff)delta=diff;
    av_route_smoothed[i]=clampi((int)av_route_smoothed[i]+delta,-95,95);
    dst=e->dest;
    av_destinations[dst]=(int16_t)clampi((int)av_destinations[dst]+(int)av_route_smoothed[i],-84,84);
  }
}
static void av_patch_edit_encoder(int e,int steps){
  av_edge_t *p=av_edge(S.pal,av_focus);
  if(e==0)p->source=(uint8_t)((p->source+AV_NSRC+(steps%AV_NSRC))%AV_NSRC);
  if(e==1)p->dest=(uint8_t)((p->dest+AV_NDST+(steps%AV_NDST))%AV_NDST);
  if(e==2)p->amount=(int8_t)clampi((int)p->amount+steps*3,-63,63);
  if(e==3)p->slew=(uint8_t)clampi((int)p->slew+steps*4,0,127);
  if(e==4)av_focus=(uint8_t)((av_focus+AV_SLOTS+(steps%AV_SLOTS))%AV_SLOTS);
  if(e==5){S.pal=(uint8_t)((S.pal+AV_BANKS+(steps%AV_BANKS))%AV_BANKS);glut_build(cur_planet);}
  for(int i=0;i<AV_SLOTS;i++)av_route_smoothed[i]=0;
}
/* Browser and any future device patch manager use the exact same setters. */
KT_API int kt_mod_get(int bank,int slot,int field){
  const av_edge_t *e;if((unsigned)bank>=AV_BANKS||(unsigned)slot>=AV_SLOTS)return -999;
  e=av_edge(bank,slot);
  if(field==0)return e->source;
  if(field==1)return e->dest;
  if(field==2)return e->amount;
  if(field==3)return e->slew;
  return -999;
}
KT_API void kt_mod_set(int bank,int slot,int field,int value){
  av_edge_t *e;if((unsigned)bank>=AV_BANKS||(unsigned)slot>=AV_SLOTS)return;
  e=av_edge(bank,slot);
  if(field==0)e->source=(uint8_t)clampi(value,0,AV_NSRC-1);
  if(field==1)e->dest=(uint8_t)clampi(value,0,AV_NDST-1);
  if(field==2)e->amount=(int8_t)clampi(value,-63,63);
  if(field==3)e->slew=(uint8_t)clampi(value,0,127);
  for(int i=0;i<AV_SLOTS;i++)av_route_smoothed[i]=0;
}
KT_API int kt_mod_get_scene(int scene,int bank,int slot,int field){
  const av_edge_t *e;
  if((unsigned)scene>=AV_SCENES||(unsigned)bank>=AV_BANKS||(unsigned)slot>=AV_SLOTS)return -999;
  av_patch_defaults(scene);
  e=&av_patch[scene][bank][slot];
  if(field==0)return e->source;
  if(field==1)return e->dest;
  if(field==2)return e->amount;
  if(field==3)return e->slew;
  return -999;
}
KT_API void kt_mod_set_scene(int scene,int bank,int slot,int field,int value){
  av_edge_t *e;
  if((unsigned)scene>=AV_SCENES||(unsigned)bank>=AV_BANKS||(unsigned)slot>=AV_SLOTS)return;
  av_patch_defaults(scene);
  e=&av_patch[scene][bank][slot];
  if(field==0)e->source=(uint8_t)clampi(value,0,AV_NSRC-1);
  if(field==1)e->dest=(uint8_t)clampi(value,0,AV_NDST-1);
  if(field==2)e->amount=(int8_t)clampi(value,-63,63);
  if(field==3)e->slew=(uint8_t)clampi(value,0,127);
}
KT_API int kt_mod_destination(int dest){return av_dest_mod(dest);}
KT_API int kt_mod_editing(void){return av_edit;}
KT_API int kt_mod_focus(void){return av_focus;}

/* ---- Cycle 5: the patch matrix persists (ABI v3). The v2 settings sector is unchanged (a v2 save still loads);
 * the 8 scenes x 4 banks x 6 routes go in their own record, written to two flash blobs in turn (A/B), each with
 * the store's CRC32 and this record's own checksum, sequence number and project id. The newest record that passes
 * every check wins; a cut or corrupted save leaves the other one standing. */
#define AV_PERSIST_TAG 0x3354504Du               /* "MPT3" */
typedef struct {
    uint32_t tag;  uint16_t ver; uint8_t profile, scenes;
    uint32_t seq;
    av_edge_t e[AV_SCENES][AV_BANKS][AV_SLOTS];
    uint32_t sum;                                /* FNV-1a over everything above */
} av_persist_t;
static uint32_t av_persist_sum(const av_persist_t *r)
{
    const uint8_t *p = (const uint8_t *)r; uint32_t h = 2166136261u, i;
    for (i = 0; i < (uint32_t)__builtin_offsetof(av_persist_t, sum); i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}
KT_API void kt_patch_export(av_persist_t *r, uint32_t seq)
{
    uint32_t i; uint8_t *p = (uint8_t *)r; int s;
    for (i = 0; i < (uint32_t)sizeof *r; i++) p[i] = 0;
    for (s = 0; s < AV_SCENES; s++) av_patch_defaults(s);
    r->tag = AV_PERSIST_TAG; r->ver = 3; r->profile = (uint8_t)KT_PROFILE; r->scenes = AV_SCENES; r->seq = seq;
    for (i = 0; i < (uint32_t)sizeof r->e; i++) ((uint8_t *)r->e)[i] = ((const uint8_t *)av_patch)[i];
    r->sum = av_persist_sum(r);
}
KT_API int kt_patch_valid(const av_persist_t *r)   /* 1: a whole, in-range record of this instrument */
{
    int s, b, i;
    if (r->tag != AV_PERSIST_TAG || r->ver != 3 || r->profile != (uint8_t)KT_PROFILE || r->scenes != AV_SCENES || r->sum != av_persist_sum(r)) return 0;
    for (s = 0; s < AV_SCENES; s++) for (b = 0; b < AV_BANKS; b++) for (i = 0; i < AV_SLOTS; i++) {
        const av_edge_t *e = &r->e[s][b][i];
        if (e->source >= AV_NSRC || e->dest >= AV_NDST || e->amount < -63 || e->amount > 63 || e->slew > 127) return 0;
    }
    return 1;
}
KT_API int kt_patch_import(const av_persist_t *r)  /* 0: taken; -1: refused, the matrix is untouched */
{
    int s;
    if (!kt_patch_valid(r)) return -1;
    for (s = 0; s < AV_SCENES; s++) av_patch_ready[s] = 1;
    { uint32_t i; for (i = 0; i < (uint32_t)sizeof av_patch; i++) ((uint8_t *)av_patch)[i] = ((const uint8_t *)r->e)[i]; }
    for (s = 0; s < AV_SLOTS; s++) av_route_smoothed[s] = 0;
    for (s = 0; s < AV_NDST; s++) av_destinations[s] = 0;
    return 0;
}
KT_API int kt_patch_record_size(void) { return (int)sizeof(av_persist_t); }
