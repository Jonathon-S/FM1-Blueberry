/* SPDX-License-Identifier: GPL-3.0-only */
/* Original single-oscillator wavetable engine; shared UI names remain adapters. */
#ifndef CPU1_CHECKPOINT
#define CPU1_CHECKPOINT(phase,word) ((void)0)
#endif
#include "additive_filter.h"
static int wt_endpoints_available(uint32_t engine){return engine<NENGINES && engine!=4u && engine!=5u;}
typedef struct {uint32_t ratio;int16_t detune;uint16_t level;uint8_t wave,duty;} a_va_t;
typedef struct {
    uint32_t drive,noise_decay,noise_release; /* Neutral drive field is retained only for authored-data fingerprints. */
    a_va_t va[3];
    uint16_t first,noise;int16_t transient;
    uint16_t transient_level,gain,noise_sustain;
    a_band_t noise_band,va_band;
    uint8_t count,vcount,kind,tone,res,filter;int8_t noise_color;
    uint8_t rate,root,compact;
} a_recipe_t;
_Static_assert(sizeof(a_recipe_t)==80 && __builtin_offsetof(a_recipe_t,first)==48 &&
               __builtin_offsetof(a_recipe_t,count)==68,"recipe layout");

#include "additive_presets.h"
#include "additive_percussion.h"
#include "wavetable_bank.h"
_Static_assert(NELEM(WT_OFFSET)==WT_BASE_WAVES,"bank and selectors agree");
typedef struct {uint32_t attack;uint16_t decay,sustain,release,noise,gain;uint8_t wave,oneshot;int8_t tuning;uint8_t sweep,texture_mode,texture_rate;} wt_patch_t;
#include "wavetable_patches.h"
#define ATMO_TEXTURE_CHECKPOINT(i) CPU1_CHECKPOINT(41,i)
#include "wavetable_texture.h"
#include "wavetable_key.h"
typedef struct {
    uint32_t phase,age,random,motion,env;
    int32_t ic1,ic2,last,last_gain,morph;
    uint16_t velocity;
    uint16_t recipe;
    uint8_t live,slot,stage,mip,previous_mip,pad[1];
    int32_t home_colour;
} a_voice_t;
_Static_assert(sizeof(a_voice_t)==56 && __builtin_offsetof(a_voice_t,recipe)==42 && __builtin_offsetof(a_voice_t,pad)==49,"bounded wide-recipe voice state");
#include "additive_storage_layout.h"
#define NV_MAP_COUNT 0u
#define a_map_unbind(slot) ((void)0)
#define a_map_bind(slot,id) ((void)0)
#define a_map_swap(a,b) ((void)0)
#define a_map_can_start(t,v,note) 1
#define a_map_active(s) 0
#define a_map_render_workers(mask) ((void)0)
#define a_map_control_boundary() ((void)0)
#define a_recipe_for(s) (&A_RECIPES[(s)->recipe])
static a_voice_t a_voices[A_VOICE_STORAGE_COUNT] __attribute__((section(".pool")));
/* Two words per voice: ATMO KEY's resonator (wavetable_key.h), or two glass partial phases (wavetable_glass.h).
 * Beside the voice so a_voice_t keeps its checked size; the core-1 recovery checkpoints them with it (mix_recovery.c). */
static atmo_key_state_t atmo_key_recovery[NVOICE] __attribute__((section(".pool")));
static atmo_key_state_t atmo_key_states[A_VOICE_STORAGE_COUNT] __attribute__((section(".pool")));
static a_voice_t a_voice_empty __attribute__((section(".pool")));
static uint32_t a_rendered_partials[NPART],a_rendered_transients[NPART],a_evaluated_partials[NPART];
static struct {uint32_t active,slot,worker_mask,counts[3],clips[3];} a_parallel __attribute__((section(".pool")));
static void a_render_count(uint32_t slot,uint32_t kind,uint32_t n)
{
    if(a_parallel.active && a_parallel.slot==slot)a_parallel.counts[kind]+=n;
    else (kind==0?a_rendered_partials:kind==1?a_rendered_transients:a_evaluated_partials)[slot/NVOICE]+=n;
}
/* Immutable boot copies remove XIP sample traffic for the hot original Lead
 * source and all40 additions. Keep the linker-verified8KiB pool reserve.
 * The BASIC raw-wave chains (64..) follow them in flash and stay XIP. */
