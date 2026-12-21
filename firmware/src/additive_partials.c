/* SPDX-License-Identifier: GPL-3.0-only */
/* One compact bank: prepare fixed pitch/macro work only when controls change. */
/* A bounded scan keeps exact terminal checks out of the dense control loop. */
static void __attribute__((noinline)) a_compact_retire(a_voice_t *s,uint32_t count)
{
    for(uint32_t k=0;k<count;k++) {
        if(!(s->cache.active&(1u<<k)) || s->lastamp[k])continue;
        const ac_envelope_t *e=&s->compact_envelope[k];uint32_t mode=(e->attack_curve>>2)&3u;
        if(!e->sustain && (mode==3u || !s->env[k]) && (mode==2u || !s->offset[k]))s->cache.active&=~(1u<<k);
    }
}

static uint32_t __attribute__((noinline)) a_compact_prepare(a_voice_t *restrict s,const ac_preset_t *restrict p,const track_t *restrict t,uint32_t base,uint32_t *pitch_scale)
{
    uint32_t e5=(uint32_t)t->p[P_E5],shape=(uint32_t)t->p[P_E3];
    uint32_t controls=(uint32_t)mod_tone(t)|((uint32_t)t->p[P_E1]<<8)|((uint32_t)t->p[P_E4]<<16)|(e5<<24);
    if(s->cache.ready && s->cache.controls==controls && s->cache.shape==shape) {
        uint32_t previous=s->cache.base;
        if(previous==base)return 0;
        /* Bound accumulated rounding; overflowing modes re-anchor on bends
         * down so they cannot reappear at an incorrect frequency. */
        if(s->cache.ready<32u && previous && (!s->cache.overflow || base>=previous) &&
           (base>>1)<=previous && (previous>>1)<=base) {
            *pitch_scale=(uint32_t)((((uint64_t)base<<28)+previous/2u)/previous);
            s->cache.base=base;s->cache.ready++;return 1;
        }
    }
    uint32_t levels_changed=!s->cache.ready || controls!=s->cache.controls || s->cache.shape!=shape;
    if(levels_changed) {
        s->cache.active=0;
        s->cache.shift=(controls&255u)>64 || t->p[P_E1]>64 || t->p[P_E4]!=64 || shape!=64?2u:0u;
    }
    s->cache.base=base;s->cache.controls=controls;s->cache.shape=(uint8_t)shape;s->cache.ready=1;s->cache.overflow=0;
    *pitch_scale=1u<<28;
    uint32_t count=p->count>A_MAX_PARTIALS?A_MAX_PARTIALS:p->count;
    for(uint32_t k=0;k<count;k++) {
        uint32_t ratio=ac_ratio(p,s->selection,k);
        if(ac_slot(p,k) && e5!=64u) {
            int32_t cents=((int32_t)e5-64)*(ac_slot(p,k)&1u?-1:1);
            ratio=(uint32_t)((int64_t)ratio+(((int64_t)ratio*cents*606)>>20));
        }
        {
            uint64_t frequency=((uint64_t)base*ratio)>>20;
            s->compact_ratio[k]=(frequency>>32)?UINT32_MAX:(uint32_t)frequency;
        }
        s->compact_envelope[k].attack_curve=(uint8_t)((s->compact_envelope[k].attack_curve&15u)|(a_bank_weight(s->compact_ratio[k])<<4));
        if(levels_changed) {
            uint32_t level=ac_level(p,s->selection,k);if(level)s->cache.active|=1u<<k;
            uint32_t harmonic=ratio>>20;if(harmonic>12u)harmonic=12u;
            uint32_t tilt=(uint32_t)clamp(32768+((int32_t)(controls&255u)-64)*(int32_t)harmonic*64+(t->p[P_E1]-64)*(ac_slot(p,k)<2u?160:-64),0,60000);
            level=(level*tilt)>>15;
            level=(level*a_edit_shape(ratio,(int32_t)shape))>>15;
            level=(uint32_t)(((uint64_t)level*a_edit_mix(ratio,t->p[P_E4],t->p[P_E5]))>>15);
            s->compact_level[k]=(uint16_t)(level>>s->cache.shift);
        }
        if((s->cache.active&(1u<<k)) && s->compact_ratio[k]==UINT32_MAX)s->cache.overflow=1;
        CPU1_CHECKPOINT(45, k);
    }
    return 0;
}
static inline __attribute__((always_inline)) uint32_t a_compact_frequency(
    a_voice_t *s,const ac_preset_t *p,uint32_t k,uint32_t base,uint32_t changed,uint32_t pitch_scale)
{
    uint32_t increment=s->compact_ratio[k];
    if(changed) {
        uint64_t frequency;
        if(increment<(1u<<22)) {
            uint32_t ratio=ac_ratio(p,s->selection,k),e5=s->cache.controls>>24;
            if(ac_slot(p,k) && e5!=64u) {
                int32_t cents=((int32_t)e5-64)*(ac_slot(p,k)&1u?-1:1);
                ratio=(uint32_t)((int64_t)ratio+(((int64_t)ratio*cents*606)>>20));
            }
            frequency=((uint64_t)base*ratio)>>20;
        } else frequency=((uint64_t)increment*pitch_scale+(1u<<27))>>28;
        increment=(frequency>>32)?UINT32_MAX:(uint32_t)frequency;
        s->compact_ratio[k]=increment;if(increment==UINT32_MAX)s->cache.overflow=1;
        s->compact_envelope[k].attack_curve=(uint8_t)((s->compact_envelope[k].attack_curve&15u)|(a_bank_weight(increment)<<4));
    }
    return increment;
}
/* Batch all partial audio in one RAM call; envelope/control work stays in XIP. */
static uint32_t __attribute__((section(".ram_text"),noinline,minsize)) a_mix_bank(a_voice_t *s,int32_t *mix,int32_t *low_bank,
                                                                       const uint16_t *previous,uint32_t count,const int16_t *restrict sine)
{
    /* The mixer and reconstruction filter both use exactly one CTL block. */
    const uint32_t n=CTL;uint32_t rendered=0;
    for(uint32_t k=0;k<count;k++) {
        CPU1_CHECKPOINT(41, k);
        uint32_t before=previous[k],target=s->lastamp[k];
        if(!(s->cache.active&(1u<<k)) && !before)continue;
        uint32_t increment=s->compact_ratio[k],phase=s->phase[k];s->phase[k]+=increment*n;
        uint32_t weight=s->compact_envelope[k].attack_curve>>4;
        uint32_t bits=(k&1u)*4u,byte=k>>1,stored=s->cache.weight[byte],old_weight=(stored>>bits)&15u;
        if(old_weight!=weight)s->cache.weight[byte]=(uint8_t)((stored&~(15u<<bits))|(weight<<bits));
        if(!before)old_weight=weight;
        if(!before && !target)continue;
        uint32_t low=weight==15u,first=before,last=target,pending_before=0,pending_target=0;
        if(weight!=old_weight || (weight && weight!=15u)) {
            uint32_t old_gain=old_weight==15u?32768u:old_weight*2185u;
            uint32_t new_gain=weight==15u?32768u:weight*2185u;
            uint32_t old_low=(before*old_gain)>>15,new_low=(target*new_gain)>>15;
            if(old_low || new_low) {
                low=1;first=old_low;last=new_low;
                pending_before=before-old_low;pending_target=target-new_low;
            } else low=0;
        }
        for(;;) {
            a_bank_sine(low?low_bank:mix,sine,phase,increment<<low,(int32_t)first*32,
                       ((int32_t)last-(int32_t)first)*(low?2:1),low?CTL/2u:CTL);
            if(!(pending_before || pending_target))break;
            low=0;first=pending_before;last=pending_target;pending_before=pending_target=0;
        }
        rendered+=n;
    }
    return rendered;
}
/* Keep uncommon wide gains out of the envelope loop's register allocation. */
static uint32_t __attribute__((noinline)) a_wide_gain(uint32_t value,uint32_t gain)
{
    return (uint32_t)(((uint64_t)value*gain)>>15);
}
static uint32_t __attribute__((noinline)) a_alias_gain(uint32_t value,uint32_t increment)
{
    return increment>=0x7d000000u?0:a_wide_gain(value,(uint32_t)((uint64_t)(0x7d000000u-increment)*32767u/0xa000000u));
}
static uint32_t __attribute__((noinline)) a_compact_mix(a_voice_t *restrict s,const ac_preset_t *restrict p,const track_t *restrict t,
                                                       int32_t *mix,int32_t *low_bank,uint32_t base,int32_t motion,uint32_t n,int gate)
{
    uint32_t pitch_scale=1u<<28,pitch_changed=a_compact_prepare(s,p,t,base,&pitch_scale);
    uint32_t evaluated=0,alive=0,age=s->age+n,speed=32u+t->p[P_E3],shift=15u-s->cache.shift,count=p->count>A_MAX_PARTIALS?A_MAX_PARTIALS:p->count,active=s->cache.active;
    if(!(age&1023u)){a_compact_retire(s,count);active=s->cache.active;}
    int32_t motion_depth=t->p[P_E2],movement=motion*motion_depth;uint16_t previous[A_MAX_PARTIALS],gains[3];
    if(motion_depth)for(uint32_t k=0;k<3;k++)gains[k]=(uint16_t)clamp(32768+((movement*(int32_t)(k+1u))>>10),0,60000);
    for(uint32_t k=0;k<count;k++) {
        previous[k]=s->lastamp[k];
        uint32_t level=s->compact_level[k];if(!(active&(1u<<k)) && !previous[k])continue;
        evaluated++;
        uint32_t env=ac_envelope_tick_cached(&s->compact_envelope[k],&s->env[k],&s->offset[k],age,gate,speed,a_render_cache(s->slot));
        uint32_t target=(env*level)>>shift;
        if(motion_depth) {
            uint32_t gain=gains[ac_slot(p,k)%3u];
            target=target<=65535u?(target*gain)>>15:a_wide_gain(target,gain);
        }
        uint32_t increment=a_compact_frequency(s,p,k,base,pitch_changed,pitch_scale);
        if(increment>0x73000000u)target=a_alias_gain(target,increment);
        if(target>65535u)target=65535u;
        s->lastamp[k]=(uint16_t)target;alive|=env;
    }
    a_render_count(s->slot,2,evaluated*n);
    /* The RAM bank is beyond the direct XIP call range. */
    __typeof__(&a_mix_bank) volatile accumulate=a_mix_bank;
    a_render_count(s->slot,0,accumulate(s,mix,low_bank,previous,count,A_BANK_SINE));
    return alive;
}

