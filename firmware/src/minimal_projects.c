/* SPDX-License-Identifier: GPL-3.0-only */
#include "minimal_projects_store.c"
static uint32_t mini_projects_size(void)
{
    uint32_t count,size=mini_store_size(&count);
    return ((size+ST_SECTOR-1u)/ST_SECTOR)*ST_SECTOR;
}
static int mini_projects_info(mini_project_info_t *info)
{
    memset(info,0,sizeof *info);str_cpy(info->name,"NEW",sizeof info->name);
    info->size=mini_projects_size();
    if(!flash_ok)return -2;
    int rc=project_open();if(rc)return rc;
    uint8_t free_blocks[PROJECT_BLOCKS];info->free_bytes=(uint32_t)project_free(free_blocks)*ST_SECTOR;
    for(uint32_t i=0;i<PROJECT_BLOCKS;i++)if(project_dir.entry[i].id)info->count++;
    int i=mini_project_id?project_index(mini_project_id):-1;
    if(i>=0)str_cpy(info->name,project_dir.entry[i].name,sizeof info->name);
    return 0;
}
static int mini_projects_label(uint32_t index,mini_project_label_t *label)
{
    if(project_copy<0)return -1;
    for(uint32_t i=0;i<PROJECT_BLOCKS;i++) {
        project_entry_t e;
        uint32_t off=project_sector((uint32_t)project_copy)+MINI_PAYLOAD+__builtin_offsetof(project_directory_t,entry)+i*sizeof e;
        if(st_read(off,&e,sizeof e))return -1;
        if(e.id&&!index--) {label->id=e.id;str_cpy(label->name,e.name,sizeof label->name);return 0;}
    }
    return -1;
}
static void mini_projects_pause(void)
{
    audio_hold();
    fm1_irq_off();mini_stop();transport_req=0;mini_save_stop_pending=0;fm1_irq_on();
}
static int mini_projects_write(uint32_t id,const char *name)
{
    mini_projects_pause();mini_capture();
    int rc=project_write_named(id,name);
    if(!rc) {
        mini_manual_dirty=0;mini_dirty=1;mini_revision++;
        if(mini_save_now())rc=-5;
    }
    audio_resume();return rc;
}
static int mini_projects_save(int as_new)
{
    if(!flash_ok)return -2;
    return mini_projects_write(as_new?0:mini_project_id,0);
}
/* Printable, not blank, and unused by any project other than `id` (0: a new one). */
static int mini_projects_name_ok(const char *name,uint32_t id)
{
    uint32_t n=str_len(name);if(!n||n>=MINI_PROJECT_NAME)return -4;
    int visible=0;
    for(uint32_t j=0;j<n;j++) {if((uint8_t)name[j]<32u||(uint8_t)name[j]>126u)return -4;visible|=name[j]!=' ';}
    if(!visible)return -4;
    int rc=project_open();if(rc)return rc;
    for(uint32_t j=0;j<PROJECT_BLOCKS;j++)if(project_dir.entry[j].id&&project_dir.entry[j].id!=id&&str_eq(name,project_dir.entry[j].name))return -4;
    return 0;
}
static int mini_projects_save_as(const char *name)
{
    if(!flash_ok)return -2;
    int rc=mini_projects_name_ok(name,0);if(rc)return rc;
    return mini_projects_write(0,name);
}
static int mini_projects_next_name(char *name) { return flash_ok?project_next_name(name):-2; }
/* The session now holds another project: clean, with no effect tails from the previous one. */
static int mini_projects_opened(void)
{
    mini_manual_dirty=0;
    memset(&fx,0,sizeof fx);memset(dly_buf,0,sizeof dly_buf);memset(cho_buf,0,sizeof cho_buf);
    memset(rev_line,0,sizeof rev_line);memset(rev_ap,0,sizeof rev_ap);
    memset(rev_l,0,sizeof rev_l);memset(rev_r,0,sizeof rev_r);rev_frz=0;
    mini_dirty=1;mini_revision++;
    return mini_save_now()?-5:0;
}
static const project_entry_t *project_loading;
static int project_decode_read(uint32_t off,void *dst,uint32_t n)
{
    return project_read_entry(project_loading,off,dst,n);
}
static int mini_projects_load(uint32_t id)
{
    if(!flash_ok)return -2;
    mini_project_invalidate();
    int rc=project_open(),i;if(rc)return rc;
    i=project_index(id);if(!id||i<0)return -1;
    project_entry_t e=project_dir.entry[i];if(!project_entry_valid(&e))return -1;
    mini_projects_pause();
    /* Checkpoint the current session before the decoder can touch its RAM. */
    mini_dirty=1;if(mini_save_now()) {audio_resume();return -5;}
    project_loading=&e;mini_decode_read=project_decode_read;
    rc=mini_store_decode(0,e.size,e.version);
    mini_decode_read=0;project_loading=0;
    if(rc) {
        /* The untouched recovery bank restores a failed or interrupted read. */
        if(!mini_store_load()) {uint8_t dirty=mini_manual_dirty;mini_init_mode(0);mini_manual_dirty=dirty;}
    } else {
        mini_project_id=id;mini_init_mode(0);rc=mini_projects_opened();
    }
    audio_resume();return rc;
}
/* NEW: the boot-default song and sounds (unnamed). Settings-page preferences, saved
 * projects, user presets and calibration are kept; nothing is deleted. */
static int mini_projects_new(void)
{
    if(!flash_ok)return -2;
    mini_project_invalidate();
    mini_projects_pause();
    uint8_t keep[NELEM(MINI_SETTINGS)],category[NTRK],preset[NTRK];uint16_t attack=ms.master_attack;
    for(uint32_t i=0;i<NELEM(MINI_SETTINGS);i++)if(MINI_SETTINGS[i].value)keep[i]=*MINI_SETTINGS[i].value;
    memcpy(category,ms.startup_category,sizeof category);memcpy(preset,ms.startup_preset,sizeof preset);
    ms.magic=0;mini_init_mode(0);
    for(uint32_t i=0;i<NELEM(MINI_SETTINGS);i++)if(MINI_SETTINGS[i].value)*MINI_SETTINGS[i].value=keep[i];
    memcpy(ms.startup_category,category,sizeof category);memcpy(ms.startup_preset,preset,sizeof preset);ms.master_attack=attack;
    mini_capture();mini_init_mode(0);   /* the ordinary load path validates and applies them */
    mini_project_id=0;
    int rc=mini_projects_opened();
    audio_resume();return rc;
}
static int mini_projects_rename(uint32_t id,const char *name)
{
    if(!flash_ok)return -2;
    int rc=mini_projects_name_ok(name,id),i;if(rc)return rc;i=project_index(id);if(!id||i<0)return -1;
    if(str_eq(name,project_dir.entry[i].name))return 0;
    mini_projects_pause();str_cpy(project_dir.entry[i].name,name,MINI_PROJECT_NAME);rc=project_commit();audio_resume();return rc;
}
static int mini_projects_delete(uint32_t id)
{
    if(!flash_ok)return -2;
    int rc=project_open(),i;if(rc)return rc;i=project_index(id);if(!id||i<0)return -1;
    mini_projects_pause();memset(&project_dir.entry[i],0,sizeof project_dir.entry[i]);rc=project_commit();
    if(!rc&&mini_project_id==id) {
        mini_project_id=0;mini_changed();if(mini_save_now())rc=-5;
    }
    audio_resume();return rc;
}

#include "minimal_user_presets.c"
