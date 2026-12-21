/* SPDX-License-Identifier: GPL-3.0-only */
/* Glass voices: up to four sine partials at fractional ratios of the note, all optionally phase-modulated by one more
 * sine (2-operator FM). A wavetable recipe is one single cycle, so it can only hold whole-number harmonics; these play
 * the inharmonic ones (cold glassy pads). They are BELL-engine presets after its generated bank (selectors
 * A_RECIPE_COUNT_7.., additive_percussion.h), browsed under PADS and BASS (MINI_PLACED, minimal_controls.c).
 * No extra RAM: the five oscillator phases reuse voice fields only a wavetable or ATMO voice uses. */
typedef struct {
    preset_t preset;
    int16_t mod[MOD_COUNT];       /* as A_PRESET_MOD: linear vibrato depth, converted on load */
    wt_patch_t env;               /* amplitude envelope and gain, as a wavetable recipe's */
    uint32_t ratio[4];            /* partial frequency / note frequency, Q16; 0 = unused */
    uint16_t level[4];            /* Q15; the levels sum to at most 1 */
    uint16_t halve[4];            /* once the swell is done, blocks per halving of the partial; 0 = held */
    uint32_t mod_ratio;           /* modulator frequency / note frequency, Q16; 0 = none */
    uint16_t index0,index1;       /* modulation index in radians (Q12) at note on and once the swell is done */
    uint16_t swell;               /* blocks */
    uint16_t fade_at;             /* blocks: when the halving partials start to fade */
} wt_glass_t;
#define COMMA ,
#define WT_Q16(x) ((uint32_t)((x)*65536.0+0.5))
#define WT_Q12(x) ((uint16_t)((x)*4096.0+0.5))
#define WT_BLOCKS(seconds) ((uint16_t)((seconds)*FS/CTL+0.5))
#define WT_HALVE(tau) WT_BLOCKS((tau)*0.693147)
#define WT_RELEASE(tau) ((uint16_t)(32768.0-32768.0*CTL/(FS*(tau))+0.5))
/* 2 s linear swell, held, 1.6 s release time constant: the attack of a bowed glass, never a noise burst. Gains put a
 * held chord at the RMS of PADS HOLLOW / GLASSAIR (about -22.5 dBFS in the reference render). */
#define WT_GLASS_ENV(gain) {WT_BLOCKS(2.0)?(uint32_t)(32767/WT_BLOCKS(2.0)):1u,32767,32767,WT_RELEASE(1.6),0,(gain),0,0,0,0,0,0}
/* attack seconds, decay time constant to the sustain level (Q15), release time constant. */
#define WT_ENV(attack,decay,sustain,release,gain) {(uint32_t)(32767/(WT_BLOCKS(attack)?WT_BLOCKS(attack):1u)),WT_RELEASE(decay),(sustain),WT_RELEASE(release),0,(gain),0,0,0,0,0,0}
/* Glass basses: a hollow near-sine body; the metallic bite is a high FM index and fractional partials that fade
 * within the first tenth of a second. Mono (or legato with glide), no vibrato. Gains
 * put the bass phrase near -25 LUFS, mid-range of the factory BASS bank. */
#define WT_GLASS_BASS(name,selector,mono_extra,chorus,reverb) \
    {name,{64,64,64,16,64,64,64,(selector)},{0,127,127,64},0,1,FX(0,chorus,0,reverb),ARP(0,2,1,70),.x={mono_extra}}
#define WT_GLASS_PRESET(name,selector,chorus,reverb) \
    {name,{64,64,64,16,64,64,64,(selector)},{0,127,127,64},0,0,FX(0,chorus,0,reverb),ARP(0,2,1,70)}
