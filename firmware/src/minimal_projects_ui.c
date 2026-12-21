/* SPDX-License-Identifier: GPL-3.0-only */
_Static_assert(MINI_USER_NAME==MINI_PROJECT_NAME,"the shared name editor covers user preset names");
enum { PJ_MENU,PJ_SAVE,PJ_LOAD,PJ_ACTION,PJ_SAVE_NAME,PJ_RENAME,PJ_OVERWRITE,PJ_UNSAVED,PJ_DELETE,PJ_ERROR,PJ_USER_SLOT,PJ_USER_NAME,PJ_USER_OVERWRITE,PJ_NEW,PJ_MANAGE,PJ_CONFIRM_NEW };
static struct {
    mini_project_info_t info;
    mini_project_label_t target;
    char name[MINI_PROJECT_NAME];
    uint8_t mode,index,cursor,user_slot;
    int error;
    uint32_t size_revision;
    uint8_t info_valid;   /* info read since the last change; an unnamed project has no name to test */
} project_ui;
/* Invalidating clears the cached storage facts; the next save-page frame rereads them once. */
static void mini_project_invalidate(void) { project_ui.info.name[0]=0;project_ui.info_valid=0; }
#ifdef FELUCCA_PROJECTS
static uint32_t mini_projects_size(void);
#else
static uint32_t mini_projects_size(void) { return 0; }
#endif
static void mini_project_refresh(void)
{
    project_ui.size_revision=mini_revision;
    (void)mini_projects_info(&project_ui.info);project_ui.info_valid=1;ui.force=1;
}
static void mini_project_sync(void)
{
    /* Once per change: rescanning every frame forced a full-screen repaint each frame. */
    if(!project_ui.info_valid) {
        mini_project_refresh();
        if((project_ui.mode==PJ_LOAD||project_ui.mode==PJ_MANAGE)&&
           project_ui.index>=project_ui.info.count)project_ui.index=project_ui.info.count?(uint8_t)(project_ui.info.count-1u):0;
    }
    if(project_ui.mode==PJ_SAVE&&project_ui.size_revision!=mini_revision) {
        /* Read before scanning: a concurrent recording edit requires another refresh. */
        project_ui.size_revision=mini_revision;
        uint32_t size=mini_projects_size();
        if(size!=project_ui.info.size){project_ui.info.size=size;ui.force=1;}
    }
}
static void mini_project_navigate(uint32_t mode)
{
    project_ui.mode=(uint8_t)mode;project_ui.index=0;project_ui.error=0;
    mini_project_sync();ui.force=1;
}
static void mini_project_enter(uint32_t mode)
{
    mini_project_invalidate();mini_project_navigate(mode);
}
static void mini_project_result(int rc)
{
    mini_project_refresh();project_ui.error=rc;
    project_ui.mode=rc?PJ_ERROR:PJ_MENU;project_ui.index=0;
}
static void mini_project_load_selected(void)
{
    mini_project_result(mini_projects_load(project_ui.target.id));
    mini_page(MP_SAVE);
}
/* Opens the shared name editor on `name`, padded to the full field. */
static void mini_project_edit_name(const char *name,uint32_t mode)
{
    memset(project_ui.name,' ',MINI_PROJECT_NAME-1u);project_ui.name[MINI_PROJECT_NAME-1u]=0;
    for(uint32_t i=0;name[i]&&i<MINI_PROJECT_NAME-1u;i++)project_ui.name[i]=name[i];
    project_ui.cursor=0;mini_project_navigate(mode);
}
static void mini_project_trim_name(void)
{
    uint32_t n=MINI_PROJECT_NAME-1u;while(n&&project_ui.name[n-1u]==' ')n--;project_ui.name[n]=0;
}
static void mini_project_new(void)
{
    mini_project_result(mini_projects_new());
    mini_page(MP_SAVE);
    if(!project_ui.error)ui_message("NEW PROJECT");
}
static void mini_project_user_save(int overwrite)
{
    char name[MINI_PROJECT_NAME];memcpy(name,project_ui.name,sizeof name);
    uint32_t n=MINI_PROJECT_NAME-1u;while(n&&name[n-1u]==' ')n--;name[n]=0;
    int rc=mini_user_save(project_ui.user_slot,name,overwrite);
    mini_project_result(rc);if(!rc)ui_message("PRESET SAVED");
}
static void mini_project_input(uint32_t pressed)
{
    mini_project_sync();
    int32_t delta=panel_enc(EN_SELECT);
    (void)panel_enc(EN_ALGO);(void)panel_enc(EN_PRESET);
    for(uint32_t k=0;k<4u;k++) {
        int32_t d=panel_enc(EN_K1+k);if(!d||(project_ui.mode!=PJ_RENAME&&project_ui.mode!=PJ_SAVE_NAME&&project_ui.mode!=PJ_USER_NAME))continue;
        if(k==0)project_ui.cursor=(uint8_t)mini_wrap((int32_t)project_ui.cursor+d,MINI_PROJECT_NAME-1u);
        if(k==1) {
            static const char chars[]=" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";
            uint32_t c=0;while(c<sizeof chars-2u&&chars[c]!=project_ui.name[project_ui.cursor])c++;
            project_ui.name[project_ui.cursor]=chars[mini_wrap((int32_t)c+d,sizeof chars-1u)];
        }
        if(k==2) {
            uint32_t n=d<0?0u-(uint32_t)d:(uint32_t)d;if(n>MINI_PROJECT_NAME-1u)n=MINI_PROJECT_NAME-1u;
            while(n--) {
                for(uint32_t j=project_ui.cursor;j<MINI_PROJECT_NAME-2u;j++)project_ui.name[j]=project_ui.name[j+1u];
                project_ui.name[MINI_PROJECT_NAME-2u]=' ';
            }
        }
        ui.force=1;
    }
    if(delta) {
        uint32_t n=project_ui.mode==PJ_MENU?5u:project_ui.mode==PJ_UNSAVED||project_ui.mode==PJ_NEW?3u:project_ui.mode==PJ_ACTION?2u:project_ui.mode==PJ_USER_SLOT?MINI_USER_SLOTS:
                   project_ui.mode==PJ_SAVE?2u:(project_ui.mode==PJ_LOAD||project_ui.mode==PJ_MANAGE)?project_ui.info.count:0u;
        if(n)project_ui.index=(uint8_t)mini_wrap((int32_t)project_ui.index+delta,n);
        ui.force=1;
    }
    if(pressed&(1u<<panel.btn[B_SAVE])) {go_home();return;}
    if(pressed&(1u<<panel.btn[B_OCTDN])) {
        uint32_t m=project_ui.mode;
        if(m==PJ_MENU)go_home();
        else if(m==PJ_SAVE_NAME||m==PJ_OVERWRITE)mini_project_navigate(mini_project_id?PJ_SAVE:PJ_MENU);
        else mini_project_navigate(m==PJ_USER_NAME?PJ_USER_SLOT:m==PJ_USER_OVERWRITE?PJ_USER_NAME:m==PJ_RENAME||m==PJ_DELETE?PJ_ACTION:m==PJ_UNSAVED?PJ_LOAD:m==PJ_ACTION?PJ_MANAGE:PJ_MENU);
        return;
    }
    if(!(pressed&(1u<<panel.btn[B_OCTUP])))return;
    switch(project_ui.mode) {
    case PJ_MENU:
        if(project_ui.index==4u)mini_project_navigate(PJ_MANAGE);
        else if(project_ui.index==3u) {
            mini_project_navigate(mini_manual_dirty?PJ_NEW:PJ_CONFIRM_NEW);
        } else if(project_ui.index==2u) {
            /* A protected mixed pair can still expose readable presets. The selected bank is
             * checked again at save time, so another healthy pair remains available. */
            int rc=mini_user_refresh();if(rc&&!mini_user_count()){mini_project_result(rc);break;}
            mini_project_navigate(PJ_USER_SLOT);
            for(uint32_t i=0;i<MINI_USER_SLOTS;i++)if(!mini_user_labels[i].name[0]){project_ui.index=(uint8_t)i;break;}
        } else if(project_ui.index==1u)mini_project_navigate(PJ_LOAD);
        else if(mini_project_id)mini_project_navigate(PJ_SAVE);
        else {                                          /* a new project is named as it is saved */
            char name[MINI_PROJECT_NAME];int rc=mini_projects_next_name(name);
            if(rc)mini_project_result(rc);else mini_project_edit_name(name,PJ_SAVE_NAME);
        }
        break;
    case PJ_USER_SLOT:
        project_ui.user_slot=project_ui.index;
        memset(project_ui.name,' ',MINI_PROJECT_NAME-1u);project_ui.name[MINI_PROJECT_NAME-1u]=0;
        if(mini_user_labels[project_ui.index].name[0]) {
            const char *name=mini_user_labels[project_ui.index].name;
            memcpy(project_ui.name,name,str_len(name));
        } else {
            char name[13]="USER ";
            name[5]=(char)('0'+(project_ui.index+1u)/10u);name[6]=(char)('0'+(project_ui.index+1u)%10u);name[7]=0;
            memcpy(project_ui.name,name,7);
        }
        project_ui.cursor=0;mini_project_navigate(PJ_USER_NAME);break;
    case PJ_USER_NAME: {
        if(mini_user_labels[project_ui.user_slot].name[0])mini_project_navigate(PJ_USER_OVERWRITE);
        else mini_project_user_save(0);
        break;
    }
    case PJ_USER_OVERWRITE:mini_project_user_save(1);break;
    case PJ_SAVE:
        if(project_ui.index)mini_project_edit_name(project_ui.info.name,PJ_SAVE_NAME);
        else mini_project_navigate(PJ_OVERWRITE);
        break;
    case PJ_SAVE_NAME:                                  /* the open project's own name overwrites it */
        mini_project_trim_name();
        if(mini_project_id&&str_eq(project_ui.name,project_ui.info.name))mini_project_navigate(PJ_OVERWRITE);
        else mini_project_result(mini_projects_save_as(project_ui.name));
        break;
    case PJ_OVERWRITE: mini_project_result(mini_projects_save(0));break;
    case PJ_LOAD:
        if(!project_ui.info.count)break;
        if(mini_projects_label(project_ui.index,&project_ui.target))mini_project_result(-1);
        else if(mini_manual_dirty)mini_project_navigate(PJ_UNSAVED);
        else mini_project_load_selected();
        break;
    case PJ_MANAGE:
        if(!project_ui.info.count)break;
        if(mini_projects_label(project_ui.index,&project_ui.target))mini_project_result(-1);
        else mini_project_navigate(PJ_ACTION);
        break;
    case PJ_ACTION:                                     /* deliberate management, separate from LOAD */
        if(!project_ui.index)mini_project_edit_name(project_ui.target.name,PJ_RENAME);
        else mini_project_navigate(PJ_DELETE);
        break;
    case PJ_RENAME:
        mini_project_trim_name();
        mini_project_result(mini_projects_rename(project_ui.target.id,project_ui.name));break;
    case PJ_UNSAVED:
        if(project_ui.index==2u)mini_project_navigate(PJ_LOAD);
        else if(project_ui.index==1u)mini_project_load_selected();
        else {
            int rc=mini_projects_save(!mini_project_id);
            if(rc)mini_project_result(rc);else mini_project_load_selected();
        }
        break;
    case PJ_NEW:                                        /* SAVE FIRST / DISCARD & NEW / CANCEL */
        if(project_ui.index==2u)mini_project_navigate(PJ_MENU);
        else if(project_ui.index==1u)mini_project_new();
        else {
            int rc=mini_projects_save(!mini_project_id);
            if(rc)mini_project_result(rc);else mini_project_new();
        }
        break;
    case PJ_CONFIRM_NEW:mini_project_new();break;
    case PJ_DELETE: mini_project_result(mini_projects_delete(project_ui.target.id));break;
    case PJ_ERROR: mini_project_navigate(project_ui.error==-3?PJ_LOAD:PJ_MENU);break;
    }
}
static void mini_project_row(uint32_t row,const char *name,int chosen)
{
    cv_begin(224,26,C_BLACK);if(chosen)cv_rect(0,0,224,24,C_WHITE);
    cv_text(0,2,&FONT_C,name,chosen?C_BLACK:C_WHITE);cv_blit(8,48u+row*27u);
}
static void mini_project_draw(int refresh)
{
    mini_project_sync();
    if(!refresh&&!ui.force)return;
    lcd_fill(0,0,240,240,C_BLACK);
    uint32_t m=project_ui.mode;char text[32];
    const char *title=(m==PJ_USER_SLOT||m==PJ_USER_NAME||m==PJ_USER_OVERWRITE)?"PRESET":m==PJ_MENU?"PROJECT":m==PJ_SAVE?"SAVE":m==PJ_SAVE_NAME?"SAVE AS":
                      m==PJ_LOAD||m==PJ_UNSAVED?"LOAD":m==PJ_MANAGE||m==PJ_ACTION?"MANAGE":m==PJ_NEW||m==PJ_CONFIRM_NEW?"NEW":m==PJ_RENAME?"RENAME":m==PJ_DELETE?"DELETE":m==PJ_OVERWRITE?"SAVE":"PROJECT";
    draw_text_box(8,MINI_TITLE_Y,104,&FONT_M,title,C_GRAY,0);
    char track_name[12]="TRACK ";fmt_int(track_name+6,(int32_t)song.sel+1);
    const char *current_name=(m==PJ_USER_SLOT||m==PJ_USER_NAME||m==PJ_USER_OVERWRITE)?track_name:project_ui.info.name[0]?project_ui.info.name:"NEW";
    const felucca_font_t *name_font=text_w(&FONT_C,current_name)<=112?&FONT_C:&FONT_S;
    draw_text_box(120,MINI_TITLE_INK_BOTTOM-mini_font_ink_bottom(name_font),112,name_font,current_name,C_GRAY,2);
    lcd_fill(8,37,224,1,C_LINE);
    if(m==PJ_MENU) {
        const char *items[]={"SAVE","LOAD","SAVE PRESET","NEW PROJECT","MANAGE"};
        for(uint32_t i=0;i<5u;i++)mini_project_row(i,items[i],i==project_ui.index);
    } else if(m==PJ_SAVE) {
        mini_project_row(0,"SAVE",!project_ui.index);mini_project_row(1,"SAVE AS",project_ui.index);
        str_cpy(text,"PROJECT SIZE: ",sizeof text);fmt_int(text+str_len(text),(int32_t)(project_ui.info.size/1024u));
        str_cpy(text+str_len(text)," KiB",sizeof text-str_len(text));draw_text_box(8,144,224,&FONT_S,text,C_GRAY,0);
        fmt_int(text,(int32_t)(project_ui.info.free_bytes/1024u));str_cpy(text+str_len(text)," KiB FREE",sizeof text-str_len(text));
        draw_text_box(8,164,224,&FONT_S,text,C_GRAY,0);draw_text_box(8,184,224,&FONT_S,"200 KiB TOTAL",C_GRAY,0);
        lcd_fill(8,207,224,4,C_LINE);lcd_fill(8,207,(104u*1024u-project_ui.info.free_bytes)*224u/(104u*1024u),4,C_HI);
    } else if(m==PJ_LOAD||m==PJ_MANAGE) {
        uint32_t start=project_ui.index>3u?project_ui.index-3u:0u;
        if(!project_ui.info.count)draw_text_box(8,74,224,&FONT_C,"NO SAVED PROJECTS",C_WHITE,0);
        for(uint32_t i=0;i<4u&&start+i<project_ui.info.count;i++) {
            mini_project_label_t label;
            if(!mini_projects_label(start+i,&label))mini_project_row(i,label.name,start+i==project_ui.index);
        }
    } else if(m==PJ_USER_SLOT) {
        uint32_t start=project_ui.index>3u?project_ui.index-3u:0u,used=0;
        for(uint32_t i=0;i<MINI_USER_SLOTS;i++)used+=mini_user_labels[i].name[0]!=0;
        for(uint32_t row=0;row<4u&&start+row<MINI_USER_SLOTS;row++) {
            uint32_t slot=start+row;char label[24];
            label[0]=(char)('0'+(slot+1u)/10u);label[1]=(char)('0'+(slot+1u)%10u);label[2]=' ';label[3]=0;
            str_cpy(label+3,mini_user_labels[slot].name[0]?mini_user_labels[slot].name:"EMPTY",sizeof label-3u);
            mini_project_row(row,label,slot==project_ui.index);
        }
        fmt_int(text,(int32_t)used);str_cpy(text+str_len(text)," / ",sizeof text-str_len(text));
        fmt_int(text+str_len(text),(int32_t)MINI_USER_SLOTS);str_cpy(text+str_len(text)," USER PRESETS",sizeof text-str_len(text));
        draw_text_box(8,165,224,&FONT_S,text,C_GRAY,0);
        draw_text_box(8,185,224,&FONT_S,"SAVING STOPS PLAYBACK",C_GRAY,0);
    } else if(m==PJ_RENAME||m==PJ_SAVE_NAME||m==PJ_USER_NAME) {
        /* The ordinary dialog face fits the complete name without shrinking. */
        cv_begin(224,30,C_BLACK);int32_t x=0;
        for(uint32_t i=0;i<MINI_PROJECT_NAME-1u;i++) {
            char ch[2]={project_ui.name[i],0};int32_t w=text_w(&FONT_C,ch);
            if(i==project_ui.cursor)cv_rect(x,0,(uint32_t)w,28,C_WHITE);
            cv_text(x,2,&FONT_C,ch,i==project_ui.cursor?C_BLACK:C_WHITE);x+=w;
        }
        cv_blit(8,64);draw_text_box(8,110,224,&FONT_C,"K1 CURSOR",C_GRAY,0);
        draw_text_box(8,140,224,&FONT_C,"K2 CHARACTER",C_GRAY,0);draw_text_box(8,170,224,&FONT_C,"K3 DELETE CHARACTER",C_GRAY,0);
    } else if(m==PJ_ACTION) {
        draw_text_box(8,48,224,&FONT_C,project_ui.target.name,C_HI,0);
        const char *items[]={"RENAME","DELETE"};
        for(uint32_t i=0;i<2u;i++)mini_project_row(i+1u,items[i],i==project_ui.index);
    } else if(m==PJ_UNSAVED||m==PJ_NEW) {
        draw_text_box(8,48,224,&FONT_C,"SAVE CHANGES?",C_WHITE,0);
        const char *items[]={"SAVE FIRST","DISCARD","CANCEL"};
        for(uint32_t i=0;i<3u;i++)mini_project_row(i+1u,items[i],i==project_ui.index);
    } else if(m==PJ_CONFIRM_NEW) {
        draw_text_box(8,64,224,&FONT_C,"CREATE NEW PROJECT?",C_WHITE,0);
    } else if(m==PJ_USER_OVERWRITE) {
        draw_text_box(8,64,224,&FONT_C,"OVERWRITE PRESET?",C_WHITE,0);
        draw_text_box(8,96,224,&FONT_C,mini_user_labels[project_ui.user_slot].name,C_HI,0);
        draw_text_box(8,136,224,&FONT_C,"CANNOT BE UNDONE",C_GRAY,0);
    } else if(m==PJ_OVERWRITE||m==PJ_DELETE) {
        const char *prompt=m==PJ_DELETE?"DELETE PROJECT?":"OVERWRITE PROJECT?";
        draw_text_box(8,64,224,&FONT_C,prompt,C_WHITE,0);
        const char *name=m==PJ_DELETE?project_ui.target.name:project_ui.info.name;
        draw_text_box(8,96,224,&FONT_C,name,C_HI,0);
        if(m==PJ_DELETE)draw_text_box(8,136,224,&FONT_C,"CANNOT BE UNDONE",C_GRAY,0);
    } else {
        const char *message=project_ui.error==-3?"NOT ENOUGH SPACE":project_ui.error==-2?"SAVE AREA IN USE":
                            project_ui.error==-4?"INVALID / USED NAME":project_ui.error==-5?"RECOVERY SAVE FAILED":project_ui.error==-6?"CONFIRM PRESET OVERWRITE":project_ui.error==-7?"VOICE CAPACITY FULL":"SAVE ACTION FAILED";
        draw_text_box(8,74,224,&FONT_C,message,C_WHITE,0);
        if(project_ui.error==-3)draw_text_box(8,110,224,&FONT_C,"DELETE A SAVED PROJECT",C_GRAY,0);
    }
    draw_text_box(8,215,104,&FONT_M,"- Back",C_WHITE,0);draw_text_box(128,215,104,&FONT_M,"+ Enter",C_WHITE,2);
}