enum {WT_RAM_WAVES=7,WT_NEW_FIRST=24,WT_NEW_LAST=64,WT_NEW_SAMPLES=40*519,
      WT_NEW_OFFSET=NELEM(WT_FLASH)-WT_BASIC_SAMPLES-WT_NEW_SAMPLES};
_Static_assert(WT_NEW_OFFSET>=WT_RAM_WAVES*519u,"original and new chains do not overlap");
static int16_t wt_ram[WT_RAM_WAVES*519u] __attribute__((section(".pool")));   /* (was .lowram: that SRAM now holds hot code, app.ld) */
static int16_t wt_new_ram[WT_NEW_SAMPLES] __attribute__((section(".pool")));
static uint8_t wt_ready;
static void a_ram_sine_init(void)
{
    if(!wt_ready){memcpy(wt_ram,WT_FLASH,sizeof wt_ram);
        memcpy(wt_new_ram,WT_FLASH+WT_NEW_OFFSET,sizeof wt_new_ram);wt_ready=1;}
}
static a_voice_t *a_voice_at(uint32_t track,uint32_t slot)
{uint32_t id=a_voice_storage_index(track,slot);return id<A_VOICE_STORAGE_COUNT?&a_voices[id]:&a_voice_empty;}
static a_voice_t *a_state(const track_t *t,const voice_t *v){return a_voice_at(t-trk,v-t->v);}
#include "wavetable_noise.h"
#include "wavetable_drift.h"
static void a_voice_binding_swap(uint32_t t,uint32_t a,uint32_t b)
{if(FM1_TRACK_LIMIT_POLICY){uint8_t id=a_voice_ids[t][a];a_voice_ids[t][a]=a_voice_ids[t][b];a_voice_ids[t][b]=id;}
 else {a_voice_t v=*a_voice_at(t,a);*a_voice_at(t,a)=*a_voice_at(t,b);*a_voice_at(t,b)=v;wt_noise_swap(t,a,b);
       wt_drift_state_t d=*wt_drift_at(t,a);*wt_drift_at(t,a)=*wt_drift_at(t,b);*wt_drift_at(t,b)=d;}}
