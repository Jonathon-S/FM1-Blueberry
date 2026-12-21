/* SPDX-License-Identifier: GPL-3.0-only */
/* Main-boundary transactions reuse the existing pitch codec and renderer. */
static int a_pitch_overlap_v1(const void *a,uint32_t na,const void *b,uint32_t nb)
{
    if(!na || !nb)return 0;
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return x<=y?y-x<na:x-y<nb;
}
static int a_pitch_plan_overlap_v1(const void *p,uint32_t n,const a_expression_t *x)
{
    return x && (a_pitch_overlap_v1(p,n,x,sizeof *x) ||
        a_pitch_overlap_v1(p,n,x->nodes,x->count*sizeof *x->nodes) ||
        a_pitch_overlap_v1(p,n,x->edges,x->edge_count*sizeof *x->edges) ||
        a_pitch_overlap_v1(p,n,x->pitch,x->pitch_count*sizeof *x->pitch));
}
static int a_pitch_word_valid_v1(uint32_t word,const a_partial_pitch_t *p)
{
    int32_t value=(int16_t)(word>>16);uint32_t remaining=word&32767u;
    if(value < -A_EXPRESSION_PITCH_LIMIT || value>A_EXPRESSION_PITCH_LIMIT)return 0;
    if(word&32768u)return remaining<=p->release && (remaining || !value);
    return remaining<=p->settle && (remaining || value==p->hold);
}
static const a_partial_pitch_t *a_pitch_descriptor_v1(const a_expression_t *x,uint32_t partial)
{
    if(x)for(uint32_t j=0;j<x->pitch_count;j++)if(x->pitch[j].partial==partial)return &x->pitch[j];
    return 0;
}
static int a_pitch_get_v1(const a_voice_t *s,const a_expression_t *x,uint32_t count,
                          uint32_t partial,a_pitch_snapshot_v1_t *out)
{
    if(!s || !out || !count || count>A_MAX_PARTIALS || partial>=count ||
       (x && !a_expression_valid_internal(x,count,1)) ||
       a_pitch_overlap_v1(out,sizeof *out,s,sizeof *s) || a_pitch_plan_overlap_v1(out,sizeof *out,x))return A_PITCH_INVALID_V1;
    a_pitch_snapshot_v1_t value={0};const a_partial_pitch_t *p=a_pitch_descriptor_v1(x,partial);
    if(p) {
        uint32_t word=s->offset[partial];if(!a_pitch_word_valid_v1(word,p))return A_PITCH_INVALID_V1;
        value.current=(int16_t)a_partial_pitch_value(word,p);value.remaining=(uint16_t)(word&32767u);
        value.duration=word&32768u?p->release:p->settle;
        value.stage=word&32768u?(value.remaining?A_PITCH_RELEASE_V1:A_PITCH_DONE_V1):
                                  (value.remaining?A_PITCH_SETTLE_V1:A_PITCH_HOLD_V1);
    }
    *out=value;return p?1:0;
}
static int a_pitch_reset_v1(const a_expression_t *x,uint32_t count,a_pitch_prepared_v1_t *out)
{
    if(!out || !count || count>A_MAX_PARTIALS || (x && (!a_expression_valid_internal(x,count,1) || (x->flags&A_EXPRESSION_TO_ORDINARY))))return A_PITCH_INVALID_V1;
    if(!x)return A_PITCH_NOOP_V1;
    if(a_pitch_plan_overlap_v1(out,sizeof *out,x))return A_PITCH_INVALID_V1;
    memset(out,0,sizeof *out);
    for(uint32_t j=0;j<x->pitch_count;j++) {
        const a_partial_pitch_t *p=&x->pitch[j];out->opaque[p->partial]=a_partial_pitch_pack(p->start,p->settle,0);
    }
    return A_PITCH_READY_V1;
}
static int a_pitch_outputs_valid_v1(const a_voice_t *s,const a_expression_t *old,
    const a_expression_t *next,const a_recipe_t *recipe,const a_proc_t *parts,
    const uint8_t *map,uint32_t old_count,a_expression_t *effective,
    a_partial_pitch_t *pitch,uint32_t capacity,a_pitch_prepared_v1_t *prepared)
{
    const void *out[]={effective,pitch,prepared};
    const uint32_t bytes[]={sizeof *effective,capacity*sizeof *pitch,sizeof *prepared};
    for(uint32_t j=0;j<3;j++) {
        if(a_pitch_overlap_v1(out[j],bytes[j],s,sizeof *s) || a_pitch_plan_overlap_v1(out[j],bytes[j],old) ||
           a_pitch_overlap_v1(out[j],bytes[j],recipe,sizeof *recipe) ||
           a_pitch_overlap_v1(out[j],bytes[j],parts,recipe->count*sizeof *parts) ||
           a_pitch_overlap_v1(out[j],bytes[j],map,old_count))return 0;
        for(uint32_t k=0;k<j;k++)if(a_pitch_overlap_v1(out[j],bytes[j],out[k],bytes[k]))return 0;
        if(next) {
            if(a_pitch_overlap_v1(out[j],bytes[j],next,sizeof *next) && !(j==0 && out[j]==next))return 0;
            if(a_pitch_overlap_v1(out[j],bytes[j],next->nodes,next->count*sizeof *next->nodes) ||
               a_pitch_overlap_v1(out[j],bytes[j],next->edges,next->edge_count*sizeof *next->edges))return 0;
            if(a_pitch_overlap_v1(out[j],bytes[j],next->pitch,next->pitch_count*sizeof *next->pitch) &&
               !(j==1 && out[j]==next->pitch))return 0;
        }
    }
    return 1;
}
static int32_t a_pitch_current_v1(uint32_t word,uint16_t release)
{
    a_partial_pitch_t p={0};p.release=release;return a_partial_pitch_value(word,&p);
}
static int a_pitch_prepare_v1(const a_voice_t *s,const a_expression_t *old,uint32_t old_count,
    const a_expression_t *next,const a_recipe_t *recipe,const a_proc_t *parts,
    const uint8_t *map,int gate,a_expression_t *effective,a_partial_pitch_t *pitch,
    uint32_t capacity,a_pitch_prepared_v1_t *prepared)
{
    if(!s || !recipe || !parts || !map || !effective || !pitch || !prepared ||
       !old_count || old_count>A_MAX_PARTIALS || !recipe->count || recipe->count>A_MAX_PARTIALS ||
       !capacity || capacity>A_MAX_PARTIALS || (gate!=0 && gate!=1) || s->slot>=NPART*NVOICE ||
       (old && !a_expression_valid_internal(old,old_count,1)) ||
       (next && !a_expression_valid_internal(next,recipe->count,1)))return A_PITCH_INVALID_V1;
    uint32_t used=0;uint8_t inverse[A_MAX_PARTIALS];memset(inverse,UINT8_MAX,sizeof inverse);
    for(uint32_t j=0;j<old_count;j++)if(map[j]!=UINT8_MAX) {
        if(map[j]>=recipe->count || (used&(1u<<map[j])))return A_PITCH_INVALID_V1;
        used|=1u<<map[j];inverse[map[j]]=(uint8_t)j;
    }
    if(!a_pitch_outputs_valid_v1(s,old,next,recipe,parts,map,old_count,effective,pitch,capacity,prepared))return A_PITCH_INVALID_V1;
    if(!old && !next)return A_PITCH_NOOP_V1;
    if(recipe->compact || recipe->kind==3u || !next || (s->live!=1u && s->live!=2u))return A_PITCH_UNSUPPORTED_V1;
    uint32_t ordinary=next->flags&A_EXPRESSION_TO_ORDINARY;
    if(ordinary && next->pitch_count)return A_PITCH_INVALID_V1;
    uint32_t legacy=next->flags&A_EXPRESSION_LEGACY_PITCH;
    uint32_t was_legacy=old && (old->flags&A_EXPRESSION_LEGACY_PITCH);
    if(ordinary && was_legacy && !legacy)return A_PITCH_UNSUPPORTED_V1;
    for(uint32_t k=0;k<recipe->count;k++) {
        if(ordinary?(legacy?parts[k].mode>2u:parts[k].mode!=0u):(parts[k].mode!=0u && parts[k].mode!=3u))return A_PITCH_UNSUPPORTED_V1;
    }
    if(ordinary && !old)return A_PITCH_NOOP_V1;
    uint32_t words[A_MAX_PARTIALS]={0},old_mask=old?old->pitch_mask:0u;
    uint16_t releases[A_MAX_PARTIALS]={0};
    if(old)for(uint32_t j=0;j<old->pitch_count;j++) {
        const a_partial_pitch_t *p=&old->pitch[j];uint32_t k=p->partial,word=s->offset[k];
        if(!a_pitch_word_valid_v1(word,p))return A_PITCH_INVALID_V1;
        releases[k]=p->release;
        if(!gate && !(word&32768u))word=(word&~32768u)?
            a_partial_pitch_pack(a_partial_pitch_value(word,p),p->release,1):a_partial_pitch_pack(0,0,1);
        words[k]=word;
    }
    uint32_t nodes=0,needed=next->pitch_mask;
    for(uint32_t j=0;j<next->count;j++)nodes|=1u<<next->nodes[j].partial;
    for(uint32_t k=0;k<old_count;k++)if((old_mask&(1u<<k)) && (words[k]&~32768u) &&
        map[k]!=UINT8_MAX && (nodes&(1u<<map[k])))needed|=1u<<map[k];
    uint32_t total=0;for(uint32_t k=0;k<recipe->count;k++)total+=(needed>>k)&1u;
    if(total>capacity)return A_PITCH_INVALID_V1;

    /* All failure paths precede this boundary. Preserve authored-array order so
     * the new unpublished pitch array can be reused in place. */
    a_expression_t result=*next;result.pitch=pitch;result.pitch_count=0;result.pitch_mask=0;
    result.flags=(uint8_t)(A_EXPRESSION_DERIVED_VALUES|(ordinary?A_EXPRESSION_TO_ORDINARY:0u)|(legacy?A_EXPRESSION_LEGACY_PITCH:0u));
    memset(prepared,0,sizeof *prepared);
    for(uint32_t j=0;j<next->pitch_count;j++) {
        a_partial_pitch_t p=next->pitch[j];uint32_t k=p.partial,at=inverse[k],word;
        if(at!=UINT8_MAX && (old_mask&(1u<<at))) {
            uint32_t before=words[at],remaining=before&32767u;int32_t current=a_pitch_current_v1(before,releases[at]);
            p.start=(int16_t)current;
            if(before&32768u){p.release=releases[at];word=before;}
            else if(remaining){p.settle=(uint16_t)remaining;word=a_partial_pitch_pack(current,remaining,0);}
            else if(current==p.hold)word=before;
            else {if(p.settle>2u)p.settle=2;word=a_partial_pitch_pack(current,p.settle,0);}
        } else {p.start=0;word=gate?a_partial_pitch_pack(0,p.settle,0):a_partial_pitch_pack(0,0,1);}
        pitch[result.pitch_count++]=p;result.pitch_mask|=1u<<k;prepared->opaque[k]=word;
    }
    for(uint32_t k=0;k<recipe->count;k++)if((needed&(1u<<k)) && !(result.pitch_mask&(1u<<k))) {
        uint32_t at=inverse[k],word=words[at],remaining=word&32767u;
        int32_t current=a_pitch_current_v1(word,releases[at]);
        a_partial_pitch_t p={(int16_t)current,0,(uint16_t)(remaining?remaining:2u),releases[at],(uint8_t)k};
        if(!(word&32768u))word=a_partial_pitch_pack(current,p.settle,0);
        pitch[result.pitch_count++]=p;result.pitch_mask|=1u<<k;prepared->opaque[k]=word;
    }
    int status=A_PITCH_READY_V1;
    if(ordinary) {
        status=result.pitch_count?(legacy && !was_legacy?A_PITCH_TRANSITION_RESET_RESAMPLER_V2:A_PITCH_TRANSITION_V1):
            (was_legacy?A_PITCH_DIRECT_EXIT_KEEP_RESAMPLER_V2:A_PITCH_DIRECT_EXIT_V1);
        if(!result.pitch_count)memset(&result,0,sizeof result);
    }
    *effective=result;return status;
}
static void a_pitch_clear_resampler_v1(a_voice_t *s)
{
    memset(&a_resamplers[s->slot/NVOICE][s->slot%NVOICE],0,sizeof(a_resample_t));
    if(s->live==1u || s->live==2u)s->live=2;
}
static void a_pitch_commit_v1(a_voice_t *s,const a_pitch_prepared_v1_t *prepared,int status)
{
    if(status!=A_PITCH_READY_V1 && status!=A_PITCH_DIRECT_EXIT_V1 && status!=A_PITCH_TRANSITION_V1 &&
       status!=A_PITCH_TRANSITION_RESET_RESAMPLER_V2 && status!=A_PITCH_DIRECT_EXIT_KEEP_RESAMPLER_V2)return;
    memcpy(s->offset,prepared->opaque,sizeof s->offset);
    if(status==A_PITCH_DIRECT_EXIT_V1 || status==A_PITCH_TRANSITION_RESET_RESAMPLER_V2)a_pitch_clear_resampler_v1(s);
    else if(s->live==1u || s->live==2u)s->live=2;
}
static int a_pitch_transition_done_v1(const a_voice_t *s,const a_expression_t *x,uint32_t count)
{
    if(!s || s->slot>=NPART*NVOICE || !x || !a_expression_valid_internal(x,count,1) ||
       !(x->flags&A_EXPRESSION_TO_ORDINARY))return A_PITCH_INVALID_V1;
    if(!s->live)return 1;
    for(uint32_t j=0;j<x->pitch_count;j++) {
        uint32_t k=x->pitch[j].partial,word=s->offset[k];
        if(!a_pitch_word_valid_v1(word,&x->pitch[j]))return A_PITCH_INVALID_V1;
        if(word&~32768u)return 0;
    }
    return 1;
}
static int a_pitch_finish_v1(a_voice_t *s,const a_expression_t *x,uint32_t count)
{
    int done=a_pitch_transition_done_v1(s,x,count);if(done!=1)return done;
    memset(s->offset,0,sizeof s->offset);
    if(!(x->flags&A_EXPRESSION_LEGACY_PITCH))a_pitch_clear_resampler_v1(s);
    return 1;
}
