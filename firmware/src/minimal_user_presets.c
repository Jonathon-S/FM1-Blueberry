/* SPDX-License-Identifier: GPL-3.0-only */
/* Dedicated A/B sector pairs between the working-song banks and the named songs (hal/fm1_flash.h). */
_Static_assert(MINI_USER_BANK_SLOTS*sizeof(mini_user_sound_t)<=ST_SECTOR,"user bank fits one sector");
_Static_assert(sizeof(mini_user_sound_t)==136u,"user sound v3 layout; change its version before extending");
static int mini_user_name_valid(const char *name)
{
    uint32_t n=0,visible=0;
    while(n<MINI_USER_NAME&&name[n]) {
        if((uint8_t)name[n]<32u||(uint8_t)name[n]>126u)return 0;
        visible|=name[n++]!=' ';
    }
    return n&&n<MINI_USER_NAME&&visible;
}
static int mini_user_sound_valid(const mini_user_sound_t *s)
{
    if(!s->name[0])return 1;
    uint32_t e=s->engine,selector=(uint32_t)s->param[P_E7];
    if(!mini_user_name_valid(s->name)||s->reserved||e>=NENGINES||s->preset>=a_preset_count(e)||selector>=a_selector_count(e))return 0;
    int32_t a=s->param[P_WAVE_A],b=s->param[P_WAVE_B],analog=s->param[P_ANALOG];
    if(a<0||a>WT_BASE_WAVES||b<0||b>WT_BASE_WAVES||(!wt_endpoints_available(e)&&(a||b))||
       (e==ENGI_DRUM || wt_sidechain_sound(e,selector)?(analog< -127||analog>127):(analog<0||analog>127))||s->param[P_VOICE]<V_POLY||s->param[P_VOICE]>V_UNISON)return 0;
    for(uint32_t k=0;k<MOD_COUNT;k++)if(s->mod[k]<0||s->mod[k]>127)return 0;
    for(uint32_t k=0;k<P_COUNT;k++) {
        if(!wt_param_enabled(e,selector,k) || (k==P_ANALOG && (e==ENGI_DRUM || wt_sidechain_sound(e,selector))))continue; /* checked above */
        const param_desc_t *d=k>=P_E0&&k<=P_E7?&ENGINES[e]->edit[k-P_E0]:&TP[k];
        const param_desc_t *source=dd_source_desc(e,selector,k);if(source)d=source;
        if(s->param[k]<d->min||s->param[k]>d->max)return 0;
    }
    return 1;
}
#define MINI_USER_BASE 0xDE000u
#define MINI_USER_MAGIC 0x31505557u
#define MINI_USER_BYTES (MINI_USER_BANK_SLOTS*sizeof(mini_user_sound_t))
#ifdef FL_STORE_OK
_Static_assert(FL_IN(MINI_USER_BASE,MINI_USER_BANKS*2u*ST_SECTOR,FL_SAVE_LO,FL_SAVE_HI),"user presets stay in the save area");
#endif
#define mini_user_bank ((mini_user_sound_t *)(void *)main_scratch.st)
_Static_assert(MINI_USER_BYTES<=sizeof main_scratch.st,"user bank reuses foreground scratch");
static uint32_t mini_user_pair(uint32_t bank) { return MINI_USER_BASE+bank*2u*ST_SECTOR; }
static uint32_t mini_user_sector(uint32_t bank,uint32_t copy) { return mini_user_pair(bank)+copy*ST_SECTOR; }
static int mini_user_erased(uint32_t bank)
{
    uint8_t bytes[256];
    for(uint32_t off=mini_user_pair(bank);off<mini_user_pair(bank)+2u*ST_SECTOR;off+=sizeof bytes) {
        if(st_read(off,bytes,sizeof bytes))return -1;
        for(uint32_t i=0;i<sizeof bytes;i++)if(bytes[i]!=255u)return -2;
        fm1_wdt_feed();
    }
    return 0;
}
static int mini_user_header(uint32_t bank,uint32_t copy,mini_header_t *h)
{
    if(st_read(mini_user_sector(bank,copy),h,sizeof *h))return -1;
    if(h->magic!=MINI_USER_MAGIC||h->hcrc!=st_crc32(h,sizeof *h-4u))return 0;
    if(h->version!=MINI_USER_VERSION||h->size!=MINI_USER_BYTES||
       h->reserved[0]!=mini_user_pair(bank)||h->reserved[1]!=2u*ST_SECTOR)return -2;
    return 1;
}
static int mini_user_body(uint32_t bank,uint32_t copy,const mini_header_t *h)
{
    if(st_read(mini_user_sector(bank,copy)+MINI_PAYLOAD,main_scratch.st,MINI_USER_BYTES))return -1;
    if(st_crc32(main_scratch.st,MINI_USER_BYTES)!=h->crc)return 0;
    for(uint32_t i=0;i<MINI_USER_BANK_SLOTS;i++) {
        if(!mini_user_sound_valid(&mini_user_bank[i]))return 0;
        if(mini_user_bank[i].name[0])for(uint32_t j=0;j<i;j++)if(str_eq(mini_user_bank[i].name,mini_user_bank[j].name))return 0;
    }
    return 1;
}
/* A committed survivor normally owns both sectors. Return 1 for a readable
 * copy beside an incompatible record, which must not be overwritten. */
