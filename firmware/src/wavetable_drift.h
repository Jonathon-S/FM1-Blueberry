/* SPDX-License-Identifier: GPL-3.0-only */
/* Stored64 is bypass. The old inverted half is mirrored on load; the UI
 * exposes only64..127 as0..100%, without changing drum source parameters. */
static int32_t wt_drift_value(int32_t raw)
{raw=clamp(raw,0,127);return raw<64?clamp(128-raw,64,127):raw;}
/* Q20 relative-increment depth: about +-8 cents at half travel and +-30 cents at full (4 December 2026; the
 * former table stayed under 3 cents for the first 50 steps). No run-time power or division. */
static const uint16_t WT_DRIFT_DEPTH[64]={
    0,22,52,91,139,196,261,335,417,509,609,717,835,961,1095,1239,
    1391,1551,1721,1899,2086,2281,2485,2698,2919,3150,3389,3636,3892,4157,4431,4713,
    5004,5304,5612,5929,6255,6589,6932,7284,7644,8013,8391,8778,9173,9576,9989,10410,
    10840,11279,11726,12182,12646,13120,13602,14092,14592,15100,15616,16142,16676,17218,17770,18330
};
/* A DRIFT step authored on the former table at the step of the nearest depth now (factory presets). */
static const uint8_t WT_DRIFT_FORMER[64]={
    0,0,0,0,0,1,1,1,2,2,3,3,3,4,4,4,
    5,5,6,6,6,7,7,8,8,8,9,9,10,10,10,11,
    11,12,12,12,13,13,14,14,14,15,15,16,16,16,17,17,
    18,18,19,19,20,21,23,26,28,31,34,37,41,44,47,51
};
typedef struct {uint32_t random;int32_t current;int16_t target;uint16_t ticks;} wt_drift_state_t;
_Static_assert(sizeof(wt_drift_state_t)==12,"private bounded drift state");
static wt_drift_state_t wt_drift_states[A_VOICE_STORAGE_COUNT] __attribute__((section(".pool")));
static wt_drift_state_t wt_drift_recovery[NVOICE] __attribute__((section(".pool")));
static wt_drift_state_t *wt_drift_at(uint32_t track,uint32_t slot)
{uint32_t id=a_voice_storage_index(track,slot);return id<A_VOICE_STORAGE_COUNT?&wt_drift_states[id]:0;}
static int wt_drift_needed(uint32_t track,uint32_t slot)
{
    const track_t *t=&trk[track];
    if(t->engine==ENGI_DRUM)return 0;
    wt_drift_state_t *s=wt_drift_at(track,slot);
    return s && (t->p[P_E5]!=64 || s->current);
}
static int32_t wt_drift_tick(wt_drift_state_t *s,uint32_t identity,uint32_t depth)
{
    int32_t desired=0;
    if(depth) {
        if(!s->ticks) {
            uint32_t x=s->random?s->random:0x9E3779B9u^((identity+1u)*0x85EBCA6Bu);
            x^=x<<13;x^=x>>17;x^=x<<5;s->random=x;
            s->target=(int16_t)(x>>16);s->ticks=(uint16_t)(2048u+(x&4095u));
        }
        s->ticks--;
        desired=((int32_t)s->target*(int32_t)depth)>>5; /* Q30, bounded +/-18770000. */
    } else if(s->current>-1024 && s->current<1024) {s->current=0;return 0;}
    /* Slow wander, with a short smooth return when switched off. No RNG or
     * target clock advances while off. Rounding retains sub-cent movement. */
    int32_t bound=(int32_t)(depth<<10);
    uint32_t returning=!depth || s->current>bound || s->current< -bound;
    int32_t delta=desired-s->current,step=delta>>(returning?7u:11u);
    if(!step && delta>0)step=1;
    s->current+=step;
    return s->current>>10; /* Relative increment in Q20. */
}
