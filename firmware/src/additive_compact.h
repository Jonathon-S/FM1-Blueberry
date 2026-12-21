/* SPDX-License-Identifier: GPL-3.0-only */
/* Immutable presets and shared envelope formulas; no neural runtime or curves. */
typedef struct {
    uint32_t ratio;
    uint16_t phase;
    uint8_t attack,fast,slow,mix,sustain,release,attack_curve,decay_curve;
    uint8_t phase_random,reserved;
} ac_partial_t;
_Static_assert(sizeof(ac_partial_t)==16,"compact partial layout");
typedef struct {
    uint8_t level,attack,decay,sustain,release;
    int8_t color;
} ac_noise_t;
typedef struct {int16_t amount;uint8_t decay,reserved;} ac_pitch_t;
typedef struct {uint8_t attack,fast,slow,mix;} ac_controls_t;
typedef struct {uint8_t sustain,release,attack_curve,decay_curve,phase_random;} ac_defaults_t;
_Static_assert(sizeof(ac_controls_t)==4 && sizeof(ac_defaults_t)==5,"compact field layout");
typedef struct {
    uint8_t nkeys,nvelocities,count,reserved;
    uint32_t gain;
    const uint8_t *notes,*velocities,*levels;
    const uint32_t *ratios;
    const uint16_t *phases;
    const ac_controls_t *controls;
    ac_defaults_t defaults;
#ifdef ADDITIVE_PRESET_OVERRIDE
    const ac_partial_t *partials; /* Independent full ACP1 rows for host candidates. */
#endif
    const ac_noise_t *noise;
    const uint16_t *transients;
    const ac_pitch_t *pitch;
    const uint8_t *transient_gain;
    const uint8_t *slots; /* Original component IDs preserve modulation after offline reduction. */
} ac_preset_t;
#ifndef ADDITIVE_PRESET_OVERRIDE
_Static_assert(sizeof(void *)!=4 || sizeof(ac_preset_t)==60,"target compact descriptor layout");
#endif
typedef struct {uint16_t key,velocity,key_mix,velocity_mix;} ac_selection_t;
#ifdef FM1_COMPACT_PRESETS_HEADER
#include FM1_COMPACT_PRESETS_HEADER
#else
#include "additive_compact_presets.h"
#endif
#ifdef ADDITIVE_PRESET_OVERRIDE
/* Host fitting supplies parameter copies; the renderer body is identical. */
static const ac_preset_t *ac_overrides[NELEM(AC_PRESETS)];
#endif
static const ac_preset_t *ac_get(uint32_t index)
{
if(index>=NELEM(AC_PRESETS))return 0;
    const ac_preset_t *p=&AC_PRESETS[index];
#ifdef ADDITIVE_PRESET_OVERRIDE
    if(ac_overrides[index])p=ac_overrides[index];
#endif
    return p->count<=A_MAX_PARTIALS && p->nkeys>=2u && p->nvelocities>=2u?p:0;
}
static uint32_t ac_slot(const ac_preset_t *p,uint32_t k) {return p->slots?p->slots[k]:k;}
/* ACP1 keeps its 16-byte records; generated flash uses aligned field arrays. */
static ac_partial_t ac_partial_at(const ac_preset_t *p,uint32_t at)
{
#ifdef ADDITIVE_PRESET_OVERRIDE
    if(p->partials)return p->partials[at];
#endif
    ac_controls_t c=p->controls[at];ac_defaults_t d=p->defaults;
    return (ac_partial_t){p->ratios[at],p->phases[at],c.attack,c.fast,c.slow,c.mix,
                         d.sustain,d.release,d.attack_curve,d.decay_curve,d.phase_random,0};
}
static uint32_t ac_lerp(uint32_t a,uint32_t b,uint32_t mix)
{
    return (uint32_t)((int64_t)a+(((int64_t)b-a)*mix>>15));
}
static uint32_t ac_lerp15(uint32_t a,uint32_t b,uint32_t mix)
{
    return (uint32_t)((int32_t)a+(((int32_t)b-(int32_t)a)*(int32_t)mix>>15));
}
static uint32_t ac_axis(const uint8_t *axis,uint32_t count,uint32_t value,uint16_t *mix)
{
    uint32_t i=0;while(i+2u<count && value>axis[i+1u])i++;
    *mix=value<=axis[i]?0:value>=axis[i+1u]?32768u:(uint16_t)((value-axis[i])*32768u/(axis[i+1u]-axis[i]));
    return i;
}
static ac_selection_t ac_select(const ac_preset_t *p,uint32_t note,uint32_t velocity)
{
    ac_selection_t s;
    s.key=(uint16_t)ac_axis(p->notes,p->nkeys,note,&s.key_mix);
    s.velocity=(uint16_t)ac_axis(p->velocities,p->nvelocities,velocity,&s.velocity_mix);
    return s;
}
static uint32_t ac_shape(uint32_t x,uint32_t curve)
{
    if(curve==1u)return (x*x)>>15;
    if(curve==2u){uint32_t y=(x*x)>>15;return (y*(98304u-2u*x))>>15;}
    return x;
}
static uint32_t ac_level(const ac_preset_t *p,ac_selection_t s,uint32_t k)
{
    uint32_t stride=p->nvelocities*p->count,at=s.key*stride+s.velocity*p->count+k;
    uint32_t a=ac_lerp15(AC_LEVEL[p->levels[at]],AC_LEVEL[p->levels[at+p->count]],s.velocity_mix);
    uint32_t b=ac_lerp15(AC_LEVEL[p->levels[at+stride]],AC_LEVEL[p->levels[at+stride+p->count]],s.velocity_mix);
    return ac_lerp15(a,b,s.key_mix);
}
static uint32_t ac_ratio(const ac_preset_t *p,ac_selection_t s,uint32_t k)
{
    uint32_t at=s.key*p->count+k;
#ifdef ADDITIVE_PRESET_OVERRIDE
    if(p->partials)return ac_lerp(p->partials[at].ratio,p->partials[at+p->count].ratio,s.key_mix);
#endif
    return ac_lerp(p->ratios[at],p->ratios[at+p->count],s.key_mix);
}
static uint32_t ac_initial_phase(const ac_preset_t *p,ac_selection_t s,uint32_t k,uint32_t random)
{
    uint32_t at=s.key*p->count+k;
    uint16_t a,b;uint32_t depth;
#ifdef ADDITIVE_PRESET_OVERRIDE
    if(p->partials){a=p->partials[at].phase;b=p->partials[at+p->count].phase;
        depth=ac_lerp15(p->partials[at].phase_random,p->partials[at+p->count].phase_random,s.key_mix);}
    else
#endif
    {a=p->phases[at];b=p->phases[at+p->count];depth=p->defaults.phase_random;}
    int32_t distance=(int16_t)(b-a);
    uint32_t phase=(uint32_t)((int32_t)a+((distance*(int32_t)s.key_mix)>>15))<<16;
    return depth?phase+(uint32_t)(((uint64_t)random*depth)>>8):phase;
}
static ac_noise_t ac_noise(const ac_preset_t *p,ac_selection_t s)
{
    uint32_t at=s.key*p->nvelocities+s.velocity;
    const ac_noise_t *a=p->noise+at,*b=a+p->nvelocities;
    ac_noise_t out;
#define AC_NOISE(field) out.field=(uint8_t)ac_lerp15(ac_lerp15(a[0].field,a[1].field,s.velocity_mix),ac_lerp15(b[0].field,b[1].field,s.velocity_mix),s.key_mix)
    AC_NOISE(level);AC_NOISE(attack);AC_NOISE(decay);AC_NOISE(sustain);AC_NOISE(release);
#undef AC_NOISE
    out.color=s.key_mix<16384u?a[s.velocity_mix>=16384u].color:b[s.velocity_mix>=16384u].color;
    return out;
}
typedef struct {
    uint8_t attack,fast,slow,mix,sustain,release,attack_curve,decay_curve;
} ac_envelope_t;
_Static_assert(sizeof(ac_envelope_t)==8,"cached envelope layout");
static ac_envelope_t ac_prepare_envelope(const ac_preset_t *p,ac_selection_t s,uint32_t k)
{
    uint32_t at=s.key*p->count+k;ac_envelope_t out;
#ifdef ADDITIVE_PRESET_OVERRIDE
    if(p->partials) {
        const ac_partial_t *a=p->partials+at,*b=a+p->count;
#define AC_ENV(field) out.field=(uint8_t)(((uint32_t)a->field*(32768u-s.key_mix)+(uint32_t)b->field*s.key_mix+16384u)>>15)
        AC_ENV(attack);AC_ENV(fast);AC_ENV(slow);AC_ENV(mix);AC_ENV(sustain);AC_ENV(release);
#undef AC_ENV
        out.attack_curve=s.key_mix<16384u?a->attack_curve:b->attack_curve;
        out.decay_curve=s.key_mix<16384u?a->decay_curve:b->decay_curve;
        return out;
    }
#endif
    const ac_controls_t *a=p->controls+at,*b=a+p->count;
#define AC_ENV(field) out.field=(uint8_t)(((uint32_t)a->field*(32768u-s.key_mix)+(uint32_t)b->field*s.key_mix+16384u)>>15)
    AC_ENV(attack);AC_ENV(fast);AC_ENV(slow);AC_ENV(mix);
#undef AC_ENV
    out.sustain=p->defaults.sustain;out.release=p->defaults.release;
    out.attack_curve=p->defaults.attack_curve;out.decay_curve=p->defaults.decay_curve;
    return out;
}
static inline __attribute__((always_inline)) uint32_t ac_decay(uint32_t value,uint32_t coefficient)
{
    /* Native wide multiply/shift beats the branched 32-bit approximation. */
    return (uint32_t)(((uint64_t)value*coefficient)>>24);
}
/* Cache-only modes: general, equal decays, fast only, slow only. The preset
 * envelope is immutable for the voice; unused components never affect output. */
