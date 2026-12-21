/* SPDX-License-Identifier: GPL-3.0-only */
/* Bounds are proved by the XIP wrappers before entering these RAM loops. */
static uint32_t __attribute__((section(".ram_text"),noinline,minsize)) a_pcm_fast(
    int32_t *restrict mix,const uint8_t *restrict pcm,uint32_t position,uint32_t step,uint32_t gain,uint32_t n)
{
    for(uint32_t i=0;i<n;i++) {
        uint32_t at=position>>16;
        int32_t a=A_MULAW[pcm[at]],b=A_MULAW[pcm[at+1u]];
        int32_t sample=a+(((b-a)*(int32_t)((position&65535u)>>1))>>15);
        mix[i]+=(sample*(int32_t)gain)>>15;position+=step;
    }
    return position;
}
static uint32_t __attribute__((section(".ram_text"),noinline,minsize)) a_pcm_pair_fast(
    int32_t *restrict mix,const uint8_t *restrict first,const uint8_t *restrict second,
    uint32_t position,uint32_t step,uint32_t gain0,uint32_t gain1)
{
    for(uint32_t i=0;i<CTL;i++) {
        uint32_t at=position>>16;int32_t fraction=(int32_t)((position&65535u)>>1);
        int32_t a=A_MULAW[first[at]],b=A_MULAW[first[at+1u]],c=A_MULAW[second[at]],d=A_MULAW[second[at+1u]];
        int32_t x=a+(((b-a)*fraction)>>15),y=c+(((d-c)*fraction)>>15);
        mix[i]+=((x*(int32_t)gain0)>>15)+((y*(int32_t)gain1)>>15);position+=step;
    }
    return position;
}
/* Equal offsets still represent two lanes with independently rounded gains. */
static uint32_t __attribute__((section(".ram_text"),noinline,minsize)) a_pcm_shared_fast(
    int32_t *restrict mix,const uint8_t *restrict pcm,uint32_t position,uint32_t step,uint32_t gain0,uint32_t gain1)
{
    for(uint32_t i=0;i<CTL;i++) {
        uint32_t at=position>>16;
        int32_t a=A_MULAW[pcm[at]],b=A_MULAW[pcm[at+1u]];
        int32_t sample=a+(((b-a)*(int32_t)((position&65535u)>>1))>>15);
        mix[i]+=((sample*(int32_t)gain0)>>15)+((sample*(int32_t)gain1)>>15);position+=step;
    }
    return position;
}
static uint32_t __attribute__((noinline)) a_mix_pcm(int32_t *restrict mix,const uint8_t *restrict pcm,uint32_t length,
                                                 uint32_t position,uint32_t step,uint32_t gain,uint32_t n)
{
    if(!gain)return length<<16;
    if(gain<=65535u && n && length>1u &&
       (uint64_t)position+(uint64_t)(n-1u)*step<((uint64_t)(length-1u)<<16)) {
        __typeof__(&a_pcm_fast) volatile accumulate=a_pcm_fast;
        return accumulate(mix,pcm,position,step,gain,n);
    }
    if(gain<=65535u)for(uint32_t i=0;i<n;i++) {
        uint32_t at=position>>16;if(at>=length)break;
        int32_t a=A_MULAW[pcm[at]],b=at+1u<length?A_MULAW[pcm[at+1u]]:0;
        int32_t sample=a+(((b-a)*(int32_t)((position&65535u)>>1))>>15);
        mix[i]+=(sample*(int32_t)gain)>>15;position+=step;
    } else for(uint32_t i=0;i<n;i++) {
        uint32_t at=position>>16;if(at>=length)break;
        int32_t a=A_MULAW[pcm[at]],b=at+1u<length?A_MULAW[pcm[at+1u]]:0;
        int32_t sample=a+(((b-a)*(int32_t)((position&65535u)>>1))>>15);
        mix[i]+=(int32_t)(((int64_t)sample*gain)>>15);position+=step;
    }
    return position;
}
static uint32_t __attribute__((noinline)) a_try_pcm_pair(a_voice_t *s,const track_t *t,int32_t *mix,
                                                       uint32_t base,uint32_t compact,uint32_t n)
{
    if(n!=CTL || !s->blend || s->blend>=32767u || s->transient[0]>=A_TRANS_COUNT || s->transient[1]>=A_TRANS_COUNT)return 0;
    const a_trans_t *a=&A_TRANS[s->transient[0]],*b=&A_TRANS[s->transient[1]];
    uint32_t position=s->transpos[0];
    if(a->format!=1u || b->format!=1u || a->len!=b->len || a->len<2u || a->factor!=b->factor || position!=s->transpos[1])return 0;
    uint32_t step=(uint32_t)(((uint64_t)base*a->factor)>>24);if(!step)step=1;
    if((uint64_t)position+(uint64_t)(n-1u)*step>=((uint64_t)(a->len-1u)<<16))return 0;
    int32_t level0=32767-s->blend,level1=s->blend;
    if(compact && s->transient_gain<32767u){level0=mulq15(level0,s->transient_gain);level1=mulq15(level1,s->transient_gain);}
    level0=mulq15(level0,t->p[P_E4]*512);level1=mulq15(level1,t->p[P_E4]*512);
    uint32_t gain0=(uint32_t)(((uint64_t)(uint32_t)level0*a->gain)>>15),gain1=(uint32_t)(((uint64_t)(uint32_t)level1*b->gain)>>15);
    if(!gain0 || !gain1 || gain0>65535u || gain1>65535u)return 0;
    if(a->off==b->off) {
        __typeof__(&a_pcm_shared_fast) volatile accumulate=a_pcm_shared_fast;
        position=accumulate(mix,A_PCM+a->off,position,step,gain0,gain1);
    } else {
        __typeof__(&a_pcm_pair_fast) volatile accumulate=a_pcm_pair_fast;
        position=accumulate(mix,A_PCM+a->off,A_PCM+b->off,position,step,gain0,gain1);
    }
    s->transpos[0]=s->transpos[1]=position;return 1;
}
