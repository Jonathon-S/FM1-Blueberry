/* SPDX-License-Identifier: GPL-3.0-only */
/* AUTO acquires its full effective count on activation, rather than reserving
 * every silent track at boot. Its own tails retain the reservation. */
static uint32_t voice_config_count(uint32_t mode,uint32_t engine,uint32_t selector,uint32_t request)
{
    if(mode==V_MONO || mode==V_LEGATO)return 1u;
    uint32_t cap=voice_max_for(engine,selector),count=request?request:engine==3u?8u:4u;
    return count<cap?count:cap;
}
static int voice_track_used(uint32_t k)
{
    const track_t *t=&trk[k];
    if(budget_track_cost(k)!=BUDGET_IDLE || t->xp_n)return 1;
    for(uint32_t q=0;q<STQ;q++)if((stq[q].on&2u) && stq[q].trk==k)return 1;
    return 0;
}
static void voice_quota_retire(void)
{
    for(uint32_t k=0;k<NPART;k++)if(!voice_requests[k] && voice_quota_count[k] && !voice_track_used(k)) {
        voice_quota_count[k]=0;voice_reserved[k]=0;voice_reserved_mask&=(uint8_t)~(1u<<k);
    }
}
static int voice_quota_accept(uint32_t track,uint32_t engine,uint32_t count,uint32_t proposed)
{
    if(!FM1_CPU_ADMISSION_POLICY)return 1;
    uint32_t cost[NPART],mask,cores[2],pools[2]={0},requests=0;
    for(uint32_t k=0;k<NPART;k++) {
        uint32_t bound=k==track?proposed:voice_reserved[k];
        cost[k]=budget_track_cost(k);if(bound>cost[k])cost[k]=bound;
        uint32_t actual=0;
        for(uint32_t v=0;v<NVOICE;v++)actual+=trk[k].v[v].active!=0;
        uint32_t want=k==track?count:voice_quota_count[k],e=k==track?engine:trk[k].eng_req;
        requests+=want;
        uint32_t old=trk[k].engine==ENGI_DRUM,new=e==ENGI_DRUM;
        pools[old]+=actual;
        if(old!=new)pools[new]+=want;else if(want>actual)pools[new]+=want-actual;
    }
    int reduces=engine==trk[track].eng_req && proposed<=voice_reserved[track];
    uint32_t front=budget_add(admission.front,requests*(BUDGET_FUTURE_PLAN+256u));
    uint32_t peak=budget_partition(cost,front,&mask,cores);
    if(!reduces && (pools[0]>SYNTH_VOICE_BUDGET || pools[1]>DRUM_VOICE_BUDGET || peak>=BUDGET_LIMIT))return 0;
    uint32_t done=admission.reserved_checks[track];
    uint32_t old_left=voice_quota_count[track]>done?voice_quota_count[track]-done:0;
    uint32_t new_left=count>done?count-done:0;
    admission.future_checks=admission.future_checks>old_left?admission.future_checks-old_left:0;
    admission.future_checks+=new_left;
    admission.accepted_peak=peak;budget_remember(cost,front,mask,cores,peak);
    if(proposed>voice_reserved[track])voice_work_dirty|=(uint8_t)(1u<<track);
    voice_quota_count[track]=(uint8_t)count;voice_reserved[track]=proposed;
    if(count)voice_reserved_mask|=(uint8_t)(1u<<track);else voice_reserved_mask&=(uint8_t)~(1u<<track);
    return 1;
}
static int voice_activate(track_t *t)
{
    if(!FM1_CPU_ADMISSION_POLICY)return 1;
    uint32_t k=(uint32_t)(t-trk);
    if(trk_silent(t))return 1;
    uint32_t count=voice_config_count((uint32_t)t->p[P_VOICE],t->eng_req,(uint32_t)t->p[P_E7],(uint32_t)voice_requests[k]);
    uint32_t bound=BUDGET_TRACK+count*voice_recipe_cost(t->eng_req,(uint32_t)t->p[P_E7]);
    if(voice_quota_count[k]==count && voice_reserved[k]>=bound)return 1;
    uint32_t started=cpu1_ticks(),nested=t5_nested_ticks;
    int fits=voice_quota_accept(k,t->eng_req,count,bound);
    admission.plan_ticks=budget_add(admission.plan_ticks,cpu1_ticks()-started-(t5_nested_ticks-nested));
    if(fits)return 1;
    admission.checks++;admission.last_reason=8;admission.denials++;return 0;
}
