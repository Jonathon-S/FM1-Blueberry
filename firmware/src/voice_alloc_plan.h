/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
typedef struct {uint8_t source,destination,next_rr;} voice_alloc_plan_t;
/* Current forecast-free role policy only; all returned pointers still name the
 * original layout. Repeated probes cannot publish replacement diagnostics. */
static int voice_alloc_prepare(const track_t *t,uint32_t note,
                              const voice_limit_plan_t *fold,voice_alloc_plan_t *out)
{
    unsigned cap=fold->cap,match=cap,best=cap,free_count=0;int32_t distance=INT32_MAX;
    if(!out || !cap || cap>NVOICE || FM1_CPU_ADMISSION_POLICY)return 0;
    for(unsigned i=0;i<cap;i++) {
        const voice_t *v=&t->v[fold->source[i]];
        if(v->active && v->note==note)match=i;
        free_count+=voice_slot_free(t,v);
    }
    voice_alloc_plan_t choice={.next_rr=t->rr};
    if(best==cap && free_count && match<cap)best=match;
    int room=voice_shared_add((uint32_t)(t-trk),1u);
    if(best==cap && room && (t->p[P_ALLOC] || t->p[P_GLIDE])) {
        for(unsigned i=0;i<cap;i++) {
            const voice_t *v=&t->v[fold->source[i]];if(!voice_slot_free(t,v))continue;
            int32_t d=v->pitch_cur-(int32_t)note*16;d=d<0?-d:d;if(!v->pitch_cur)d=0x7ffffff0;
            if(d<distance){distance=d;best=i;}
        }
    } else if(best==cap && room) {
        for(unsigned i=0;i<cap;i++) {
            unsigned k=(t->rr+i)%cap;
            if(voice_slot_free(t,&t->v[fold->source[k]])){best=k;break;}
        }
        choice.next_rr=(uint8_t)(((best==cap?t->rr:best)+1u)%cap);
    }
    if(best==cap) {
        uint32_t order=voice_fifo_order[t-trk];
        for(unsigned i=0;i<NVOICE && best==cap;i++,order>>=4) {
            unsigned id=order&15u;if(!id)break;
            for(unsigned k=0;k<cap;k++)if(id==fold->source[k]+1u && t->v[id-1u].active){best=k;break;}
        }
        if(best==cap)for(unsigned i=0;i<cap;i++)if(t->v[fold->source[i]].active){best=i;break;}
    }
    if(best>=cap)return 0;
    choice.source=fold->source[best];choice.destination=(uint8_t)best;*out=choice;return 1;
}
