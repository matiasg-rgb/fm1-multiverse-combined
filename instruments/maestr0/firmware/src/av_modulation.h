/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 MULTIVERSE — EXPRESSIVE SIGNAL FIELD, CYCLE 3
 * Integer-only, statically allocated; no allocation in audio interrupt.
 * LOW/MID/HIGH follow actual stereo PCM from post-effects signal and not
 * browser canvas time. Burst follows number of real grain creation events.
 * All geometry uses the very same RGB565 framebuffer on FM-1 and in WASM.
 */
static uint32_t av_prior_grains, av_smooth_tick;
static int32_t av_env, av_low, av_mid, av_high, av_burst, av_space, av_drum;
static int32_t av_lfo;
static int32_t av_slew(int32_t was, int32_t target, uint32_t dt, int attack, int release) {
    int32_t factor = target > was ? attack : release;
    int32_t step = (target - was) * (int32_t)(dt > 80u ? 80u : dt) * factor / 1024;
    if(step == 0 && target != was) step = target > was ? 1 : -1;
    return clampi(was + step, 0, 127);
}
static void av_tick(uint32_t dt) {
    uint32_t events=ao_grain_events, diff=events-av_prior_grains;
    av_prior_grains=events;
    /* milliseconds are bounded; convergence is frame-rate independent. */
    if(dt<1u)dt=1u;
    av_env=av_slew(av_env,clampi(ao_peak/100,0,127),dt,18,5);
    av_low=av_slew(av_low,clampi((int32_t)ao_band_low/30,0,127),dt,15,6);
    av_mid=av_slew(av_mid,clampi((int32_t)ao_band_mid/30,0,127),dt,15,6);
    av_high=av_slew(av_high,clampi((int32_t)ao_band_high/30,0,127),dt,19,8);
    av_space=av_slew(av_space,clampi(ap_wet/260,0,127),dt,6,7);
    av_drum=av_slew(av_drum,clampi((a_kick_env+a_snare_env+a_hat_env)/140,0,127),dt,27,12);
    /* The impulse rises on grain creation, then fades even when voice sustains. */
    if(diff > 0u)av_burst=clampi(av_burst+(int32_t)(diff>20u?20u:diff)*18,0,127);
    else av_burst=clampi(av_burst-(int32_t)(dt*2u),0,127);
    av_lfo=(kt_sine(now_ms*(240000u+(uint32_t)S.p[P_DRIFT]*19200u))>>9)+64;
    av_smooth_tick=now_ms;
}
/* These draw helpers are shared between native and wasm, after f_dot/f_line. */
static void av_geometry(void) {
    const kt_planet_t *P=&KT_PLANETS[cur_planet];
    uint16_t cold=RGB565(P->gl0[0],P->gl0[1],P->gl0[2]);
    uint16_t warm=RGB565(P->gl2[0],P->gl2[1],P->gl2[2]);
    uint16_t mid=RGB565(P->gl1[0],P->gl1[1],P->gl1[2]);
    int i, x,y,depth=1+S.p[P_SCAT]/25, dx=(av_lfo-64)/12;
    /* EDIT physical key (S.lens) cycles three shape families; LFO routes colours. */
    if(S.lens==0){
        /* orbit filaments: mid follows sound body, high draws glitter edges */
        for(i=0;i<4;i++){
            int r=36+i*10+av_low/10+av_dest_mod(8)/5;
            int a=(int)(now_ms/16u)+(i*123);
            int px=60+(kt_sine((uint32_t)a*11900000u)*r>>15);
            int py=60+(kt_sine((uint32_t)a*11900000u+0x40000000u)*r>>15);
            f_dot(px,py,scale565((i&1)?warm:mid,72u+((uint32_t)av_mid*110u)/127u));
            if(av_high>10)f_line(px,py,px+(av_high/20),py-(av_high/22),scale565(warm,(uint32_t)(av_high+50)));
        }
    } else if(S.lens==1){
        /* braided spectral waveform plotted on frame edges, preserving subject */
        for(i=2;i<117;i++){
            uint32_t ph=(uint32_t)i*(14000000u+(uint32_t)S.p[P_DRIFT]*40000u)+now_ms*130000u;
            int q=(kt_sine(ph)*((av_mid>>4)+2))>>15;
            f_dot(i,3+q,scale565(warm,80u+(uint32_t)av_high));
            f_dot(i,115-q,scale565(mid,70u+(uint32_t)av_low));
        }
    }else{
        /* harmonic staircase, calculated from measured post-effects bands */
        for(i=0;i<9;i++){
            int cx=7+i*13, h=2+((av_low*(9-i)+av_mid*(i+2)+av_high*(i%3+1))/145);
            if(h>27)h=27;
            for(y=0;y<h;y++)f_dot(cx,110-y,scale565((i&1)?mid:warm,60u+(uint32_t)h*4u));
        }
    }
    /* A finite trigger halo: genuine new grain events, never a self-timed sparkle. */
    if(av_burst>5){
      int count=clampi(1+av_burst/13+av_dest_mod(11)/6,1,24);
      for(i=0;i<count;i++){
        uint32_t h=kt_hash((ao_grain_events<<7)+(uint32_t)i*0x9e3779b9u);
        x=clampi(7+(int)(h%105u)+dx,0,LW-1);y=clampi(9+(int)((h>>10)%98u),0,LH-1);
        f_dot(x,y,scale565((i&1)?warm:cold,(uint32_t)(80+av_burst)));
      }
    }
    (void)depth;
}

