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

int main(void)
{
    panel_init();settings_init();mini_init();
    check_position_ui(NULL);
    for(unsigned perform=0;perform<=1;perform++){
        ms.play_mode=perform;
        ms.section_change=MINI_CHANGE_INSTANT;
        mini_jump(0,0);
        mini_page(MP_SEQ);ui_draw();
        section_mark(0,C_WHITE,C_WHITE);
        mini_page(MP_SEL);mini_start();ui_draw();
        unsigned k=0;
        while(k<27 && mini_black(k)!=1)k++;
        assert(k<27);
        key(k,1);key(k,0);ui_draw();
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
    puts("PASS Song and Perform section boxes, edit-only underline and queued outline");
    return 0;
}
