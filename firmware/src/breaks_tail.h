/* SPDX-License-Identifier: GPL-3.0-only */
/* Two forward reads of the same ADPCM hit. Reuse the voice's checkpointed
 * ATMO/Glass scratch for the second interpolator. random bits 16..23 hold
 * its step index + 1 (zero outside overlaps), 24..31 the slice number.
 * env packs the fade duration and remaining output frames. No extra voice. */
static uint32_t brk_tail_frames(uint32_t hit)
{
    uint32_t slot=BRK_HITS[hit].slot;
    const uint32_t hundredths=slot==7u?68u:slot==8u?180u:252u;
    uint32_t frames=hundredths*(FS*60u/100u)/(uint32_t)clamp(control_global(G_BPM),20,300);
    if(slot==7u)return frames>FS*84u/100u?FS*84u/100u:frames;
    /* Bound the cubic release at both tempo extremes. The packed counters
     * hold at most 65535 frames. */
    return (uint32_t)clamp((int32_t)frames,FS*7/10,FS*14/10);
}

/* Gain proportional to sin(pi*x/2), approximated by a quadratic in Q14.
 * Evaluate only the block endpoints, then ramp both gains sample by sample. */
static int32_t brk_window(uint32_t x)
{return (int32_t)((x*(28672u-((3u*x)>>2)))>>14);}

static __attribute__((noinline)) void brk_overlap(a_voice_t *s,brk_play_t *b,int32_t *y,uint32_t step,uint32_t n)
{
    const brk_hit_t *h=&BRK_HITS[b->hit];
    uint32_t len=h->samples,width=len/5u;
    if(width>832u)width=832u;   /* up to 38 ms at the original pitch */
    uint32_t join=len*7u/10u,seq=s->random>>24,idx=(s->random>>16)&255u;
    if(h->slot!=7u) {
        /* Let the strike and wash develop. Keep the final block clear of
         * the baked fade even at +36. Electronic hits have longer fades. */
        join=len*9u/10u;
        width=len/4u;
        if(width>2048u)width=2048u;
    }
    /* End each slice slightly earlier or later to break up cyclic accents.
     * Leave the recorded attack alone and stay ahead of the baked fade. */
    uint32_t jitter=seq?((seq*157u&255u)*width)>>10:0;
    if(!idx && b->pos+width+jitter<join)return;
    uint32_t cp=(join-2u*width)/BRK_CHK_SPACING;
    atmo_key_state_t *state=&atmo_key_states[s-a_voices];
    brk_play_t q;
    q.hit=b->hit;
    if(!idx) {
        q.pos=cp*BRK_CHK_SPACING;q.frac=0;
        q.pred=q.prev=q.cur=BRK_CHK_PRED[h->chk+cp];q.idx=BRK_CHK_IDX[h->chk+cp];
    } else {
        q.pos=(uint32_t)state->bp>>16;q.frac=(uint16_t)state->bp;
        q.prev=(int16_t)state->lp;q.pred=q.cur=state->lp>>16;q.idx=(uint8_t)(idx-1u);
    }
    int32_t next[CTL];
    uint32_t start=q.pos-cp*BRK_CHK_SPACING;
    brk_stream(&q,step,next,n);
    uint32_t end=q.pos-cp*BRK_CHK_SPACING;
    uint32_t x=start*16384u/width,z=end>=width?16384u:end*16384u/width;
    int32_t a=brk_window(16384u-x),c=brk_window(x);
    int32_t da=(brk_window(16384u-z)-a)*256/(int32_t)n,dc=(brk_window(z)-c)*256/(int32_t)n;
    a*=256;c*=256;
    for(uint32_t i=0;i<n;i++){
        a+=da;c+=dc;
        y[i]=clamp((y[i]*(a>>8)+next[i]*(c>>8))>>14,-32768,32767);
    }
    if(end>=width) {
        /* The hit stays the same. Copy the new decoder state explicitly so
         * this RAM routine never branches to the flash memcpy helper. */
        b->pos=q.pos;b->frac=q.frac;b->idx=q.idx;
        b->pred=q.pred;b->prev=q.prev;b->cur=q.cur;
        s->random=(seq+1u)<<24;
        if(!s->env)s->env=brk_tail_frames(b->hit)*65537u;
    } else {
        state->bp=(int32_t)((q.pos<<16)|q.frac);
        state->lp=(int32_t)(((uint32_t)q.cur<<16)|(uint16_t)q.prev);
        s->random=(seq<<24)|((q.idx+1u)<<16);
    }
}