static const wt_glass_t WT_GLASS[WT_GLASS_COUNT]={
    /* 1 : 1.41 FM, low index swelling 0.6 -> 1.15 rad over 3.5 s. */
    {WT_GLASS_PRESET("COLDGLAS",A_RECIPE_COUNT_7+0u,12,28),{0,0,18,5,0,0},WT_GLASS_ENV(10400),
     {WT_Q16(1.0)},{32767},{0},WT_Q16(1.41),WT_Q12(0.6),WT_Q12(1.15),WT_BLOCKS(3.5)},
    /* The 1 : 1.41 voice as a pair 5.5 cents apart: slow beating. */
    {WT_GLASS_PRESET("TWINCOLD",A_RECIPE_COUNT_7+1u,16,26),{0,0,18,4,0,0},WT_GLASS_ENV(14700),
     {WT_Q16(0.998413),WT_Q16(1.001590)},{16384,16383},{0},WT_Q16(1.41),WT_Q12(0.6),WT_Q12(1.15),WT_BLOCKS(3.5)},
    /* BASS (MINI_PLACED). DnB sub: sine body, a 3.53 clank and index 2.4 -> 0.15 within 0.1 s. */
    {WT_GLASS_BASS("DNBCLANK",A_RECIPE_COUNT_7+2u,P_VOICE+1 COMMA V_MONO,0,0),{0},WT_ENV(0.003,0.5,32767,0.10,14700),
     {WT_Q16(1.0),WT_Q16(3.53)},{26000,6700},{0,WT_HALVE(0.03)},WT_Q16(1.41),WT_Q12(2.4),WT_Q12(0.15),WT_BLOCKS(0.10),0},
    /* Rubbery round legato with glide: 1:1.41 index 1.6 -> 0.45 over 0.25 s. */
    {WT_GLASS_BASS("RUBBERFM",A_RECIPE_COUNT_7+3u,P_GLIDE+1 COMMA 54,0,0),{0},WT_ENV(0.004,0.5,32767,0.14,11700),
     {WT_Q16(1.0)},{32767},{0},WT_Q16(1.41),WT_Q12(1.6),WT_Q12(0.45),WT_BLOCKS(0.25),0},
    /* Plucky: decays to silence in under a second; partials 2.76 / 5.40 and index 1.5 -> 0.2 gone within 0.08 s. */
    {WT_GLASS_BASS("PLUCKICE",A_RECIPE_COUNT_7+4u,P_VOICE+1 COMMA V_MONO,0,4),{0},WT_ENV(0.002,0.22,0,0.08,32767),
     {WT_Q16(1.0),WT_Q16(2.76),WT_Q16(5.40)},{24000,5800,2900},{0,WT_HALVE(0.03),WT_HALVE(0.018)},WT_Q16(1.41),WT_Q12(1.5),WT_Q12(0.2),WT_BLOCKS(0.08),0},
    /* Growl: a 4.83 bite fading in 0.05 s, then the 1:1.5 index rises 0.3 -> 1.4 over 1.2 s while held. */
    {WT_GLASS_BASS("GROWLGLS",A_RECIPE_COUNT_7+5u,P_VOICE+1 COMMA V_MONO,0,0),{0},WT_ENV(0.005,0.5,32767,0.15,13600),
     {WT_Q16(1.0),WT_Q16(4.83)},{28000,4700},{0,WT_HALVE(0.05)},WT_Q16(1.5),WT_Q12(0.3),WT_Q12(1.4),WT_BLOCKS(1.2),0},
#include "wavetable_glass_bank.h"   /* the glass audition's YES set (tools/gen_glass_bank.py); selectors are their positions */
};
_Static_assert(WT_GLASS_ADOPTED+WT_GLASS_SHIPPED==WT_GLASS_COUNT,"additive_percussion.h counts the adopted bank");
/* Glass presets carry their own mod/glide/trim and skip the 46-column catalogue tables; the per-track selector history
 * (mini_voice_history) and the uint8 preset index bound the count. */
_Static_assert(A_RECIPE_COUNT_7+WT_GLASS_COUNT<=128u,"selector history covers 128 selectors");

/* The patch (envelope) a selector plays: a glass voice's own, or its wavetable recipe's. */
static const wt_patch_t *wt_patch_for(uint32_t engine,uint32_t selector)
{
    uint32_t g=a_glass_index(engine,selector);
    return g?&WT_GLASS[g-1u].env:&WT_PATCHES[a_recipe_index_for(engine,selector,60u)];
}
/* A sound's resting cutoff, the recipe's own filter as CUT (minimal_mod.c): its rest, 127 for none, for a glass voice
 * or a dedicated drum (their renders pass 127). Above 127 only as authored, kept by mod_filter_cut. */
