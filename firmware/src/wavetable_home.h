/* SPDX-License-Identifier: GPL-3.0-only */
/* One manual source position plus an independent, continuous track LFO.
 * Adjacent anchors share the existing oscillator phase and envelope. */
#include "wavetable_home_tables.h"
typedef struct {int32_t value,step,target;uint32_t active;} wt_home_block_t;
static uint32_t wt_move_phase[NTRK];
static void wt_move_block(uint32_t n)
{
    for(uint32_t t=0;t<NTRK;t++)if(trk[t].p[P_MOVE_DEPTH])
        {uint32_t increment=LFO_INC[(uint32_t)trk[t].p[P_MOVE_RATE]&127u];
        wt_move_phase[t]+=n==CTL?increment:(uint32_t)(((uint64_t)increment*n)/CTL);}
}
static int32_t wt_home_colour(int32_t value,uint32_t pwm)
{
    (void)pwm;value=clamp(value,0,127)-64;
    return value<0?value*32767/64:value*32767/63;
}
/* Five fixed, measured gain points use the existing smoothed VCA. There is
 * no level follower, extra sample stage, oscillator or persistent state. */
static int32_t wt_home_gain_q14(uint32_t recipe,int32_t position)
{
    uint32_t x=(uint32_t)(clamp(position,-32767,32767)+32768),i=x>>14;
    const uint16_t *g=WT_HOME_GAIN[recipe];
    return g[i]+(((int32_t)(g[i+1u]-g[i])*(int32_t)(x&16383u))>>14);
}
static inline int wt_home_needed(const track_t *t,const a_voice_t *a,int32_t shape)
{return a->home_colour || t->p[P_E1]!=64 || t->p[P_MOVE_DEPTH] || shape!=(64<<8);}
static wt_home_block_t wt_home_begin(const track_t *t,a_voice_t *a,uint32_t n,int32_t shape)
{
    int32_t target=wt_home_colour(t->p[P_E1],0)+(shape-(64<<8))*2;
    int32_t depth=clamp(t->p[P_MOVE_DEPTH],0,127)*258;uint32_t limit=WT_HOME_DEPTH_MAX[a->recipe];
    if(depth && limit!=127u)depth=depth*(int32_t)limit/127;
    if(depth)target+=mulq15(osc_sine(wt_move_phase[t-trk]),depth);
    /* Reflection keeps the LFO moving at both boundaries; clipping creates plateaus. */
    target=clamp(target,-98301,98301);
    if(target>32767)target=65534-target;else if(target< -32767)target=-65534-target;
    int32_t before=a->home_colour,delta=target-before;
    return (wt_home_block_t){before,n==CTL?delta/CTL:delta/(int32_t)n,target,(uint32_t)(before!=0||target!=0)};
}
static void wt_home_finish(a_voice_t *a,wt_home_block_t h)
{a->home_colour=h.target;CPU1_CHECKPOINT(90,1);}
/* Alternate texture excitations: short held grains and sparse bipolar grains.
 * Replace the former spectral tilt; no second texture engine or filter stage. */
static inline int32_t wt_grain(int32_t x,int32_t *held,uint32_t age,uint32_t seed,int32_t colour)
{
    x=clamp(x,-65535,65535);if(!(age&3u))*held=x;
    int32_t alternate=colour<0?*held:((seed^(age*0x9e3779b9u))&0x80000000u)?0:(x*181)>>7;
    int32_t amount=colour<0?-colour:colour;
    return x+((((alternate-x)/2)*amount)>>14);
}
static void wt_home_texture(a_voice_t *a,wt_home_block_t h,int32_t *pcm,uint32_t n)
{
    int32_t colour=h.value;
    for(uint32_t i=0;i<n;i++){colour+=h.step;pcm[i]=wt_grain(pcm[i],&a->morph,a->age+i,a->random,colour);CPU1_CHECKPOINT(88,i);}
}
