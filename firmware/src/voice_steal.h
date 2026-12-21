/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* C0 note boundaries only, after the preceding worker join/hold. DSP IDs form
 * a global FIFO independent of audible age/drift seeds, with no counter wrap. */
static uint8_t voice_global_fifo[A_SHARED_VOICES] __attribute__((section(".pool")));
static int32_t voice_drop_value[NPART] __attribute__((section(".pool")));
static uint8_t voice_drop_left[NPART] __attribute__((section(".pool")));
static struct {int32_t value;uint8_t left;} voice_drop_backup __attribute__((section(".pool")));
static void voice_global_started(track_t *t,uint32_t slot)
{
    if(!FM1_TRACK_LIMIT_POLICY)return;
    uint8_t id=a_voice_ids[t-trk][slot];if(!id)return;
    unsigned n=0;
    for(unsigned i=0;i<A_SHARED_VOICES;i++)if(voice_global_fifo[i] && voice_global_fifo[i]!=id)voice_global_fifo[n++]=voice_global_fifo[i];
    if(n<A_SHARED_VOICES)voice_global_fifo[n++]=id;
    while(n<A_SHARED_VOICES)voice_global_fifo[n++]=0;
}
static int voice_steal_shared(void)
{return 1; /* Shared allocation is the fixed device policy. */}
/* External retirement must free a charged identity, not a pending promise.
 * Any sounding identity of an eligible donor can go; reservation protects a
 * count, never a specific old slot. Own replacement does not grow the charge. */
static uint32_t voice_steal_find_for(uint32_t requester,int external_only,int drum_priority)
{
    if(!voice_steal_shared() && !drum_priority)return NPART*NVOICE;
    uint32_t eligible=0;
    for(unsigned k=0;k<NPART;k++) {
        uint32_t active=MINI_FAR(voice_shared_active)(k),reserve=voice_shared_reserve(k),claims=voice_shared_claims(k),growth;
        uint32_t pending=voice_shared_pending(k,&growth);
        if(k==requester){if(!external_only && active>reserve)eligible|=1u<<k;continue;}
        if(active>reserve+claims && voice_shared_demand(active,reserve,claims,growth,pending)>
            voice_shared_demand(active-1u,reserve,claims,growth,pending))eligible|=1u<<k;
    }
    for(unsigned i=0;i<A_SHARED_VOICES;i++) {
        uint32_t id=voice_global_fifo[i];if(!id || id>A_SHARED_VOICES)continue;
        uint32_t slot=a_voices[id-1u].slot,k=slot/NVOICE,v=slot%NVOICE;
        if(slot<NPART*NVOICE && (eligible&(1u<<k)) && a_voice_ids[k][v]==id &&
           !dd_selected(trk[k].eng_req,(uint32_t)trk[k].p[P_E7]) && !dd_kind(a_voices[id-1u].recipe) &&
           !voice_slot_free(&trk[k],&trk[k].v[v]))return slot;
    }
    return NPART*NVOICE;
}
static uint32_t voice_steal_find(uint32_t requester,int external_only)
{return MINI_FAR(voice_steal_find_for)(requester,external_only,dd_selected(trk[requester].eng_req,(uint32_t)trk[requester].p[P_E7])!=0);}
static void voice_drop_add(uint32_t k,int32_t last)
{
    int64_t value=(int64_t)voice_drop_value[k]*voice_drop_left[k]/CTL+last;
    const int32_t limit=INT32_MAX/CTL;
    voice_drop_value[k]=(int32_t)(value>limit?limit:value< -limit?-limit:value);
    voice_drop_left[k]=CTL;
}
static int voice_drop_render(uint32_t k,int32_t *out,uint32_t n)
{
    uint32_t left=voice_drop_left[k];if(!left)return 0;
    for(unsigned i=0;i<n && left;i++,left--)out[i]+=(int32_t)((int64_t)voice_drop_value[k]*left/CTL);
    voice_drop_left[k]=(uint8_t)left;if(!left)voice_drop_value[k]=0;return 1;
}
static void voice_drop_save(uint32_t k)
{voice_drop_backup.value=voice_drop_value[k];voice_drop_backup.left=voice_drop_left[k];}
static void voice_drop_restore(uint32_t k)
{voice_drop_value[k]=voice_drop_backup.value;voice_drop_left[k]=voice_drop_backup.left;}
/* Retire only an eligible non-drum loan at a quiescent C0 boundary. */
static uint32_t voice_steal_retire(uint32_t slot)
{
    if(slot>=NPART*NVOICE)return 0;
    uint32_t k=slot/NVOICE,v=slot%NVOICE,id=a_voice_ids[k][v];
    track_t *from=&trk[k];voice_t *old=&from->v[v];
    if(!id || voice_slot_free(from,old) || dd_selected(from->eng_req,(uint32_t)from->p[P_E7]) || dd_kind(a_voices[id-1u].recipe))return 0;
    voice_drop_add(k,a_voice_at(k,v)->last);
    old->active=old->gate=old->stage=0;
    a_map_unbind(slot);a_voice_ids[k][v]=0;a_voices[id-1u].live=0;return id;
}
/* Transfer one identity; stored input ramps and FX histories stay on the owner. */
static int voice_steal_bind(track_t *to,voice_t *dest)
{
    uint32_t target=(uint32_t)(to-trk),id=MINI_FAR(voice_steal_retire)(voice_steal_find(target,0));
    if(!id)return 0;
    a_voice_ids[target][dest-to->v]=(uint8_t)id;a_map_bind(target*NVOICE+(uint32_t)(dest-to->v),id-1u);
    memset(&a_voices[id-1u],0,sizeof a_voices[id-1u]);
    return 1;
}
