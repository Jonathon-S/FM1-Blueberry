/* SPDX-License-Identifier: GPL-3.0-only */
/* Validation is called before publishing a generated flash map to audio. */
static int ac_map_partial(const ac_note_velocity_map_t *m,uint32_t reference,a_proc_t *out)
{
    ac_map_delta_t delta={0};
    if(reference&32768u) {
        if((reference&32767u)>=m->delta_count)return 0;
        delta=m->deltas[reference&32767u];reference=delta.base;
    }
    if(reference>=m->partial_count)return 0;
    const ac_map_partial_t *p=&m->partials[reference];
    if(p->envelope>=m->envelope_count)return 0;
    const ac_map_env_t *e=&m->envelopes[p->envelope];
    int64_t ratio=(int64_t)p->ratio+delta.ratio;
    int32_t level0=(int32_t)p->level0+delta.level0,level1=(int32_t)p->level1+delta.level1;
    if(ratio<=0 || ratio>UINT32_MAX || level0<0 || level0>32767 || level1<0 || level1>32767)return 0;
    *out=(a_proc_t){(uint32_t)ratio,p->phase,e->attack,e->decay,e->release,
        (uint16_t)level0,(uint16_t)level1,e->sustain,p->detune,p->depth,p->mode,p->slot};
    return 1;
}
static uint32_t ac_map_reference(const ac_note_velocity_map_t *m,const ac_map_anchor_t *a,uint32_t k)
{
    if(a->overrides&32768u)return m->dense[a->first+k];
    for(uint32_t i=0;i<a->overrides;i++) {
        const ac_map_override_t *o=&m->overrides[a->first+i];
        if(o->partial==k)return o->reference;
        if(o->partial>k)break;
    }
    return m->base[k];
}
static int ac_map_compatible(const ac_note_velocity_map_t *,const ac_map_anchor_t *,const ac_map_anchor_t *);
static int ac_map_valid(const ac_note_velocity_map_t *m,
                        int (*expression_valid)(const a_expression_t *,uint32_t))
{
    if(!m || m->axes.nkeys<2u || m->axes.nkeys>88u || m->axes.nvelocities<2u ||
       m->axes.nvelocities>32u || !m->axes.notes || !m->axes.velocities ||
       !m->grid || !m->base || !m->anchors || !m->partials || !m->envelopes || !m->recipes ||
       !m->anchor_count || !m->partial_count || m->partial_count>32768u || m->delta_count>32768u ||
       !m->envelope_count || !m->recipe_count || !m->family_count || m->family_count>m->anchor_count ||
       !m->family_ids || !m->family_anchors || (m->override_count && !m->overrides) ||
       (m->delta_count && !m->deltas) || (m->dense_count && !m->dense) || (m->expression_count && (!m->expressions || !expression_valid)) ||
       m->grid_count!=(uint32_t)m->axes.nkeys*m->axes.nvelocities)return 0;
    for(uint32_t axis=0;axis<2;axis++) {
        const uint8_t *p=axis?m->axes.velocities:m->axes.notes;
        uint32_t n=axis?m->axes.nvelocities:m->axes.nkeys;
        for(uint32_t i=0;i<n;i++)if(p[i]>127u || (i && p[i]<=p[i-1]))return 0;
        if(axis && (p[0]!=1u || p[n-1]!=127u))return 0;
    }
    for(uint32_t i=0;i<m->grid_count;i++)if(m->grid[i]>=m->anchor_count)return 0;
    for(uint32_t i=0;i<m->anchor_count;i++) {
        const ac_map_anchor_t *a=&m->anchors[i];
        uint32_t dense=a->overrides&32768u,n=a->overrides&32767u,span=dense?m->dense_count:m->override_count;
        if(a->recipe>=m->recipe_count || a->first>span || n>span-a->first || n>A_MAX_PARTIALS ||
           !a->gain || a->gain>8u*32768u || a->fine_cents < -100 || a->fine_cents>100 ||
           (a->expression!=UINT16_MAX && a->expression>=m->expression_count))return 0;
        const a_recipe_t *r=&m->recipes[a->recipe];
        if(!r->count || r->count>A_MAX_PARTIALS || r->vcount>3u || r->compact || r->kind==3u ||
           r->kind>7u || r->tone>127u || r->res>127u || r->rate>127u || r->root>127u ||
           r->filter>2u || r->drive>1048552u || r->noise_color < -1 || r->noise_color>1 || r->noise>32767u ||
           r->noise_decay>1048576u || r->noise_release>1048576u || r->noise_sustain>32767u ||
           r->gain>32767u || r->transient < -1 || (r->transient>=0 && (uint32_t)r->transient>=m->transient_count) || r->transient_level>32767u ||
           r->noise_band.hp>32767u || r->noise_band.lp>32767u || r->va_band.hp>32767u || r->va_band.lp>32767u ||
           (dense && n!=r->count))return 0;
        for(uint32_t k=0;k<r->vcount;k++)if(!r->va[k].ratio || r->va[k].wave>3u || r->va[k].level>32767u)return 0;
        uint32_t seen=0;
        for(uint32_t k=0;k<r->count;k++) {
            a_proc_t p;if(!ac_map_partial(m,ac_map_reference(m,a,k),&p) || p.slot>=32u ||
                (seen&(1u<<p.slot)) || p.mode>3u || !p.attack || p.attack>1048576u ||
                p.decay>1048576u || p.release>1048576u || p.sustain>32767u)return 0;
            seen|=1u<<p.slot;
        }
        for(uint32_t k=0;!dense && k<n;k++) {
            const ac_map_override_t *o=&m->overrides[a->first+k];
            if(o->partial>=r->count || (k && o->partial<=o[-1].partial))return 0;
        }
        if(a->expression!=UINT16_MAX && !expression_valid(&m->expressions[a->expression],r->count))return 0;
    }
    /* Validate categorical families once, never reconstruct them in audio. */
    for(uint32_t i=0;i<m->anchor_count;i++) {
        uint32_t family=m->family_ids[i];
        if(family>=m->family_count || m->family_anchors[family]>=m->anchor_count ||
           !ac_map_compatible(m,&m->anchors[i],&m->anchors[m->family_anchors[family]]))return 0;
    }
    return 1;
}
/* Signed 64-bit differences retain full coefficient/phase precision. */
static int64_t ac_map_lerp(int64_t a,int64_t b,uint32_t mix)
{
    return a+((b-a)*(int64_t)mix)/32768;
}
static int64_t ac_map_blend(int64_t a,int64_t b,int64_t c,int64_t d,ac_selection_t s)
{
    return ac_map_lerp(ac_map_lerp(a,b,s.velocity_mix),ac_map_lerp(c,d,s.velocity_mix),s.key_mix);
}
static uint32_t ac_map_phase(uint32_t a,uint32_t b,uint32_t mix)
{
    return a+(uint32_t)(((int64_t)(int32_t)(b-a)*mix)/32768);
}
static const a_expression_t *ac_map_expression(const ac_note_velocity_map_t *m,const ac_map_anchor_t *a)
{
    return a->expression==UINT16_MAX?0:&m->expressions[a->expression];
}
static int ac_map_compatible(const ac_note_velocity_map_t *m,const ac_map_anchor_t *a,const ac_map_anchor_t *b)
{
    const a_recipe_t *x=&m->recipes[a->recipe],*y=&m->recipes[b->recipe];
    if(x->count!=y->count || x->vcount!=y->vcount || x->kind!=y->kind || x->filter!=y->filter ||
       x->transient!=y->transient || x->root!=y->root || x->noise_color!=y->noise_color ||
       (!x->noise_band.hp)!=(!y->noise_band.hp) || (!x->noise_band.lp)!=(!y->noise_band.lp) ||
       (!x->va_band.hp)!=(!y->va_band.hp) || (!x->va_band.lp)!=(!y->va_band.lp))return 0;
    for(uint32_t k=0;k<x->count;k++) {
        a_proc_t p,q;ac_map_partial(m,ac_map_reference(m,a,k),&p);ac_map_partial(m,ac_map_reference(m,b,k),&q);
        if(p.slot!=q.slot || p.mode!=q.mode)return 0;
    }
    for(uint32_t k=0;k<x->vcount;k++)if(x->va[k].wave!=y->va[k].wave)return 0;
    const a_expression_t *p=ac_map_expression(m,a),*q=ac_map_expression(m,b);
    if(!p || !q)return p==q;
    if(p->count!=q->count || p->edge_count!=q->edge_count || p->pitch_count!=q->pitch_count || p->pitch_mask!=q->pitch_mask)return 0;
    for(uint32_t k=0;k<p->count;k++)if(p->nodes[k].partial!=q->nodes[k].partial ||
        p->nodes[k].first!=q->nodes[k].first || p->nodes[k].inputs!=q->nodes[k].inputs)return 0;
    for(uint32_t k=0;k<p->edge_count;k++)if(p->edges[k].source!=q->edges[k].source)return 0;
    for(uint32_t k=0;k<p->pitch_count;k++)if(p->pitch[k].partial!=q->pitch[k].partial)return 0;
    return 1;
}
/* The caller validated m before audio. Invalid MIDI values leave out untouched;
 * velocity zero is deliberately not a playable anchor. No global mutable state. */