/* CYCLE 4 / Six deliberately distinct, signal-derived motion signatures.
 * Restrained border-layer marks preserve focal character detail in 120x120.
 * These are rendered by the actual device display pipeline, not by browser CSS.
 */
static void av_signature(void){
    const kt_planet_t *P=&KT_PLANETS[cur_planet];
    uint16_t cool=RGB565(P->gl1[0],P->gl1[1],P->gl1[2]);
    uint16_t light=RGB565(P->gl2[0],P->gl2[1],P->gl2[2]);
    int k, a, v;
#if KT_PROFILE==1
    /* MARTIAN / phosphor voice-formant probes and broken frequency columns. */
    for(k=0;k<11;k++){
      int h=1+((av_mid*(k%3+1)+av_high*(10-k))/55)%13;
      int x=4+k;
      f_line(x,97-h,x,97,scale565(k%2?cool:light,65u+av_env));
      f_line(119-x,97-h,119-x,97,scale565(k%2?light:cool,65u+av_env));
    }
    if(av_burst>16){int sy=15+av_burst/10;f_line(7,sy,19,sy-2,light);f_line(101,sy-2,113,sy,light);}
#elif KT_PROFILE==2
    /* BLUE MARS / living temple columns and slow orbital lattice. */
    for(k=0;k<5;k++){
      int h=8+((av_low+av_space)/8)+((k+cur_planet)%3)*4;
      int x=5+k*3;
      f_line(x,108,x,108-h,scale565(cool,50u+av_low));
      f_line(119-x,108,119-x,108-h,scale565(light,50u+av_low));
    }
    if(av_env>13){int y=17-av_env/20;f_line(7,y,26,y+3,cool);f_line(94,y+3,113,y,light);}
#elif KT_PROFILE==3
    /* ROBOT DUO / clocked rim LEDs, deliberately asymmetric stereo motion. */
    for(k=0;k<10;k++){
      int h=2+((av_high+k*13+av_burst)/22)%12;
      int x=4+k*2;
      f_line(x,100-h,x,100,scale565(k&1?cool:light,70u+av_high));
      f_line(119-x,100-h/2,119-x,100,scale565(k&1?light:cool,70u+av_mid));
    }
    if(av_drum>15){f_line(7,9,20,9,light);f_line(100,9,113,9,cool);}
#elif KT_PROFILE==4
    /* WINTER / quietly drifting snow and a soft granular music staff. */
    for(k=0;k<13;k++){
      uint32_t hash=kt_hash((uint32_t)k*4781u+(uint32_t)cur_planet*3101u);
      int x=(k&1)?4+(int)(hash%14u):103+(int)(hash%13u);
      int y=10+(int)((hash>>9)%92u)+(int)(now_ms/(60u+(uint32_t)k*13u))%9;
      if(y>104)y-=94;
      f_dot(x,y,scale565(light,70u+av_high));
      if(av_burst>44)f_dot(x+1,y,scale565(cool,105u+av_burst));
    }
    for(k=0;k<3;k++)f_line(3,100+k*3,18,100+k*3,scale565(cool,36u+av_low/2));
#elif KT_PROFILE==5
    /* SCHNAUZER DUET / two independent register traces at image margins. */
    for(k=0;k<13;k++){
      a=(int)(kt_sine(now_ms*(38000u+(uint32_t)k*250u)+(uint32_t)k*120000000u)>>13);
      v=2+(av_low+av_env)/23;
      f_dot(6+k,18+clampi(a*v/5,-15,15),scale565(cool,72u+av_low));
      a=(int)(kt_sine(now_ms*(65000u+(uint32_t)k*200u)+(uint32_t)k*193000000u)>>13);
      v=2+(av_mid+av_high)/29;
      f_dot(101+k,18+clampi(a*v/5,-15,15),scale565(light,72u+av_mid));
    }
    if(av_burst>20){f_dot(18,30,light);f_dot(102,30,cool);}
#elif KT_PROFILE==6
    /* VIDEO RESONANCE / phase/topology graph mapped from source grains. */
    for(k=0;k<8;k++){
      int y=10+k*12;
      int x=4+clampi(av_low/22+((k*13+cur_planet*7)%9),0,16);
      f_dot(x,y,scale565(cool,65u+av_low));
      f_dot(119-x,y+clampi(av_mid/35,-1,4),scale565(light,65u+av_high));
      if(k>0&&av_burst>25)f_line(x,y,x+3,y+2,scale565(light,40u+av_burst));
    }
    if(av_space>22){int q=6+av_space/10;f_line(7,7+q,17,7+q,scale565(cool,58u+av_space));}
#endif
}

