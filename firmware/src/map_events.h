/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#if NV_MAP_COUNT
#include "map_retarget.h"

/* Total conversion after startup/schema and event-argument validation. */
static void a_map_materialize_target(unsigned recipe,unsigned note,unsigned velocity,ac_mapped_config_t *out)
{
    unsigned b=a_map_binding(recipe);
    if(b){(void)a_map_resolve_config(NV_MAP_REGISTRY[b-1u].map,note,velocity,out);return;}
    const a_recipe_t *r=&A_RECIPES[recipe];memset(out,0,sizeof *out);out->recipe=*r;out->gain=32768;
    memcpy(out->partials,&A_PARTIALS[r->first],r->count*sizeof out->partials[0]);
#if A_MAP_HAS_GRAPH
    const a_expression_t *x=a_expression_for(r);
    if(x) {
        out->expression=*x;memcpy(out->nodes,x->nodes,x->count*sizeof out->nodes[0]);
        if(x->edge_count)memcpy(out->edges,x->edges,x->edge_count*sizeof out->edges[0]);
        if(x->pitch_count)memcpy(out->pitch,x->pitch,x->pitch_count*sizeof out->pitch[0]);
        out->expression.nodes=out->nodes;out->expression.edges=out->edges;out->expression.pitch=out->pitch;
    }
#endif
}
static int a_map_resolve_target(unsigned recipe,unsigned note,unsigned velocity,ac_mapped_config_t *out)
{
    if(!out || !a_map_storage.validated || recipe>=NELEM(A_RECIPES) || note>127u)return 0;
    unsigned b=a_map_binding(recipe);if(b>NV_MAP_COUNT)return 0;
    if(!b) {
        const a_recipe_t *r=&A_RECIPES[recipe];
        if(!r->count || r->count>A_MAX_PARTIALS || r->compact || r->kind==3u ||
           r->first>NELEM(A_PARTIALS) || r->count>NELEM(A_PARTIALS)-r->first)return 0;
#if A_MAP_HAS_GRAPH
        const a_expression_t *x=a_expression_for(r);if(x && !a_expression_valid(x,r->count))return 0;
#endif
    }
    velocity=velocity?velocity>127u?127u:velocity:1u;
    a_map_materialize_target(recipe,note,velocity,out);return 1;
}

/* The caller computes native effective velocity (including UNISON zero) and
 * chooses the physical voice before calling. The descriptor scratch can be
 * reused immediately after this returns; prepared owns all effective pitch. */
static int a_map_prepare_legato(const track_t *t,const voice_t *v,unsigned note,
                                unsigned velocity,a_map_retarget_t *prepared)
{
    a_voice_t *s=a_state(t,v);
    if(!a_map_storage.validated || !a_map_handle(s->slot))return A_PITCH_INVALID_V1;
    ac_mapped_config_t resolved;
    unsigned recipe=s->recipe; /* Non-retrigger legato keeps its owning instrument. */
    if(!a_map_resolve_target(recipe,note,velocity,&resolved))return A_PITCH_UNSUPPORTED_V1;
    int result=a_map_retarget_prepare(s,&resolved,v->gate,prepared);
    if(result>=0){prepared->recipe=(uint8_t)recipe;prepared->velocity=(uint8_t)(velocity?velocity>127u?127u:velocity:1u);
        prepared->note=(uint8_t)note;prepared->binding=(uint8_t)a_map_binding(recipe);}
    return result;
}

static int a_map_legato_ready(const track_t *t,const voice_t *v,unsigned note,const a_map_retarget_t *prepared)
{
    const a_voice_t *s=a_state(t,v);
    return prepared && a_map_storage.validated && a_map_handle(s->slot) &&
        prepared->physical==s->slot && prepared->generation==a_map_slots.generation &&
        prepared->recipe==s->recipe && prepared->binding==a_map_binding(prepared->recipe) &&
        prepared->note==note && note<=127u && prepared->velocity && prepared->velocity<=127u &&
        prepared->old_count==a_recipe_for(s)->count && prepared->pitch_result>=0 && prepared->pitch_result<=5;
}
/* All cohort members pass a_map_legato_ready before the first mutation.
 * Immutable maps and the captured MIDI pair make materialization nonfailing. */
