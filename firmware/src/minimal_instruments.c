/* SPDX-License-Identifier: GPL-3.0-only */
/* The project is the patch cache. No preset lookup or NOR read at a jump. */
static uint8_t mini_patch_section;
static void mini_patch_save(mini_patch_t *p,uint32_t k)
{
    const track_t *t=&trk[k];
    p->engine=t->eng_req;p->preset=t->preset;p->user=t->user;
    for(uint32_t i=0;i<P_COUNT;i++)p->p[i]=(int8_t)mini_lock_base_value(k,i,t->p[i]);
    for(uint32_t i=0;i<MOD_COUNT;i++)p->mod[i]=(int8_t)mini_lock_base_value(k,P_COUNT+i,t->mod[i]);
    p->p[P_LEVEL]=p->p[P_PAN]=p->p[P_MUTE]=p->p[P_PRIO]=p->p[P_TFLT]=0;
    memcpy(p->hit,ms.brk_hit[k],sizeof p->hit);
}
static void mini_patch_load(uint32_t k,const mini_patch_t *p)
{
    track_t *t=&trk[k];
    for(uint32_t i=0;i<P_COUNT;i++)
        if(i!=P_LEVEL && i!=P_PAN && i!=P_MUTE && i!=P_PRIO && i!=P_TFLT)t->p[i]=p->p[i];
    t->p[P_E7]=(uint8_t)p->p[P_E7];
    for(uint32_t i=0;i<MOD_COUNT;i++)t->mod[i]=p->mod[i];
    memcpy(ms.brk_hit[k],p->hit,sizeof p->hit);
    t->eng_req=p->engine;t->preset=p->preset;t->user=p->user;
    voice_requests[k]=0;
}
/* Retire old owners now. Posting a panic for the next block would kill the
 * first incoming notes. The normal 8-block fade uses the outgoing controls. */
static void mini_patch_switch(uint32_t k,mini_patch_t *from,const mini_patch_t *to)
{
    mini_patch_t temporary;
    if(!from)from=&temporary;
    mini_patch_save(from,k);
    if(!memcmp(from,to,sizeof *to))return;
    mini_locks_release_track(k);
    sound_change(&trk[k]);
    if(mini_notes.on[k] || mini_arp_sequence.count[k])mini_release_track_sequence(k);
    mini_track_panic(k);
    panic_req&=(uint8_t)~(1u<<k);
    mini_patch_load(k,to);
    ui.force=1;
}
static void mini_instruments_switch(void)
{
    if(mini_section==mini_patch_section)return;
    for(uint32_t k=0;k<NTRK;k++)
        mini_patch_switch(k,mini_patch_section<MINI_SECTIONS?&ms.instrument[mini_patch_section][k]:0,
                          &ms.instrument[mini_section][k]);
    mini_patch_section=mini_section;
}
static void mini_instruments_mode(uint32_t per_section)
{
    if(!ms.instrument_map){
        for(uint32_t k=0;k<NTRK;k++)mini_patch_save(&ms.instrument[0][k],k);
        for(uint32_t s=1;s<MINI_SECTIONS;s++)memcpy(ms.instrument[s],ms.instrument[0],sizeof ms.instrument[0]);
        ms.instrument_map=1;
        mini_patch_section=mini_section;
    } else if(per_section)mini_instruments_switch();
    else {
        for(uint32_t k=0;k<NTRK;k++)mini_patch_save(&ms.instrument[mini_section][k],k);
        mini_patch_section=MINI_SECTIONS;
    }
}
static void mini_instruments_copy(uint32_t src,uint32_t dst,uint8_t muted)
{
    if(src==dst)return;
    for(uint32_t k=0;k<NTRK;k++)if(!(muted&(1u<<k))){
        mini_patch_t *p=&ms.instrument[dst][k];
        if(src==mini_section)mini_patch_save(p,k);
        else *p=ms.instrument[src][k];
        if(dst==mini_section)mini_patch_switch(k,0,p);
    }
}
static void mini_instruments_init(void)
{
    mini_patch_section=MINI_SECTIONS;
    if(!ms.instrument_scope)return;
    if(!ms.instrument_map){mini_instruments_mode(1);return;}
    mini_patch_section=mini_section;
    for(uint32_t k=0;k<NTRK;k++){
        mini_patch_load(k,&ms.instrument[mini_section][k]);
        trk[k].engine=trk[k].eng_req;
    }
}
