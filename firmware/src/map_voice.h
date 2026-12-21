/* SPDX-License-Identifier: GPL-3.0-only */
/* One optional mapped cache per shared DSP identity. */
#ifdef FM1_NOTE_VELOCITY_MAP_BANK
typedef struct {const ac_note_velocity_map_t *map;uint8_t recipe;const nv_topology_t *topology;} ac_map_binding_t;
#include FM1_NOTE_VELOCITY_MAP_BANK
#endif
#ifndef NV_MAP_COUNT
#define NV_MAP_COUNT 0u
#define NV_HAS_EXPRESSION 0
#define NV_HAS_LEGACY_DEPTH 0
#endif
#if NV_MAP_COUNT
_Static_assert(NV_MAP_COUNT<=255u,"byte registry bindings");
#ifdef A_MAP_TEST_COUNT
#define ac_map_resolve ac_map_resolve_impl
#endif
#include "note_velocity_map.c"
#ifdef A_MAP_TEST_COUNT
#undef ac_map_resolve
static unsigned a_map_resolve_calls;
static int a_map_test_bypass;
static int ac_map_resolve(const ac_note_velocity_map_t *map,int note,int velocity,ac_mapped_config_t *out)
{a_map_resolve_calls++;return ac_map_resolve_impl(map,note,velocity,out);}
#endif
#include "map_cache.h"
static int a_expression_valid(const a_expression_t *,uint32_t);
static uint32_t a_envelope(uint32_t *,uint8_t *,uint32_t,uint32_t,uint32_t,uint32_t,int);
static void a_procedural_prepare_rows(a_voice_t *,const a_recipe_t *,const track_t *,const a_proc_t *);
static int a_procedural_prepare_map(a_voice_t *,const a_recipe_t *,const track_t *,const ac_note_velocity_map_t *,unsigned,unsigned);
static int a_map_registry_indices_valid(const ac_map_binding_t *bindings,unsigned count,const uint8_t *lookup)
{
    if(!bindings || !lookup || !count || count>255u)return 0;
    for(unsigned recipe=0;recipe<256u;recipe++) {
        unsigned b=lookup[recipe];
        if(b>count || (b && bindings[b-1u].recipe!=recipe))return 0;
    }
    for(unsigned b=0;b<count;b++)
        if(bindings[b].recipe>=NELEM(A_RECIPES) || lookup[bindings[b].recipe]!=b+1u)return 0;
    return 1;
}
static int a_map_validate_before_audio(uint64_t physical_ids)
{
    a_map_storage_init();
    if(__builtin_popcountll(physical_ids)>A_MAP_POOL_CAPACITY ||
       !a_map_registry_indices_valid(NV_MAP_REGISTRY,NV_MAP_COUNT,NV_MAP_LOOKUP))return 0;
    for(unsigned b=0;b<NV_MAP_COUNT;b++) {
        const ac_map_binding_t *binding=&NV_MAP_REGISTRY[b];
        const ac_note_velocity_map_t *map=binding->map;
        if(binding->recipe>=NELEM(A_RECIPES) || !map || !binding->topology ||
           map->transient_count!=A_TRANS_COUNT || !ac_map_valid(map,a_expression_valid))return 0;
        for(unsigned family=0;family<map->family_count;family++) {
            const ac_map_anchor_t *anchor=&map->anchors[map->family_anchors[family]];
            const nv_topology_t *topology=&binding->topology[family];
            if(topology->expression!=ac_map_expression(map,anchor))return 0;
            for(unsigned k=0;k<map->recipes[anchor->recipe].count;k++) {
                a_proc_t p;if(!ac_map_partial(map,ac_map_reference(map,anchor,k),&p) || topology->identity[k]!=(p.slot|(p.mode<<5)))return 0;
            }
        }
        for(unsigned i=0;i<map->recipe_count;i++) {
            int id=map->recipes[i].transient;
            if(id>=0 && A_TRANS[id].len>1764u)return 0;
        }
    }
    a_map_pool_token_t prepared;
    if(a_map_pool_prepare(&a_map_slots,physical_ids,0,0,&prepared)!=A_MAP_POOL_READY ||
       a_map_pool_commit(&a_map_slots,&prepared)!=A_MAP_POOL_READY)return 0;
    a_map_storage.validated=1;return 1;
}
static unsigned a_map_binding(uint32_t recipe)
{
#ifdef A_MAP_TEST_COUNT
    if(a_map_test_bypass)return 0;
#endif
    return a_map_storage.validated && recipe<256u?NV_MAP_LOOKUP[recipe]:0u;
}
static unsigned a_map_handle(unsigned slot)
{
    if(slot>=NPART*NVOICE)return 0;
    unsigned h=a_map_slots.handles[slot];
    return h && h<=A_MAP_POOL_CAPACITY && a_map_slots.owners[h-1u]==slot+1u?h:0u;
}
static int a_map_config_uses(uint32_t engine,uint32_t selector)
{
    return a_map_binding(a_recipe_index_for(engine,selector,60))!=0;
}
static int a_map_track_ready(const track_t *t,uint32_t count)
{
    if(!a_map_storage.validated)return 0;
    if(!a_map_config_uses(t->eng_req,(uint32_t)t->p[P_E7]))return 1;
    if(count>NVOICE)return 0;
    unsigned track=(unsigned)(t-trk);if(track>=NPART)return 0;
    for(unsigned v=0;v<NVOICE;v++)if(a_voice_ids[track][v] && a_map_handle(track*NVOICE+v)!=a_voice_ids[track][v])return 0;
    return 1;
}
static int a_map_can_start(const track_t *t,const voice_t *v,uint32_t note)
{
    if(!a_map_storage.validated)return 0;
    if(!a_map_binding(a_recipe_index(t,t->engine,note)))return 1;
    unsigned track=(unsigned)(t-trk),slot=(unsigned)(v-t->v);
    return track<NPART && slot<NVOICE && (!a_voice_ids[track][slot] || a_map_handle(track*NVOICE+slot)==a_voice_ids[track][slot]);
}
static int a_map_active(const a_voice_t *s)
{
    unsigned h=a_map_handle(s->slot);return a_map_cache_published(h);
}
static unsigned a_map_config(const a_voice_t *s)
{return a_map_active(s)?a_map_handle(s->slot):0;}
static const nv_topology_t *a_map_topology(unsigned h)
{
    unsigned b=a_map_storage.bindings[h-1u];
    return b?&NV_MAP_REGISTRY[b-1u].topology[a_map_configs.graph[h-1u].topology]:0;
}
static unsigned a_map_identity(const a_voice_t *s,unsigned h,unsigned k)
{
    const nv_topology_t *topology=a_map_topology(h);
    if(topology)return topology->identity[k];
    const a_proc_t *p=&A_PARTIALS[A_RECIPES[s->recipe].first+k];return p->slot|(p->mode<<5);
}
static uint16_t a_map_topology_id(unsigned b,unsigned note,unsigned velocity)
{
    if(!b)return 0;
    const ac_note_velocity_map_t *m=NV_MAP_REGISTRY[b-1u].map;
    ac_selection_t s=ac_select(&m->axes,note,velocity);
    unsigned cell=s.key*m->axes.nvelocities+s.velocity+(s.key_mix>=16384u?m->axes.nvelocities:0u)+(s.velocity_mix>=16384u);
    return m->family_ids[m->grid[cell]];
}
static const a_expression_t *a_map_expression_handle(const a_voice_t *s,unsigned h)
{
    const nv_topology_t *topology=a_map_topology(h);const nv_topology_t ordinary={0};
    unsigned worker=(a_map_storage.worker_tracks>>(s->slot/NVOICE))&1u;
    return nv_graph_expand(&a_map_configs.graph[h-1u],topology?topology:&ordinary,
        a_map_configs.recipes[h-1u].count,&a_map_configs.views[worker]);
}
static int a_map_resolve_config(const ac_note_velocity_map_t *map,int note,int velocity,ac_mapped_config_t *out)
{
    if(!ac_map_resolve(map,note,velocity,out))return 0;
#if A_MAP_HAS_GRAPH
    if(out->expression.count)out->expression.flags=A_EXPRESSION_DERIVED_VALUES;
#endif
    return 1;
}
static int a_map_store_config(unsigned h,const ac_mapped_config_t *resolved,unsigned note,unsigned velocity,unsigned binding)
{
    if(!nv_model_store(&a_map_configs,h-1u,resolved,resolved->expression.count?&resolved->expression:0,
        a_map_topology_id(binding,note,velocity),note,velocity))return 0;
    a_map_storage.bindings[h-1u]=(uint8_t)binding;return 1;
}
static int a_map_start(a_voice_t *s,const voice_t *v,const track_t *t)
{
    unsigned h=a_map_handle(s->slot),b=a_map_binding(s->recipe);
    if(h)a_map_cache_visibility(h,0);
    if(!a_map_storage.validated)return 0;
    if(!b)return 1;
    if(!h)return 0; /* All role handles were reserved before audio. */
    unsigned velocity=v->vel?v->vel:1u;if(velocity>127u)velocity=127u;
    ac_mapped_config_t resolved;
    if(!a_map_resolve_config(NV_MAP_REGISTRY[b-1u].map,v->note,velocity,&resolved))return 0;
    if(!a_map_store_config(h,&resolved,v->note,velocity,b))return 0;
    const a_recipe_t *r=&a_map_configs.recipes[h-1u];
    for(unsigned k=0;k<r->count;k++){s->phase[k]=resolved.partials[k].phase;s->stage[k]=1;}
    a_map_storage.bindings[h-1u]=(uint8_t)b;
    s->procedural.ready=0;
    a_procedural_prepare_rows(s,r,t,resolved.partials);a_map_cache_visibility(h,1);return 1;
}
static const a_recipe_t *a_recipe_for(const a_voice_t *s)
{unsigned h=a_map_config(s);return h?&a_map_configs.recipes[h-1u]:&A_RECIPES[s->recipe];}
static const a_expression_t *a_map_expression_for(const a_voice_t *s)
{unsigned h=a_map_config(s);return h?a_map_expression_handle(s,h):0;}
static uint32_t a_map_pitch(const a_voice_t *s,uint32_t base)
{
    unsigned h=a_map_config(s);return h?base+(uint32_t)((int32_t)(base>>12)*a_map_configs.scalar[h-1u].fine):base;
}
static void a_map_gain(const a_voice_t *s,int32_t *a,int32_t *b)
{
    unsigned h=a_map_config(s);if(h){uint32_t gain=a_map_configs.scalar[h-1u].gain;
        *a=(int32_t)(((int64_t)*a*gain)>>15);*b=(int32_t)(((int64_t)*b*gain)>>15);}
}
static uint32_t a_map_envelope(a_voice_t *s,const a_proc_t *p,uint32_t k,uint32_t decay,int gate)
{
    unsigned h=a_map_config(s);if(!h)return a_envelope(&s->env[k],&s->stage[k],p->attack,decay,p->sustain,p->release,gate);
    uint32_t attack,release,sustain;nv_envelope_get(&a_map_configs,h-1u,k,&attack,&release,&sustain);
    return a_envelope(&s->env[k],&s->stage[k],attack,decay,sustain,release,gate);
}
static uint32_t a_map_slot(const a_voice_t *s,const a_proc_t *p,uint32_t k)
{unsigned h=a_map_config(s);return h?a_map_identity(s,h,k)&31u:p->slot;}
static uint32_t a_map_mode(const a_voice_t *s,const a_proc_t *p,uint32_t k)
{unsigned h=a_map_config(s);return h?a_map_identity(s,h,k)>>5:p->mode;}
static uint32_t a_map_depth(const a_voice_t *s,const a_proc_t *p,uint32_t k)
{unsigned h=a_map_config(s);return h?a_map_configs.depth[h-1u][k]:p->depth;}
static int a_map_prepare(a_voice_t *s,const a_recipe_t *r,const track_t *t)
{
    unsigned h=a_map_config(s);if(!h)return 0;
    uint32_t macros=(uint32_t)mod_tone(t)|((uint32_t)t->p[P_E1]<<8)|((uint32_t)t->p[P_E3]<<16)|((uint32_t)t->p[P_E4]<<24);
    if((s->procedural.ready&1u) && s->procedural.macros==macros && s->procedural.drift==(uint32_t)t->p[P_E5])return 1;
    unsigned b=a_map_storage.bindings[a_map_handle(s->slot)-1u];
    if(!b)a_procedural_prepare_rows(s,r,t,&A_PARTIALS[A_RECIPES[s->recipe].first]);
    else {
        /* Stream immutable rows: the worker's 2816-byte stack cannot hold an 868-byte resolved model. */
        if(!a_procedural_prepare_map(s,r,t,NV_MAP_REGISTRY[b-1u].map,a_map_configs.scalar[h-1u].note,a_map_configs.scalar[h-1u].velocity))
            a_map_storage.error=A_PITCH_INVALID_V1; /* Retain old rows, never native fallback. */
    }
    return 1;
}
/* Shared DSP bindings own the same numbered cache row. No independent cache
 * quota can refuse an already admitted DSP identity or alias another track. */
