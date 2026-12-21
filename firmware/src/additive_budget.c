/* SPDX-License-Identifier: GPL-3.0-only */
/* Prospective half-buffer admission. Units are TIMER4 ticks (24 MHz), not
 * host time or oscillator counters. Calibration/assumptions: docs/admission.md. */
#define BUDGET_BLOCKS (HALF_FRAMES / CTL)
#define BUDGET_LIMIT ((HALF_FRAMES * 1000000u / FS) * 24u * 85u / 100u)
/* Serial front before the hand-off; the bus stage runs beside core 1 (fx.c mix_bus) and is in BUDGET_NESTED. */
#define BUDGET_SHARED 12000u
#define BUDGET_NESTED 40000u
#define BUDGET_FRONT 4000u
#define BUDGET_TRACK 5120u
#define BUDGET_IDLE 1536u
#define BUDGET_CHECKS 32u
#define BUDGET_PLAN_MAX 2048u
#define BUDGET_PLAN_CACHED 512u
#define BUDGET_FUTURE_PLAN BUDGET_PLAN_CACHED /* Source-bound production -O2 cache maximum217 ticks; reserve512. */
_Static_assert(NPART == 8 && BUDGET_BLOCKS == 8, "recalibrate admission geometry");
_Static_assert(BUDGET_LIMIT > 118000u && BUDGET_LIMIT < 119000u, "bounded half timer arithmetic");

#include "wavetable_schedule.h"
static struct {
    uint32_t cold[NPART], front, checks, blocks, plan_ticks, accepted_peak;
    uint32_t mask, core[2], shared, inclusive, denials;
    uint32_t last_reason; /* 1: lifetime/render, 2: attack, 4: bounded event work */
    uint32_t future_checks,reserved_checks[NPART],last_cached;
} admission __attribute__((used));
static volatile uint32_t t5_nested_ticks;
/* Workers own different words; core 0 reads after join/hold. Failed partial
 * jobs are not complete CPU measurements and remain a fault-domain limit. */
static volatile uint32_t budget_work_ticks[2];
static uint32_t budget_wait_ticks, budget_fallback_ticks;
static uint8_t budget_fault; /* per-core measurements require a successful join for the entire half */
static struct {
    uint32_t core0, core1, shared, nested, inclusive;
    uint32_t valid;
    uint32_t max_inclusive, max_nested, max_core0, max_core1, max_shared;
} audio_budget_time __attribute__((used));
static uint32_t budget_track_cost(uint32_t k);
static void voice_quota_retire(void);
static uint32_t budget_pending(uint32_t cost[NPART], const track_t *self, uint32_t note, int candidate_future);
static uint32_t budget_partition(const uint32_t cost[NPART], uint32_t front, uint32_t *mask, uint32_t core[2]);
static uint32_t budget_search(const uint32_t cost[NPART],uint32_t front,uint32_t *mask,uint32_t core[2]);

static uint32_t budget_add(uint32_t a, uint32_t b)
{
    return a >= BUDGET_LIMIT || b >= BUDGET_LIMIT - a ? BUDGET_LIMIT : a + b;
}

static void budget_reserved(uint32_t cost[NPART])
{
    if(!voice_reserved_mask)return;
    for(uint32_t k=0;k<NPART;k++)if(voice_reserved[k]>cost[k])cost[k]=voice_reserved[k];
}

static uint32_t budget_future_checks(void){return admission.future_checks;}
static uint32_t budget_future_front(void){return budget_future_checks()*(BUDGET_FUTURE_PLAN+256u);}
static struct {uint32_t cost[NPART],mode,mask,core[2],peak,valid;} budget_cache;
static uint32_t budget_mode(void){return !cpu1_on()?257u:cpu1_units<0?256u:(uint32_t)cpu1_units&255u;}
static int budget_cached(const uint32_t cost[NPART])
{
    return budget_cache.valid && budget_cache.mode==budget_mode() && !memcmp(cost,budget_cache.cost,sizeof budget_cache.cost);
}
static void budget_remember(const uint32_t cost[NPART],uint32_t front,uint32_t mask,const uint32_t core[2],uint32_t peak)
{
    memcpy(budget_cache.cost,cost,sizeof budget_cache.cost);budget_cache.mode=budget_mode();
    budget_cache.mask=mask;budget_cache.core[0]=core[0]-front;budget_cache.core[1]=core[1];budget_cache.peak=peak-front;budget_cache.valid=1;
}

