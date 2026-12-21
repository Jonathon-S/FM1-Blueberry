/* SPDX-License-Identifier: GPL-3.0-only */
/* No bank descriptors means the compiler removes the opt-in renderer entirely. */
static const a_expression_t *a_expression_for(const a_recipe_t *r)
{
    if(!A_EXPRESSION_COUNT || r->compact || r->kind==3u || !r->count)return 0;
    const a_proc_t *p=&A_PARTIALS[r->first];
    return p->mode==3u && p->depth<A_EXPRESSION_COUNT?&A_EXPRESSIONS[p->depth]:0;
}
static const a_expression_t *a_expression_voice(const a_voice_t *s,const a_recipe_t *r)
{
    return s->procedural.ready&128u?0:a_map_active(s)?a_map_expression_for(s):a_expression_for(r);
}
static int a_expression_is_graph(const a_expression_t *x)
{
    return x && !(x->flags&A_EXPRESSION_LEGACY_PITCH);
}
/* Runtime trust-boundary check also protects private C descriptors; generated
 * plans have this exact validation offline. Never inspect a malformed pointer. */
static int a_expression_valid_internal(const a_expression_t *x,uint32_t count,int derived)
{
    if(!x || !count || count>A_MAX_PARTIALS || !x->count || x->count>count ||
       x->edge_count>A_EXPRESSION_EDGES || x->pitch_count>count || !x->nodes ||
       (x->edge_count && !x->edges) || (x->pitch_count && !x->pitch))return 0;
    if((x->flags & ~(A_EXPRESSION_DERIVED_VALUES|A_EXPRESSION_TO_ORDINARY|A_EXPRESSION_LEGACY_PITCH)) ||
       (x->flags && !derived) || ((x->flags&A_EXPRESSION_TO_ORDINARY) && !(x->flags&A_EXPRESSION_DERIVED_VALUES)))return 0;
    if((x->flags&A_EXPRESSION_LEGACY_PITCH) &&
       x->flags!=(A_EXPRESSION_DERIVED_VALUES|A_EXPRESSION_TO_ORDINARY|A_EXPRESSION_LEGACY_PITCH))return 0;
    uint32_t seen=0,edges=0,pitches=0;
    for(uint32_t j=0;j<x->count;j++) {
        const a_pm_node_t *node=&x->nodes[j];
        if(node->partial>=count || (seen&(1u<<node->partial)) || node->inputs>A_EXPRESSION_INPUTS ||
           node->first!=edges || edges+node->inputs>x->edge_count)return 0;
        for(uint32_t i=0;i<node->inputs;i++) {
            const a_pm_edge_t *e=&x->edges[edges+i];
            if(e->source>=count || !(seen&(1u<<e->source)) || (!e->depth && !(derived && (x->flags&A_EXPRESSION_DERIVED_VALUES))) ||
               e->depth < -16384 || e->depth>16384)return 0;
            if(i && e->source==x->edges[edges].source)return 0;
        }
        edges+=node->inputs;seen|=1u<<node->partial;
    }
    if(edges!=x->edge_count)return 0;
    for(uint32_t j=0;j<x->pitch_count;j++) {
        const a_partial_pitch_t *p=&x->pitch[j];
        if(p->partial>=count || !(seen&(1u<<p->partial)) || (pitches&(1u<<p->partial)) ||
           p->start < -A_EXPRESSION_PITCH_LIMIT || p->start>A_EXPRESSION_PITCH_LIMIT ||
           p->hold < -A_EXPRESSION_PITCH_LIMIT || p->hold>A_EXPRESSION_PITCH_LIMIT ||
           !p->settle || p->settle>32767u || !p->release || p->release>32767u ||
           (!p->start && !p->hold && !(derived && (x->flags&A_EXPRESSION_DERIVED_VALUES))))return 0;
        pitches|=1u<<p->partial;
    }
    uint32_t needed=0;
    for(uint32_t j=x->count;j-->0;) {
        const a_pm_node_t *node=&x->nodes[j];
        if(node->output)needed|=1u<<node->partial;
        if(needed&(1u<<node->partial))for(uint32_t i=0;i<node->inputs;i++)
            needed|=1u<<x->edges[node->first+i].source;
    }
    if(x->flags&A_EXPRESSION_TO_ORDINARY) {
        if(x->count!=count || x->edge_count)return 0;
        for(uint32_t j=0;j<count;j++)if(x->nodes[j].partial!=j || x->nodes[j].output!=255u || x->nodes[j].inputs)return 0;
    }
    return needed && needed==seen && pitches==x->pitch_mask;
}
static int a_expression_valid(const a_expression_t *x,uint32_t count)
{
    return a_expression_valid_internal(x,count,0);
}
/* The ordinary renderer never uses offset[]. One checkpointed word holds
 * signed Q8 current/release-origin : release flag : 15-bit remaining count. */
