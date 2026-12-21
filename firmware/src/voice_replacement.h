/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* Count committed replacements, never a speculative strum/allocation probe. */
static void voice_replacement_committed(const track_t *t,const voice_t *v,uint32_t note)
{
    if(FM1_CPU_ADMISSION_POLICY || t->p[P_VOICE]!=V_POLY || voice_slot_free(t,v))return;
    for(unsigned i=0;i<trk_nvoice(t);i++)if(voice_slot_free(t,&t->v[i]))return;
    voice_layout_full[t-trk]++;voice_own_fifo_replacements[t-trk]++;
}