static int32_t wt_rest_cut(uint32_t engine,uint32_t selector)
{
    if(a_glass_index(engine,selector) || dd_selected(engine,selector))return 127;
    const a_recipe_t *r=&A_RECIPES[a_recipe_index_for(engine,selector,60u)];int32_t tone=r->filter?r->tone:64;
    return tone!=64?110+(tone-64)/2:127;
}
/* EDIT 1 (64 is the sound as authored, exactly): RATI P_E2 scales the modulator ratio (or, without one, the upper
 * partials' distance from the fundamental) by 2^((v-64)/64); SWEL P_E4 the index swell time by 2^((v-64)/32); BEAT P_E6
 * detunes the partials by +-(v-64)*12/63 cents in alternate directions (beating); FADE P_MOVE_RATE scales the partials'
 * fade by 2^((64-v)/32) and, above 64, lets the FM depth fall from the attack (half-life about 7 s at 65, 1.5 s at 127). */
static uint32_t wt_glass_pow2(int32_t octaves_q10)   /* 2^(x/1024), Q16; x in [-4096,4096) */
{
    int32_t whole=octaves_q10>>10;uint32_t f=(uint32_t)(octaves_q10&1023);
    uint32_t r=65536u+((f*43025u)>>10)+((((f*f)>>10)*22512u)>>10);   /* 1 + 0.6565 f + 0.3435 f^2 */
    return whole>=0?r<<whole:r>>(-whole);
}
/* level * 2^(-blocks/halve), the fraction by a quadratic (within 0.3 %). */
static int32_t wt_glass_fade(int32_t level,uint32_t blocks,uint32_t halve)
{
    uint32_t k=blocks/halve;if(k>=15u)return 0;
    int32_t f=(int32_t)((blocks%halve)*32767u/halve);
    int32_t r=32768-((21512*f)>>15)+((((f*f)>>15)*5128)>>15);
    return ((level*r)>>15)>>k;
}
static __attribute__((noinline)) void wt_glass_render(track_t *t,voice_t *v,a_voice_t *s,uint32_t identity,const wt_glass_t *g,int32_t *out,uint32_t n,const vmod_t *m)
{
    const wt_patch_t *p=&g->env;
    uint32_t inc=m->inc;   /* fine tuning, glide, PITCH and vibrato */
    wt_drift_state_t *d=&wt_drift_states[identity];
    if(t->p[P_E5]!=64 || d->current) {
        uint32_t depth=WT_DRIFT_DEPTH[(uint32_t)(wt_drift_value(t->p[P_E5])-64)];
        int32_t drift=wt_drift_tick(d,identity,depth);
        inc+=(uint32_t)(((int32_t)(inc>>16)*drift)>>4);
    }
    /* The wavetable voice's envelope, unchanged. */
    uint32_t env=s->env;
    if(!v->gate)s->stage=3;
    if(s->stage==1u){env+=analog_env_step(p->attack,v->analog_amp);if(env>=32767u){env=32767u;s->stage=2;}}
    else if(s->stage==2u){uint32_t decay=32768u-(uint32_t)clamp((int32_t)analog_env_step(32768u-p->decay,v->analog_amp),0,32768);env=p->sustain+(((env-p->sustain)*decay)>>15);}
    else {uint32_t release=32768u-(uint32_t)clamp((int32_t)analog_env_step(32768u-p->release,v->analog_amp),0,32768);env=(env*release)>>15;}
    if(t->p[P_AON])env=v->stage==4u?0u:32767u;
    if(env<8u && s->stage!=1u)env=0;s->env=env;
    int32_t gain=mulq15(mulq15((int32_t)env,s->velocity),p->gain);
    gain=mulq15(mulq15(gain,m->amp1),24000);
    /* Modulation index: swells about as rise^1.5, scaled by HOME WAVE (none at 0, double at 127), falls with the tail. */
    uint32_t blocks=s->age>>CTL_LOG2;
    int32_t rati=t->p[P_E2],swel=t->p[P_E4],beat=t->p[P_E6],fade=t->p[P_MOVE_RATE];
    uint32_t swell=g->swell;if(swel!=64){swell=(uint32_t)(((uint64_t)swell*wt_glass_pow2((swel-64)*32))>>16);if(!swell)swell=1;}
    int32_t rise=blocks>=swell?32767:(int32_t)(blocks*32767u/swell);
    rise=mulq15(rise,(rise+32767)>>1);
    int32_t index=(g->index0+mulq15(g->index1-g->index0,rise))*clamp(t->p[P_E1],0,127)/64;
    if(fade>64)index=wt_glass_fade(index,blocks,WT_HALVE(8.0)*16u/(uint32_t)(fade-48)+1u);   /* the FM depth dies away from the attack */
    if(s->stage==3u)index=mulq15(index,(int32_t)env);
    int32_t scale=clamp((index*20861)>>12,0,65535);   /* radians Q12 -> phase per unit sine: 2^17 / (2 pi) */
    /* Phases: partials 0..3, then the modulator. */
    uint32_t *const slot[5]={&s->phase,&s->motion,(uint32_t *)&s->morph,(uint32_t *)&atmo_key_states[identity].bp,(uint32_t *)&atmo_key_states[identity].lp};
    uint32_t ph[4],step[4],count=0,used[4];int32_t level[4];
    uint32_t spread=rati==64?65536u:wt_glass_pow2((rati-64)*16);
    for(uint32_t k=0;k<4u;k++) {
        uint32_t ratio=g->ratio[k];
        if(ratio && rati!=64 && !g->mod_ratio && k)ratio=65536u+(uint32_t)(((int64_t)((int32_t)ratio-65536)*spread)>>16);
        if(ratio && beat!=64)ratio+=(uint32_t)(((int64_t)ratio*(beat-64)*(k&1u?1:-1)*69336)/630000000);
        uint64_t wide=((uint64_t)inc*ratio)>>16;
        if(!ratio || wide>=0x70000000u)continue;   /* above about 0.44 FS: left out, no aliasing */
        uint32_t halve=g->halve[k];if(halve && fade!=64){halve=(uint32_t)(((uint64_t)halve*wt_glass_pow2((64-fade)*32))>>16);if(!halve)halve=1;}
        int32_t l=g->level[k];if(halve && blocks>g->fade_at)l=wt_glass_fade(l,blocks-g->fade_at,halve);
        ph[count]=*slot[k];step[count]=(uint32_t)wide;level[count]=l;used[count++]=k;
    }
    uint32_t mod_ratio=g->mod_ratio;if(mod_ratio && rati!=64)mod_ratio=(uint32_t)(((uint64_t)mod_ratio*wt_glass_pow2((rati-64)*16))>>16);
    uint32_t mph=*slot[4],minc=(uint32_t)(((uint64_t)inc*mod_ratio)>>16);
    if(!g->mod_ratio)scale=0;
    int32_t mix[CTL];
    for(uint32_t i=0;i<n;i++) {
        uint32_t offset=0;if(scale){offset=(uint32_t)(osc_sine(mph)*scale);mph+=minc;}   /* no modulator: partials only */
        int32_t y=0;
        for(uint32_t k=0;k<count;k++){y+=mulq15(osc_sine(ph[k]+offset),level[k]);ph[k]+=step[k];}
        mix[i]=y;CPU1_CHECKPOINT(41,i);
    }
    for(uint32_t k=0;k<count;k++)*slot[used[k]]=ph[k];
    *slot[4]=mph;
    /* The wavetable voice's filter, VCA ramp and retrigger de-click, unchanged. */
    uint32_t filtered=mod_filter_on(t);
    tsvf_t filter;int32_t damping=0;
    if(filtered) {
        int32_t cut=mod_filter_cut(t,127)+m->cutoff+v->analog_cutoff;
        wt_filter_coefficients(&filter,m->worker,clamp(cut,0,127<<8),clamp(t->p[P_E3],0,127));damping=8192-t->p[P_E3]*7600/127;
    }
    int32_t amp=s->last_gain*32,da=gain-s->last_gain;s->last_gain=gain;
    int32_t last=s->last;uint32_t peak=0;
    for(uint32_t i=0;i<n;i++) {
        int32_t y=grand_diag_clip(mix[i],65535,0,s->recipe,s->slot);
        if(filtered)y=a_filter(&filter,damping,grand_diag_clip(y,30000,1,s->recipe,s->slot),&s->ic1,&s->ic2,1u);
        amp+=da;y=grand_diag_clip(mulq15(y,amp>>5),32767,2,s->recipe,s->slot);
        if(s->live==2u) {
            int32_t ramp=(y-last)*(int32_t)(i+1u);
            y=last+(n==CTL?(ramp+((ramp>>31)&(CTL-1)))>>CTL_LOG2:ramp/(int32_t)n);
        }
        out[i]+=y;s->last=y;uint32_t a=(uint32_t)(y<0?-y:y);if(a>peak)peak=a;
    }
    v->peak=peak;s->age+=n;if(s->live==2u)s->live=1u;if(!env)s->live=0;
    a_render_count(s->slot,0,n);a_render_count(s->slot,2,n);
}
