/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* App adapter only: the generic cache/pool receive explicit physical IDs. */
#if NV_MAP_COUNT
static uint64_t a_map_role_physical_ids(void)
{
    uint64_t ids=0;for(unsigned t=0;t<NPART;t++)for(unsigned v=0;v<NVOICE;v++)
        if(a_voice_ids[t][v])ids|=UINT64_C(1)<<(t*NVOICE+v);
    return ids;
}
static int a_map_init_before_audio(void)
{
    if(!FM1_TRACK_LIMIT_POLICY || a_map_role_physical_ids())return 0;
    return a_map_validate_before_audio(0); /* Cache rows bind only with actual DSP identities. */
}
#else
#define a_map_init_before_audio() 1
#endif