#include "additive_release.c"
#include "breaks.h"
#include "grand_diagnostic.h"
static int32_t control_pitch_q[NTRK];
static void additive_note_on(track_t *t,voice_t *v)
{
    a_voice_t *s=a_state(t,v);if(s==&a_voice_empty)return;
    int32_t last=s->live?s->last:0;uint32_t restart=s->live && v->peak;
    memset(s,0,sizeof *s);s->last=last;s->live=restart?2:1;s->stage=1;
    if(t->engine==5u)atmo_key_states[s-a_voices]=(atmo_key_state_t){0,0};   /* KEY's resonator starts at rest */
    wt_noise_reset((uint32_t)(t-trk),(uint32_t)(v-t->v));
    s->slot=(uint8_t)((t-trk)*NVOICE+(v-t->v));s->velocity=(uint16_t)(v->vel>127?32767:v->vel*258u);
    s->recipe=(uint16_t)a_recipe_index(t,t->engine,v->note);
    if(t->engine!=ENGI_DRUM && t->p[P_E5]==64) {wt_drift_state_t *d=wt_drift_at((uint32_t)(t-trk),(uint32_t)(v-t->v));if(d && d->current)d->current=0;}
    if(wt_endpoints_available(t->engine))s->motion=(uint32_t)clamp(t->p[P_WAVE_A],0,WT_BASE_WAVES)|((uint32_t)clamp(t->p[P_WAVE_B],0,WT_BASE_WAVES)<<WT_ENDPOINT_BITS);
    s->random=0x9e3779b9u^(v->age*747796405u)^s->slot;if(!s->random)s->random=1;
    if(t->engine==WT_GLASS_ENGINE && (s->pad[0]=(uint8_t)a_glass_index(t->engine,(uint32_t)t->p[P_E7]))) {
        s->motion=0;atmo_key_states[s-a_voices]=(atmo_key_state_t){0,0};   /* glass phases (wavetable_glass.h) */
    }
    {uint32_t kit=a_brk_index(t->engine,(uint32_t)t->p[P_E7]),one=a_brk_single(t->engine,(uint32_t)t->p[P_E7]);   /* BREAKS (breaks.h) */
     if(kit || one)brk_note_on(t,v,s,kit?kit-1u:BRK_ONE|(one-1u));}
}
static int additive_done(track_t *t,voice_t *v){return !a_state(t,v)->live;}
typedef struct {const int16_t *row;uint32_t bits;} wt_reader_t;
static inline wt_reader_t wt_reader(uint32_t wave,uint32_t mip)
{
    uint32_t at=WT_OFFSET[wave][mip];
    const int16_t *row=wave<WT_RAM_WAVES?wt_ram+at:
        wave>=WT_NEW_FIRST && wave<WT_NEW_LAST?wt_new_ram+(at-WT_NEW_OFFSET):WT_FLASH+at;
    return (wt_reader_t){row,WT_BITS[wave][mip]};
}
static inline __attribute__((always_inline)) int32_t wt_read(uint32_t phase,const wt_reader_t *r)
{
    uint32_t position=phase>>(17u-r->bits),index=position>>15,fraction=position&32767u;
    int32_t a=r->row[index],b=r->row[index+1u];return a+(((b-a)*(int32_t)fraction)>>15);
}
static inline int32_t wt_lookup(uint32_t phase,uint32_t wave,uint32_t mip)
{wt_reader_t r=wt_reader(wave,mip);return wt_read(phase,&r);}
static uint32_t wt_mip(uint32_t increment,uint32_t wave)
{uint32_t m=0,limit=WT_MIP_FIRST[wave];while(m<6u && increment>limit){m++;limit<<=1;}return m;}
static inline __attribute__((always_inline)) int32_t a_filter(const tsvf_t *c,int32_t damping,int32_t in,int32_t *ic1,int32_t *ic2,uint32_t type)
{
    /* Exhaustive coefficient bounds in additive_arithmetic_test prove these
     * sums fit int32 for input +/-30000 and stored states +/-150000. */
    int32_t v3=in-*ic2,bp=(c->a1* *ic1+c->a2*v3)>>13;
    int32_t lp=*ic2+((c->a2* *ic1+c->a3*v3)>>13);
    *ic1=clamp(2*bp-*ic1,-150000,150000);*ic2=clamp(2*lp-*ic2,-150000,150000);
    if(type==1u)return lp;
    if(type==2u)return bp;
    int32_t hp=in-((damping*bp)>>12)-lp;
    return type==2u?bp:type==3u?hp:type==4u?hp+lp:lp;
}
#include "wavetable_filter.h"
#include "wavetable_home.h"
/* Positive uint16 table entries: both cross-products and shifted numerators fit uint32. */
static inline int32_t wt_custom_gain(const wt_custom_norm_t *a,const wt_custom_norm_t *b)
{
    return (uint32_t)a->rms*b->peak<=32700u*b->rms ?
        (int32_t)(((uint32_t)a->rms<<15)/b->rms):(int32_t)((32700u<<15)/b->peak);
}
/* Static source gain preserves articulation and velocity; no loudness work in the sample loop. */
static int32_t wt_factory_gain(int32_t gain,const a_recipe_t *r)
{
#ifndef FM1_FACTORY_REFERENCE_GAIN
    if(r->gain!=32767u)return mulq15(gain,r->gain);
#endif
    return gain;
}
#include "wavetable_glass.h"
/* ATMO texture EDIT 1 (64 / 0 are the patch as authored, exactly). RATE (P_MOVE_RATE) is the texture's speed: the
 * generator runs 2^((v-64)/32) samples per output sample (0.25x .. 2x, held or decimated), so every mode slows or
 * hurries (held below 64, decimated above). */
