/* SPDX-License-Identifier: GPL-3.0-only */
/* Rebuild only on configuration edits: note admission uses the cached bound. */
static uint32_t mini_voice_cost(uint32_t track,uint32_t engine,uint32_t selector,uint32_t request,int preserve_base)
{
    if(!request)return 0;
    uint32_t per=voice_recipe_cost(engine,selector);uint64_t seen[2]={0,0};seen[selector>>6]|=1ull<<(selector&63u);
    /* COUNT and recorded recipe edits must also afford the returning lock base. */
    if(preserve_base && engine==trk[track].eng_req) {
        uint32_t base=(uint32_t)clamp(mini_lock_base_value(track,P_E7,trk[track].p[P_E7]),0,ENGINES[engine]->edit[7].max);
        seen[base>>6]|=1ull<<(base&63u);uint32_t cost=voice_recipe_cost(engine,base);if(cost>per)per=cost;
    }
    for(uint32_t n=0;n<128u;n++)if(mini_voice_history[track][n>>6]&(1ull<<(n&63u))) {
        uint32_t value=n>(uint32_t)ENGINES[engine]->edit[7].max?(uint32_t)ENGINES[engine]->edit[7].max:n;
        if(seen[value>>6]&(1ull<<(value&63u)))continue;seen[value>>6]|=1ull<<(value&63u);
        uint32_t cost=voice_recipe_cost(engine,value);if(cost>per)per=cost;
    }
    return BUDGET_TRACK+request*per;
}
static int mini_voice_accept(uint32_t track,uint32_t engine,uint32_t selector,uint32_t request,uint32_t mode,int preserve_base)
{
    uint32_t donor;
    if(request>voice_max_for(engine,selector) || !voice_shared_config_prepare(track,engine,selector,request,&donor)){mini_voice_full=1;return 0;}
    if(FM1_CPU_ADMISSION_POLICY) {
        uint32_t count=voice_config_count(mode,engine,selector,request);
        uint32_t proposed=!request && !voice_track_used(track)?0:mini_voice_cost(track,engine,selector,count,preserve_base);
        if(!voice_quota_accept(track,engine,proposed?count:0,proposed)){mini_voice_full=1;return 0;}
    }
    if(donor<NPART*NVOICE && !MINI_FAR(voice_steal_retire)(donor)){mini_voice_full=1;return 0;}
    return 1;
}

static void mini_voice_rebuild(void)
{
    voice_reserved_mask=0;
    if(!FM1_CPU_ADMISSION_POLICY){memset(voice_reserved,0,sizeof voice_reserved);memset(voice_quota_count,0,sizeof voice_quota_count);return;}
    for(uint32_t k=0;k<NPART;k++) {
        voice_quota_count[k]=voice_requests[k]?(uint8_t)trk_nvoice(&trk[k]):0;
        voice_reserved[k]=mini_voice_cost(k,trk[k].eng_req,(uint32_t)trk[k].p[P_E7],voice_quota_count[k],1);
        if(voice_requests[k])voice_reserved_mask|=(uint8_t)(1u<<k);
    }
}