static const a_recipe_t *budget_recipe_for(const track_t *t,uint32_t engine,uint32_t note)
{return &A_RECIPES[a_recipe_index(t,engine,note)];}
static const a_recipe_t *budget_recipe(const track_t *t, uint32_t note)
{
    return budget_recipe_for(t, t->engine, note);
}

/* These are floors for future full attacks/controls, never quiet-tail averages.
 * FX, sends, filters and their transitions are reserved independently of voices. */
static uint32_t budget_voice(const a_recipe_t *r)
{
    /* Wavetable values are relative placement weights, not measured ceilings.
     * Admission is disabled; exact full-path timing determines eligibility. */
    return A_BUDGET_VOICE[r-A_RECIPES];
}
static uint32_t budget_attack(const a_recipe_t *r)
{
    return A_BUDGET_ATTACK[r-A_RECIPES];
}

static void budget_begin_half(void)
{
    if(!FM1_CPU_ADMISSION_POLICY){admission.front=admission.checks=admission.blocks=admission.plan_ticks=admission.future_checks=admission.accepted_peak=0;memset(admission.cold,0,sizeof admission.cold);return;}
    voice_quota_retire();
    for (uint32_t k = 0; k < NPART; k++) admission.cold[k] = 0;
    admission.front = admission.checks = admission.blocks = admission.plan_ticks = 0;
    memset(admission.reserved_checks,0,sizeof admission.reserved_checks);
    admission.future_checks=0;
    if(voice_reserved_mask)for(uint32_t k=0;k<NPART;k++)admission.future_checks+=(uint32_t)voice_quota_count[k];
    admission.last_reason = 0;
    uint32_t cost[NPART], mask, cores[2], started=cpu1_ticks(), nested=t5_nested_ticks;
    for (uint32_t k=0;k<NPART;k++) cost[k]=budget_track_cost(k);
    uint32_t front=budget_pending(cost,0,UINT32_MAX,0);
    if(voice_reserved_mask) {
        budget_reserved(cost);front=budget_add(front,budget_future_front());
        admission.accepted_peak=budget_partition(cost,front,&mask,cores);
        budget_remember(cost,front,mask,cores,admission.accepted_peak);
    } else admission.accepted_peak=budget_search(cost,front,&mask,cores);
    admission.plan_ticks=cpu1_ticks()-started-(t5_nested_ticks-nested);
}
static void budget_begin_block(void)
{
    if(!FM1_CPU_ADMISSION_POLICY)return;
    if (admission.blocks >= BUDGET_BLOCKS) budget_begin_half();
    admission.blocks++;
}
static void budget_note_started(const track_t *t, const voice_t *v)
{
    if(!FM1_CPU_ADMISSION_POLICY)return;
    uint32_t k = (uint32_t)(t - trk);
    admission.cold[k] = budget_add(admission.cold[k], budget_attack(&A_RECIPES[a_voice_at(k,v-t->v)->recipe]));
    admission.front = budget_add(admission.front, 256u);
}
static void budget_note_queued(void) { if(!FM1_CPU_ADMISSION_POLICY)return;admission.front=budget_add(admission.front,64u); }

/* Exact bounded partition of eight indivisible tracks. Shared effects follow
 * the join; they cannot be hidden underneath core 1's work. Nested IRQs can. */
