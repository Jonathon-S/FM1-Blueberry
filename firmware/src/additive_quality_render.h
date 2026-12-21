/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* NEW recipes only. Full-rate high fundamentals remain explicitly priced. */
static int32_t a_quality_profile_cut(int32_t cut)
{
    /* Preserve the authored full-rate cutoff. High corners use the explicit
     * full-rate path instead of silently compressing their response. */
    return cut;
}
static uint32_t a_quality_coefficients(tsvf_t *c,int32_t cut,int32_t resonance,
                                     uint32_t filtered,uint32_t high_fundamental)
{
    if(!filtered)return high_fundamental!=0u; /* No SVF lookup/conversion when disabled. */
    int32_t i=cut>>8,g=SVF_G[i],fraction=0;
    if(i<127)fraction=(SVF_G[i+1]-g)*(cut&255);
    /* Retain quarter-table-unit precision before tan(2x); upper-band
     * conversion amplifies prematurely discarded interpolation bits. */
    int32_t g4=g*4+(fraction>>6);
    uint32_t full=high_fundamental || (filtered && g4>SVF_G[116]*4);
    if(full){tsvf_coef(c,cut,resonance);return 1;}
    g=(int32_t)(((int64_t)g4*134217728)/(268435456-g4*g4));
    int32_t k=8192-resonance*7600/127;
    int32_t den=4096+(int32_t)(((int64_t)g*(g+k))>>12);
    c->a1=(int32_t)((4096u<<13)/(uint32_t)den);
    c->a2=(c->a1*g)>>12;c->a3=(c->a2*g)>>12;
    return 0;
}
/* Settled full-rate LP only: fuse the exact helper and the existing bounded
 * VCA law. Other modes/restarts/transitions keep the independently tested path.
 * Avoid materializing and rereading32 processed samples per voice/block. */
static uint32_t a_quality_full_output(a_voice_t *s,voice_t *v,const int32_t *mix,
                                      int32_t *out,uint32_t n,
                                      const a_quality_params_t *p,
                                      int32_t gain0,int32_t gain1)
{
    a_quality_state_t *q=&s->quality;
    if(n!=32u || s->live!=1u || s->velocity>32767u ||
       gain0 < -65536 || gain0 > 65536 || gain1 < -65536 || gain1 > 65536 ||
       q->ready!=1u || q->next>=11u || q->full_rate!=1u || q->fade_remaining ||
       p->full_rate!=1u || p->filter_type!=1u || !p->coef || !p->ic1 || !p->ic2 ||
       p->damping<0 || p->damping>8192 || p->previous_drive<2048u ||
       p->previous_drive>32768u || p->target_drive<2048u || p->target_drive>32768u)
        return 0;
    /* The actual engine supplies separate stack mix and track output. Reject
     * overlap before changing state; the generic fallback remains available. */
    uintptr_t in_address=(uintptr_t)mix,out_address=(uintptr_t)out;
    if(in_address<=out_address ? out_address-in_address<n*sizeof *mix :
                                in_address-out_address<n*sizeof *mix)return 0;
    int32_t velocity=s->velocity;
    int32_t limit=velocity?(int32_t)(1073709056u/(uint32_t)velocity):65535;
    if(limit>65535)limit=65535;
    int32_t gain=gain0*velocity,gs=((gain1-gain0)/(int32_t)CTL)*velocity;
    int32_t drive=(int32_t)p->previous_drive*32;
    int32_t ds=(int32_t)p->target_drive-(int32_t)p->previous_drive;
    int32_t last=0,filtered_last=0;uint32_t peak=0;
#define A_QUALITY_FUSED(at,raw,meter) do { \
    int32_t y=clamp((raw),-limit,limit); \
    y=(y*(gain>>15))>>15; \
    if(meter){uint32_t mag=(uint32_t)(y<0?-y:y);if(mag>peak)peak=mag;} \
    last=y;out[(at)]+=y;gain+=gs; \
} while(0)
#define A_QUALITY_FULL_SAMPLE(at,raw,driven) do { \
    int32_t filtered=a_quality_filter((driven)?a_quality_drive((raw),drive>>5):(raw),p); \
    drive+=ds; \
    A_QUALITY_FUSED(at,filtered,!((at)&3u)); \
    filtered_last=filtered; \
} while(0)
#define A_QUALITY_FULL_LOOP(driven) \
    do { \
        for(uint32_t i=0;i<6u;i++) { \
            int32_t raw=a_quality_past(q,5u-i); \
            A_QUALITY_FULL_SAMPLE(i,raw,driven); \
        } \
        for(uint32_t i=6u;i<n;i++) { \
            int32_t raw=mix[i-6u]; \
            A_QUALITY_FULL_SAMPLE(i,raw,driven); \
        } \
    } while(0)
    /* Preserve six physical samples of latency without pushing/reloading all
     * 32 samples. The original ring is read until processing is complete. */
    if(p->previous_drive==2048u && p->target_drive==2048u){A_QUALITY_FULL_LOOP(0);}
    else {A_QUALITY_FULL_LOOP(1);}