static void av_modulate_scene(uint32_t dt){
    const kt_planet_t *P=&KT_PLANETS[cur_planet];
    uint16_t tint=RGB565(P->gl1[0],P->gl1[1],P->gl1[2]);
    uint16_t row[LW];
    int y,x,dx,route=(int)(S.pal&3u);
    int energy=(av_low+av_mid+av_high)/3;
    int power=clampi(energy/25+av_burst/35+S.p[P_SCAT]/45+av_dest_mod(7)/9,0,15);
    /* Spectral shear is level-dependent but uses a different transfer function
       for each route. Low -> broad waves; mid -> alternating folds; high ->
       fine angular ripples; FX -> smeared slow spatial drift. */
    for(y=9;y<112;y++){
        int32_t angle=(int32_t)(now_ms*70000u+(uint32_t)y*(route==2?51500000u:23500000u));
        int l=(kt_sine((uint32_t)angle)*power)>>15;
        int a=(av_lfo-64)/27;
        if(route==1)l+=(((y/5)&1)?av_mid/35:-av_mid/35);
        if(route==2)l+=(kt_sine((uint32_t)angle*3u)*av_high>>21);
        if(route==3)l=(kt_sine((uint32_t)angle/3u)*clampi(av_space/18,0,8))>>15;
        dx=clampi(l+a+av_dest_mod(7)/12,-15,15);
        for(x=0;x<LW;x++){int px=clampi(x+dx,0,LW-1);row[x]=kt_frame[y*LW+px];}
        for(x=0;x<LW;x++){
            uint16_t c=row[x];
            /* Iridescent shade tied to genuine high band and reverb control. */
            if(KT_PROFILE!=20 && (route==2 || av_dest_mod(9)>15) && av_high>6 && ((x+y+(int)(now_ms>>5))&15)==0)
                c=mix565(c,tint,(uint32_t)clampi(av_high/2,0,85));
            kt_frame[y*LW+x]=c;
        }
    }
#if !W_NO_GENERIC_GEOM
    av_geometry();
    av_signature();
#endif
    (void)dt;
}
/* Existing stable telemetry indices 0..8 remain backward compatible.
 * 9..14 expose new smoothed spectral bands and physically controllable shapes. */
KT_API uint32_t kt_av_bus(uint32_t i){
    switch(i){
      case 0:return (uint32_t)clampi(av_env,0,127);
      case 1:return (uint32_t)clampi((int32_t)ao_grain_count*4,0,127);
      case 2:return (uint32_t)clampi((int32_t)ao_voice_count*12,0,127);
      case 3:return (uint32_t)clampi(av_drum,0,127);
      case 4:return (uint32_t)clampi(av_space,0,127);
      case 5:return (uint32_t)clampi(av_lfo,0,127);
      case 6:return (uint32_t)S.p[P_TONE];
      case 7:return S.pal&3u;
      case 8:return ao_grain_events;
      case 9:return (uint32_t)clampi(av_low,0,127);
      case 10:return (uint32_t)clampi(av_mid,0,127);
      case 11:return (uint32_t)clampi(av_high,0,127);
      case 12:return (uint32_t)clampi(av_burst,0,127);
      case 13:return (uint32_t)(S.lens%3u);
      case 14:return (uint32_t)clampi((av_low+av_mid+av_high)/3,0,127);
      case 15:return (uint32_t)av_edit;
      case 16:return (uint32_t)av_focus;
      case 17:return (uint32_t)S.pal;
      case 18:return (uint32_t)clampi(av_dest_mod(7)+64,0,127);
      case 19:return (uint32_t)clampi(av_dest_mod(8)+64,0,127);
      case 20:return (uint32_t)clampi(av_dest_mod(9)+64,0,127);
      case 21:return (uint32_t)clampi(av_dest_mod(10)+64,0,127);
      case 22:return (uint32_t)clampi(av_dest_mod(11)+64,0,127);
      default:return 0;
    }
}
