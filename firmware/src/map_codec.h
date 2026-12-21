/* SPDX-License-Identifier: GPL-3.0-only */
/* One persistent full-payload cache and two ephemeral render views. */
#pragma once
#define NV_ROWS A_MAP_POOL_CAPACITY
typedef struct {uint32_t gain;int16_t fine;uint8_t note,velocity;} nv_scalar_t;
typedef struct {
    uint16_t topology,pitch_mask;
    uint8_t flags,reserved,output[16];
    int16_t depth[6];
    uint8_t hold[28],history[88];
} nv_graph_t;
typedef struct {
    a_expression_t expression;
    a_pm_node_t nodes[16];a_pm_edge_t edges[6];a_partial_pitch_t pitch[16];
} nv_graph_view_t;
typedef struct {
    a_recipe_t recipes[NV_ROWS];nv_scalar_t scalar[NV_ROWS];
    uint16_t depth[NV_ROWS][16];nv_graph_t graph[NV_ROWS];
    uint8_t envelope[NV_ROWS][114]; /* attack21,release21,sustain15 per partial */
    nv_graph_view_t views[2];
} nv_pool_t;
_Static_assert(sizeof(nv_graph_t)==150,"graph columns, exact 14-bit holds");
_Static_assert(sizeof(nv_scalar_t)==8,"scalar recipe reference");
_Static_assert(sizeof(void *)!=4 || sizeof(nv_graph_view_t)==268,"two explicit core-owned views");
_Static_assert(sizeof(void *)!=4 || sizeof(nv_pool_t)==7448,"target pool incl both views");

#ifndef NV_LAYOUT_ONLY
static uint64_t nv_bits_read(const uint8_t *data,unsigned bit,unsigned width)
{
    unsigned bytes=(width+bit%8u+7u)/8u;
    return (nv_load(data+bit/8u,bytes)>>(bit%8u))&((UINT64_C(1)<<width)-1u);
}
static void nv_bits_write(uint8_t *data,unsigned bit,unsigned width,uint64_t value)
{nv_or(data+bit/8u,(width+bit%8u+7u)/8u,value<<(bit%8u));}
static int nv_graph_pack(const a_expression_t *x,uint16_t topology,nv_graph_t *out)
{
    nv_history_t h;if(!nv_history_pack(x,0,1,&h) || x->count>16u || x->edge_count>6u ||
        (x->count&&!x->nodes) || (x->edge_count&&!x->edges))return 0;
    nv_graph_t g={.topology=topology,.pitch_mask=x->pitch_mask,.flags=x->flags};
    for(unsigned j=0;j<x->count;j++)g.output[j]=x->nodes[j].output;
    for(unsigned j=0;j<x->edge_count;j++)g.depth[j]=x->edges[j].depth;
    for(unsigned j=0;j<x->pitch_count;j++) {
        const a_partial_pitch_t *p=&x->pitch[j];if(p->hold < -6144 || p->hold>6144)return 0;
        nv_bits_write(g.hold,p->partial*14u,14,(unsigned)(p->hold+6144));
    }
    memcpy(g.history,h.history,sizeof g.history);*out=g;return 1;
}
static const a_expression_t *nv_graph_expand(const nv_graph_t *g,const nv_topology_t *topology,unsigned count,nv_graph_view_t *v)
{
    const a_expression_t *base=topology->expression;memset(v,0,sizeof *v);
    if(g->flags&A_EXPRESSION_TO_ORDINARY) {
        v->expression.count=(uint8_t)count;
        for(unsigned j=0;j<count;j++){v->nodes[j]=(a_pm_node_t){(uint8_t)j,255,0,0};CPU1_CHECKPOINT(49,j);}
    } else if(base) {
        v->expression=*base;
        for(unsigned j=0;j<base->count;j++){v->nodes[j]=base->nodes[j];v->nodes[j].output=g->output[j];CPU1_CHECKPOINT(49,j);}
        for(unsigned j=0;j<base->edge_count;j++){v->edges[j]=base->edges[j];v->edges[j].depth=g->depth[j];}
    } else return 0;
    nv_history_t h={.pitch_mask=g->pitch_mask,.flags=g->flags};memcpy(h.history,g->history,sizeof h.history);
    v->expression.pitch_count=(uint8_t)nv_history_expand(&h,base,v->pitch);
    for(unsigned j=0;j<v->expression.pitch_count;j++) {
        a_partial_pitch_t *p=&v->pitch[j];p->hold=(int16_t)((int32_t)nv_bits_read(g->hold,p->partial*14u,14)-6144);
    }
    v->expression.nodes=v->nodes;v->expression.edges=v->edges;v->expression.pitch=v->pitch;
    v->expression.pitch_mask=g->pitch_mask;v->expression.flags=g->flags;return &v->expression;
}
static int nv_model_store(nv_pool_t *pool,unsigned row,const ac_mapped_config_t *model,
                          const a_expression_t *effective,uint16_t topology,unsigned note,unsigned velocity)
{
    if(!pool || !model || row>=NV_ROWS || note>127u || !velocity || velocity>127u ||
       !model->recipe.count || model->recipe.count>16u || model->recipe.compact || model->recipe.kind==3u)return 0;
    uint8_t envelope[114]={0};uint16_t depth[16]={0};nv_graph_t graph={.topology=topology};
    if(effective && !nv_graph_pack(effective,topology,&graph))return 0;
    for(unsigned k=0;k<model->recipe.count;k++) {
        const a_proc_t *p=&model->partials[k];
        if(p->attack>1048576u || p->release>1048576u || p->sustain>32767u)return 0;
        uint64_t bits=p->attack|((uint64_t)p->release<<21)|((uint64_t)p->sustain<<42);
        nv_bits_write(envelope,k*57u,57,bits);depth[k]=p->depth;
    }
    pool->recipes[row]=model->recipe;pool->recipes[row].first=0;
    pool->scalar[row]=(nv_scalar_t){model->gain,model->fine_cents,(uint8_t)note,(uint8_t)velocity};
    pool->graph[row]=graph;memcpy(pool->envelope[row],envelope,sizeof envelope);memcpy(pool->depth[row],depth,sizeof depth);return 1;
}
static void nv_envelope_get(const nv_pool_t *pool,unsigned row,unsigned k,uint32_t *attack,uint32_t *release,uint32_t *sustain)
{
    uint64_t bits=nv_bits_read(pool->envelope[row],k*57u,57);
    *attack=(uint32_t)(bits&2097151u);*release=(uint32_t)((bits>>21)&2097151u);*sustain=(uint32_t)(bits>>42);
}
#endif