/* Ordinary factory partials share the existing reconstruction history. Keep the
 * FM/PM source at full rate so its modulation bus remains sample aligned. */
static void __attribute__((noinline)) a_mix_procedural(a_voice_t *s,uint32_t k,int32_t *mix,int32_t *low_bank,
                             uint32_t phase,uint32_t increment,int32_t amp,int32_t step)
{
    uint32_t weight=a_bank_weight(increment),old=s->compact_level[k];
    s->compact_level[k]=(uint16_t)weight;
    if(!amp)old=weight;
    int32_t before=amp>>5,target=before+step;
    uint32_t gain0=old==15u?32768u:old*2185u,gain1=weight==15u?32768u:weight*2185u;
    int32_t low0=(before*(int32_t)gain0)>>15,low1=(target*(int32_t)gain1)>>15;
    if(low0 || low1)a_bank_sine(low_bank,A_BANK_SINE,phase,increment<<1,low0*32,(low1-low0)*2,CTL/2u);
    before-=low0;target-=low1;
    if(before || target)a_bank_sine(mix,A_BANK_SINE,phase,increment,before*32,target-before,CTL);
}

/* Stream cold coefficients to preserve the worker's stack margin. */
_Static_assert(1048576u*159u<UINT32_MAX,"decay delta product fits32bits for validated coefficients/controls");
static int a_procedural_prepare_begin(a_voice_t *s,const track_t *t)
{
    uint32_t macros=(uint32_t)mod_tone(t)|((uint32_t)t->p[P_E1]<<8)|((uint32_t)t->p[P_E3]<<16)|((uint32_t)t->p[P_E4]<<24);
    uint32_t drift=(uint32_t)t->p[P_E5];
    if(((A_EXPRESSION_COUNT || NV_HAS_EXPRESSION)?(s->procedural.ready&1u):s->procedural.ready) && s->procedural.macros==macros && s->procedural.drift==drift)return 0;
    s->procedural.ready=((A_EXPRESSION_COUNT || NV_HAS_EXPRESSION)?(s->procedural.ready&128u):0u)|1u;s->procedural.macros=macros;s->procedural.drift=(uint8_t)drift;
    return 1;
}
#if NV_MAP_COUNT
static void __attribute__((noinline)) a_procedural_prepare_partial(a_voice_t *s,const a_recipe_t *r,const track_t *t,const a_proc_t *p,uint32_t k)
#else
static inline void __attribute__((always_inline)) a_procedural_prepare_partial(a_voice_t *s,const a_recipe_t *r,const track_t *t,const a_proc_t *p,uint32_t k)
#endif
{
    uint32_t ratio=p->ratio;
    if(k && p->mode)s->procedural.ready|=2u;
    int32_t cents=p->detune+(p->slot?(t->p[P_E5]-64)*(p->slot&1u?-1:1):0);
    ratio=(uint32_t)((int64_t)ratio+(((int64_t)ratio*cents*606)>>20));
    s->compact_ratio[k]=ratio;
    uint32_t harmonic=ratio>>20;if(harmonic>12u)harmonic=12u;
    int32_t tilt=clamp(32768+(mod_tone(t)-64)*(int32_t)harmonic*64+(t->p[P_E1]-64)*(p->slot<2u?160:-64),0,60000);
    int32_t level=p->level0+mulq15((int32_t)p->level1-p->level0,t->p[P_E3]*258);
    level=(int32_t)(((int64_t)level*tilt)>>15);
    level=(int32_t)(((int64_t)level*a_edit_shape(ratio,t->p[P_E3]))>>15);
    /* New sparse struck keys retain the strike register through legato and
     * brighten with strike velocity; compact originals
     * keep their model-defined velocity layers and envelopes unchanged. */
    if(r->kind==5u || r->kind==6u) {
        uint32_t velocity=(s->velocity>3000u?((uint32_t)s->velocity-3000u)/230u:0u)*258u;
        uint32_t weight=32768u;
        if(ratio>1572864u)weight=r->kind==6u?
            1638u+(((velocity*velocity)>>15)*31130u>>15):
            ratio<=3670016u?11469u+(velocity*21299u>>15):3277u+(velocity*29491u>>15);
        level=(int32_t)(((int64_t)level*weight)>>15);
    }
    s->procedural_params[k].level=(uint32_t)(((int64_t)level*a_edit_mix(ratio,t->p[P_E4],t->p[P_E5]))>>15);
    uint32_t delta=((1048576u-p->decay)*(32u+t->p[P_E3]))/96u;
    if(r->kind==5u || r->kind==6u) {
        int32_t note=s->procedural.strike_note;
        uint32_t register_scale=(uint32_t)clamp(256+(note-60)*(r->kind==5u?5:3),128,512);
        delta=(uint32_t)(((uint64_t)delta*register_scale)>>8);
    }
    s->procedural_params[k].decay=delta>=1048576u?0u:1048576u-delta;
    CPU1_CHECKPOINT(44, k);
}
#if NV_MAP_COUNT
static void __attribute__((noinline)) a_procedural_prepare_rows(a_voice_t *s,const a_recipe_t *r,const track_t *t,const a_proc_t *parts)
#else
static void __attribute__((noinline)) a_procedural_prepare(a_voice_t *s,const a_recipe_t *r,const track_t *t)
#endif
{
    if(!a_procedural_prepare_begin(s,t))return;
    for(uint32_t k=0;k<r->count && k<A_MAX_PARTIALS;k++) {
#if NV_MAP_COUNT
        const a_proc_t *p=parts+k;
#else
        const a_proc_t *p=&A_PARTIALS[r->first+k];
#endif
        a_procedural_prepare_partial(s,r,t,p,k);
    }
}
#if NV_MAP_COUNT
static int __attribute__((noinline)) a_procedural_prepare_map(a_voice_t *s,const a_recipe_t *r,const track_t *t,
                                                           const ac_note_velocity_map_t *map,unsigned note,unsigned velocity)
{
    ac_map_cursor_t cursor;if(!ac_map_select_cursor(map,note,velocity,&cursor) ||
        map->recipes[cursor.anchor[cursor.nearest]->recipe].count!=r->count)return 0;
    if(!a_procedural_prepare_begin(s,t))return 1;
    for(uint32_t k=0;k<r->count;k++) {
        a_proc_t partial;ac_map_blend_partial(map,&cursor,k,&partial);
        a_procedural_prepare_partial(s,r,t,&partial,k);
    }
    return 1;
}
#endif