typedef struct {
    ac_selection_t selection;
    const ac_map_anchor_t *anchor[4];
    uint32_t nearest;uint8_t categorical;
} ac_map_cursor_t;
/* One immutable selection, shared by full note-on resolve and streamed DSP rows. */
static int ac_map_select_cursor(const ac_note_velocity_map_t *m,int note,int velocity,ac_map_cursor_t *out)
{
    if(note<0 || note>127 || velocity<1 || velocity>127 || !out)return 0;
    ac_selection_t s=ac_select(&m->axes,(uint32_t)note,(uint32_t)velocity);
    uint32_t at=s.key*m->axes.nvelocities+s.velocity,step=m->axes.nvelocities;
    uint16_t ids[4]={m->grid[at],m->grid[at+1],m->grid[at+step],m->grid[at+step+1]};
    /* Zero-weight corners cannot impose an unrelated categorical topology. */
    if(!s.key_mix){ids[2]=ids[0];ids[3]=ids[1];}
    else if(s.key_mix==32768u){ids[0]=ids[2];ids[1]=ids[3];}
    if(!s.velocity_mix){ids[1]=ids[0];ids[3]=ids[2];}
    else if(s.velocity_mix==32768u){ids[0]=ids[1];ids[2]=ids[3];}
    const ac_map_anchor_t *a[4]={&m->anchors[ids[0]],&m->anchors[ids[1]],&m->anchors[ids[2]],&m->anchors[ids[3]]};
    uint32_t nearest=(s.key_mix>=16384u?2u:0u)+(s.velocity_mix>=16384u);
    uint32_t compatible=1;
    for(uint32_t j=1;j<4;j++)compatible&=m->family_ids[ids[0]]==m->family_ids[ids[j]];
    if(!compatible)for(uint32_t j=0;j<4;j++)a[j]=a[nearest];
    ac_map_cursor_t next={.selection=s,.nearest=nearest,.categorical=(uint8_t)!compatible};
    for(unsigned j=0;j<4;j++)next.anchor[j]=a[j];
    *out=next;return 1;
}
static void ac_map_blend_partial(const ac_note_velocity_map_t *m,const ac_map_cursor_t *cursor,unsigned k,a_proc_t *out)
{
    a_proc_t rows[4];for(unsigned j=0;j<4;j++)ac_map_partial(m,ac_map_reference(m,cursor->anchor[j],k),&rows[j]);
    ac_selection_t s=cursor->selection;*out=rows[cursor->nearest];
#define PARTIAL(field) out->field=(__typeof__(out->field))ac_map_blend(rows[0].field,rows[1].field,rows[2].field,rows[3].field,s)
    PARTIAL(ratio);PARTIAL(attack);PARTIAL(decay);PARTIAL(release);PARTIAL(level0);PARTIAL(level1);PARTIAL(sustain);PARTIAL(detune);PARTIAL(depth);
#undef PARTIAL
    out->phase=ac_map_phase(ac_map_phase(rows[0].phase,rows[1].phase,s.velocity_mix),ac_map_phase(rows[2].phase,rows[3].phase,s.velocity_mix),s.key_mix);
}
static int ac_map_resolve(const ac_note_velocity_map_t *m,int note,int velocity,ac_mapped_config_t *out)
{
    if(!out)return 0;
    ac_map_cursor_t cursor;if(!ac_map_select_cursor(m,note,velocity,&cursor))return 0;
    ac_selection_t s=cursor.selection;uint32_t nearest=cursor.nearest;
    const ac_map_anchor_t *const *a=cursor.anchor;
    out->categorical_boundary=cursor.categorical;
    const a_recipe_t *r[4];for(uint32_t j=0;j<4;j++)r[j]=&m->recipes[a[j]->recipe];
    out->recipe=*r[nearest];out->recipe.first=0;
#define BLEND(field,src,dst) dst.field=(__typeof__(dst.field))ac_map_blend(src[0]->field,src[1]->field,src[2]->field,src[3]->field,s)
    BLEND(drive,r,out->recipe);BLEND(noise_decay,r,out->recipe);BLEND(noise_release,r,out->recipe);
    BLEND(noise,r,out->recipe);BLEND(transient_level,r,out->recipe);BLEND(gain,r,out->recipe);
    BLEND(noise_sustain,r,out->recipe);BLEND(noise_band.hp,r,out->recipe);BLEND(noise_band.lp,r,out->recipe);
    BLEND(va_band.hp,r,out->recipe);BLEND(va_band.lp,r,out->recipe);BLEND(tone,r,out->recipe);BLEND(res,r,out->recipe);BLEND(rate,r,out->recipe);
    for(uint32_t k=0;k<out->recipe.vcount;k++) {
        BLEND(va[k].ratio,r,out->recipe);BLEND(va[k].detune,r,out->recipe);BLEND(va[k].level,r,out->recipe);BLEND(va[k].duty,r,out->recipe);
    }
    BLEND(gain,a,(*out));BLEND(fine_cents,a,(*out));
    for(uint32_t k=0;k<out->recipe.count;k++)ac_map_blend_partial(m,&cursor,k,&out->partials[k]);
    const a_expression_t *x[4];for(uint32_t j=0;j<4;j++)x[j]=ac_map_expression(m,a[j]);
    out->expression=(a_expression_t){0};
    if(x[0]) {
        out->expression=*x[nearest];out->expression.nodes=out->nodes;out->expression.edges=out->edges;out->expression.pitch=out->pitch;
        for(uint32_t k=0;k<x[0]->count;k++) {
            out->nodes[k]=x[nearest]->nodes[k];
            out->nodes[k].output=(uint8_t)ac_map_blend(x[0]->nodes[k].output,x[1]->nodes[k].output,x[2]->nodes[k].output,x[3]->nodes[k].output,s);
        }
        for(uint32_t k=0;k<x[0]->edge_count;k++) {
            out->edges[k]=x[nearest]->edges[k];
            out->edges[k].depth=(int16_t)ac_map_blend(x[0]->edges[k].depth,x[1]->edges[k].depth,x[2]->edges[k].depth,x[3]->edges[k].depth,s);
        }
        for(uint32_t k=0;k<x[0]->pitch_count;k++) {
            out->pitch[k]=x[nearest]->pitch[k];
#define PITCH(field) out->pitch[k].field=(__typeof__(out->pitch[k].field))ac_map_blend(x[0]->pitch[k].field,x[1]->pitch[k].field,x[2]->pitch[k].field,x[3]->pitch[k].field,s)
            PITCH(start);PITCH(hold);PITCH(settle);PITCH(release);
#undef PITCH
        }
    }
#undef BLEND
    return 1;
}