static int mini_user_open(uint32_t bank,int *current,mini_header_t *header)
{
    if(!flash_ok)return -2;
    mini_header_t h[2];int valid[2]={mini_user_header(bank,0,&h[0]),mini_user_header(bank,1,&h[1])};
    if(valid[0]==-1||valid[1]==-1)return -1;  /* A transport error takes precedence over an incompatible copy. */
    uint32_t first=valid[1]>0&&(valid[0]<=0||mini_generation_after(h[1].seq,h[0].seq))?1u:0u;
    for(uint32_t i=0;i<2u;i++) {
        uint32_t copy=first^i;if(valid[copy]<=0)continue;
        int rc=mini_user_body(bank,copy,&h[copy]);if(rc<0)return -1;
        if(rc){*current=(int)copy;*header=h[copy];return valid[copy^1u]==-2;}
    }
    int rc=mini_user_erased(bank);if(rc)return rc;
    memset(main_scratch.st,0,MINI_USER_BYTES);memset(header,0,sizeof *header);*current=-1;return 0;
}
static void mini_user_refresh_labels(uint32_t bank)
{
    for(uint32_t i=0;i<MINI_USER_BANK_SLOTS;i++) {
        mini_user_label_t *l=&mini_user_labels[bank*MINI_USER_BANK_SLOTS+i];
        str_cpy(l->name,mini_user_bank[i].name,MINI_USER_NAME);
        l->engine=mini_user_bank[i].engine;
    }
}