static void a_map_unbind(unsigned slot)
{
    unsigned h=a_map_handle(slot);if(!h)return;
    a_map_cache_visibility(h,0);a_map_slots.handles[slot]=0;a_map_slots.owners[h-1u]=0;
    a_map_storage.bindings[h-1u]=0;a_map_slots.generation++;
}
static void a_map_bind(unsigned slot,unsigned id)
{
    unsigned h=id+1u;
    a_map_cache_visibility(h,0);a_map_slots.handles[slot]=(uint8_t)h;a_map_slots.owners[id]=(uint8_t)(slot+1u);
    a_map_storage.bindings[id]=0;a_map_slots.generation++;
}
static void a_map_swap(unsigned a,unsigned b)
{a_map_pool_swap(&a_map_slots,a,b);}
#else
#define a_map_unbind(slot) ((void)0)
#define a_map_bind(slot,id) ((void)0)
#define a_map_start(s,v,t) ((void)0)
#define a_map_validate_before_audio(ids) 1
#define a_map_track_ready(t,count) 1
#define a_map_can_start(t,v,note) 1
#define a_map_active(s) 0
#define a_recipe_for(s) (&A_RECIPES[(s)->recipe])
#define a_map_expression_for(s) 0
#define a_map_pitch(s,base) (base)
#define a_map_gain(s,a,b) ((void)0)
#define a_map_swap(a,b) ((void)0)
#define a_map_render_workers(mask) ((void)0)
#define a_map_envelope(s,p,k,decay,gate) a_envelope(&(s)->env[k],&(s)->stage[k],(p)->attack,decay,(p)->sustain,(p)->release,gate)
#define a_map_slot(s,p,k) ((p)->slot)
#define a_map_mode(s,p,k) ((p)->mode)
#define a_map_depth(s,p,k) ((p)->depth)
#endif
