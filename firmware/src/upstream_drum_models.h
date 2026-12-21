/* SPDX-License-Identifier: GPL-3.0-only */
/* Independent fixed-point one-shot state and complete worker rollback. */
#include "dedicated_drum_controls.h"
#include "dedicated_drums.h"
typedef dd_state_t up_drum_state_t;
static up_drum_state_t up_drum_states[A_VOICE_STORAGE_COUNT] __attribute__((section(".pool")));
static up_drum_state_t up_drum_recovery[NVOICE] __attribute__((section(".pool")));   /* (was .lowram: that SRAM now holds hot code, app.ld) */
_Static_assert(A_PRESET_COUNT_4==4,"exactly four dedicated machines");

static uint32_t up_drum_model(uint32_t recipe)
{return dd_kind(recipe);}
static up_drum_state_t *up_drum_state(uint32_t track,uint32_t slot)
{
    uint32_t id=a_voice_storage_index(track,slot);
    return id<A_VOICE_STORAGE_COUNT?&up_drum_states[id]:0;
}
/* A new hit, once per note and out of line. DRIFT: 0 is none, 127 about +-50 cents of slow wander. The KICK follows
 * it through the hit; the others take it once a hit (held in pad[0], 128 = none), so their pitch tables are not
 * rebuilt every block. */
static __attribute__((noinline)) void up_drum_hit(up_drum_state_t *s,uint32_t kind,const track_t *t,const voice_t *v,a_voice_t *a)
{
    dd_hit(s,kind,t->p,a->random,v->vel);
    if(v->analog_amount && kind!=DD_KICK) {
        /* ANALOG: the voice's card also sets this hit's decay (+-18 %, from its amplitude speed) and its noise tone
         * (+-18 steps, from its cutoff), so hits differ as on a real kit. The cache then re-derives the hit. */
        uint32_t ms=(uint32_t)s->p[1]*4096u/v->analog_amp;s->p[1]=(int16_t)(ms?ms:1u);
        uint32_t tone=kind==DD_HAT?4u:kind==DD_SNARE?3u:0u;
        s->p[tone]=(int16_t)clamp(s->p[tone]+v->analog_cutoff/64,0,127);
        s->cache_magic=0;
    }
    a->pad[0]=(uint8_t)clamp(((((osc_sine(t->mod_ph[1]+a->slot*0x12973456u)>>8)*t->p[P_E2])>>7)>>1)+128,1,255);
}
static void up_drum_render(track_t *t,voice_t *v,a_voice_t *a,int32_t *out,uint32_t n,const vmod_t *m)
{
    uint32_t kind=dd_kind(a->recipe);
    up_drum_state_t *s=up_drum_state((uint32_t)(t-trk),(uint32_t)(v-t->v));if(!s)return;
    int32_t pcm[CTL],pitch=m->pitch16-60*16;
    if(!a->pad[0])MINI_FAR(up_drum_hit)(s,kind,t,v,a);
    wt_home_block_t home={0};if(wt_home_needed(t,a,m->shape))home=wt_home_begin(t,a,n,m->shape);
    int32_t drift=kind==DD_KICK?((osc_sine(t->mod_ph[1]+a->slot*0x12973456u)>>8)*t->p[P_E2])>>7:((int32_t)a->pad[0]-128)*2;
    uint32_t hold=kind==DD_KICK && t->p[P_AON] && v->stage==1u;
    if(home.active)dd_run_home(s,pitch,m->fine+drift,pcm,n,hold,home.value,home.step);
    else MINI_FAR(dd_run_held)(s,pitch,m->fine+drift,pcm,n,hold);
    if(home.active)wt_home_finish(a,home);
    /* ENV 2/2 CUT / AMT and the filter LFO stay live around the dedicated circuit (minimal_mod.c); CUT open, AMT 0
     * and no filter LFO keep the circuit's dry output. */
    const int32_t colour=0; /* HOME colour now uses the separate balanced timbre path. */
    int filter_active=mod_filter_on(t);
    if(filter_active || (colour || a->morph)) {
        /* Common colour/motion reuse the paid filter and morph/phase state.
         * Neutral macros bypass this work; source controls remain next-hit. */
        tsvf_t filter;int32_t resonance=clamp(colour,0,63);
        wt_filter_coefficients(&filter,m->worker,clamp(mod_filter_cut(t,127)+colour/2*256+m->cutoff,0,127<<8),resonance);
        int32_t damping=8192-resonance*7600/127;
        if(!filter_active) {
            int32_t target=clamp((colour<0?-colour:colour)*512,0,32767),mix=a->morph,step=(target-mix)/(int32_t)n;
            for(uint32_t i=0;i<n;i++){mix+=step;int32_t wet=a_filter(&filter,damping,clamp(pcm[i],-30000,30000),&a->ic1,&a->ic2,1);pcm[i]+=mulq15(wet-pcm[i],mix);}
            a->morph=target;
        } else {
            for(uint32_t i=0;i<n;i++)pcm[i]=a_filter(&filter,damping,clamp(pcm[i],-30000,30000),&a->ic1,&a->ic2,1);
            a->morph=32767;
        }
    }
    int32_t gain=m->amp1;
    gain=mulq15(gain,(32767-64*(127-(int32_t)clamp(v->vel,1,127))*32767/(127*127)));
    gain=wt_factory_gain(mulq15(gain,24000),a_recipe_for(a));int32_t amp=a->last_gain*32,delta=gain-a->last_gain;a->last_gain=gain;
    uint32_t peak=0;int32_t previous=a->last;
    for(uint32_t i=0;i<n;i++) {
        amp+=delta;int32_t y=mulq15(clamp(pcm[i],-32767,32767),amp>>5);
        if(a->live==2u)y=previous+(y-previous)*(int32_t)(i+1u)/(int32_t)n;
        out[i]+=y;a->last=y;uint32_t z=(uint32_t)(y<0?-y:y);if(z>peak)peak=z;
        CPU1_CHECKPOINT(84,i);
    }
    a_render_count(a->slot,0,n);
    if(a->live==2u)a->live=1;
    a->age+=n;v->peak=peak;if(!s->on)a->live=0;
}
