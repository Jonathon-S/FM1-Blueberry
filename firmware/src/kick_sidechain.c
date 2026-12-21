/* SPDX-License-Identifier: GPL-3.0-only */
/* SIDE is one macro: depth 0..95 % and a tempo-locked length 1/16 .. 1/8 .. 1/4 note rise together;
 * recovery 1 - depth (1 - t / len)^2. Units advance by n x BPM, so tempo changes keep it relative. */
static void kick_sidechain_block(uint32_t n)
{
    if(!kick_sidechain.queued && !kick_sidechain.running)return;
    int32_t hit=0;
    uint32_t exclude=kick_sidechain.sources;
    for(uint32_t k=0;k<NTRK;k++) {
        const track_t *t=&trk[k];
        int source=wt_sidechain_sound(t->eng_req,(uint32_t)t->p[P_E7]) && t->p[P_ANALOG]<0;
        if(source)exclude|=1u<<k;
        uint32_t active=0;for(uint32_t v=0;v<NVOICE;v++)active|=t->v[v].active;
        if(kick_sidechain.pending[k] && active && !trk_silent(t) && t->engine==t->eng_req && source) {
            if(kick_sidechain.pending[k]>hit)hit=kick_sidechain.pending[k];
            kick_sidechain.sources|=(uint8_t)(1u<<k);
        }
        kick_sidechain.pending[k]=0;
    }
    kick_sidechain.queued=0;
    kick_sidechain.exclude=(uint8_t)exclude;
    kick_sidechain.g0=kick_sidechain.g1;
    int32_t depth=hit*31129/127; /* Maximum 95% attenuation. */
    if(hit && depth>=kick_sidechain.reduction) {     /* a shallower later hit never weakens a deeper duck */
        int32_t x=hit*258;                           /* Q15 */
        kick_sidechain.depth=depth;kick_sidechain.t=0;
        kick_sidechain.len=(uint32_t)(((uint64_t)BEAT_U*(uint32_t)(8192+x/4+mulq15(x,x)/2))>>15); /* 1/4 .. 1/2 .. 1 beat */
    }
    int32_t reduction=0;
    if(kick_sidechain.t<kick_sidechain.len) {
        int32_t y=32767-(int32_t)((kick_sidechain.t<<10)/(kick_sidechain.len>>5)); /* 1 - t / len (t < len < 2^22) */
        reduction=!kick_sidechain.t?kick_sidechain.depth:y>0?mulq15(kick_sidechain.depth,mulq15(y,y)):0;
        uint32_t adv=n*(uint32_t)clamp(control_global(G_BPM),20,300);
        kick_sidechain.t=kick_sidechain.t+adv<kick_sidechain.t?0xFFFFFFFFu:kick_sidechain.t+adv;
    }
    kick_sidechain.reduction=reduction;
    kick_sidechain.g1=32768-reduction;
    kick_sidechain.running=kick_sidechain.t<kick_sidechain.len || kick_sidechain.g0!=32768;
    if(!kick_sidechain.running)kick_sidechain.sources=kick_sidechain.exclude=0;
}