static uint32_t wt_hash(uint32_t x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);}
static __attribute__((noinline)) int wt_texture_run(const track_t *t,a_voice_t *s,const wt_patch_t *p,uint32_t noise,int32_t *mix,uint32_t n)
{
    int32_t speed=(t->p[P_MOVE_RATE]-64)*32;   /* octaves, Q10 */
    if(!speed)return atmo_texture_block(&s->phase,&s->motion,&s->random,p->texture_mode,p->texture_rate,noise,mix,n);
    uint32_t step=wt_glass_pow2(clamp(speed,-2048,1024)),m=(uint32_t)(((uint64_t)n*step+65535u)>>16);   /* Q16 per output sample */
    int32_t tmp[2u*CTL];
    for(uint32_t done=0;done<m;done+=CTL)
        if(!atmo_texture_block(&s->phase,&s->motion,&s->random,p->texture_mode,p->texture_rate,noise,tmp+done,m-done<CTL?m-done:CTL))return 0;
    for(uint32_t i=0;i<n;i++)mix[i]=tmp[(uint32_t)(((uint64_t)i*step)>>16)];
    return 1;
}
/* DENS (P_E4): below 64 drops whole 1024-sample windows at random (sparser), above 64 adds a fine grain floor. */
static __attribute__((noinline)) void wt_texture_density(const track_t *t,const a_voice_t *s,int32_t *mix,uint32_t n,uint32_t noise)
{
    int32_t dens=t->p[P_E4];
    if(dens<64) {
        if((int32_t)(wt_hash(s->slot*0x85ebca6bu+(s->age>>10))&63u)>=dens)for(uint32_t i=0;i<n;i++)mix[i]=0;
        return;
    }
    uint32_t x=wt_hash(s->age+s->slot)|1u;int32_t level=(int32_t)((uint32_t)(dens-64)*noise/126u);
    for(uint32_t i=0;i<n;i++){x^=x<<13;x^=x>>17;x^=x<<5;mix[i]+=mulq15((int32_t)(x>>16)-32768,level);}
}
#include "upstream_drum_models.h"
static void additive_render(track_t *t,voice_t *v,int32_t *out,uint32_t n,const vmod_t *m)
{
    if(!n || n>CTL)return;
    uint32_t identity=a_voice_storage_index((uint32_t)(t-trk),(uint32_t)(v-t->v));
    if(identity>=A_VOICE_STORAGE_COUNT)return;
    a_voice_t *s=&a_voices[identity];if(!s->live)return;
    if(s->live>=3u){a_release_mix(s,v,out,n);return;}
    if(t->engine==BRK_ENGINE && (s->pad[0]&BRK_ON)){brk_render(t,v,s,out,n,m);return;}
    if(up_drum_model(s->recipe)){up_drum_render(t,v,s,out,n,m);return;}
    if(t->engine==WT_GLASS_ENGINE && s->pad[0]){wt_glass_render(t,v,s,identity,&WT_GLASS[s->pad[0]-1u],out,n,m);return;}
    const wt_patch_t *p=&WT_PATCHES[s->recipe];const a_recipe_t *r=a_recipe_for(s);
    uint32_t texture=t->engine==5u && (uint32_t)(p->texture_mode-1u)<30u;
    uint32_t inc=m->inc,mip=s->mip,previous=mip;
    if(!texture) {
    if(a_is_percussion(t->engine)) {
        int32_t pitch=(int32_t)A_PERC_PITCH_ROOT[s->recipe]*16+m->pitch16-60*16;
        pitch+=(int32_t)p->tuning*16;
        if(A_PERC_PITCH_ROOT[s->recipe]==36u)pitch+=(int32_t)(s->env>>8)*(p->sweep?p->sweep:1u);
        inc=pitch_inc(clamp(pitch,0,2047));
        if(m->fine)inc+=(uint32_t)((int32_t)(inc>>12)*m->fine);
    }
    /* Melodic m.inc already includes fine tuning and fractional glide. */
    wt_drift_state_t *d=&wt_drift_states[identity];
    if(t->engine!=5u && (t->p[P_E5]!=64 || d->current)) {   /* ATMO: P_E5 is KEY, and a bed has no oscillator to drift */
        uint32_t depth=WT_DRIFT_DEPTH[(uint32_t)(wt_drift_value(t->p[P_E5])-64)];
        int32_t drift=wt_drift_tick(d,identity,depth);
        inc+=(uint32_t)(((int32_t)(inc>>16)*drift)>>4);
    }
    mip=wt_mip(inc,p->wave);previous=s->mip;
    if(s->recipe>=A_FACTORY_RECIPES && !s->age)previous=mip;
    s->previous_mip=(uint8_t)previous;s->mip=(uint8_t)mip;
    }
    uint32_t env=s->env;
    int percussion=a_is_percussion(t->engine),gate=v->gate || (p->oneshot && (!t->p[P_AON] || percussion));
    if(!gate)s->stage=3;
    if(s->stage==1u){env+=analog_env_step(p->attack,v->analog_amp);if(env>=32767u){env=32767u;s->stage=2;}}
    else if(s->stage==2u){uint32_t decay=32768u-(uint32_t)clamp((int32_t)analog_env_step(32768u-p->decay,v->analog_amp),0,32768);env=p->sustain+(((env-p->sustain)*decay)>>15);}
    else {uint32_t release=32768u-(uint32_t)clamp((int32_t)analog_env_step(32768u-p->release,v->analog_amp),0,32768);env=(env*release)>>15;}
    if(t->p[P_AON] && !percussion)env=v->stage==4u?0u:32767u;
    if(env<8u && s->stage!=1u)env=0;s->env=env;
    if(t->p[P_AON] && percussion)env=32767u; /* the voice's ATK/DEC owns the level; s->env still drives the sweep */
    int32_t gain=mulq15(mulq15((int32_t)env,s->velocity),p->gain);
    gain=mulq15(gain,WT_BODY_GAIN[s->recipe]);
    gain=mulq15(gain,m->amp1);gain=wt_factory_gain(mulq15(gain,24000),r);
    uint32_t noise=p->noise+(uint32_t)t->p[P_E6]*128u;if(noise>32767u)noise=32767u;
    uint32_t bed=t->engine==5u;
    int32_t legacy=bed?0:s->morph,legacy_target=bed?0:clamp((m->shape-(64<<8))/2,0,32767);
    uint32_t legacy_active=legacy || legacy_target;int32_t legacy_delta=legacy_target-legacy;
    int32_t legacy_step=legacy_active?(n==CTL?legacy_delta/CTL:legacy_delta/(int32_t)n):0;
    if(!bed && legacy_active)s->morph=legacy_target;
    int32_t home_shape=bed?m->shape:64<<8;
    uint32_t requested=bed?0u:(uint32_t)clamp(t->p[P_WAVE_A],0,WT_BASE_WAVES)|((uint32_t)clamp(t->p[P_WAVE_B],0,WT_BASE_WAVES)<<WT_ENDPOINT_BITS);
    wt_home_block_t home={0};if(wt_home_needed(t,s,home_shape))home=wt_home_begin(t,s,n,home_shape);
    if(!bed && (s->motion || requested)) {
        /* An inaudible endpoint can switch immediately; an audible one fades via original. */
        if(!home.value)s->motion=requested;
        if(home.value>=0 && home.target>=0)s->motion=(s->motion&~WT_ENDPOINT_MASK)|(requested&WT_ENDPOINT_MASK);
        if(home.value<=0 && home.target<=0)s->motion=(s->motion&WT_ENDPOINT_MASK)|(requested&~WT_ENDPOINT_MASK);
        if(s->motion!=requested){home.target=0;home.step=-home.value/(int32_t)n;home.active=1;}
    }
    uint32_t custom_side=bed?0u:(s->motion>>(home.target>0?WT_ENDPOINT_BITS:0u))&WT_ENDPOINT_MASK;
    if(home.active && !custom_side && WT_HOME_GAIN_ACTIVE[s->recipe]) {
        int32_t adjusted=(int32_t)(((int64_t)gain*wt_home_gain_q14(s->recipe,home.target))>>14);
        /* Limit extra boost to the existing32-bit VCA's headroom. Existing
         * louder envelope settings are never increased or silently reduced. */
        if(adjusted>32767 && adjusted>gain)adjusted=gain>32767?gain:32767;
        gain=adjusted;
    }
    int32_t amp=s->last_gain*32,da=gain-s->last_gain;s->last_gain=gain;
    int32_t home_value=home.value;
    const wt_home_table_t *profile=&WT_HOME_TABLES[t->engine%11u][p->wave];
    int32_t mix[CTL];
    wt_reader_t base={0},prior={0},alternate[2]={{0}};
    uint32_t anchor_phase[2]={0};int32_t anchor_gain[2]={0};
    if(!bed) {
        base=wt_reader(p->wave,mip);if(previous!=mip)prior=wt_reader(p->wave,previous);
        if(home.active) {
            for(uint32_t k=0;k<2;k++) {
                /* The truncated linear ramp stays between its endpoints; zero reads side0. */
                if(k ? !(home.value>0 || home.target>0) : !(home.value<=0 || home.target<=0))continue;
                uint32_t selected=(s->motion>>(WT_ENDPOINT_BITS*k))&WT_ENDPOINT_MASK;
                if(selected){uint32_t wave=selected-1u;const wt_custom_pair_t *pair=&WT_CUSTOM_PAIRS[p->wave][wave];
                    uint32_t other_mip=wt_mip(inc,wave);alternate[k]=wt_reader(wave,other_mip);anchor_phase[k]=(uint32_t)pair->phase<<25;anchor_gain[k]=pair->gain;
                    if(wave!=p->wave && (mip || other_mip)){
                        const wt_custom_norm_t *a=&WT_CUSTOM_NORM[p->wave][mip],*b=&WT_CUSTOM_NORM[wave][other_mip];
                        anchor_gain[k]=wt_custom_gain(a,b);}
                } else {
                    uint32_t wave=k?profile->bright:profile->soft;
                    alternate[k]=wt_reader(wave,wt_mip(inc,wave));anchor_phase[k]=profile->phase[k];anchor_gain[k]=profile->gain[k];
                }
            }
        }
    }
    wt_noise_state_t *ns=0;wt_noise_block_t nb={0};
    if(noise && !bed){ns=wt_noise_state_at((uint32_t)(t-trk),(uint32_t)(v-t->v));if(ns)nb=wt_noise_begin(ns,r,s->age,n,noise,gate);}
    uint32_t noise_active=ns && (nb.gain || nb.step);
    /* Literal specialization retains the original inactive sample loop. */
    /* Keep per-sample source reads independent of voice-state writes. */
    uint32_t oscillator_phase=s->phase;
    uint32_t peak=0;
    int32_t tone=r->filter?r->tone:64;
    uint32_t filtered=tone!=64 || mod_filter_on(t);   /* the recipe's filter, or CUT / AMT / FDEP (minimal_mod.c) */
    if(!bed && !legacy_active && !noise_active && !filtered && s->live==1u && previous==mip) {
        int32_t last_out=0;
#define WT_FAST_BLOCK(HOME) do { \
        for(uint32_t i=0;i<n;i++) { \
            int32_t y=wt_read(oscillator_phase,&base); \
            if(HOME) { \
                home_value+=home.step;uint32_t side=home_value>0; \
                int32_t target=mulq15(wt_read(oscillator_phase+anchor_phase[side],&alternate[side]),anchor_gain[side]); \
                int32_t blend=home_value<0?-home_value:home_value;y+=mulq15(target-y,blend); \
            } \
            oscillator_phase+=inc;y=grand_diag_clip(y,65535,0,s->recipe,s->slot); \
            amp+=da;y=grand_diag_clip(mulq15(y,amp>>5),32767,2,s->recipe,s->slot); \
            out[i]+=y;last_out=y;uint32_t magnitude=(uint32_t)(y<0?-y:y);if(magnitude>peak)peak=magnitude; \
            CPU1_CHECKPOINT(41,i); \
        } \
} while(0)
        if(home.active)WT_FAST_BLOCK(1);else WT_FAST_BLOCK(0);
#undef WT_FAST_BLOCK
        s->phase=oscillator_phase;s->last=last_out;
        if(home.active)wt_home_finish(s,home);
        goto rendered_done;
    }
