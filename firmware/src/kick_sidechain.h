/* SPDX-License-Identifier: GPL-3.0-only */
/* Core0 accepted-note writer; the render workers only read the block snapshot. */
static struct {
    int32_t reduction, depth, g0, g1;
    uint32_t t, len;                                 /* tempo units (n x BPM per block) since the hit, its length */
    uint8_t pending[NTRK], sources, exclude, running, queued;
} kick_sidechain;
static void kick_sidechain_reset(void)
{
    memset(&kick_sidechain,0,sizeof kick_sidechain);
    kick_sidechain.g0=kick_sidechain.g1=32768;
}
static void kick_sidechain_cancel(const track_t *t)
{
    kick_sidechain.pending[(uint32_t)(t-trk)]=0;
}
static void kick_sidechain_trigger(const track_t *t,uint32_t velocity,uint32_t note)
{
    /* Negative values distinguish SIDECHAIN from historical positive ANALOG locks. */
    uint32_t selector=(uint32_t)t->p[P_E7];   /* every KICK sound; a kit only on its kick keys */
    /* (voice_start_admitted runs from RAM, app.ld: its calls into flash go through MINI_FAR) */
    if(!velocity || !MINI_FAR(wt_sidechain_sound)(t->engine,selector) || (MINI_FAR(a_brk_index)(t->engine,selector) && !MINI_FAR(brk_kick_note)(t,note)) || MINI_FAR(trk_silent)(t))return;
    uint32_t k=(uint32_t)(t-trk);int32_t raw=t->p[P_ANALOG];
    if(control_all_track_mask & (1u<<k)) {
        for(uint32_t i=0;i<control_all_count;i++)if(control_all[i].code==P_ANALOG && (control_all[i].mask & (1u<<k))) {
            raw=control_all[i].q[k]/256;break;
        }
    }
    if(raw>=0)return;
    uint32_t depth=(uint32_t)clamp(-raw,0,127);
    kick_sidechain.pending[k]=(uint8_t)depth; /* Only the final mono start can render this block. */
    kick_sidechain.queued=1;
}