static uint32_t budget_cache_result(uint32_t front,uint32_t *mask,uint32_t core[2])
{
    *mask=budget_cache.mask;core[0]=budget_cache.core[0]+front;core[1]=budget_cache.core[1];
    return budget_cache.peak+front;
}
static uint32_t budget_search(const uint32_t cost[NPART], uint32_t front, uint32_t *mask,
                              uint32_t core[2])
{
    uint32_t capable = cpu1_on();
    uint32_t eligible = capable ? (cpu1_units < 0 ? 255u : (uint32_t)cpu1_units & 255u) : 0;
    uint32_t prefix[NPART], total = 0, right = 0, idle = 0, idle_count = 0;
    for (uint32_t k = 0; k < NPART; k++) {
        if (capable && cpu1_units < 0 && cost[k] == BUDGET_IDLE) {
            /* Auto starts with every bit set and visits each track once. */
            eligible -= 1u << k; idle |= 1u << k; idle_count++;
        }
        prefix[k] = right;
        total += cost[k];
        if (eligible & (1u << k)) right += cost[k];
    }
    uint32_t subset = eligible, best = UINT32_MAX, saved = 0;
    for (;;) {
        /* Equal idle costs need only the two nearest counts, not 2^idle_count
         * duplicate searches. Keep idle tracks available to either core. */
        uint32_t m = 0;
        if (idle) {
            int32_t delta = (int32_t)(total + BUDGET_NESTED) - (int32_t)(2u * right);
            if (delta > 0) m = (uint32_t)delta / (2u * BUDGET_IDLE);
            if (m > idle_count) m = idle_count;
        }
        for (uint32_t count = m; count <= m + (m < idle_count); count++) {
            uint32_t rr = right + count * BUDGET_IDLE;
            uint32_t left = total - rr + BUDGET_NESTED;
            uint32_t peak = (left > rr ? left : rr) + BUDGET_SHARED + BUDGET_FRONT + front;
            if (peak < best) {
                uint32_t bits = idle, take = count, extra = 0;
                while (take--) { uint32_t bit = bits & (~bits + 1u); extra |= bit; bits &= ~bit; }
                best = peak; saved = subset | extra;
                core[0] = left + BUDGET_SHARED + BUDGET_FRONT + front;
                core[1] = rr;
            }
        }
        if (!subset || cpu1_units >= 0) break;
        uint32_t bit = subset & (~subset + 1u), k = 0;
        while ((1u << k) != bit) k++;
        right += prefix[k] - cost[k]; subset = (subset - 1u) & eligible;
    }
    *mask = saved;
    return best;
}

static uint32_t budget_partition(const uint32_t cost[NPART],uint32_t front,uint32_t *mask,uint32_t core[2])
{
    return budget_cached(cost)?budget_cache_result(front,mask,core):budget_search(cost,front,mask,core);
}

static uint32_t budget_track_cost(uint32_t k)
{
    const track_t *t = &trk[k]; uint32_t cost = 0;
    for (uint32_t v = 0; v < NVOICE; v++) if (t->v[v].active) {
        cost += budget_voice(&A_RECIPES[a_voice_at(k,v)->recipe]);
        /* The voice's own filter (minimal_mod.c): counted when CUT below the sound's rest, AMT or FDEP switch it in. */
        int32_t rest=wt_rest_cut(t->engine,(uint32_t)t->p[P_E7]);if(rest>127)rest=127;
        if((t->engine!=ENGI_DRUM && t->p[P_E0]!=64) || t->p[P_FCUT]<rest || t->p[P_ED_FLT] || t->mod[MOD_FILTER_DEPTH] || t->p[P_LD_FLT])cost+=1000u;
        if(t->p[P_ED_FLT])cost+=2125u;
    }
    uint32_t tail = (t->tail && (t->p[P_ITYPE] || lal_drive_active(&t->dist,(uint32_t)t->p[P_DIST]))) ||
                    (t->ins_run && t->ins_res > 16u && t->ins_xt < 255u);
    uint32_t base=(cost || tail || t->xf_on ? BUDGET_TRACK : BUDGET_IDLE);
    /* Relative placement cost includes independent per-hit controls/effect tails. */

    /* Silent tracks return before sends. Keep their placement cost idle so
     * feedback does not chase work this path never performs. Admission keeps
     * its existing prospective allowance for future notes. */
    if((FM1_CPU_ADMISSION_POLICY || base!=BUDGET_IDLE) &&
       (t->p[P_CHOR] || t->p[P_DLY] || t->p[P_REV]))cost+=1000u;
    if(t->engine==ENGI_DRUM && cost)cost+=4096u;
    return base+cost;
}