#if NV_MAP_COUNT
static void a_procedural_prepare(a_voice_t *s,const a_recipe_t *r,const track_t *t)
{
    if(!a_map_prepare(s,r,t))a_procedural_prepare_rows(s,r,t,&A_PARTIALS[r->first]);
}
#endif
#include "additive_expression.c"

/* Keep ordinary synthesis out of the modal/compact renderer's register set. */
static uint32_t __attribute__((noinline)) a_procedural_mix(a_voice_t *s,const a_recipe_t *r,const track_t *t,
    int32_t *mix,int32_t *low_bank,int32_t *modulator,uint32_t base,int32_t motion,int gate)
{
    a_procedural_prepare(s,r,t);uint32_t alive=0,modulated=s->procedural.ready&2u;
    for(uint32_t k=0;k<r->count && k<A_MAX_PARTIALS;k++) {
        const a_proc_t *p=&A_PARTIALS[r->first+k];uint32_t ratio=s->compact_ratio[k],mode=a_map_mode(s,p,k),depth=mode?a_map_depth(s,p,k):0u,slot=a_map_slot(s,p,k);
        uint32_t env=a_map_envelope(s,p,k,s->procedural_params[k].decay,gate);
        alive|=env || s->stage[k]==1u;
        int32_t target=(int32_t)(((uint64_t)env*s->procedural_params[k].level)>>15);
        if(t->p[P_E2])target=(int32_t)(((int64_t)target*clamp(32768+((motion*t->p[P_E2]*(int32_t)((slot%3u)+1u))>>10),0,60000))>>15);
        target=clamp(target,0,65535);
        uint64_t frequency=((uint64_t)base*ratio)>>20;uint32_t increment=(uint32_t)frequency;
        if(frequency>=0x7d000000u)target=0;
        else if(frequency>0x73000000u)target=mulq15(target,(int32_t)((0x7d000000u-frequency)*32767u/0xa000000u));
        int32_t amp=(int32_t)s->lastamp[k]*32,step=target-s->lastamp[k];s->lastamp[k]=(uint16_t)target;
        uint32_t phase=s->phase[k];s->phase[k]+=increment*CTL;
        if(!amp && !target)continue;
        if(!mode) {
            if(k || !modulated)a_mix_procedural(s,k,mix,low_bank,phase,increment,amp,step);
            else {
                a_mix_sine(modulator,A_SINE,phase,increment,amp,step,CTL);
                for(uint32_t i=0;i<CTL;i++)mix[i]+=modulator[i];
            }
        } else for(uint32_t i=0;i<CTL;i++) {
            uint32_t pm=mode==1u?(uint32_t)((int64_t)modulator[i]*depth*2):0;
            int32_t y=mulq15(a_sine(phase+pm+0x40000000u),amp>>5);mix[i]+=y;if(!k)modulator[i]=y;
            phase+=increment+(mode==2u?(uint32_t)(((int64_t)increment*modulator[i]*depth)>>30):0);amp+=step;
        }
        alive|=(uint32_t)target;a_render_count(s->slot,0,CTL);
    }
    return alive;
}

#if A_EXPRESSION_COUNT || NV_HAS_EXPRESSION
#include "additive_legacy_pitch.c"
#endif
