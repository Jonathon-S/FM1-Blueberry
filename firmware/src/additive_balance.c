/* SPDX-License-Identifier: GPL-3.0-only */
/* Completed exclusive work informs placement. Prospective weights cover a new
 * work cohort; measured feedback never changes quotas, admission or sound. */
static volatile uint16_t wurli_work_ticks[NPART];
static volatile uint8_t wurli_work_layout[NPART];
static uint32_t wurli_work_stamp(const track_t *t)
{
    uint32_t voices=0,kind=t->engine;
    for(uint32_t v=0;v<NVOICE;v++)voices+=t->v[v].active!=0;
    return voices|(kind<<4);
}
static int wurli_balance_active(void) { return 1; }
static uint32_t wurli_track_work(uint32_t k) { return budget_track_cost(k) / BUDGET_BLOCKS; }
static uint32_t wurli_balanced_units(uint32_t eligible)
{
    static uint32_t saved_mask;
    (void)eligible;
    saved_mask = budget_units();
    return saved_mask;
}

/* Compact pitched instruments reserve sixteen held voices. More independent
 * tracks cannot share one track's work between cores; release tails remain
 * available to the quiet-voice shedding guard. Drums retain their separate pool. */
static int voice_capacity(const track_t *self,uint32_t note)
{
    if(!FM1_CPU_ADMISSION_POLICY)return 1;
    if(voice_quota_count[self-trk]>0) {
        uint32_t active=0;for(uint32_t v=0;v<NVOICE;v++)active+=self->v[v].active && self->v[v].stage!=4u;
        if(active>=trk_nvoice(self))return 1; /* Deterministic own-quota replacement needs no new slot. */
    }
    if(self->engine==ENGI_DRUM) {
        if(voices_busy(self)<DRUM_VOICE_BUDGET)return 1;
        for(uint32_t i=0;i<NVOICE;i++)
            if(self->v[i].active && self->v[i].note==note)return 1; /* same-lane retrigger */
        return 0;
    }
    if(!A_RECIPES[a_recipe_index(self,self->engine,note)].compact)return 1;
    uint32_t count=0,own=0;
    for(uint32_t t=0;t<NPART;t++)if(trk[t].engine!=ENGI_DRUM)
        for(uint32_t i=0;i<NVOICE;i++) {
            const voice_t *v=&trk[t].v[i];
            if(!v->active || !v->gate || v->stage==4u)continue;
            if(&trk[t]==self){own++;if(v->note==note)return 1;}
            count+=A_RECIPES[a_voice_at(t,i)->recipe].compact!=0;
        }
    return count<16u || own>=trk_nvoice(self) || (note<128u && own && self->p[P_VOICE]!=V_POLY);
}
