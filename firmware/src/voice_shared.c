/* SPDX-License-Identifier: GPL-3.0-only */
/* Shared identity admission is separate from CPU eligibility. Reservations are
 * protected even while silent. Pending fade/sequence notes count before DSP. */
/* A loaded dedicated drum promises its mono identity even with saved AUTO0. */
static uint32_t voice_reservation_for(uint32_t engine,uint32_t selector,uint32_t request)
{return request?request:dd_selected(engine,selector)?1u:0u;}
static uint32_t voice_shared_reserve(uint32_t track)
{return voice_reservation_for(trk[track].eng_req,(uint32_t)trk[track].p[P_E7],(uint32_t)voice_requests[track]);}
static uint32_t voice_shared_active(uint32_t track)
{
    uint32_t n=0;for(uint32_t v=0;v<NVOICE;v++)n+=!voice_slot_free(&trk[track],&trk[track].v[v]);return n;
}
static uint8_t voice_shared_claim_hint __attribute__((section(".pool")));
static uint8_t voice_shared_delivery __attribute__((section(".pool")));
static uint8_t voice_xp_growth[NPART][NVOICE] __attribute__((section(".pool")));
static uint32_t voice_shared_pending(uint32_t track,uint32_t *growth)
{
    const track_t *t=&trk[track];uint32_t pending=t->xp_n;*growth=0;
    for(uint32_t i=0;i<t->xp_n;i++)*growth+=voice_xp_growth[track][i]&1u;
    if(stq_live)for(uint32_t q=0;q<STQ;q++)if((stq[q].on&2u) && stq[q].trk==track){pending++;*growth+=(stq[q].on&4u)!=0;}
    uint32_t cap=trk_nvoice(t);return pending>cap?cap:pending;
}
/* Growth bit0; bits1..4 name a donor+1 for an accepted future replacement. */
static uint32_t voice_shared_claims(uint32_t donor)
{
    if(!voice_shared_claim_hint)return 0;
    uint32_t claims=0,any=0;
    for(unsigned k=0;k<NPART;k++)for(unsigned i=0;i<trk[k].xp_n;i++) {
        uint32_t tag=voice_xp_growth[k][i]>>1;any|=tag;claims+=tag==donor+1u;
    }
    if(stq_live)for(unsigned q=0;q<STQ;q++)if(stq[q].on&2u){uint32_t tag=stq[q].on>>3;any|=tag;claims+=tag==donor+1u;}
    if(!any)voice_shared_claim_hint=0;
    return claims;
}
static uint32_t voice_shared_demand(uint32_t active,uint32_t reserve,uint32_t claims,uint32_t growth,uint32_t pending)
{
    uint32_t surplus=active>reserve?active-reserve:0u;
    active-=claims<surplus?claims:surplus;
    uint32_t used=active+growth;return used>pending?used:pending;
}
static uint32_t voice_shared_used(uint32_t track)
{
    uint32_t growth,pending=voice_shared_pending(track,&growth);
    return voice_shared_demand(MINI_FAR(voice_shared_active)(track),voice_shared_reserve(track),voice_shared_claims(track),growth,pending);
}
static int voice_shared_fits(uint32_t track,uint32_t used,uint32_t reserve)
{
    if(!FM1_TRACK_LIMIT_POLICY)return 1;
    uint32_t total=0;
    for(uint32_t k=0;k<NPART;k++) {
        uint32_t n=k==track?used:MINI_FAR(voice_shared_used)(k),r=k==track?reserve:voice_shared_reserve(k);
        total+=n>r?n:r;
    }
    return total<=A_SHARED_VOICES;
}
static int voice_shared_grow(uint32_t track,uint32_t wanted)
{
    uint32_t used=MINI_FAR(voice_shared_used)(track);if(wanted<used)wanted=used;
    /* Configuration admission already protected this whole reservation.
     * Pending accepted growth is included in used, so it cannot be spent twice. */
    if(wanted<=voice_shared_reserve(track))return 1;
    return MINI_FAR(voice_shared_fits)(track,wanted,voice_shared_reserve(track));
}
/* A fresh immediate identity adds to accepted future growth, rather than
 * treating that promise as spare room for the new note. */
