/* SPDX-License-Identifier: GPL-3.0-only */
#if NV_MAP_COUNT
static uint32_t map_stack_pick(const track_t *t,const uint8_t *stack,unsigned count)
{
    if(!count)return 0;
    (void)t;return stack[count-1u];   /* fixed last-note priority (P_PRIO is now DUCK) */
}
static unsigned map_stack_without(const track_t *t,uint32_t note,uint8_t *next)
{
    unsigned count=0;
    for(unsigned i=0;i<t->nmono && i<8;i++)if(t->mono_stack[i]!=note)next[count++]=t->mono_stack[i];
    return count;
}
static int map_mono_prepare(track_t *t,const voice_limit_plan_t *fold,uint32_t note,
                            uint32_t velocity,int retrigger,map_mono_plan_t *out)
{
    unsigned count=t->p[P_VOICE]==V_UNISON?fold->cap:1u;
    out->mapped=0;out->count=(uint8_t)count;
    unsigned active=MINI_FAR(voice_shared_active)((uint32_t)(t-trk));
    if(!a_map_track_ready(t,fold->cap) || !voice_shared_add((uint32_t)(t-trk),count>active?count-active:0u))return 0;
    for(unsigned i=0;i<count;i++) {
        unsigned source=fold->source[i];voice_t *v=&t->v[source];
        a_voice_t *s=a_state(t,v);out->source[i]=(uint8_t)source;
        int fresh=retrigger || voice_slot_free(t,v) || !v->gate;
        unsigned effective=fresh?(count>=NVOICE?velocity*36u/100u:count>1u?velocity/2u:velocity):
            count==1u && velocity>v->vel?velocity:v->vel;
        if(effective>127u)effective=127u;out->velocity[i]=(uint8_t)effective;
        if(fresh) {
            if(!a_map_can_start(t,v,note))return 0;
        } else if(a_map_active(s) || a_map_binding(s->recipe)) {
            if(a_map_prepare_legato(t,v,note,effective,&out->pitch[i])<0)return 0;
            out->mapped|=(uint8_t)(1u<<i);
        }
    }
    return 1;
}
/* No fallible work follows the combined fold/mapper validation. The caller
 * still owns every original slot; physical swaps happen only after this loop. */
