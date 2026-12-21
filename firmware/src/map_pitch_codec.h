/* SPDX-License-Identifier: GPL-3.0-only */
/* Lossless effective pitch descriptors; opaque DSP words remain DSP-owned. */
#pragma once
#define NV_HISTORY_BYTES 88u
typedef struct {
    uint16_t pitch_mask;
    uint8_t note,velocity,flags,reserved;
    uint8_t history[NV_HISTORY_BYTES];
} nv_history_t;
_Static_assert(sizeof(nv_history_t)==94,"lossless pitch history record");

#ifndef NV_LAYOUT_ONLY
static uint64_t nv_load(const uint8_t *p,unsigned n)
{uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8u*i);return v;}
static void nv_or(uint8_t *p,unsigned n,uint64_t v)
{for(unsigned i=0;i<n;i++)p[i]|=(uint8_t)(v>>(8u*i));}

static int nv_history_pack(const a_expression_t *x,unsigned note,unsigned velocity,nv_history_t *out)
{
    if(!x || !out || note>127u || !velocity || velocity>127u || x->pitch_count>16u ||
       x->flags&~7u || (x->pitch_count && !x->pitch))return 0;
    nv_history_t staged={.pitch_mask=x->pitch_mask,.note=(uint8_t)note,.velocity=(uint8_t)velocity,.flags=x->flags};
    unsigned seen=0;
    for(unsigned j=0;j<x->pitch_count;j++) {
        const a_partial_pitch_t *p=&x->pitch[j];unsigned k=p->partial;
        if(k>=16u || seen&(1u<<k) || p->start < -6144 || p->start>6144 ||
           !p->settle || p->settle>32767u || !p->release || p->release>32767u)return 0;
        seen|=1u<<k;
        uint64_t v=(uint16_t)(p->start+6144)|((uint64_t)p->settle<<14)|((uint64_t)p->release<<29);
        unsigned bit=k*44u;nv_or(staged.history+bit/8u,6,v<<(bit%8u));
    }
    if(seen!=x->pitch_mask)return 0;
    *out=staged;return 1;
}
/* Hold/topology come from the immutable current model; carried absent pitches
 * have hold0. Authored ordering followed by ascending carries matches API2. */
static a_partial_pitch_t nv_history_at(const nv_history_t *h,unsigned k,int16_t hold)
{
    unsigned bit=k*44u;uint64_t v=nv_load(h->history+bit/8u,6)>>(bit%8u);
    return (a_partial_pitch_t){(int16_t)((int32_t)(v&16383u)-6144),hold,(uint16_t)((v>>14)&32767u),(uint16_t)((v>>29)&32767u),(uint8_t)k};
}
static unsigned nv_history_expand(const nv_history_t *h,const a_expression_t *authored,a_partial_pitch_t *out)
{
    unsigned seen=0,count=0;
    if(authored && !(h->flags&A_EXPRESSION_TO_ORDINARY))for(unsigned j=0;j<authored->pitch_count;j++) {
        const a_partial_pitch_t *p=&authored->pitch[j];unsigned k=p->partial;
        if(h->pitch_mask&(1u<<k)){out[count++]=nv_history_at(h,k,p->hold);seen|=1u<<k;}
    }
    for(unsigned k=0;k<16;k++)if((h->pitch_mask&~seen)&(1u<<k))out[count++]=nv_history_at(h,k,0);
    return count;
}
#endif