#define WT_HOME_PCM_BLOCK(ADDED_HOME) do { \
    for(uint32_t i=0;i<n;i++) { \
        int32_t y=wt_read(oscillator_phase,&base); \
        if(previous!=mip){int32_t before=wt_read(oscillator_phase,&prior);y=before+(((y-before)*(int32_t)(i+1u))>>5);} \
        if(ADDED_HOME==2) { \
            home_value+=home.step;int32_t distance=home_value<0?-home_value:home_value,blend=legacy; \
            if(distance*2<legacy) { \
                blend-=distance*2;if(blend)y+=mulq15(osc_sine(oscillator_phase)-y,blend); \
            } else if(distance) { \
                /* The legacy sine component reaches zero before changing target. \
                 * Continuous at the knot; endpoints retain their full character. \
                 * Still exactly one base and one adjacent-source lookup. */ \
                int32_t pivot=legacy>>1;blend=((distance-pivot)*32767)/(32767-pivot); \
                uint32_t side=home_value>0,phase=oscillator_phase+anchor_phase[side]; \
                int32_t target=mulq15(wt_read(phase,&alternate[side]),anchor_gain[side]); \
                y+=mulq15(target-y,blend); \
            } \
        } else if(ADDED_HOME) { \
            home_value+=home.step;uint32_t side=home_value>0; \
            uint32_t phase=oscillator_phase+anchor_phase[side]; \
            int32_t target=mulq15(wt_read(phase,&alternate[side]),anchor_gain[side]); \
            int32_t blend=(home_value<0?-home_value:home_value); \
            y+=mulq15(target-y,blend); \
        } \
        mix[i]=y;oscillator_phase+=inc;if(ADDED_HOME==2)legacy+=legacy_step;CPU1_CHECKPOINT(41,i); \
    } \
} while(0)
    if(texture && wt_texture_run(t,s,p,noise,mix,n)) {
        /* The procedural texture has already filled mix. */
        if(t->p[P_E4]!=64)wt_texture_density(t,s,mix,n,noise);
    } else if(bed) {
        for(uint32_t i=0;i<n;i++) {
            int32_t y=0;
            if(noise){uint32_t x=s->random;x^=x<<13;x^=x>>17;x^=x<<5;s->random=x;
                y=mulq15((int32_t)(x>>16)-32768,noise);}
            mix[i]=y;CPU1_CHECKPOINT(41,i);
        }
    } else {
        if(legacy_active)WT_HOME_PCM_BLOCK(2);else if(home.active)WT_HOME_PCM_BLOCK(1);else WT_HOME_PCM_BLOCK(0);
    }