static int map_mono_ready(const track_t *t,unsigned note,const map_mono_plan_t *plan)
{
    for(unsigned i=0;i<plan->count;i++)if((plan->mapped&(1u<<i)) &&
        !a_map_legato_ready(t,&t->v[plan->source[i]],note,&plan->pitch[i]))return 0;
    return 1;
}
static void map_mono_commit(track_t *t,uint32_t note,int glide,const map_mono_plan_t *plan)
{
    for(unsigned i=0;i<plan->count;i++)if(plan->mapped&(1u<<i)) {
        voice_t *v=&t->v[plan->source[i]];
        int32_t k=2*(int32_t)i-(int32_t)(plan->count-1u);
        if(plan->count>1u && plan->count<NVOICE)k=k*(NVOICE-1)/(int32_t)(plan->count-1u);
        v->fine=plan->count>1u?k*VOICE_DETUNE*56/889:0;
        v->note=(uint8_t)note;v->pitch16=(int32_t)note*16;v->vel=plan->velocity[i];glide_set(t,v,glide);
        /* Immutable maps/controls and the unchanged physical slot make the
         * commit's defensive rejection unreachable after this preflight. */
        a_map_commit_legato_validated(t,v,note,&plan->pitch[i]);
    }
}
static void map_note_indicators(track_t *t,uint32_t note)
{
    unsigned track=(unsigned)(t-trk);vis_hit|=(uint8_t)(1u<<(track&3u));
    vis_note[track&3u]=(uint8_t)note;if(note<128u)note_hits[track]=1;
}
static void __attribute__((noinline)) map_note_on_staged(track_t *t,uint32_t note,uint32_t velocity)
{
    if(note>127u || velocity>127u){voice_denied++;return;}
    if(trk_silent(t))return;
    voice_limit_plan_t fold;
    if(!voice_limit_prepare(t,trk_nvoice(t),&fold) || !a_map_track_ready(t,fold.cap)){voice_denied++;return;}
    if(t->p[P_VOICE]==V_POLY) {
        voice_alloc_plan_t choice;
        if(!voice_alloc_prepare(t,note,&fold,&choice) ||
           !a_map_can_start(t,&t->v[choice.source],note) || !voice_capacity(t,note) ||
           !budget_admit(t,&t->v[choice.source],note) || !voice_limit_plan_valid(t,&fold)) {voice_denied++;return;}
        voice_limit_commit(t,&fold);voice_phrase(t);t->rr=choice.next_rr;t->nmono=0;t->mono_note=0;
        voice_t *v=&t->v[choice.destination];v->fine=0;
        voice_start(t,v,note,velocity,t->p[P_GLIDE]!=0);map_note_indicators(t,note);return;
    }
    uint8_t stack[8];unsigned count=map_stack_without(t,note,stack);
    if(count==8){for(unsigned i=1;i<8;i++)stack[i-1u]=stack[i];count=7;}
    stack[count++]=(uint8_t)note;
    uint32_t want=map_stack_pick(t,stack,count);voice_t *first=&t->v[fold.source[0]];
    int sounding=t->mono_note && first->active && first->gate && !voice_slot_free(t,first);
    int retrigger=t->p[P_VOICE]==V_MONO || !sounding;
    int wins=!(sounding && want==t->mono_note && (t->p[P_VOICE]!=V_MONO || note!=want));
    int glide=t->p[P_VOICE]==V_MONO?(t->p[P_GLIDE]!=0 || t->slide_glide):
        sounding && (t->p[P_GLIDE]!=0 || t->slide_glide);
    map_mono_plan_t mapped;
    if(wins && ((!sounding && !budget_admit(t,first,note)) ||
       !map_mono_prepare(t,&fold,want,velocity,retrigger,&mapped))) {voice_denied++;return;}
    if(!voice_limit_plan_valid(t,&fold) || (wins && !map_mono_ready(t,want,&mapped))){voice_denied++;return;}
    if(wins)map_mono_commit(t,want,glide,&mapped);
    voice_limit_commit(t,&fold);voice_phrase(t);memcpy(t->mono_stack,stack,count);t->nmono=(uint8_t)count;
    if(wins)MINI_FAR(mono_play)(t,want,velocity,retrigger,glide,retrigger MAP_MONO_PASS(&mapped));
    map_note_indicators(t,note);
}
static void __attribute__((noinline)) map_note_off_staged(track_t *t,uint32_t note)
{
    if(note>127u){voice_denied++;return;}
    uint8_t stack[8];unsigned count=map_stack_without(t,note,stack);
    uint32_t mode=(uint32_t)t->p[P_VOICE],next=0;voice_limit_plan_t fold;
    if(!voice_limit_prepare(t,trk_nvoice(t),&fold)){voice_denied++;return;}
    if(mode!=V_POLY && t->mono_note==note)next=map_stack_pick(t,stack,count);
    map_mono_plan_t mapped;unsigned velocity=t->v[fold.source[0]].vel;
    if(next && !map_mono_prepare(t,&fold,next,velocity,0,&mapped)){voice_denied++;return;}
    if(!voice_limit_plan_valid(t,&fold) || (next && !map_mono_ready(t,next,&mapped))){voice_denied++;return;}
    if(next)map_mono_commit(t,next,t->p[P_GLIDE]!=0,&mapped);
    voice_limit_commit(t,&fold);
    strum_cancel(t,note,0);unsigned kept=0;
    for(unsigned i=0;i<t->xp_n;i++)if(t->xp_note[i]!=note){t->xp_note[kept]=t->xp_note[i];t->xp_vel[kept++]=t->xp_vel[i];}
    t->xp_n=(uint8_t)kept;memcpy(t->mono_stack,stack,count);t->nmono=(uint8_t)count;
    unsigned voices=mode==V_UNISON?fold.cap:1u;
    if(mode!=V_POLY && t->mono_note==note) {
        if(next)MINI_FAR(mono_play)(t,next,velocity,0,t->p[P_GLIDE]!=0,0 MAP_MONO_PASS(&mapped));
        else {
            for(unsigned i=0;i<voices;i++)if(t->v[i].gate){t->v[i].gate=0;t->v[i].stage=3;}
            t->mono_note=0;
        }
    }
    for(unsigned i=0;i<NVOICE;i++)if(t->v[i].note==note && t->v[i].gate &&
        (mode==V_POLY || i>=(mode==V_UNISON?fold.cap:1u) || t->mono_note!=note)) {
        t->v[i].gate=0;t->v[i].stage=3;
    }
}
#endif