static void a_map_commit_legato_validated(track_t *t,voice_t *v,unsigned note,const a_map_retarget_t *prepared)
{
    a_voice_t *s=a_state(t,v);unsigned h=a_map_handle(s->slot);
    unsigned recipe=prepared->recipe,b=prepared->binding,velocity=prepared->velocity;
    ac_mapped_config_t resolved;a_map_materialize_target(recipe,note,velocity,&resolved);
    a_map_remap_articulation(s,&resolved,prepared);s->recipe=(uint8_t)recipe;
    a_map_cache_visibility(h,0);
    unsigned lookup_velocity=velocity?velocity:1u;if(lookup_velocity>127u)lookup_velocity=127u;
    if(!a_map_store_config(h,&resolved,note,lookup_velocity,b)){a_map_storage.error=A_PITCH_INVALID_V1;return;}
    a_map_storage.bindings[h-1u]=(uint8_t)b;
    s->procedural.ready=0;
    if(!t->xf_on && !t->pold)a_procedural_prepare_rows(s,&a_map_configs.recipes[h-1u],t,resolved.partials);
    a_map_retarget_publish(s,h,prepared);
    if(s->live==1u || s->live==2u)s->live=2u; /* One existing stored-last-sample handoff, including plain NOOP pitch. */
    a_map_cache_visibility(h,1);
    /* An ordinary factory target needs no persistent provider view. */
#if A_MAP_HAS_GRAPH
    if(!b && !a_map_expression_handle(s,h))a_map_cache_visibility(h,0);
#else
    if(!b)a_map_cache_visibility(h,0);
#endif
}
static int a_map_commit_legato(track_t *t,voice_t *v,unsigned note,unsigned velocity,const a_map_retarget_t *prepared)
{
    (void)velocity;
    if(!a_map_legato_ready(t,v,note,prepared))return A_PITCH_INVALID_V1;
    a_map_commit_legato_validated(t,v,note,prepared);return 1;
}

/* Call once in C0 before journal/snapshot publication, never from a renderer.
 * A validation failure is returned to the owning control path as an error. */
static int a_map_finish_transitions(void)
{
#if A_MAP_HAS_GRAPH
    if(!a_map_storage.transitions)return 1;
    for(unsigned h=1;h<=A_MAP_POOL_CAPACITY;h++)if(a_map_cache_published(h)) {
        if(!(a_map_configs.graph[h-1u].flags&A_EXPRESSION_TO_ORDINARY))continue;
        unsigned physical=a_map_slots.owners[h-1u]-1u;
        if(physical>=NPART*NVOICE)return A_PITCH_INVALID_V1;
        a_voice_t *s=a_voice_at(physical/NVOICE,physical%NVOICE);
        if(s==&a_voice_empty)return A_PITCH_INVALID_V1;
        const a_expression_t *expression=a_map_expression_handle(s,h);
        int done=a_pitch_transition_done_v1(s,expression,a_map_configs.recipes[h-1u].count);
        if(done<0)return done;
        if(done!=1)continue;
        int finished=a_pitch_finish_v1(s,expression,a_map_configs.recipes[h-1u].count);
        if(finished!=1)return finished<0?finished:A_PITCH_INVALID_V1;
        a_map_cache_visibility(h,0);
        uint16_t topology=a_map_configs.graph[h-1u].topology;
        a_map_configs.graph[h-1u]=(nv_graph_t){.topology=topology};
        if(a_map_storage.bindings[h-1u])a_map_cache_visibility(h,1);
    }
#endif
    return 1;
}
static void a_map_control_boundary(void)
{
    int status=a_map_finish_transitions();
    if(status<0)a_map_storage.error=(int8_t)status;
}
#else
#define a_map_finish_transitions() 1
#define a_map_control_boundary() ((void)0)
#endif