static uint32_t a_partial_pitch_pack(int32_t pitch,uint32_t remaining,uint32_t released)
{
    return ((uint32_t)(uint16_t)pitch<<16)|remaining|(released?32768u:0u);
}
/* Before release the high half is current pitch; after release it retains
 * the origin so even a one-quantum ramp spans its entire authored duration. */
static int32_t a_partial_pitch_value(uint32_t state,const a_partial_pitch_t *p)
{
    int32_t pitch=(int16_t)(state>>16);
    return state&32768u?pitch*(int32_t)(state&32767u)/(int32_t)p->release:pitch;
}
#if A_EXPRESSION_COUNT || NV_HAS_EXPRESSION
/* A released out-of-band carrier can return before its pitch ramp ends. */
static int a_expression_pitch_pending(const a_voice_t *s)
{
    const a_expression_t *x=a_expression_voice(s,a_recipe_for(s));
    if(x)for(uint32_t j=0;j<x->pitch_count;j++)
        if(a_partial_pitch_value(s->offset[x->pitch[j].partial],&x->pitch[j]))return 1;
    return 0;
}
#else
#define a_expression_pitch_pending(s) 0
#endif
static int32_t a_partial_pitch_tick(uint32_t *state,const a_partial_pitch_t *p,int gate)
{
    uint32_t remaining=*state&32767u,released=*state&32768u;
    int32_t pitch=(int16_t)(*state>>16);
    if(!gate && !released){released=32768u;remaining=p->release;}
    if(released) {
        if(remaining)remaining--;
        if(!remaining)pitch=0;
        *state=a_partial_pitch_pack(pitch,remaining,1);
        return pitch*(int32_t)remaining/(int32_t)p->release;
    }
    if(remaining) {
        remaining--;
        pitch=p->start+((int32_t)p->hold-p->start)*(int32_t)(p->settle-remaining)/(int32_t)p->settle;
    }
    *state=a_partial_pitch_pack(pitch,remaining,0);return pitch;
}
/* Existing pitch lookup, interpolated at control rate. No floats, exp or audio
 * lookup conversion; saturation prevents a high harmonic wrapping into band. */