/* The queue's bit 1 denotes an accepted future strum. Raw test/MIDI input is
 * unaccepted work until its note transaction runs. Note-offs cancel either. */
static uint32_t budget_pending(uint32_t cost[NPART], const track_t *self, uint32_t note, int candidate_future)
{
    uint8_t used[NPART] = {0}; uint32_t front = 0;
    for (uint32_t k = 0; k < NPART; k++)
        for (uint32_t v = 0; v < NVOICE; v++) used[k] += trk[k].v[v].active != 0;
    for (uint32_t q = 0; q < STQ; q++) if ((stq[q].on & 2u) && stq[q].trk < NPART) {
        uint32_t k = stq[q].trk, duplicate = &trk[k] == self && stq[q].note == note;
        for (uint32_t p = 0; p < q; p++)
            duplicate |= (stq[p].on & 2u) && stq[p].trk == k && stq[p].note == stq[q].note;
        for (uint32_t v = 0; v < NVOICE; v++)
            duplicate |= trk[k].v[v].active && trk[k].v[v].note == stq[q].note;
        const a_recipe_t *r = budget_recipe_for(&trk[k], trk[k].eng_req, stq[q].note);
        if (!duplicate && used[k] < NVOICE) {
            if (!used[k]) cost[k] = BUDGET_TRACK;
            cost[k] += budget_voice(r); used[k]++;
        }
        cost[k] = budget_add(cost[k], budget_attack(r)); front = budget_add(front, 256u);
    }
    for (uint32_t k = 0; k < NPART; k++) if (trk[k].xp_n || (candidate_future && &trk[k] == self)) {
        uint32_t future = BUDGET_TRACK;
        uint32_t replace=NELEM(trk[k].xp_note);
        if (candidate_future && &trk[k]==self) {
            for (uint32_t q=0;q<trk[k].xp_n;q++) if (trk[k].xp_note[q]==note) replace=q;
            if (replace==NELEM(trk[k].xp_note) && trk[k].xp_n==NELEM(trk[k].xp_note)) replace=trk[k].xp_n-1u;
        }
        for (uint32_t q = 0; q < trk[k].xp_n; q++) {
            const a_recipe_t *r = budget_recipe_for(&trk[k], trk[k].eng_req, q==replace?note:trk[k].xp_note[q]);
            future = budget_add(future, budget_voice(r) + budget_attack(r));
            front = budget_add(front, 256u);
        }
        if (candidate_future && &trk[k] == self && replace==NELEM(trk[k].xp_note)) {
            const a_recipe_t *r = budget_recipe_for(self, self->eng_req, note);
            future = budget_add(future, budget_voice(r) + budget_attack(r));
            front = budget_add(front, 256u);
        }
        /* Engine/preset fades clear the old slots before starting the queue. */
        if (future > cost[k]) cost[k] = future;
    }
    return front;
}

/* Constant specializations remove reservation/cache bookkeeping from AUTO.
 * Both variants retain one source for the allocation forecast and guards. */
