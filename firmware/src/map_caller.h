/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#if NV_MAP_COUNT
typedef struct {
    a_map_retarget_t pitch[NVOICE];
    uint8_t source[NVOICE],velocity[NVOICE],mapped,count;
} map_mono_plan_t;
#define MAP_MONO_ARG ,const map_mono_plan_t *mapped
#define MAP_MONO_PASS(plan) ,plan
static void map_note_on_staged(track_t *,uint32_t,uint32_t);
static void map_note_off_staged(track_t *,uint32_t);
static int map_caller_needed(const track_t *t)
{
    unsigned track=(unsigned)(t-trk);
    if(track>=NPART)return 0;
    /* Retiring preset fades keep their strike body; queued notes resolve after
     * the existing engine handoff, without a new fallible retarget mid-fade. */
    if(t->xf_on || t->pold || t->eng_req!=t->engine)return 0;
    if(!a_map_storage.validated || a_map_config_uses(t->engine,(uint32_t)t->p[P_E7]))return 1;
    for(unsigned i=0;i<NVOICE;i++)if(t->v[i].active && a_map_active(a_voice_at(track,i)))return 1;
    return 0;
}
#else
#define MAP_MONO_ARG
#define MAP_MONO_PASS(plan)
#endif