/* Each bank refreshes on its own: an unreadable bank hides only its slots. Returns the first error. */
static int mini_user_refresh(void)
{
    memset(mini_user_labels,0,sizeof mini_user_labels);
    int result=0;
    for(uint32_t bank=0;bank<MINI_USER_BANKS;bank++) {
        int current;mini_header_t header;int rc=mini_user_open(bank,&current,&header);
        if(rc && !result)result=rc>0?-2:rc;
        if(rc<0)continue;
        mini_user_refresh_labels(bank);
    }
    return result;
}
static int mini_user_save(uint32_t slot,const char *name,int overwrite)
{
    if(slot>=MINI_USER_SLOTS||!mini_user_name_valid(name))return -4;
    /* Names are unique across all banks: the labels hold every committed name. */
    for(uint32_t i=0;i<MINI_USER_SLOTS;i++)if(i!=slot&&str_eq(name,mini_user_labels[i].name))return -4;
    uint32_t bank=slot/MINI_USER_BANK_SLOTS,index=slot%MINI_USER_BANK_SLOTS;
    int current;mini_header_t header;int rc=mini_user_open(bank,&current,&header);if(rc)return rc>0?-2:rc;
    if(mini_user_bank[index].name[0]&&!overwrite)return -6;
    for(uint32_t i=0;i<MINI_USER_BANK_SLOTS;i++)if(i!=index&&str_eq(name,mini_user_bank[i].name))return -4;
    mini_user_sound_t sound={0};str_cpy(sound.name,name,sizeof sound.name);
    /* Snapshot base controls, never a transient sequencer lock or Control All overlay. */
    fm1_irq_off();
    sound.engine=TSEL->eng_req;sound.preset=TSEL->preset;
    for(uint32_t k=0;k<P_COUNT;k++)sound.param[k]=mini_lock_base_value(song.sel,k,TSEL->p[k]);
    for(uint32_t k=0;k<MOD_COUNT;k++)sound.mod[k]=mini_lock_base_value(song.sel,P_COUNT+k,TSEL->mod[k]);
    fm1_irq_on();
    if(!mini_user_sound_valid(&sound))return -4;
    mini_user_bank[index]=sound;
    mini_projects_pause();
    uint32_t copy=current==0?1u:0u,base=mini_user_sector(bank,copy);
    header.magic=MINI_USER_MAGIC;header.version=MINI_USER_VERSION;header.size=MINI_USER_BYTES;header.seq++;
    header.crc=st_crc32(main_scratch.st,MINI_USER_BYTES);header.reserved[0]=mini_user_pair(bank);header.reserved[1]=2u*ST_SECTOR;
    header.hcrc=st_crc32(&header,sizeof header-4u);
    rc=st_erase(base);
    for(uint32_t off=0;!rc&&off<MINI_USER_BYTES;off+=256u) {
        uint32_t n=MINI_USER_BYTES-off;if(n>256u)n=256u;uint8_t actual[256];
        rc=st_prog(base+MINI_PAYLOAD+off,main_scratch.st+off,n)||st_read(base+MINI_PAYLOAD+off,actual,n)||memcmp(actual,main_scratch.st+off,n)?-1:0;
        fm1_wdt_feed();
    }
    mini_header_t check;
    if(!rc)rc=st_prog(base,&header,sizeof header)||mini_user_header(bank,copy,&check)!=1||memcmp(&header,&check,sizeof header)||mini_user_body(bank,copy,&check)!=1?-1:0;
    audio_resume();
    if(!rc) {
        mini_user_refresh_labels(bank); /* The verified bank is still in scratch. */
        TSEL->user=(uint8_t)(slot+1u);
        ui.force=1;
    } else (void)mini_user_refresh();
    return rc;
}
static int mini_user_session_param(uint32_t k)
{
    return k==P_MUTE;
}
static int mini_user_recall(track_t *t,uint32_t slot)
{
    if(slot>=MINI_USER_SLOTS||!flash_ok)return -4;
    int current;mini_header_t header;int rc=mini_user_open(slot/MINI_USER_BANK_SLOTS,&current,&header);if(rc<0)return rc;
    mini_user_sound_t s=mini_user_bank[slot%MINI_USER_BANK_SLOTS];if(!s.name[0])return -1;
    uint32_t track=(uint32_t)(t-trk);
    fm1_irq_off();
    if(!mini_voice_accept(track,s.engine,(uint32_t)s.param[P_E7],0,(uint32_t)s.param[P_VOICE],0)) {fm1_irq_on();return -7;}
    mini_locks_release_track(track);sound_change(t);panic_req|=(uint8_t)(1u<<track);
    t->eng_req=s.engine;t->preset=s.preset;t->user=(uint8_t)(slot+1u);voice_requests[track]=0;
    for(uint32_t k=0;k<P_COUNT;k++)if(!mini_user_session_param(k))t->p[k]=s.param[k];
    memcpy(t->mod,s.mod,sizeof s.mod);mini_changed();ui.force=1;
    fm1_irq_on();return 0;
}