static int voice_shared_add(uint32_t track,uint32_t extra)
{
    uint32_t wanted=MINI_FAR(voice_shared_used)(track)+extra,reserve=voice_shared_reserve(track);
    if(wanted<=reserve)return 1;
    return MINI_FAR(voice_shared_fits)(track,wanted,reserve);
}
#include "voice_steal.h"
/* New drum admission may recall one unreserved melodic loan, in either policy.
 * Prepare without mutation; retirement follows every configuration/CPU check. */
static int voice_shared_config_prepare(uint32_t track,uint32_t engine,uint32_t selector,uint32_t request,uint32_t *donor)
{
    uint32_t used=MINI_FAR(voice_shared_used)(track),reserve=voice_reservation_for(engine,selector,request);
    *donor=NPART*NVOICE;
    if(MINI_FAR(voice_shared_fits)(track,used,reserve))return 1;
    if(!dd_selected(engine,selector) || !MINI_FAR(voice_shared_fits)(track,used,0))return 0;
    *donor=MINI_FAR(voice_steal_find_for)(track,1,1);return *donor<NPART*NVOICE;
}

/* A queued event either holds new capacity or reuses this track's protected
 * active/pending capacity. The credit follows its queue entry until delivery. */
static int voice_shared_queue(uint32_t track,uint32_t *growth)
{
    uint32_t used=MINI_FAR(voice_shared_used)(track),g,pending=voice_shared_pending(track,&g),cap=trk_nvoice(&trk[track]);
    if(used<cap && voice_shared_grow(track,used+1u)){*growth=1;return 1;}
    uint32_t wanted=pending<cap?pending+1u:cap;if(wanted<used)wanted=used;
    *growth=0;if(used && voice_shared_grow(track,wanted))return 1;
    uint32_t victim=voice_steal_find(track,1);
    if(victim>=NPART*NVOICE)return 0;
    *growth=1u|((victim/NVOICE+1u)<<1);voice_shared_claim_hint=1;return 1;
}
static void voice_shared_collect(void)
{
    if(!FM1_TRACK_LIMIT_POLICY)return;
    for(uint32_t t=0;t<NPART;t++)for(uint32_t v=0;v<NVOICE;v++)
        if(a_voice_ids[t][v] && voice_slot_free(&trk[t],&trk[t].v[v])) {
            trk[t].v[v].active=trk[t].v[v].gate=trk[t].v[v].stage=0;
            a_map_unbind(t*NVOICE+v);a_voice_ids[t][v]=0;
        }
}
static int voice_shared_bind_admitted(track_t *t,voice_t *v,int admitted)
{
    if(!FM1_TRACK_LIMIT_POLICY)return 1;
    uint32_t track=(uint32_t)(t-trk),slot=(uint32_t)(v-t->v);
    if(a_voice_ids[track][slot] && !voice_slot_free(t,v))return 1;
    if(!admitted && !voice_shared_add(track,1u))return voice_steal_bind(t,v);
    voice_shared_collect();uint32_t used=0;
    for(uint32_t k=0;k<NPART;k++)for(uint32_t j=0;j<NVOICE;j++)if(a_voice_ids[k][j])used|=1u<<(a_voice_ids[k][j]-1u);
    for(uint32_t id=0;id<A_SHARED_VOICES;id++)if(!(used&(1u<<id))) {
        a_voice_ids[track][slot]=(uint8_t)(id+1u);a_map_bind(track*NVOICE+slot,id);memset(&a_voices[id],0,sizeof a_voices[id]);return 1;
    }
    return 0;
}

static int voice_shared_bind(track_t *t,voice_t *v)
{return voice_shared_bind_admitted(t,v,0);}
