/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* A DSP can finish in the preceding block before its active flag is swept. */
static int voice_slot_free(const track_t *t,const voice_t *v)
{
    if(!v->active)return 1;
    /* Every active category uses the same owning Wavetable envelope. Avoid an
     * indirect engine callback inside repeated allocation/reservation scans. */
    return !a_state(t,v)->live;

}
