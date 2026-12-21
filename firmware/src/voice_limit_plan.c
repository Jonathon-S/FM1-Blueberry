/* SPDX-License-Identifier: GPL-3.0-only */
/* The proposal names ORIGINAL slots. Pitch/body commits happen there before
 * this nonfailing physical permutation, in the same quiescent C0 boundary. */
static int voice_limit_prepare(const track_t *t,uint32_t cap,voice_limit_plan_t *out)
{
    uint32_t track=(uint32_t)(t-trk);
    if(!out || track>=NPART || !cap || cap>NVOICE)return 0;
    voice_limit_plan_t plan={.fifo=voice_fifo_order[track],.cap=(uint8_t)cap,
        .previous=voice_limit_applied[track],.changed=voice_limit_applied[track]!=cap};
    for(unsigned i=0;i<NVOICE;i++)plan.source[i]=(uint8_t)i;
    if(!plan.changed){*out=plan;return 1;}
    uint32_t sounding=0;
    for(unsigned i=0;i<NVOICE;i++)if(t->v[i].active) {
        if(voice_slot_free(t,&t->v[i]))plan.finished|=(uint8_t)(1u<<i);
        else sounding|=1u<<i;
    }
    uint8_t arrival[NVOICE];unsigned count=0;uint32_t seen=0,order=plan.fifo;
    for(unsigned i=0;i<NVOICE;i++,order>>=4) {
        unsigned id=order&15u;if(!id)break;
        if(id>NVOICE)return 0;
        unsigned bit=1u<<(id-1u);
        if((sounding&bit) && !(seen&bit)){arrival[count++]=(uint8_t)(id-1u);seen|=bit;}
    }
    /* Directly constructed diagnostics have no FIFO record; stable slot order
     * is their deterministic fallback, without renumbering audible vage. */
    for(unsigned i=0;i<NVOICE;i++)if((sounding&~seen)&(1u<<i))arrival[count++]=(uint8_t)i;
    uint32_t keep=sounding;
    for(unsigned i=0;count-i>cap;i++)keep&=~(1u<<arrival[i]);
    for(unsigned at=0;at<cap;at++)if(!(keep&(1u<<plan.source[at]))) {
        for(unsigned i=cap;i<NVOICE;i++)if(keep&(1u<<plan.source[i])) {
            uint8_t v=plan.source[at];plan.source[at]=plan.source[i];plan.source[i]=v;break;
        }
    }
    *out=plan;return 1;
}
static int voice_limit_plan_valid(const track_t *t,const voice_limit_plan_t *plan)
{
    unsigned track=(unsigned)(t-trk);
    if(!plan || track>=NPART || !plan->cap || plan->cap>NVOICE || plan->cap!=trk_nvoice(t) ||
       plan->previous!=voice_limit_applied[track] || plan->fifo!=voice_fifo_order[track] ||
       plan->changed!=(plan->previous!=plan->cap))return 0;
#if NV_MAP_COUNT
    if(!a_map_pool_valid(&a_map_slots))return 0;
#endif
    uint32_t seen=0;
    for(unsigned i=0;i<NVOICE;i++) {
        unsigned id=plan->source[i];if(id>=NVOICE || (seen&(1u<<id)))return 0;
        seen|=1u<<id;
        if(!plan->changed && id!=i)return 0;
        if((plan->finished&(1u<<i)) && !voice_slot_free(t,&t->v[i]))return 0;
    }
    return 1;
}
static void voice_limit_commit(track_t *t,const voice_limit_plan_t *plan)
{
    if(!plan->changed)return;
    unsigned track=(unsigned)(t-trk);uint8_t current[NVOICE];
    for(unsigned i=0;i<NVOICE;i++)current[i]=(uint8_t)i;
    for(unsigned at=0;at<plan->cap;at++)if(current[at]!=plan->source[at]) {
        unsigned other=at+1;
        while(other<NVOICE && current[other]!=plan->source[at])other++;
        /* PREPARE supplies a complete permutation; no fallible lookup follows
         * the validated event boundary. */
        voice_fifo_swap(track,at,other);
        voice_limit_swap(&t->v[at],&t->v[other],sizeof(voice_t));
        a_voice_binding_swap(track,at,other);
        a_map_swap(track*NVOICE+at,track*NVOICE+other);
        a_voice_t *first=a_voice_at(track,at),*second=a_voice_at(track,other);
        if(first!=&a_voice_empty)first->slot=(uint8_t)(track*NVOICE+at);
        if(second!=&a_voice_empty)second->slot=(uint8_t)(track*NVOICE+other);
        uint8_t v=current[at];current[at]=current[other];current[other]=v;
    }
    int64_t last=0;
    for(unsigned i=0;i<NVOICE;i++) {
        unsigned original=current[i];
        if((plan->finished&(1u<<original)) || (i>=plan->cap && t->v[i].active)) {
            if(!(plan->finished&(1u<<original)))last+=a_voice_at(track,i)->last;
            t->v[i].active=t->v[i].gate=t->v[i].stage=0;
            a_voice_t *s=a_voice_at(track,i);if(s!=&a_voice_empty)s->live=0;
        }
    }
    if(last && t->v[0].active) {
        a_voice_t *s=a_voice_at(track,0);last+=s->last;
        s->last=(int32_t)(last<INT32_MIN?INT32_MIN:last>INT32_MAX?INT32_MAX:last);
        if(s->live==1u || s->live==2u)s->live=2u;
        /* An existing stored-value release keeps its deadline and never
         * resurrects the retired full DSP engine. */
    }
    uint32_t order=voice_fifo_order[track],next=0,shift=0;
    for(unsigned i=0;i<NVOICE;i++,order>>=4) {
        unsigned id=order&15u;if(!id)break;
        if(id<=plan->cap && t->v[id-1u].active){next|=id<<shift;shift+=4;}
    }
    voice_fifo_order[track]=next;voice_limit_applied[track]=plan->cap;
}
static MINI_RARE void voice_limit_change(track_t *t,unsigned cap)
{
    voice_limit_plan_t plan;
    if(voice_limit_prepare(t,cap,&plan) && voice_limit_plan_valid(t,&plan))voice_limit_commit(t,&plan);
}
static void voice_limit_apply(track_t *t)
{
    unsigned cap=trk_nvoice(t);
    if(voice_limit_applied[(unsigned)(t-trk)]!=cap)MINI_FAR(voice_limit_change)(t,cap);
}
