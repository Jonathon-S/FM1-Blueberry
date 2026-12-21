/* SPDX-License-Identifier: GPL-3.0-only */
/* Shared short transients. Historical modal data remains in the offline assets. */
typedef struct {uint32_t at;int32_t previous,sample,index;} a_decoder_t;
static void a_decoder_init(a_decoder_t *d,uint32_t id)
{
    const a_trans_t *t=&A_TRANS[id];d->at=0;d->previous=d->sample=t->predictor;d->index=t->index;
}
static int32_t a_decode(a_decoder_t *d,uint32_t id,uint32_t position)
{
    const a_trans_t *t=&A_TRANS[id];uint32_t at=position>>16;
    if(at>=t->len)return 0;
    if(t->format==1u) {
        const uint8_t *pcm=A_PCM+t->off;int32_t a=A_MULAW[pcm[at]],b=at+1u<t->len?A_MULAW[pcm[at+1u]]:0;
        return mulq15(a+(((b-a)*(int32_t)((position&65535u)>>1))>>15),t->gain);
    }
    while(d->at<=at) {
        d->previous=d->sample;
        if(d->at+1u>=t->len){d->sample=0;d->at++;break;}
        uint32_t packed=A_PCM[t->off+d->at/2u],code=(packed>>((d->at&1u)*4u))&15u;
        int32_t step=A_STEPS[d->index],delta=step>>3;
        if(code&4u)delta+=step;if(code&2u)delta+=step>>1;if(code&1u)delta+=step>>2;
        d->sample=clamp(d->sample+((code&8u)?-delta:delta),-32768,32767);
        d->index=clamp(d->index+A_INDEX[code&7u],0,88);d->at++;
    }
    int32_t sample=d->previous+(((d->sample-d->previous)*(int32_t)((position&65535u)>>1))>>15);
    return mulq15(sample,t->gain);
}