static inline __attribute__((always_inline)) int budget_admit_for(const track_t *t,const voice_t *slot,uint32_t note,int reserved)
{
    uint32_t cost[NPART], plain[NPART], mask, cores[2], k = (uint32_t)(t - trk);
    if(reserved) {if(budget_blocked(t))return 0;}
    else {
        uint32_t slack=admission.accepted_peak<BUDGET_LIMIT?BUDGET_LIMIT-admission.accepted_peak:0;
        if(admission.checks>=BUDGET_CHECKS || admission.plan_ticks+BUDGET_PLAN_MAX>=BUDGET_FRONT+slack) {
            admission.last_reason=4;admission.denials++;return 0;
        }
        admission.last_cached=0;
    }
    admission.checks++;
    if(reserved && voice_quota_count[k]>0) {
        if(admission.reserved_checks[k]<(uint32_t)voice_quota_count[k] && admission.future_checks)admission.future_checks--;
        admission.reserved_checks[k]++;
    }
    uint32_t started = cpu1_ticks(), nested = t5_nested_ticks;
    int future = !slot && (t->xf_on || t->eng_req != t->engine || t->pold);
    const a_recipe_t *r = budget_recipe_for(t, future ? t->eng_req : t->engine, note);
    for (uint32_t p = 0; p < NPART; p++) cost[p] = budget_track_cost(p);
    if (slot && slot->active) cost[k] -= budget_voice(&A_RECIPES[a_voice_at(k,slot - t->v)->recipe]);
    else if (!future) {
        uint32_t any = 0;
        for (uint32_t v = 0; v < NVOICE; v++) any |= t->v[v].active;
        if (!any) cost[k] = BUDGET_TRACK;
    }
    if (!future) cost[k] += budget_voice(r);
    uint32_t front = budget_pending(cost, t, note, future);
    for (uint32_t p = 0; p < NPART; p++) {
        plain[p] = cost[p]; cost[p] = budget_add(cost[p], admission.cold[p]);
    }
    if (!future) cost[k] = budget_add(cost[k], budget_attack(r));
    uint32_t planned=admission.plan_ticks+BUDGET_PLAN_MAX;
    if(reserved) {
        budget_reserved(cost);
        /* Reuse one exact match for the reserve and the partition result. */
        admission.last_cached=(uint32_t)budget_cached(cost);
        if(admission.last_cached)planned=admission.plan_ticks+BUDGET_PLAN_CACHED;
    }
    uint32_t extra=planned>BUDGET_FRONT?planned-BUDGET_FRONT:0;
    uint32_t projected_front=budget_add(front,admission.front+256u+extra);
    if(reserved)projected_front=budget_add(projected_front,budget_future_front());
    uint32_t peak=reserved && admission.last_cached?budget_cache_result(projected_front,&mask,cores):
                                                  budget_search(cost,projected_front,&mask,cores);
    admission.mask = mask; admission.core[0] = cores[0]; admission.core[1] = cores[1];
    admission.shared = BUDGET_SHARED; admission.inclusive = peak;
    if (peak >= BUDGET_LIMIT) {
        uint32_t plain_peak=reserved?budget_partition(plain,0,&mask,cores):budget_search(plain,0,&mask,cores);
        admission.last_reason=plain_peak>=BUDGET_LIMIT?1u:2u;
        admission.denials++;
    } else {admission.accepted_peak=peak;if(reserved)budget_remember(cost,projected_front,mask,cores,peak);}
    admission.plan_ticks = budget_add(admission.plan_ticks, cpu1_ticks()-started-(t5_nested_ticks-nested));
    return peak < BUDGET_LIMIT;
}