#undef WT_HOME_PCM_BLOCK
    if(!bed)s->phase=oscillator_phase;
    /* Optional noise keeps its exact sample/RNG order outside the oscillator loop. */
    if(noise_active)for(uint32_t i=0;i<n;i++) {
        mix[i]+=wt_noise_tick(ns,&nb,&s->random);CPU1_CHECKPOINT(91,i);
    }
    if(bed && home.active)wt_home_texture(s,home,mix,n);
    /* KEY: the bed takes the note's pitch (wavetable_key.h); m->inc carries glide, PITCH and vibrato. */
    if(bed && t->p[P_E5]>64)atmo_key_block(&atmo_key_states[identity],(uint32_t)(t->p[P_E5]-64),m->inc,mix,n);
    if(home.active)wt_home_finish(s,home);
    tsvf_t filter;int32_t damping=0;
    if(filtered) {
        int32_t cut=mod_filter_cut(t,tone!=64?110+(tone-64)/2:127)+m->cutoff+v->analog_cutoff;
        wt_filter_coefficients(&filter,m->worker,clamp(cut,0,127<<8),clamp(t->p[P_E3],0,127));damping=8192-t->p[P_E3]*7600/127;
    }
    int32_t last=s->last;
    for(uint32_t i=0;i<n;i++) {
        int32_t y=grand_diag_clip(mix[i],65535,0,s->recipe,s->slot);
        if(filtered)y=a_filter(&filter,damping,grand_diag_clip(y,30000,1,s->recipe,s->slot),&s->ic1,&s->ic2,1u);
        amp+=da;y=grand_diag_clip(mulq15(y,amp>>5),32767,2,s->recipe,s->slot);
        if(s->live==2u) {
            /* Both endpoints are clipped to +/-32767; n<=32, so this product
             * fits int32. Match signed division's truncation towards zero. */
            int32_t ramp=(y-last)*(int32_t)(i+1u);
            y=last+(n==CTL?(ramp+((ramp>>31)&(CTL-1)))>>CTL_LOG2:ramp/(int32_t)n);

        }
        out[i]+=y;s->last=y;uint32_t a=(uint32_t)(y<0?-y:y);if(a>peak)peak=a;
    }
rendered_done:
    v->peak=peak;s->age+=n;if(s->live==2u)s->live=1u;if(!env)s->live=0;
    a_render_count(s->slot,0,n);a_render_count(s->slot,2,n);
    CPU1_CHECKPOINT(42,(uint32_t)(v-t->v));
}