static uint32_t __attribute__((noinline)) a_partial_pitch_increment(uint64_t frequency,int32_t pitch)
{
    int32_t whole=pitch/16,remainder=pitch%16;
    if(remainder<0){whole--;remainder+=16;}
    uint32_t low=pitch_inc((uint32_t)(960+whole));
    uint32_t scale=low+(uint32_t)(((uint64_t)(pitch_inc((uint32_t)(961+whole))-low)*(uint32_t)remainder)>>4);
    if(frequency>(uint64_t)UINT32_MAX*4u)return UINT32_MAX;
    uint64_t value=frequency*scale/pitch_inc(960);
    return value>UINT32_MAX?UINT32_MAX:(uint32_t)value;
}
static void a_expression_start(a_voice_t *s,const a_recipe_t *r)
{
    const a_expression_t *x=a_expression_voice(s,r);if(!x)return;
    /* Invalid descriptors never reach the audio graph. Factory authoring must
     * reject them; a private invalid plan deterministically falls back. */
    if(!(a_map_active(s)?a_expression_valid_internal(x,r->count,1):a_expression_valid(x,r->count))){s->procedural.ready=128u;return;}
    for(uint32_t j=0;j<x->pitch_count;j++) {
        const a_partial_pitch_t *p=&x->pitch[j];
        s->offset[p->partial]=a_partial_pitch_pack(p->start,p->settle,0);
    }
}
static uint32_t a_expression_mix(a_voice_t *s,const a_recipe_t *r,const a_expression_t *x,const track_t *t,
                                int32_t *mix,int32_t *bus,int32_t *low_bank,uint32_t base,int32_t motion,int gate,int pitch_gate)
{
    /* Only feature-enabled voices enter here. This scalar scratch replaces any
     * per-operator audio block. Offsets are future DSP state, never a cache. */
    _Static_assert(A_MAX_PARTIALS<=CTL/2u,"graph scalar scratch reuses the caller's two unused banks");
    int32_t *value=low_bank,amp[A_MAX_PARTIALS],step[A_MAX_PARTIALS];
    uint32_t *first=(uint32_t *)bus,*last=first+A_MAX_PARTIALS,alive=0;
    a_procedural_prepare(s,r,t);
    for(uint32_t j=0;j<x->count;j++) {
        uint32_t k=x->nodes[j].partial;const a_proc_t *p=&A_PARTIALS[r->first+k];
        uint32_t env=a_map_envelope(s,p,k,s->procedural_params[k].decay,gate);
        /* Inaudible modulators cannot extend a finished carrier's lifetime. */
        if(x->nodes[j].output)alive|=env || s->stage[k]==1u;
        int32_t target=(int32_t)(((uint64_t)env*s->procedural_params[k].level)>>15);
        if(t->p[P_E2])target=(int32_t)(((int64_t)target*clamp(32768+((motion*t->p[P_E2]*(int32_t)((a_map_slot(s,p,k)%3u)+1u))>>10),0,60000))>>15);
        target=clamp(target,0,65535);
        uint64_t frequency=((uint64_t)base*s->compact_ratio[k])>>20;
        first[k]=last[k]=frequency>UINT32_MAX?UINT32_MAX:(uint32_t)frequency;
        amp[k]=(int32_t)s->lastamp[k]*32;step[k]=target; /* alias gain follows pitch below */
    }
    for(uint32_t j=0;j<x->pitch_count;j++) {
        const a_partial_pitch_t *p=&x->pitch[j];uint32_t k=p->partial;
        /* Zero excursion with no remaining segment cannot revive before reset. */
        if(!(s->offset[k]&~32768u))continue;
        uint64_t frequency=((uint64_t)base*s->compact_ratio[k])>>20;
        first[k]=a_partial_pitch_increment(frequency,a_partial_pitch_value(s->offset[k],p));
        last[k]=a_partial_pitch_increment(frequency,a_partial_pitch_tick(&s->offset[k],p,pitch_gate));
        CPU1_CHECKPOINT(47,k);
    }
    for(uint32_t j=0;j<x->count;j++) {
        uint32_t k=x->nodes[j].partial,increment=first[k]>last[k]?first[k]:last[k];
        uint32_t target=(uint32_t)step[k];
        if(increment>0x73000000u)target=a_alias_gain(target,increment);
        step[k]=(int32_t)target-s->lastamp[k];s->lastamp[k]=(uint16_t)target;
        last[k]=(uint32_t)(((int64_t)last[k]-first[k])/CTL);
    }
    for(uint32_t i=0;i<CTL;i++) {
      for(uint32_t j=0;j<x->count;j++) {
        const a_pm_node_t *node=&x->nodes[j];uint32_t k=node->partial;
        int64_t pm=0;
        for(uint32_t q=0;q<node->inputs;q++) {
            const a_pm_edge_t *e=&x->edges[node->first+q];
            pm+=(int64_t)value[e->source]*e->depth*4;
        }
        pm=pm>INT32_MAX?INT32_MAX:pm<INT32_MIN?INT32_MIN:pm;
        int32_t y=mulq15(a_sine(s->phase[k]+(uint32_t)pm+0x40000000u),amp[k]>>5);
        value[k]=clamp(y,-32767,32767);
        if(node->output)mix[i]+=node->output==255u?y:(y*node->output)>>8;
        s->phase[k]+=first[k];first[k]+=last[k];amp[k]+=step[k];
    }
      CPU1_CHECKPOINT(48,i);
    }
    a_rendered_partials[s->slot/NVOICE]+=x->count*CTL;
    a_evaluated_partials[s->slot/NVOICE]+=x->count*CTL;return alive;
}

#include "additive_pitch_retarget.c"
