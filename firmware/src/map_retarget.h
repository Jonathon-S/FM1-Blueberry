/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* Included after the provider and DSP declarations. PREPARE is read-only with
 * respect to every published voice/cache; all output is caller-owned scratch. */
typedef struct {
#if A_MAP_HAS_GRAPH
    a_pitch_prepared_v1_t pitch_state;
    a_partial_pitch_t pitch[A_MAX_PARTIALS];
    a_expression_t effective;
#endif
    uint8_t old_to_new[A_MAX_PARTIALS],old_count,physical,recipe,velocity;
    int pitch_result;uint8_t note,binding;uint32_t generation;
} a_map_retarget_t;

static int a_map_match_partials(const a_voice_t *s,const a_recipe_t *old,
                              const a_proc_t *next,unsigned count,uint8_t *map)
{
    uint32_t before=0,after=0;
    if(!old->count || old->count>A_MAX_PARTIALS || !count || count>A_MAX_PARTIALS)return 0;
    for(unsigned j=0;j<count;j++) {
        unsigned id=next[j].slot;if(id>=32u || (after&(1u<<id)))return 0;
        after|=1u<<id;
    }
    for(unsigned j=0;j<old->count;j++) {
        const a_proc_t *p=&A_PARTIALS[old->first+j];
        unsigned id=a_map_slot(s,p,j);
        if(id>=32u || (before&(1u<<id)))return 0;
        before|=1u<<id;map[j]=UINT8_MAX;
        for(unsigned k=0;k<count;k++)if(id==next[k].slot){map[j]=(uint8_t)k;break;}
    }
    return 1;
}

/* resolved owns all new arrays. The prepared descriptor keeps scalar metadata;
 * publication rebinds its node/edge/pitch pointers to the destination cache. */
static int a_map_retarget_prepare(const a_voice_t *s,const ac_mapped_config_t *resolved,
                                 int gate,a_map_retarget_t *out)
{
    if(!s || !resolved || !out || s->slot>=A_MAP_PHYSICAL_SLOTS)return A_PITCH_INVALID_V1;
    if(s->live!=1u && s->live!=2u)return A_PITCH_UNSUPPORTED_V1;
    const a_recipe_t *old=a_recipe_for(s);
    uint8_t map[A_MAX_PARTIALS];
    if(!a_map_match_partials(s,old,resolved->partials,resolved->recipe.count,map))return A_PITCH_INVALID_V1;
#if A_MAP_HAS_GRAPH
    const a_expression_t *before=a_expression_voice(s,old);
    const a_expression_t *next=resolved->expression.count?&resolved->expression:0;
    a_expression_t ordinary; a_pm_node_t carriers[A_MAX_PARTIALS];
    if(before && !next) {
        for(unsigned k=0;k<resolved->recipe.count;k++)carriers[k]=(a_pm_node_t){(uint8_t)k,255,0,0};
        ordinary=(a_expression_t){.nodes=carriers,.count=resolved->recipe.count,
            .flags=A_EXPRESSION_DERIVED_VALUES|A_EXPRESSION_TO_ORDINARY};
#if A_PITCH_RETARGET_API_VERSION >= 2
        unsigned legacy=(before->flags&A_EXPRESSION_LEGACY_PITCH)!=0;
        for(unsigned k=0;k<resolved->recipe.count;k++)legacy|=resolved->partials[k].mode==1u || resolved->partials[k].mode==2u;
        if(legacy)ordinary.flags|=A_EXPRESSION_LEGACY_PITCH;
#endif
        next=&ordinary;
    }
    int result=a_pitch_prepare_v1(s,before,old->count,next,&resolved->recipe,resolved->partials,
        map,gate,&out->effective,out->pitch,A_MAX_PARTIALS,&out->pitch_state);
    if(result<0)return result;
    /* NOOP leaves effective/pitch/opaque untouched. No caller may publish them. */
#else
    (void)gate;int result=A_PITCH_NOOP_V1;
#endif
    memcpy(out->old_to_new,map,old->count);out->old_count=old->count;
    out->physical=s->slot;out->pitch_result=result;out->generation=a_map_slots.generation;return result;
}

/* Unchanged owning slot and successful complete-event preflight are mandatory.
 * Only articulation arrays are remapped. Encoded pitch remains DSP-owned. */
static void a_map_remap_articulation(a_voice_t *s,const ac_mapped_config_t *resolved,
                                   const a_map_retarget_t *prepared)
{
    uint32_t phase[A_MAX_PARTIALS],env[A_MAX_PARTIALS];
    uint16_t amp[A_MAX_PARTIALS];uint8_t stage[A_MAX_PARTIALS];
    memcpy(phase,s->phase,sizeof phase);memcpy(env,s->env,sizeof env);
    memcpy(amp,s->lastamp,sizeof amp);memcpy(stage,s->stage,sizeof stage);
    for(unsigned k=0;k<resolved->recipe.count;k++) {
        s->phase[k]=resolved->partials[k].phase;s->env[k]=0;s->lastamp[k]=0;s->stage[k]=1;
    }
    for(unsigned j=0;j<prepared->old_count;j++)if(prepared->old_to_new[j]!=UINT8_MAX) {
        unsigned k=prepared->old_to_new[j];s->phase[k]=phase[j];s->env[k]=env[j];
        s->lastamp[k]=amp[j];s->stage[k]=stage[j];
    }
}

static void a_map_retarget_publish(a_voice_t *s,unsigned h,const a_map_retarget_t *prepared)
{
#if A_MAP_HAS_GRAPH
    if(prepared->pitch_result!=A_PITCH_NOOP_V1) {
        /* PREPARE's nodes/edges belonged to expired resolved scratch. Only its
         * scalar metadata and owned pitch array may be read at publication. */
        a_expression_t effective=prepared->effective;effective.pitch=prepared->pitch;
        nv_history_t history;int valid=nv_history_pack(&effective,0,1,&history);
        if(!valid){a_map_storage.error=A_PITCH_INVALID_V1;return;}
        nv_graph_t *graph=&a_map_configs.graph[h-1u];
        graph->pitch_mask=effective.pitch_mask;graph->flags=effective.flags;
        memcpy(graph->history,history.history,sizeof graph->history);memset(graph->hold,0,sizeof graph->hold);
        for(unsigned j=0;j<effective.pitch_count;j++) {
            const a_partial_pitch_t *p=&prepared->pitch[j];
            nv_bits_write(graph->hold,p->partial*14u,14,(unsigned)(p->hold+6144));
        }
    }
    a_pitch_commit_v1(s,&prepared->pitch_state,prepared->pitch_result);
#else
    (void)s;(void)h;(void)prepared;
#endif
}