static __attribute__((noinline)) int budget_admit_auto(const track_t *t,const voice_t *slot,uint32_t note)
{
    return budget_admit_for(t,slot,note,0);
}
static __attribute__((noinline)) int budget_admit_reserved(const track_t *t,const voice_t *slot,uint32_t note)
{
    uint32_t k=(uint32_t)(t-trk),request=(uint32_t)voice_quota_count[k];
    /* A configured quota already paid for these full attacks and transactions.
     * Reuse that proof only while every active slot fits its reserved recipe. */
    if(request && slot && admission.reserved_checks[k]<request &&
       admission.accepted_peak<BUDGET_LIMIT && !t->xf_on && !t->pold && t->engine==t->eng_req) {
        uint32_t started=cpu1_ticks(),nested=t5_nested_ticks,active=0,covered=1;
        const a_recipe_t *r=budget_recipe(t,note);
        uint32_t ceiling=BUDGET_TRACK+request*(budget_voice(r)+budget_attack(r));
        for(uint32_t v=0;v<NVOICE;v++)if(t->v[v].active) {
            const a_recipe_t *old=&A_RECIPES[a_voice_at(k,v)->recipe];
            active++;
            if(BUDGET_TRACK+request*(budget_voice(old)+budget_attack(old))>voice_reserved[k])covered=0;
        }
        if(covered && active+!slot->active<=request && ceiling<=voice_reserved[k]) {
            if(budget_blocked(t))return 0;
            admission.checks++;admission.reserved_checks[k]++;
            if(admission.future_checks)admission.future_checks--;
            admission.last_cached=1;admission.inclusive=admission.accepted_peak;
            admission.plan_ticks=budget_add(admission.plan_ticks,cpu1_ticks()-started-(t5_nested_ticks-nested));
            return 1;
        }
    }
    return budget_admit_for(t,slot,note,1);
}
static int budget_admit(const track_t *t,const voice_t *slot,uint32_t note)
{
    if(!FM1_CPU_ADMISSION_POLICY)return 1;
    return voice_reserved_mask?budget_admit_reserved(t,slot,note):budget_admit_auto(t,slot,note);
}

static inline __attribute__((always_inline)) int budget_blocked(const track_t *t)
{
    if(!FM1_CPU_ADMISSION_POLICY)return 0;
    if(voice_reserved_mask) {
        uint32_t future=budget_future_checks(),k=(uint32_t)(t-trk);
        uint32_t mine=voice_quota_count[k]>0 && admission.reserved_checks[k]<(uint32_t)voice_quota_count[k];
        if(admission.checks+(future>mine?future-mine:0u)>=BUDGET_CHECKS){admission.last_reason=4;admission.denials++;return 1;}
        if(mine)return 0; /* Its transaction was prepaid; other input cannot consume it. */
    }
    uint32_t slack=admission.accepted_peak<BUDGET_LIMIT?BUDGET_LIMIT-admission.accepted_peak:0;
    if (admission.checks<BUDGET_CHECKS && admission.plan_ticks+BUDGET_PLAN_MAX<BUDGET_FRONT+slack) return 0;
    admission.last_reason = 4; admission.denials++; return 1;
}

static uint32_t budget_units_excluding(uint32_t excluded)
{
    static uint32_t saved_cost[NPART], saved_mode = UINT32_MAX, saved_mask, saved_excluded = UINT32_MAX;
    uint32_t cost[NPART], mask, cores[2], mode = cpu1_on() ? (uint32_t)cpu1_units : 0;
    for (uint32_t k = 0; k < NPART; k++) {
        cost[k]=budget_add(budget_track_cost(k),admission.cold[k]);wt_work_basis[k]=cost[k]==BUDGET_IDLE?0:wt_work_tag(k,cost[k]);
        if(!FM1_CPU_ADMISSION_POLICY)cost[k]=wt_work_cost(k,cost[k]);
    }
    budget_reserved(cost);
    /* Paired voices have already used both cores; balance only remaining work. */
    for(uint32_t k=0;k<NPART;k++)if(excluded&(1u<<k))cost[k]=0;
    if (mode == saved_mode && excluded == saved_excluded && !memcmp(cost, saved_cost, sizeof cost)) return saved_mask;
    memcpy(saved_cost, cost, sizeof cost); saved_mode = mode; saved_excluded = excluded;
    if(!FM1_CPU_ADMISSION_POLICY){saved_mask=wt_work_split(cost,saved_mask)&~excluded;return saved_mask;}
    if(voice_reserved_mask) {
        uint32_t front=budget_add(admission.front,budget_future_front());
        uint32_t peak=budget_partition(cost,front,&mask,cores);budget_remember(cost,front,mask,cores,peak);
    } else budget_search(cost,admission.front,&mask,cores);
    saved_mask = mask & ~excluded; return saved_mask;
}
static uint32_t budget_units(void) { return budget_units_excluding(0); }