#undef A_QUALITY_FULL_SAMPLE
    /* Exactly the ring bytes/next value left by 32 chronological pushes. */
    uint32_t next=q->next?q->next-1u:10u,pos=next;
    for(uint32_t i=n-11u;i<n;i++) {
        q->history[pos]=clamp(mix[i],-65535,65535);
        if(++pos==11u)pos=0;
    }
    q->next=(uint8_t)next;
#undef A_QUALITY_FULL_LOOP
#undef A_QUALITY_FUSED
    q->reduced_previous=q->last_output=filtered_last;
    s->last=last;s->live=1;v->peak=peak;
    return 1;
}
static uint32_t a_quality_render(const track_t *t,a_voice_t *s,const a_recipe_t *r,
                             const vmod_t *m,int32_t *mix,uint32_t n,
                             uint32_t filtered,int32_t cut,int32_t resonance,
                             uint32_t base,voice_t *v,int32_t *out,
                             int32_t gain0,int32_t gain1)
{
    uint32_t high=0;
    for(uint32_t k=0;k<r->vcount;k++) {
        uint64_t f=((uint64_t)base*r->va[k].ratio)>>20;
        int32_t cents=r->va[k].detune+((k || r->count)?(t->p[P_E5]-64)*(k&1u?-1:1):0);
        f=(uint64_t)((int64_t)f+((int64_t)f*cents*606>>20));
        if(f>=0x20000000u)high=1; /* >=5512.5 Hz: use full-rate preservation. */
    }
    cut=a_quality_profile_cut(cut);
    tsvf_t c;uint32_t full=a_quality_coefficients(&c,cut,resonance,filtered,high);
    if(!s->quality.ready)a_quality_reset(&s->quality,0,0,full);
    a_quality_params_t p={.coef=&c,.ic1=&s->ic1,.ic2=&s->ic2,
        .damping=8192-resonance*7600/127,
        .previous_drive=2048,
        .target_drive=2048,.filter_type=filtered,.full_rate=full};
    /* CTL==32, generated count==compact==0 and bounded inputs are preconditions. */
    uint32_t emitted=a_quality_full_output(s,v,mix,out,n,&p,gain0,gain1);
    if(!emitted)(void)a_quality_process(&s->quality,mix,n,&p);
    return emitted;
}
static void a_quality_output(a_voice_t *s,voice_t *v,const int32_t *mix,
                             int32_t *out,uint32_t n,int32_t gain0,int32_t gain1)
{
    if(s->live==2u || gain0 < -65536 || gain0 > 65536 || gain1 < -65536 || gain1 > 65536) {
        /* Exact wide/restart path; filter arguments are unused for filtered==0. */
        a_output_mix(s,v,&A_RECIPES[s->recipe],0,(int32_t *)mix,out,n,0,gain0,gain1);return;
    }
    int32_t velocity=s->velocity,step=(gain1-gain0)/(int32_t)CTL;
    int32_t limit=velocity?(int32_t)(1073709056u/(uint32_t)velocity):65535;
    if(limit>65535)limit=65535;
    /* Keep the physical32-frame gain ramp in Q30, folding velocity once/block.
     * Before clipping, the two-rounding difference is bounded by six outputLSB.
     * Clipping y before the folded gain also bounds each narrow signed product. */
    int32_t gain=gain0*velocity,gain_step=step*velocity,last=s->last;
    uint32_t peak=0;s->live=1;
#define A_QUALITY_OUT(at,meter) do { \
    int32_t y=clamp(mix[(at)],-limit,limit); \
    y=(y*(gain>>15))>>15; \
    if(meter){uint32_t mag=(uint32_t)(y<0?-y:y);if(mag>peak)peak=mag;} \
    last=y;out[(at)]+=y;gain+=gain_step; \
} while(0)
    for(uint32_t i=0;i<n;i+=8u) {
        A_QUALITY_OUT(i,1);A_QUALITY_OUT(i+1u,0);A_QUALITY_OUT(i+2u,0);A_QUALITY_OUT(i+3u,0);
        A_QUALITY_OUT(i+4u,1);A_QUALITY_OUT(i+5u,0);A_QUALITY_OUT(i+6u,0);A_QUALITY_OUT(i+7u,0);
    }
#undef A_QUALITY_OUT
    s->last=last;v->peak=peak;
}
