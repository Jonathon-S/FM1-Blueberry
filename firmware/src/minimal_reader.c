/* SPDX-License-Identifier: GPL-3.0-only */
/* Foreground only. The LCD canvas is reusable after its DMA finishes; no new text buffer. */
#ifndef FM1_READER
#define FM1_READER 1
#endif
#if FM1_READER && FELUCCA_OTA
#include "ann_words.h"
#define ANN_NAME "Blueberry 0.1.1 words " ANN_WORDS_ID
#define ANN_MAX 160u
#define ANN_DATA                           /* .bss */
#include "announce.c"
_Static_assert(sizeof ann==184u,"reader low-RAM footprint");
_Static_assert((ANN_MAX+9u)/3u<=SXQ,"complete announcement fits the existing USB queue");
static struct {
    uint32_t context,control[4],message,transport,position,detail,when;
    uint8_t started,whole;
} mini_reader __attribute__((section(".pool")));
static int mini_reader_room(uint32_t bytes)
{
    uint32_t used=so_w-so_r;
    return usb.config && !usb.suspended && !sx_busy && used<=SXQ && (bytes+2u)/3u<=SXQ-used;
}
static int ann_wire_send(const uint8_t *p,uint32_t n)
{
    if(!mini_reader_room(n))return -1;
    /* Only foreground owns the SysEx writer; reserving the whole frame prevents its wait loop. */
    return ota_wire_send(p,n);
}
static void mini_reader_receive(uint32_t now)
{
    const uint8_t *p;uint32_t n;
    if(!ota_frame_get(&p,&n) || n<3 || p[0]!=ANN_H0 || p[1]!=ANN_H1 || p[2]!=ANN_H2)return;
    if((n==5 && p[3]==ANN_HELLO && p[4]==ANN_VER) ||
       (n==4 && (p[3]==ANN_BYE || p[3]==ANN_WHERE)))ann_frame(p,n,now);
    ota_frame_done(); /* Malformed reader commands never reach OTA/editor handlers. */
}
static char *mini_reader_text(void) { return (char *)cv_px; }
static void mini_reader_add(const char *s)
{
    char *text=mini_reader_text();uint32_t n=(uint32_t)str_len(text);
    if(s)str_cpy(text+n,s,ANN_MAX+1u-n);
}
static void mini_reader_number(int32_t n)
{
    char number[16];fmt_int(number,n);mini_reader_add(number);
}
static uint32_t mini_reader_hash(const char *text)
{
    uint32_t hash=2166136261u;while(*text)hash=(hash^(uint8_t)*text++)*16777619u;return hash;
}
static void mini_reader_position(void)
{
    mini_reader_add(song.playing?"Playing section ":"Section ");
    char section[2]={(char)('A'+mini_section),0};mini_reader_add(section);
    if(mini_seq_edit || mini_mute_edit){section[0]=(char)('A'+mini_edit_section);mini_reader_add(". Editing section ");mini_reader_add(section);}
    if(mini_section_req>=0){section[0]=(char)('A'+mini_section_req);mini_reader_add(". Queued section ");mini_reader_add(section);
        if(mini_bar_req){mini_reader_add(" bar ");mini_reader_number(mini_bar_req);}}
    if(mini_mute_edit) {
        mini_reader_add(". Muted tracks ");unsigned muted=0;
        for(unsigned t=0;t<NTRK;t++)if(trk[t].p[P_MUTE]){if(muted++)mini_reader_add(", ");mini_reader_number(t+1);}
        if(!muted)mini_reader_add("none");
    }
}
static void mini_reader_context(void)
{
    mini_reader_add(MINI_PAGES[ui.page].name);mini_reader_add(". Track ");mini_reader_number(song.sel+1);
    if(ui.page==MP_SETTINGS){mini_reader_add(". ");mini_reader_add(MINI_SETTING_PAGES[mini_setting].name);}
    else if(ui.page!=MP_SAVE){mini_reader_add(". ");mini_reader_add(MINI_ENGINE_LABELS[mini_track_category(TSEL)]);mini_reader_add(". ");mini_reader_add(mini_preset_name(TSEL));}
    mini_reader_add(song.playing?". Playing":". Stopped");if(song.rec)mini_reader_add(". Recording");
}
static void mini_reader_detail(void)
{
    if(mini_clear_active) {
        mini_reader_add("Clear notes and locks. Section ");if(mini_clear_section<MINI_SECTIONS)mini_reader_number(mini_clear_section+1);else mini_reader_add("all");
        mini_reader_add(". Bar ");if(mini_clear_bar)mini_reader_number(mini_clear_bar);else mini_reader_add("all");
        mini_reader_add(". Track ");if(mini_clear_track<NTRK)mini_reader_number(mini_clear_track+1);else mini_reader_add("all");
        mini_reader_add(". Section and bar keys select. Octave up confirms. Octave down cancels.");return;
    }
    if(mini_random_pending){mini_reader_add("Randomise sound. Keep holding edit to confirm. Release to cancel.");return;}
    if(ui.page==MP_SAVE) {
        static const char *const names[]={"Project menu","Save project","Load project","Manage project","Save project","Rename","Overwrite project?","Unsaved changes","Delete project?","Project error","Save preset slot","Preset name","Overwrite user preset?","New project. Save changes?","Manage projects","Create new project?"};
        uint32_t mode=project_ui.mode;mini_reader_add(names[mode<NELEM(names)?mode:0]);mini_reader_add(". ");
        if(mode==PJ_ERROR){mini_reader_add("Operation failed. Error ");mini_reader_number(project_ui.error);}
        else if(mode==PJ_LOAD||mode==PJ_MANAGE) {
            mini_project_label_t label;
            if(!project_ui.info.count)mini_reader_add("No saved projects");
            else if(!mini_projects_label(project_ui.index,&label)){mini_reader_add(label.name);mini_reader_add(". ");mini_reader_number(project_ui.index+1);mini_reader_add(" of ");mini_reader_number(project_ui.info.count);}
        } else if(mode==PJ_MENU||mode==PJ_ACTION){
            if(mode==PJ_ACTION){mini_reader_add(project_ui.target.name);mini_reader_add(". ");}
            mini_reader_add(mode==PJ_MENU?(const char *const[]){"Save","Load","Save preset","New project","Manage projects"}[project_ui.index%5]:(const char *const[]){"Rename","Delete"}[project_ui.index%2]);
            mini_reader_add(". ");mini_reader_number(project_ui.index+1);mini_reader_add(mode==PJ_MENU?" of 5":" of 2");}
        else if(mode==PJ_NEW||mode==PJ_UNSAVED){
            mini_reader_add((const char *const[]){"Save first",mode==PJ_NEW?"Discard and new":"Discard and load","Cancel"}[project_ui.index%3]);
            mini_reader_add(". ");mini_reader_number(project_ui.index+1);mini_reader_add(" of 3");}
        else if(mode==PJ_USER_SLOT){
            mini_reader_add("Slot ");mini_reader_number(project_ui.index+1);mini_reader_add(" of 16. ");
            mini_reader_add(mini_user_labels[project_ui.index].name[0]?mini_user_labels[project_ui.index].name:"Empty");
            mini_reader_add(". Saving stops playback");
        }
        else if(mode==PJ_USER_OVERWRITE){mini_reader_add(mini_user_labels[project_ui.user_slot].name);mini_reader_add(". Cannot be undone");}
        else if(mode==PJ_RENAME||mode==PJ_SAVE_NAME||mode==PJ_USER_NAME){mini_reader_add(project_ui.name);mini_reader_add(". Character ");mini_reader_number(project_ui.cursor+1);}
        else if(mode==PJ_OVERWRITE)mini_reader_add(project_ui.info.name);
        else if(mode!=PJ_CONFIRM_NEW)mini_reader_add(project_ui.target.name);
        mini_reader_add(". Octave up confirms. Octave down goes back.");return;
    }
    if(ui.page==MP_SETTINGS && MINI_GRAND_PAGE(mini_setting)) {
        mini_reader_add("Polyphony test, all tracks. Timing misses ");mini_reader_number((int32_t)grand_diag.misses);
        mini_reader_add(". Knob two resets while quiet.");return;
    }
    if(ui.page==MP_SCOPES){mini_reader_add("Scope horizontal ");mini_reader_number(mini_scope_horizontal);mini_reader_add(". Vertical ");mini_reader_number(mini_scope_vertical);return;}
    if(ui.page==MP_SEQ && mini_action==MA_COPY) {
        mini_reader_add("Copy. ");
        if(mini_source>=0){char name[16];mini_edit_name(name,mini_source);mini_reader_add(name);mini_reader_add(" selected. To: tap destination key. Octave down cancels.");}
        else mini_reader_add("Tap the key to copy, then the key to copy it to.");return;
    }
    if(ui.page==MP_SEQ){mini_reader_add((const char *const[]){"Edit bars","Add bar","Delete bar","Copy","Clear","Move section"}[mini_action]);mini_reader_add(". ");mini_reader_number(ms.bars[mini_edit_section]);mini_reader_add(" bars. Enabled bars ");
        unsigned n=0;for(unsigned bar=0;bar<MINI_BARS;bar++)if(mini_bar_enabled(mini_edit_section,bar)){if(n++)mini_reader_add(", ");mini_reader_number(bar+1);}
        mini_reader_add(". Octave up doubles. Octave down halves.");return;}
    mini_reader_position();
}
static int mini_reader_control(unsigned k)
{
    int16_t *value=0;const param_desc_t *d=0;char label[24],formatted[32];const char *unit=0;
    if(ui.page==MP_SETTINGS) {
        if(MINI_GRAND_PAGE(mini_setting))return 0;
        unsigned index=mini_setting_at(mini_setting,k);if(index>=NELEM(MINI_SETTINGS))return 0;
        mini_reader_add(mini_setting_name(index,label));mini_reader_add(" ");mini_reader_add(mini_setting_text(index,formatted));return 1;
    }
    if(ui.page==MP_SAVE || ui.page==MP_SEQ || ui.page==MP_SCOPES)return 0;
    if(ui.page==MP_SEL){unsigned t=mini_meter_bank+k;mini_reader_add("Track ");mini_reader_number(t+1);mini_reader_add(" volume ");mini_reader_number(control_all_shown(t,P_LEVEL,trk[t].p[P_LEVEL])*100/127);mini_reader_add(" percent");return 1;}
    d=mini_param(k,&value);if(!d || !value || d->max<=d->min)return 0;
    int32_t id=mini_param_id(k);int16_t shown=control_all_shown(id<0?0:song.sel,mini_lock_code(id),*value);
    if(ui.page==MP_VOICE && !k && id==P_VOICE) {
        mini_reader_add("VOICE ");mini_reader_add(shown>=V_POLY && shown<=V_UNISON?d->names[shown]:"Unknown");return 1;
    }
    if(ui.page==MP_GLOBAL && k==2u)shown=(int16_t)mini_quantise_strength(song.sel);
    if(ui.page==MP_GLOBAL && k==3u && !control_all_shown(0,MINI_LOCAL_PARAMS+G_CLOCK,song.g[G_CLOCK]))shown=0;
    if(d->fmt==F_REV){int32_t r=clamp(shown,0,127);   /* KIT REV: "forward", "reverse 30 percent", "reverse" */
        if(!r)mini_reader_add("forward");else if(r==127)mini_reader_add("reverse");else{mini_reader_add("reverse ");mini_reader_number((uint32_t)(r*100+63)/127);mini_reader_add(" percent");}
        return 1;}
    mini_reader_add(ui.page==MP_WAVES?(const char *const[]){"WAVE 1","WAVE 2","DEPTH","SPEED"}[k&3u]:d->label);mini_reader_add(" ");if(id==P_WAVE_A || id==P_WAVE_B){mini_reader_add(d->names[clamp(shown,d->min,d->max)]);return 1;}param_format(d,shown,formatted,&unit);if(formatted[0]=='.')mini_reader_add("0");mini_reader_add(formatted);
    if(unit && *unit){mini_reader_add(" ");mini_reader_add(unit);}return 1;
}
static uint32_t mini_reader_position_stamp(void)
{
    uint32_t position=mini_section | ((mini_section_req+1u)<<4) | (mini_edit_section<<8) | ((uint32_t)mini_bar_req<<24);
    if(mini_mute_edit)for(unsigned t=0;t<NTRK;t++)position|=(uint32_t)!!trk[t].p[P_MUTE]<<(16+t);
    return position;
}
static void mini_reader_tick(uint32_t now)
{
    if(!ann_on() || !usb.config || usb.suspended || now-ann.heard>ANN_GONE_MS){ann_tick(now);mini_reader.started=0;return;}
    int whole=ann_where();uint32_t context=ui.page | (song.sel<<5) | (mini_setting<<8) | (TSEL->eng_req<<12) | (TSEL->preset<<16) | (TSEL->user<<24);
    if(!mini_reader.started || whole){mini_reader.whole=1;mini_reader.started=1;}
    if(context!=mini_reader.context){
        mini_reader.context=context;
        if(!whole && mini_reader.whole!=1){
            mini_reader.whole=7;mini_reader.when=now;
            /* Replace a former page's pending knob before advancing its quiet timer. */
            lcd_sync();mini_reader_text()[0]=0;mini_reader_context();ann_later(mini_reader_text(),ANN_NOW,200,now);
        }
    }
    if(!mini_reader_room(ANN_MAX+7u))return;
    if(mini_reader.whole!=1)ann_tick(now); /* WHERE's NOW context cancels any former readout first. */
    if(mini_reader.whole==7){if(now-mini_reader.when<200u)return;mini_reader.whole=2;}
    lcd_sync();mini_reader_text()[0]=0; /* Canvas ownership returns after DMA; audio never uses it. */
    if(ui.msg_until!=mini_reader.message && (int32_t)(ui.msg_until-now)>0) {
        mini_reader.message=ui.msg_until;
        if(ui.page==MP_SEQ && mini_action==MA_COPY && mini_copy_done_target>=0 && str_eq(ui.msg,"COPIED")) {
            char name[16];mini_edit_name(name,mini_copy_done_source);mini_reader_add(name);mini_reader_add(" copied to ");
            mini_edit_name(name,mini_copy_done_target);mini_reader_add(name);
        } else mini_reader_add(ui.msg);
        ann_say(mini_reader_text(),0,ANN_NOW|ANN_KEEP);return;
    }
    uint32_t transport=song.playing | (song.rec<<1);
    if(mini_reader.transport!=transport && !mini_reader.whole){mini_reader.transport=transport;mini_reader_context();ann_say(mini_reader_text(),0,ANN_NOW);return;}
    mini_reader.transport=transport;
    if(mini_reader.whole) {
        unsigned cursor=mini_reader.whole++;
        if(cursor==1)mini_reader_context();
        else if(cursor<=5){if(!mini_reader_control(cursor-2))return;mini_reader.control[cursor-2]=mini_reader_hash(mini_reader_text());}
        else {mini_reader_detail();mini_reader.whole=0;mini_reader.detail=mini_reader_hash(mini_reader_text());mini_reader.position=mini_reader_position_stamp();}
        ann_say(mini_reader_text(),0,cursor==1?ANN_NOW:0);return;
    }
    uint32_t position=mini_reader_position_stamp();
    if(position!=mini_reader.position){mini_reader.position=position;mini_reader_position();ann_later(mini_reader_text(),0,200,now);return;}
    mini_reader_detail();uint32_t detail=mini_reader_hash(mini_reader_text());
    if(detail!=mini_reader.detail){mini_reader.detail=detail;ann_later(mini_reader_text(),ANN_NOW,200,now);return;}
    for(unsigned k=0;k<4;k++) {
        mini_reader_text()[0]=0;if(!mini_reader_control(k))continue;
        uint32_t hash=mini_reader_hash(mini_reader_text());if(hash==mini_reader.control[k])continue;
        mini_reader.control[k]=hash;ann_later(mini_reader_text(),ANN_NOW,120,now);return;
    }
}
#else
static void mini_reader_receive(uint32_t now) {(void)now;}
static void mini_reader_tick(uint32_t now) {(void)now;}
#endif
