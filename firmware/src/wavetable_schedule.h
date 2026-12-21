/* SPDX-License-Identifier: GPL-3.0-only */
/* Feedback changes placement only: never quotas, admission, voices or sound.
 * Worker-private lines are read before dispatch, after the previous join/hold. */
typedef struct {volatile uint32_t ticks,key;} wt_work_t;
static wt_work_t wt_work[2][NPART] __attribute__((section(".pool"),aligned(64)));
static uint32_t wt_work_basis[NPART] __attribute__((section(".pool")));
_Static_assert(sizeof wt_work[0]==64,"separate worker work-sample lines");
static uint32_t wt_work_tag(uint32_t k,uint32_t estimate)
{
    return estimate|((uint32_t)trk[k].engine<<20)|(((uint32_t)trk[k].p[P_E7]&63u)<<24);
}
static uint32_t wt_work_cost(uint32_t k,uint32_t estimate)
{
    if(estimate==BUDGET_IDLE)return estimate;
    wt_work_t *s=&wt_work[(a_parallel.worker_mask>>k)&1u][k];uint32_t ticks=s->ticks;
    if(!ticks || s->key!=wt_work_tag(k,estimate))return estimate;
    uint32_t measured=((ticks+63u)&~63u)*BUDGET_BLOCKS,floor=estimate/2u;
    return measured>floor?measured:floor;
}
static void wt_work_note(uint32_t k,uint32_t worker,uint32_t elapsed)
{
    uint32_t key=wt_work_basis[k];
    if(cpu1_units>=0 || !key || key==BUDGET_IDLE)return;
    wt_work_t *s=&wt_work[worker][k];uint32_t ticks=elapsed>65535u?65535u:elapsed;
    uint32_t old=s->ticks;
    /* Smooth/bin scheduling inputs; actual deadline diagnostics remain raw. */
    s->ticks=old && s->key==key?(old+ticks+1u)>>1:ticks;
    cpu1_sync();s->key=key;
}
/* Core 0's work beside core 1, per half: the bus stage (fx.c mix_bus) and what nests in it.
 * Measured and smoothed; the constant stands until a measurement arrives (and on the host). */
static uint32_t wt_work_nested=BUDGET_NESTED;
static void wt_work_bus(uint32_t ticks)
{
    if(!ticks)return;
    int32_t half=(int32_t)((ticks>65535u?65535u:ticks)*BUDGET_BLOCKS);
    wt_work_nested=(uint32_t)((int32_t)wt_work_nested+(half-(int32_t)wt_work_nested)/8);
}
/* Exact eight-track placement visits 128 complementary Gray-code pairs.
 * The larger side is always nearer the target with nested work on core0.
 * A small margin retains cache locality without accepting a poor partition. */
static uint32_t wt_work_split(const uint32_t cost[NPART],uint32_t previous)
{
    if(!cpu1_on())return 0;
    if(cpu1_units>=0)return (uint32_t)cpu1_units&255u;
    uint32_t total=0,old_right=0;
    for(uint32_t k=0;k<NPART;k++){total+=cost[k];if(previous&(1u<<k))old_right+=cost[k];}
    if(total<=wt_work_nested)return 255u;
    uint32_t target=total+wt_work_nested,lower=(target+1u)/2u;
    uint32_t old_left=target-old_right,old_peak=old_left>old_right?old_left:old_right;
    /* No feasible partition beats half the total. If the current placement
     * already meets the existing margin against that bound, the exhaustive
     * search would retain it too. Skip only that provably redundant work. */
    if(old_peak<=lower+(lower>>6))return previous;
    uint32_t best=UINT32_MAX,mask=0,gray=0,right=0;
    for(uint32_t i=0;i<128u;i++) {
        uint32_t r=right,m=gray;
        if(r<total-r){r=total-r;m^=255u;}
        int32_t delta=(int32_t)target-(int32_t)(2u*r);
        uint32_t distance=(uint32_t)(delta<0?-delta:delta);
        if(distance<best){best=distance;mask=m;}
        if(i<127u){uint32_t k=(uint32_t)__builtin_ctz(i+1u),bit=1u<<k;gray^=bit;right=gray&bit?right+cost[k]:right-cost[k];}
    }
    uint32_t peak=(target+best)/2u;
    return old_peak<=peak+(peak>>6)?previous:mask;
}