static ac_envelope_t ac_cache_envelope(ac_envelope_t p)
{
    uint32_t mode=p.mix==0u?2u:p.mix==255u?3u:p.fast==p.slow?1u:0u;
    p.attack_curve=(uint8_t)((p.attack_curve&3u)|(mode<<2));return p;
}
static inline __attribute__((always_inline)) uint32_t ac_speed(uint32_t coefficient,uint32_t speed)
{
    uint32_t delta=((16777216u-coefficient)*speed)/96u;
    return delta>=16777216u?0u:16777216u-delta;
}
/* Two exclusive rendering owners share disposable coefficients across tracks.
 * Every entry is fully keyed by code/index and speed; no checkpoint state grows. */
static uint32_t ac_speed_cache[2][256] __attribute__((section(".pool")));
static inline __attribute__((always_inline)) uint32_t ac_coefficient(uint32_t code,uint32_t speed,uint32_t *cache)
{
    uint32_t coefficient=AC_DECAY[code];
    if(speed==96u)return coefficient;
    if(!cache)return ac_speed(coefficient,speed);
    uint32_t entry=cache[code];
    if((entry>>24)==speed)return entry&0xffffffu;
    coefficient=ac_speed(coefficient,speed);
    if(coefficient<0x1000000u)cache[code]=(speed<<24)|coefficient;
    return coefficient;
}
static uint32_t ac_envelope_tick_cached(const ac_envelope_t *restrict p,uint32_t *restrict fast,uint32_t *restrict slow,uint32_t age,int gate,uint32_t speed,uint32_t *cache)
{
    uint32_t mode=(p->attack_curve>>2)&3u,env;
    if(mode) {
        uint32_t code=gate?(mode==3u?p->slow:p->fast):p->release;
        uint32_t coefficient=AC_DECAY[code];
        if(gate && speed!=96u)coefficient=ac_coefficient(code,speed,cache);
        uint32_t *value=mode==3u?slow:fast;
        *value=ac_decay(*value,coefficient);if(mode==1u)*slow=*value;
        env=*value>>9;
    } else {
        uint32_t f=AC_DECAY[p->fast],l=AC_DECAY[p->slow];
        if(!gate)f=l=AC_DECAY[p->release];
        else if(speed!=96u){f=ac_coefficient(p->fast,speed,cache);l=ac_coefficient(p->slow,speed,cache);}
        uint32_t same=f==l && *fast==*slow;
        uint32_t next_fast=ac_decay(*fast,f),next_slow=same?next_fast:ac_decay(*slow,l);
        *fast=next_fast;*slow=next_slow;
        uint32_t mix=((uint32_t)p->mix*257u+128u)>>8;
        env=(((next_fast>>9)*(256u-mix))+((next_slow>>9)*mix))>>8;
    }
    if(gate && p->sustain){uint32_t sustain=p->sustain*129u;env=sustain+(((32768u-sustain)*env)>>15);}
    env=ac_shape(env,p->decay_curve);
    uint32_t attack=AC_TIME[p->attack];
    if(age<attack) {
        uint32_t progress=age<=131071u?(age<<15)/attack:(uint32_t)(((uint64_t)age<<15)/attack);
        env=(env*ac_shape(progress,p->attack_curve&3u))>>15;
    }
    return env;
}
static uint32_t ac_envelope_tick(const ac_envelope_t *p,uint32_t *fast,uint32_t *slow,uint32_t age,int gate,uint32_t speed)
{
    return ac_envelope_tick_cached(p,fast,slow,age,gate,speed,0);
}
static uint32_t ac_envelope(const ac_preset_t *p,ac_selection_t s,uint32_t k,
                           uint32_t *fast,uint32_t *slow,uint32_t age,int gate,uint32_t speed)
{
    ac_envelope_t envelope=ac_prepare_envelope(p,s,k);
    return ac_envelope_tick(&envelope,fast,slow,age,gate,speed);
}
