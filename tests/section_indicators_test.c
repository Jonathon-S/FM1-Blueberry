/* SPDX-License-Identifier: GPL-3.0-only */
#define main original_suite
#include "minimal_test.c"
#undef main

static void section_mark(unsigned position,unsigned fill,unsigned line)
{
    unsigned x=13+20*position;
    assert(screen[177*240+x]==swap16(fill));
    assert(screen[198*240+x]==swap16(line));
    if(fill==C_WHITE){
        unsigned dark=0;
        for(unsigned y=178;y<198;y++)for(unsigned c=x+1;c<x+13;c++)
            dark+=screen[y*240+c]==swap16(C_BLACK);
        assert(dark); /* readable letter on the white box */
    }
}

static unsigned black_key(int section)
{
    for(unsigned k=0;k<27;k++)if(mini_black(k)==section)return k;
    abort();
}

static void sel_jump(int section)
{
    unsigned k=black_key(section);
    key(k,1);key(k,0);
}

static void check_jumps(unsigned perform)
{
    ms.play_mode=perform;
    ms.count_in=0;
    mini_setting=1;mini_page(MP_SETTINGS);
    assert(mini_setting_at(1,0)==MSET_PLAY_MODE && mini_setting_at(1,1)==MSET_SWITCH);
    assert(mini_setting_at(1,2)==MSET_MUTES && mini_setting_at(1,3)==MSET_USB_SYNC);
    ms.section_change=MINI_CHANGE_INSTANT;
    turn(EN_K2,1);ui_draw();check_settings_screen();
    assert(ms.section_change==MINI_CHANGE_BAR);
    mini_page(MP_SEL);
    ms.enabled[1]=0;
    mini_jump(0,0);
    sel_jump(1);
    assert(mini_section==perform && !ms.enabled[1] && mini_section_req<0);
    mini_start();assert(mini_section==perform);mini_stop();
    if(!perform){
        chord(B_SEQ,black_key(1));assert(ms.enabled[1]);
        chord(B_SEQ,black_key(1));assert(!ms.enabled[1]);
    }
    ms.enabled[1]=!perform;
    ms.enabled[2]=0;
    ms.bars[0]=2;
    for(unsigned timing=MINI_CHANGE_INSTANT;timing<=MINI_CHANGE_SECTION;timing++){
        mini_jump(0,0);ms.section_change=timing;mini_start();
        if(!perform){
            sel_jump(2);
            assert(!ms.enabled[2] && mini_section==0 && mini_section_req<0);
        }
        sel_jump(1);
        if(timing!=MINI_CHANGE_INSTANT){
            assert(mini_section==0 && mini_section_req==1);
            if(!perform){sel_jump(2);assert(!ms.enabled[2] && mini_section_req==1);}
            sel_jump(1);assert(mini_section_req<0);
            sel_jump(1);assert(mini_section_req==1);
            if(timing==MINI_CHANGE_SECTION){
                assert(mini_record_next_bar(0,0)==16);
                mini_next_bar();assert(!mini_section && mini_bar==1 && mini_section_req==1);
            }
            assert(mini_record_next_bar(0,mini_bar)==(1u<<8));
            mini_next_bar();
        }
        assert(mini_section==1 && mini_section_req<0 && ms.enabled[1]==!perform);
        mini_stop();
    }
    ms.bars[0]=1;
}

int main(void)
{
    panel_init();settings_init();mini_init();
    check_position_ui(NULL);
    for(unsigned perform=0;perform<=1;perform++){
        check_jumps(perform);
        ms.section_change=MINI_CHANGE_INSTANT;
        mini_jump(0,0);
        mini_page(MP_SEQ);ui_draw();
        section_mark(0,C_WHITE,C_WHITE);
        mini_page(MP_SEL);mini_start();ui_draw();
        sel_jump(1);ui_draw();
        assert(mini_section==1 && mini_section_req<0);
        section_mark(0,C_BLACK,C_BLACK);
        section_mark(1,C_WHITE,C_WHITE);
        mini_page(MP_SEQ);ui_draw();
        section_mark(1,C_WHITE,C_WHITE);
        mini_edit_section=0;ui.force=1;ui_draw();
        section_mark(0,C_BLACK,C_HI);
        section_mark(1,C_WHITE,C_WHITE);
        mini_page(MP_SEL);ui_draw();
        section_mark(0,C_BLACK,C_BLACK);
        mini_section_req=2;fm1_ms=(fm1_ms/800+1)*800;
        ui_draw();assert(screen[176*240+52]==swap16(C_HI));
        fm1_ms+=400;ui_draw();assert(screen[176*240+52]==swap16(C_BLACK));
        section_mark(1,C_WHITE,C_WHITE);
        mini_cancel_section_request();mini_stop();
    }
    puts("PASS SEL eligibility, timing, recording look-ahead and cancellation in both modes");
    puts("PASS Song and Perform section boxes, edit-only underline and queued outline");
    return 0;
}
