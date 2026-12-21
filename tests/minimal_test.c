/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <pthread.h>
#ifndef MINI_VEL_NEW_PROJECT
#define MINI_VEL_NEW_PROJECT 0   /* fixtures start with GLOBAL2 VEL OFF; minimal_velocity_test keeps the firmware default */
#endif
#define __attribute__(x)
#define memset felucca_memset
#define memcpy felucca_memcpy
#define memcmp felucca_memcmp
#include "felucca_tables.h"
#include "../firmware/src/libc.c"
#undef memset
#undef memcpy
#undef memcmp
static struct { volatile uint32_t notes, buttons, pressed, released; } fm1_in;
static volatile uint32_t fm1_remote_btn;
static void (*irq_off_hook)(void);
static void (*irq_on_hook)(void);
static void fm1_irq_off(void) { if(irq_off_hook) { void (*hook)(void)=irq_off_hook;irq_off_hook=0;hook(); } }
static void fm1_irq_on(void) { if(irq_on_hook) { void (*hook)(void)=irq_on_hook;irq_on_hook=0;hook(); } }
#include "../firmware/src/minimal_touch.h"
#include "../firmware/src/core.h"
#include "../firmware/src/minimal_song.h"
#include "../firmware/src/cpu1.h"
#include "cpu1_host.c"
#define cpu1_timeouts (cpu1_host_timeouts())
#include "../firmware/src/engines.c"
#include "../firmware/src/drums.c"
#include "../firmware/src/params.c"
#include "../firmware/src/voice.c"
#include "../firmware/src/fx.c"
static void fm1_delay_ms(uint32_t ms) {fm1_ms+=ms;}
#define USYNC_PADS 1   /* USB SYNC's pads (usb_sync.c): 1 GPIO, 0 back to USB; D+ / D- read high */
static uint32_t usync_mock_pads, usync_mock_low, usync_mock_in = 3u;
#define usync_pads_io() (usync_mock_pads = 1u)
#define usync_pads_drive(low) (usync_mock_low = (low))
#define usync_pads_read() usync_mock_in
#define usync_pads_off() (usync_mock_pads = 0u)
#include "../firmware/src/usb.c"
#include "../firmware/hal/fm1_uart.h"
#define FM1_TICKS_PER_US 24u
static uint32_t uart_ticks, uart_count, uart_wr, uart_stops;
static uint32_t fm1_ticks(void) { return uart_ticks; }
static void mock_uart_init(volatile uint8_t *ring, uint32_t len) { (void)ring; (void)len; uart_count=uart_wr=0; }
static uint32_t mock_uart_take(void) { uint32_t n=uart_count;uart_count=0;return n; }
#define fm1_uart1_midi_init mock_uart_init
#define fm1_uart1_rx_start mock_uart_init
#define fm1_uart1_rx_stop() (uart_stops++)
#define fm1_uart1_rx_take mock_uart_take
#include "../firmware/src/midi_uart.c"
static uint16_t screen[240*240];
static uint32_t position_clears;
static uint32_t lcd_pixels, dial_blits[4];
static void (*lcd_blit_hook)(uint32_t x,uint32_t y,uint32_t w,uint32_t h);
static void (*lcd_fill_hook)(uint32_t x,uint32_t y,uint32_t w,uint32_t h,uint16_t c);
static void lcd_sync(void) {}
static void lcd_fill(uint32_t x,uint32_t y,uint32_t w,uint32_t h,uint16_t c) {
    assert(x+w<=240 && y+h<=240);
    lcd_pixels+=w*h;
    if(y<=176 && y+h>176)position_clears++;
    for(uint32_t r=y;r<y+h;r++) for(uint32_t col=x;col<x+w;col++) screen[r*240+col]=(uint16_t)((c>>8)|(c<<8));
    if(lcd_fill_hook)lcd_fill_hook(x,y,w,h,c);
}
static void lcd_blit(uint32_t x,uint32_t y,uint32_t w,uint32_t h,const uint16_t *p) {
    assert(x+w<=240 && y+h<=240);
    lcd_pixels+=w*h;
    if(y==104 && w==60)dial_blits[x/60]++;
    for(uint32_t r=0;r<h;r++) for(uint32_t c=0;c<w;c++) screen[(y+r)*240+x+c]=p[r*w+c];
    if(lcd_blit_hook)lcd_blit_hook(x,y,w,h);
}
#define GFX_TEST 1
#include "../firmware/src/gfx.c"
static int32_t enc[7];
static int32_t fm1_enc_take(uint32_t i) {int32_t v=enc[i];enc[i]=0;return v;}
/* Store the host LED mock by logical key id; the emulator checks the real matrix. */
#define FM1_NCOL 41
#define FM1_NKEY 41
static uint8_t fm1_led[FM1_NCOL];
static uint8_t fm1_led_bg[FM1_NCOL];
static uint16_t fm1_led_bg_ns;
static void fm1_led_buttons_bg(uint16_t ns) {
    for(uint32_t k=0;k<FM1_NCOL;k++)fm1_led_bg[k]=k<14;
    fm1_led_bg_ns=ns;
}
static uint32_t led_backlight_key, led_level_key;
static uint16_t led_backlight_ns, led_level;
static void fm1_led_button_backlight(uint32_t id,uint16_t ns) {led_backlight_key=id;led_backlight_ns=ns;}
static void fm1_led_button_level(uint32_t id,uint16_t level) {led_level_key=id;led_level=level;}
static uint32_t led_colour_key=255, led_colour_mode; /* PLAY COLOUR (the real matrix: tests/minimal_touch_hal_test.c) */
static void fm1_led_colour(uint32_t id,uint32_t mode) {led_colour_key=id;led_colour_mode=mode;}
static uint16_t led_key_floor_ns; /* the idle note-key floor (fm1_led_keys_floor) */
static void fm1_led_keys_floor(uint16_t ns) {led_key_floor_ns=ns;}
static void (*led_write_hook)(void);
static void fm1_led_key(uint32_t k,int on) {assert(k<FM1_NCOL);fm1_led[k]=(uint8_t)on;if(led_write_hook)led_write_hook();}
static void (*input_edges_hook)(void);
static uint32_t fm1_input_edges(uint32_t n) {(void)n;if(input_edges_hook)input_edges_hook();return 0;}
static uint32_t fm1_input_snapshot(uint32_t *held,uint32_t *released) {
    uint32_t p=fm1_in.pressed;if(held)*held=fm1_in.buttons;if(released)*released=fm1_in.released;
    fm1_in.pressed=fm1_in.released=0;if(input_edges_hook)input_edges_hook();return p;
}
static uint32_t fm1_input_note_edges(void) {return 0;}
static uint8_t rec_tempo,rec_count,rec_quant_off,cpu1_off;
#include "../firmware/src/panel.c"
#include "../firmware/src/minimal_seq.c"
#include "../firmware/src/minimal_ui.c"
#include "../firmware/src/minimal_init.c"
/* Backend-only reservation fixture. The app has no manual-count entry point. */
static int test_reserve_voices(uint32_t track,int32_t request)
{
    if(track>=NTRK || request<0 || (uint32_t)request>voice_instrument_max(&trk[track]))return 0;
    if(!mini_voice_accept(track,trk[track].eng_req,(uint32_t)trk[track].p[P_E7],(uint32_t)request,(uint32_t)trk[track].p[P_VOICE],1))return 0;
    voice_requests[track]=(int16_t)request;mini_voice_rebuild();return 1;
}
static int32_t audio[CTL*2];
static void block(void) {fm6_poll();mix_block(audio,CTL);fm1_ms++;}
static void render(uint32_t count) {while(count--) block();}
static void key(uint32_t k,int down) {if(down)fm1_in.notes|=1u<<k;else fm1_in.notes&=~(1u<<k);block();ui_input();}
static void button(uint32_t b,int down) {uint32_t bit=1u<<panel.btn[b];if(down){fm1_in.buttons|=bit;fm1_in.pressed|=bit;}else{fm1_in.buttons&=~bit;fm1_in.released|=bit;}ui_input();block();}
static void tap(uint32_t b) {button(b,1);button(b,0);}
static void turn(uint32_t role,int v) {enc[panel.enc[role]]=v;ui_input();block();}
static void chord(uint32_t b,uint32_t k) {button(b,1);key(k,1);key(k,0);button(b,0);}
static void seq_key(uint32_t k) {if(!mini_seq_edit)tap(B_SEQ);key(k,1);key(k,0);}
static void section_key(uint32_t k) {if(!mini_seq_edit)tap(B_SEQ);chord(B_SEQ,k);}
static void advance_step(void) {uint32_t t=mini_tick;while(mini_tick==t)block();}
static void write_ppm(const char *path) {
    FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\n240 240\n255\n");
    for(uint32_t i=0;i<240*240;i++) {uint16_t p=(screen[i]>>8)|(screen[i]<<8);unsigned char c[3]={(p>>11)*255/31,((p>>5)&63)*255/63,(p&31)*255/31};fwrite(c,1,3,f);}fclose(f);
}
static void check_position(void) {
    if((ui.page==MP_SCOPES||ui.page==MP_SAVE)&&!mini_clear_active&&!mini_clear_draw_mode)return;
    uint32_t section=mini_seq_edit?mini_edit_section:mini_section;
    for(uint32_t position=0;position<MINI_SECTIONS && !(mini_seq_edit&&mini_action==MA_MOVE);position++) {
        uint32_t i=ms.section_order[position];
        assert(screen[177*240+13+position*20]==swap16(i==mini_section && !mini_perform()?C_WHITE:C_BLACK));
        assert(screen[198*240+13+position*20]==swap16((mini_seq_edit || mini_mute_edit) && i==mini_edit_section && !(mini_perform() && i==mini_section)?C_HI:i==mini_section?C_WHITE:C_BLACK));
        if(i!=mini_section) {
            uint32_t lit=0;
            for(uint32_t y=176;y<198;y++)for(uint32_t x=14+position*20;x<26+position*20;x++) {
                uint16_t pixel=screen[y*240+x];
                if(pixel!=swap16(C_BLACK)){assert(pixel==swap16(mini_perform() || ms.enabled[i]?C_HI:C_LINE));lit++;}
            }
            assert(lit>0);
        }
    }
    for(uint32_t i=0;i<MINI_BARS;i++) {
        uint32_t x=2+(i%8)*30,y=208+(i/8)*12;
        int current=i==mini_bar && section==mini_section;
        for(uint32_t r=0;r<8;r++)for(uint32_t c=0;c<26;c++) {
            uint16_t colour= r>=4 ? C_BLACK : current ? C_WHITE : mini_bar_enabled(section,i)?C_HI:C_LINE;
            assert(screen[(y+r)*240+x+c]==swap16(colour));
        }
        assert(screen[y*240+x-1]==swap16(C_BLACK) && screen[y*240+x+26]==swap16(C_BLACK));
    }
    if(!(ms.quantise&1)) {   /* QUANTISE off: one continuous 4px line (step-box height), 2px white playhead */
        uint32_t head=0;
        for(uint32_t x=2;x<238 && !head;x++)if(screen[233*240+x]==swap16(C_WHITE))head=x;
        assert(head);
        for(uint32_t x=0;x<240;x++)for(uint32_t r=232;r<237;r++) {
            int line=r<236, cap=x>=head&&x<head+2u&&r<236;
            uint16_t want=cap?C_WHITE:!line||x<2||x>=238?C_BLACK:x<head?C_HI:C_LINE;
            assert(screen[r*240+x]==swap16(want));
        }
        uint32_t start=2+mini_step*16u*236u/256u,end=2+(mini_step*16u+15u)*236u/256u;
        assert(head>=(start>236?236:start) && head<=(end>236?236:end));
        return;
    }
    for(uint32_t i=0;i<16;i++) {
        uint32_t x=2+i*15;
        uint16_t colour=swap16(i==mini_step?C_WHITE:i<mini_step?C_HI:C_LINE);
        for(uint32_t r=232;r<236;r++)for(uint32_t c=0;c<11;c++)assert(screen[r*240+x+c]==colour);
        assert(screen[236*240+x]==swap16(C_BLACK));
        assert(screen[232*240+x-1]==swap16(C_BLACK) && screen[232*240+x+11]==swap16(C_BLACK));
    }
}
static int notice_blank(void) {
    if(ui.page==MP_SETTINGS||ui.page==MP_SCOPES||ui.page==MP_SAVE||(ui.page==MP_SEQ&&mini_action==MA_MOVE))return 1;
    for(uint32_t i=172*240;i<176*240;i++)if(screen[i]!=swap16(C_BLACK))return 0;
    return 1;
}
static uint32_t setting_knob(uint32_t index) {
    for(uint32_t page=0;page<NELEM(MINI_SETTING_PAGES);page++)
        for(uint32_t row=0;row<4;row++) {
            /* The GLOBAL page's second row shows RATIO or ATTACK, whichever is off the COMP page. */
            if(index==MSET_COMP_ATTACK && MINI_SETTING_PAGES[page].setting[row]==MSET_COMP_RATIO)ms.comp_knob=0;
            else if(index==MSET_COMP_RATIO && MINI_SETTING_PAGES[page].setting[row]==MSET_COMP_RATIO)ms.comp_knob=1;
            if(index==MSET_SWITCH && ms.play_mode!=1){ms.play_mode=1;mini_settings_frame_invalid=1;}   /* SECTION CHANGE shows in PERFORM only */
            if((index==MSET_START_PRESET || index==MSET_PRESET_ORDER) && MINI_SETTING_PAGES[page].setting[row]==index && !mini_startup_value(MSET_START_CATEGORY)) {
                for(uint32_t t=0;t<NTRK;t++)if(mini_startup_track>=NTRK || t==mini_startup_track)ms.startup_category[t]=1u+ENGI_BASS;   /* RANDOM hides them */
                mini_settings_frame_invalid=1;
            }
            if(mini_setting_at(page,row)==index){mini_setting=(uint8_t)page;return EN_K1+row;}
        }
    assert(0);return EN_K1;
}
static void check_settings_screen(void) {
    if(mini_setting==MINI_GRAND_DIAGNOSTIC_PAGE)return;


    uint32_t ink[2]={0};
    for(uint32_t y=0;y<240;y++)for(uint32_t x=0;x<240;x++) {
        if(screen[y*240+x]==swap16(C_BLACK))continue;
        int region=x>=8&&x<168&&y>=8&&y<32?0:
                   x>=176&&x<232&&y>=14&&y<34?1:
                   x>=8&&x<232&&y==37?2:-1;
        if(y>=46&&y<230&&x>=8&&x<232) {
            uint32_t row=(y-46)/46, local=(y-46)%46;
            assert(mini_setting_at(mini_setting,row)<NELEM(MINI_SETTINGS));
            uint32_t index=mini_setting_at(mini_setting,row);
            int divider=local==45&&row<3&&mini_setting_at(mini_setting,row+1)<NELEM(MINI_SETTINGS);
            assert(divider||(x<MINI_SETTING_LEFT+MINI_SETTING_LABEL_W&&local>=3&&local<43)||(x>=MINI_SETTING_VALUE_X&&local>=12&&local<32));
            region=2;
        }
        assert(region>=0);if(region<2)ink[region]++;
    }
    assert(ink[0]&&ink[1]);
    for(uint32_t row=0;row<4;row++) {
        uint32_t name=0,value=0,y=46+row*46;
        for(uint32_t dy=0;dy<46;dy++)for(uint32_t x=8;x<232;x++)
            if(screen[(y+dy)*240+x]!=swap16(C_BLACK)) {if(x<MINI_SETTING_VALUE_X)name++;else value++;}
        if(mini_setting_at(mini_setting,row)<NELEM(MINI_SETTINGS))assert(name&&value);
        else assert(!name&&!value);
    }
}
static void check_settings_ui(void) {
    uint16_t previous[240*240], counters[NELEM(MINI_SETTING_PAGES)][56*20];
    go_home();ui_draw();check_position();
    mini_setting=0;mini_page(MP_SETTINGS);ui_draw();check_settings_screen();
    memcpy(previous,screen,sizeof previous);
    uint8_t track=song.sel;
    song.rec=1;mini_step=7;
    trk_note_on(TSEL,60,100);ui_draw();check_settings_screen();
    assert(!memcmp(previous,screen,sizeof previous));
    trk_note_off(TSEL,60);song.rec=0;mini_step=0;
    turn(EN_SELECT,-1);assert(mini_setting==NELEM(MINI_SETTING_PAGES)-1);
    turn(EN_SELECT,1);assert(mini_setting==0);
    uint64_t seen=0;
    for(uint32_t i=0;i<NELEM(MINI_SETTING_PAGES);i++) {
        turn(EN_SELECT,1);ui_draw();check_settings_screen();
        assert(mini_setting==(i+1)%NELEM(MINI_SETTING_PAGES)&&song.sel==track);
        for(uint32_t y=0;y<20;y++)memcpy(counters[i]+y*56,screen+(14+y)*240+176,56*2);
        for(uint32_t prior=0;prior<i;prior++)assert(memcmp(counters[prior],counters[i],sizeof counters[i]));
        for(uint32_t row=0;row<4;row++) {
            uint32_t index=MINI_SETTING_PAGES[mini_setting].setting[row];
            if(index>=NELEM(MINI_SETTINGS))continue;
            assert(!(seen&(1ull<<index)));seen|=1ull<<index;

            /* SECTION CHANGE shows in PERFORM only: walk it there, then return to the saved PLAY MODE. */
            uint8_t play_mode=ms.play_mode;
            if(index==MSET_SWITCH){ms.play_mode=1;mini_settings_frame_invalid=1;ui.force=1;ui_draw();}
            uint8_t category=ms.startup_category[mini_startup_track];
            if(index==MSET_START_PRESET || index==MSET_PRESET_ORDER){ms.startup_category[mini_startup_track]=1u+ENGI_BASS;mini_settings_frame_invalid=1;ui.force=1;ui_draw();}   /* RANDOM offers no presets and hides both rows */
            uint8_t comp_knob=ms.comp_knob;   /* row 4 of SOUND is RATIO only while COMP KNOB is ATTACK; ATTACK itself: minimal_settings_cleanup_test */
            if(index==MSET_COMP_RATIO){ms.comp_knob=1;seen|=1ull<<MSET_COMP_ATTACK;mini_settings_frame_invalid=1;ui.force=1;ui_draw();}
            uint32_t knob=row;for(uint32_t k=0;k<4;k++)if(mini_setting_at(mini_setting,k)==index)knob=k;   /* a hidden row above moves it up */
            uint32_t value_y=46+knob*46;
            uint8_t original=mini_setting_value(index);
            turn(EN_K1+knob,MINI_SETTINGS[index].first-original);ui_draw();
            memcpy(previous,screen,sizeof previous);
            turn(EN_K1+knob,1);ui_draw();check_settings_screen();
            assert(index==MSET_START_CATEGORY?mini_setting_value(index)!=MINI_SETTINGS[index].first:mini_setting_value(index)==MINI_SETTINGS[index].first+1);   /* ALGORITHM steps alphabetically */
            assert(memcmp(previous+value_y*240,screen+value_y*240,240*46*sizeof(uint16_t)));
            if (MINI_SETTINGS[index].value != &ms.colour_scheme && index!=MSET_START_TRACK && index!=MSET_PLAY_MODE && index!=MSET_COMP_KNOB && index!=MSET_START_CATEGORY) {   /* these show, hide or swap rows below */
                assert(!memcmp(previous,screen,value_y*240*sizeof(uint16_t)));
                assert(!memcmp(previous+(value_y+46)*240,screen+(value_y+46)*240,(240-value_y-46)*240*sizeof(uint16_t)));
            }
            turn(EN_K1+knob,-199);assert(mini_setting_value(index)==MINI_SETTINGS[index].first);
            turn(EN_K1+knob,199);assert(index==MSET_START_CATEGORY || mini_setting_value(index)==MINI_SETTINGS[index].first+mini_setting_count(index)-1);
            turn(EN_K1+knob,original-mini_setting_value(index));
            if(index==MSET_START_PRESET || index==MSET_PRESET_ORDER){ms.startup_category[mini_startup_track]=category;mini_settings_frame_invalid=1;ui.force=1;}
            if(index==MSET_SWITCH){ms.play_mode=play_mode;mini_settings_frame_invalid=1;ui.force=1;}
            if(index==MSET_COMP_RATIO){ms.comp_knob=comp_knob;mini_settings_frame_invalid=1;ui.force=1;}
            ui_draw();
        }
        memcpy(previous,screen,sizeof previous);
        for(uint32_t row=0;row<4;row++)if(MINI_SETTING_PAGES[mini_setting].setting[row]>=NELEM(MINI_SETTINGS)) {
            uint32_t revision=mini_revision;turn(EN_K1+row,1);turn(EN_K1+row,-1);ui_draw();
            assert(mini_revision==revision&&!memcmp(previous,screen,sizeof previous));
        }
    }
    assert(seen==((1ull<<NELEM(MINI_SETTINGS))-1));
    tap(B_HOME);ui_draw();check_position();
    assert(screen[2*240+3]==swap16(C_WHITE));
    turn(EN_SELECT,1);assert(song.sel==(track+1)%NTRK);turn(EN_SELECT,-1);
    puts("PASS: four-row Settings pages, SELECT wrap, independent bounded knobs, blank unused knobs and restored HOME");
}
static void check_position_ui(const char *worst_case_path) {
    memset(ms.enabled,1,sizeof ms.enabled);
    mini_section=10;mini_bar=15;mini_step=14;ms.bars[10]=16;
    go_home();ui_draw();check_position();
    if(worst_case_path)write_ppm(worst_case_path);
    uint32_t clears=position_clears;
    mini_step=15;ui_draw();check_position();assert(position_clears==clears);
    /* Performance pages retain the marks across both sides of a bar boundary. */
    for(uint32_t page=0;page<MP_COUNT;page++) {
        if(page==MP_SETTINGS)continue;
        mini_page(page);
        for(uint32_t step=0;step<16;step++) {mini_step=(uint8_t)step;ui_draw();check_position();}
        mini_bar=0;mini_step=0;ui_draw();check_position();
        mini_bar=15;
    }
    mini_page(MP_HOME);
    for(uint32_t section=0;section<MINI_SECTIONS;section++) {
        mini_section=(uint8_t)section;mini_bar=0;mini_step=0;ms.bars[section]=1;
        ui_draw();check_position();
    }
    for(uint32_t bar=0;bar<MINI_BARS;bar++) {
        ms.bars[10]=(uint8_t)(bar+1);mini_bar=(uint8_t)bar;
        ui_draw();check_position();
    }
    /* Automatic notifications and page hints never occupy the status strip. */
    ui_message("SONG MEMORY FULL");ui_draw();check_position();assert(notice_blank());
    fm1_ms+=2001;ui_draw();check_position();assert(notice_blank());
    for(uint32_t page=0;page<MP_COUNT;page++){
        mini_page(page);ui_message("AUTOMATIC STATUS");ui_draw();assert(notice_blank());
    }
    mini_page(MP_SAVE);ui_draw();
    uint16_t saved_text[240*16];memcpy(saved_text,screen+48*240,sizeof saved_text);
    mini_project_enter(PJ_LOAD);ui_draw();assert(notice_blank());
    assert(memcmp(saved_text,screen+48*240,sizeof saved_text));
    mini_project_enter(PJ_MENU);
    go_home();ui_draw();assert(notice_blank());mini_save_failed=0;
    mini_section_req=2;fm1_ms=(fm1_ms/800+1)*800+400;ui.force=1;ui_draw();check_position();
    assert(screen[176*240+52]==swap16(C_HI));
    fm1_ms+=400;ui_draw();check_position();assert(screen[176*240+52]==swap16(C_HI));
    mini_section_req=-1;mini_loop=2;mini_lo=2;mini_hi=4;ui.force=1;ui_draw();
    for(uint32_t bar=0;bar<8;bar++)assert(screen[214*240+2+bar*30]==swap16(bar>=2&&bar<=4?C_REC:C_BLACK));
    mini_loop=0;mini_section=mini_bar=mini_step=0;
    memset(ms.enabled,0,sizeof ms.enabled);ms.enabled[0]=1;
    for(uint32_t i=0;i<MINI_SECTIONS;i++)ms.bars[i]=1;
    go_home();ui_draw();check_position();
    puts("PASS: symmetric position grid on every performance page, all sections/bars/steps, notices, queued sections and loop markers");
}
static void check_seq_screen(void) {
    uint32_t ink[6]={0};
    for(uint32_t y=36;y<172;y++)for(uint32_t x=0;x<240;x++) {
        if(screen[y*240+x]==swap16(C_BLACK))continue;
        int region=y>=36&&y<60?(x>=8&&x<56?0:x>=64&&x<232?1:-1):
                   mini_action==MA_MOVE&&!mini_clear_active?(y>=76&&y<100?2:y>=108&&y<132?3:-1):
                   y>=64&&y<88?2:y>=92&&y<116?3:y>=120&&y<144?4:y>=148&&y<172?5:-1;
        if(!(region>=0&&x>=8&&x<232))fprintf(stderr,"Unexpected SEQ ink x=%u y=%u page=%u action=%u clear=%u\n",x,y,ui.page,mini_action,mini_clear_active);
        assert(region>=0&&x>=8&&x<232);ink[region]++;
    }
    assert(ink[0]&&ink[1]);
    if(mini_clear_active)assert(ink[2]&&ink[3]&&ink[4]&&ink[5]);
    /* COPY has two fixed rows, COPY <source> and TO <destination> (TO __ until a source is picked); the command row
     * (- CANCEL) shows once there is a source. */
    else if(mini_action==MA_COPY)assert(!ink[2]&&ink[3]&&ink[4]&&!!ink[5]==(mini_source>=0));
    else if(mini_action==MA_TOGGLE)assert(!ink[2]&&!ink[3]&&!ink[4]&&ink[5]);
    else assert(ink[2]&&ink[3]&&!ink[4]&&!ink[5]);
    int warning=mini_clear_active?mini_clear_warning!=0||mini_clear_done:mini_action==MA_TOGGLE&&mini_double_warning; /* a CLEAR confirmation also takes the command row */
    if(!warning&&mini_action!=MA_MOVE) {
        uint32_t left=0,right=0;
        for(uint32_t y=148;y<172;y++)for(uint32_t x=0;x<240;x++) {
            if(screen[y*240+x]==swap16(C_BLACK))continue;
            assert((x>=8&&x<112)||(x>=128&&x<232));
            if(x<112)left++;else right++;
        }
        assert(!!left==(!mini_clear_active&&((mini_action==MA_COPY&&mini_source>=0)||mini_action==MA_TOGGLE)));
        assert(!!right==(mini_clear_active||mini_action==MA_TOGGLE));
        const char *plus=mini_clear_active?"+ CLEAR":mini_action==MA_TOGGLE?"+ DOUBLE":"";
        for(uint32_t y=148;y<172;y++)for(uint32_t x=128;x<232u-text_w(&FONT_M,plus);x++)
            assert(screen[y*240+x]==swap16(C_BLACK));
    }
}
static void check_header_row(void) {
    if(ui.page==MP_SEL||ui.page==MP_SAVE||ui.page==MP_SCOPES)return;
    if(ui.page==MP_SETTINGS){check_settings_screen();return;}
    if(ui.page==MP_SEQ){check_seq_screen();return;}
    static const uint16_t fields[4][2]={{8,56},{64,160},{168,232},{232,240}};
    static const uint16_t gaps[3][2]={{56,64},{160,168},{232,240}};
    int named=!str_eq(MINI_PAGES[ui.page].number,"1/1") || ui.page==MP_ARP;
    for(uint32_t field=0;field<4;field++){
        uint32_t ink=0;
        for(uint32_t y=36;y<60;y++)for(uint32_t x=fields[field][0];x<fields[field][1];x++)
            ink+=screen[y*240+x]!=swap16(C_BLACK);
        if(field==3||(field==2&&!named))assert(!ink);
        else assert(ink);
    }
    for(uint32_t gap=0;gap<3;gap++)for(uint32_t y=36;y<60;y++)
        for(uint32_t x=gaps[gap][0];x<gaps[gap][1];x++)assert(screen[y*240+x]==swap16(C_BLACK));
    /* Every authored preset fits the same normal24px face. */
    uint32_t category=mini_track_category(TSEL);   /* the browse category: drums by sound (minimal_controls.c) */
    const char *instrument=category==8u?"BASC":category==MINI_CAT_SNARE?"SNAR":MINI_ENGINE_LABELS[category];
    char preset[12],page[4];mini_preset_label(preset,mini_preset_name(TSEL));
    str_cpy(page,TSEL->eng_req==ENGI_DRUM && ui.page==MP_SOUND1?"ED1":TSEL->eng_req==ENGI_DRUM && ui.page==MP_VOICE?"ED2":named?MINI_PAGES[ui.page].name:"",sizeof page);
    const char *text[]={instrument,preset,page};
    for(uint32_t field=0;field<3;field++) {
        uint32_t width=fields[field][1]-fields[field][0];
        const felucca_font_t *font=&FONT_M;
        assert(text_w(font,text[field])<=(int32_t)width);
        cv_begin(width,FONT_M.h,C_BLACK);
        cv_text(field==2u?(int32_t)width-text_w(font,text[field]):0,18u-mini_font_ink_bottom(font),font,text[field],field==2u?C_WHITE:C_HI);
        for(uint32_t y=0;y<FONT_M.h;y++)for(uint32_t x=0;x<width;x++)
            if(screen[(36+y)*240+fields[field][0]+x]!=cv_px[y*width+x]){fprintf(stderr,"HEADER engine=%u preset=%u page=%u field=%u expected=%s x=%u y=%u\n",TSEL->eng_req,TSEL->preset,ui.page,field,text[field],x,y);assert(0);}
    }
    if(named) {
        char name[4];str_cpy(name,MINI_PAGES[ui.page].name,sizeof name);
        for(uint32_t y=36;y<60;y++)for(uint32_t x=168;x<232u-text_w(&FONT_M,name);x++)
            assert(screen[y*240+x]==swap16(C_BLACK));
    }
    for(uint32_t y=60;y<92;y++)for(uint32_t x=0;x<240;x++)
        if((!mini_track_scope_page(ui.page)&&!mini_master_page(ui.page))||y<60||y>=(mini_master_page(ui.page)?102:90))   /* COMP and TONE share the master scope */assert(screen[y*240+x]==swap16(C_BLACK));
}
static void check_engine_controls(void) {
    uint32_t total=0;
    for(uint32_t category=0;category<NENGINES;category++) {
        set_engine_of(TSEL,category);
        assert(ENGINES[category]->render==additive_render && mini_preset_count(category)==ENGINES[category]->npresets);
        for(uint32_t position=0;position<mini_preset_count(category);position++) {
            uint32_t pi=mini_preset_at(category,position);
            apply_preset_to(TSEL,pi);render(16);go_home();ui_draw();check_header_row();
            assert(TSEL->preset==pi && TSEL->p[P_E7]==ENGINES[category]->presets[pi].e[7]);
            assert(str_eq(mini_preset_name(TSEL),ENGINES[category]->presets[pi].name));
            const char *name=mini_preset_name(TSEL);uint32_t length=0;
            for(const char *p=name;*p;p++){assert(*p>=32 && *p<127);length++;}
            assert(length && length<=8 && text_w(&FONT_M,name)<=96);
            for(uint32_t other=0;other<pi;other++)assert(!str_eq(name,ENGINES[category]->presets[other].name));
            for(uint32_t mod=0;mod<MOD_COUNT;mod++)assert(TSEL->mod[mod]==A_PRESET_MOD[a_source_category(category)][a_source_preset(category,pi)][mod]);
            mini_page(MP_SOUND1);
            for(uint32_t slot=0;slot<4;slot++) {
                int16_t *value;const param_desc_t *d=mini_param(slot,&value);
                assert(d && value && d->max>d->min);
                int32_t id=mini_param_id(slot);int16_t shared=TSEL->p[id];
                mini_param_change(song.sel,id,64,-1);turn(EN_K1+slot,1);
                mini_param(slot,&value);assert(*value>64 || d->max<=64);

            }
            total++;
        }
    }
    assert(total==275);puts("PASS: eleven categories/275 visible presets, four dedicated drums, shared renderer, controls and saved LFO defaults");
}
int main(int argc,char **argv) {
    panel_init();settings_init();mini_init();
    assert(NTRK==8 && N_BASE_ENGINES==9 && NENGINES==11);
    assert(str_eq(MINI_ENGINE_LABELS[0],"BASS")&&str_eq(MINI_ENGINE_LABELS[1],"PADS"));
    assert(str_eq(MINI_ENGINE_LABELS[ENGI_DRUM],"KICK")&&str_eq(MINI_PAGES[MP_SEL].name,"MUTE"));   /* the category is KICK since the any-engine rename */
    assert(str_eq(MINI_ENGINE_LABELS[5],"ATMO")&&str_eq(MINI_ENGINE_LABELS[6],"CHIP"));
    char page_label[4];
    for(uint32_t page=0;page<MP_COUNT;page++){
        if(!MINI_PAGES[page].name)continue;
        str_cpy(page_label,MINI_PAGES[page].name,sizeof page_label);
        assert(str_len(page_label)==3u);
    }
    str_cpy(page_label,MINI_PAGES[MP_AMP].name,sizeof page_label);assert(str_eq(page_label,"AMP"));
    str_cpy(page_label,MINI_PAGES[MP_FX].name,sizeof page_label);assert(str_eq(page_label,"SEN"));
    str_cpy(page_label,MINI_PAGES[MP_REVERB].name,sizeof page_label);assert(str_eq(page_label,"REV"));
    str_cpy(page_label,MINI_PAGES[MP_DELAY].name,sizeof page_label);assert(str_eq(page_label,"DEL"));
    /* Signed amounts cover the whole dial, and out-of-range values clamp at the ends. */
    uint32_t lit_prev=0;
    for(int32_t v=-65;v<=64;v++) {
        cv_begin(60,64,C_BLACK);mini_knob(v,-64,63);
        uint32_t lit=0;
        for(uint32_t i=0;i<60*64;i++)lit+=cv_px[i]==swap16(C_HI);
        assert(lit>=lit_prev);
        if(v<=-64)assert(lit==0);
        lit_prev=lit;
    }
    assert(lit_prev>100);
    go_home();ui_draw();if(argc>1)write_ppm(argv[1]);
    check_settings_ui();
    if(argc>2) {
        FILE *f=fopen(argv[2],"wb");assert(f);
        for(uint32_t engine=0;engine<NENGINES;engine++) {
            set_engine_of(TSEL,engine);
            for(uint32_t page=0;page<MP_COUNT;page++) {
                if(!MINI_PAGES[page].name)continue;
                mini_page(page);ui_draw();check_header_row();
                assert(text_w(&FONT_M,MINI_PAGES[page].name)<=(page==MP_SAVE?104:72));
                for(uint32_t i=36*240;i<60*240;i++) {uint16_t p=(screen[i]>>8)|(screen[i]<<8);fwrite(&p,2,1,f);}
            }
        }
        fclose(f);set_engine_of(TSEL,0);go_home();
    }
    check_engine_controls();
    check_position_ui(argc>3?argv[3]:0);
    for(uint32_t pg=0;pg<MP_COUNT;pg++) {
        if(pg==MP_SETTINGS || !MINI_PAGES[pg].name)continue;
        mini_page(pg);
        for(uint32_t t=0;t<NTRK;t++) {
            turn(EN_SELECT,1);
            if(pg==MP_SAVE)assert(song.sel==0);
            else if(pg==MP_SEL) {assert(song.sel==0);assert(mini_meter_bank==((t+1)%2)*4);}
            else assert(song.sel==(t+1)%NTRK);
            assert(ui.page==pg);
        }
        ui_draw();
        for(uint32_t k=0;k<4;k++) {int16_t *p;const param_desc_t *d=mini_param(k,&p);if(d&&p){turn(EN_K1+k,1);assert(*p>=d->min&&*p<=d->max);}}
    }
    ms.velocity_sensitivity=MINI_VEL_NEW_PROJECT;mini_touch_settings(); /* Reset GLOBAL2 VEL exercised above. */
    go_home();song.sel=0;
    for(uint32_t e=0;e<NENGINES;e++) {
        fm1_irq_off();set_engine_of(TSEL,e);fm1_irq_on();render(12);
        assert(TSEL->eng_req==e);uint32_t n=ENGINES[e]->npresets;
        uint32_t old_preset=TSEL->preset;turn(EN_PRESET,1);assert(TSEL->eng_req==e);
        assert(TSEL->preset==mini_preset_at(e,(mini_preset_position(e,old_preset)+1u)%mini_preset_count(e)));
        key(7,1);double energy=0;for(uint32_t i=0;i<150;i++){block();for(uint32_t j=0;j<CTL*2;j++)energy+=(double)audio[j]*audio[j];}key(7,0);render(150);
        fprintf(stderr,"engine %u energy %.0f\n",e,energy);assert(energy>0);ui_draw();
    }
    set_engine_of(TSEL,0);render(12);
    TSEL->p[P_AMODE]=0;tap(B_ARP);assert(TSEL->p[P_AMODE]);tap(B_ARP);assert(!TSEL->p[P_AMODE]);
    tap(B_OCTUP);assert(mini_octave[0]==1);turn(EN_SELECT,1);assert(mini_octave[1]==0);turn(EN_SELECT,-1);assert(song.octave==1);
    ms.seq_mode=1;
    seq_key(key_of_lane(15));assert(ms.bars[0]==16 && !song.playing);
    section_key(3);assert(ms.enabled[1] && mini_section==0);
    turn(EN_K2,1);assert(mini_edit_section==1 && mini_section==0);
    seq_key(key_of_lane(3));assert(ms.bars[1]==4);
    mini_jump(1,0);mini_set_bars(4);
    button(B_PLAY,1);key(key_of_lane(3),1);key(key_of_lane(3),0);key(key_of_lane(1),1);key(key_of_lane(1),0);button(B_PLAY,0);
    assert(!song.playing && mini_loop==2 && mini_lo==1 && mini_hi==3);
    tap(B_PLAY);assert(song.playing && mini_bar==1);
    for(uint32_t i=0;i<70;i++){advance_step();assert(mini_bar>=1 && mini_bar<=3);}
    chord(B_PLAY,3);assert(song.playing && mini_loop==2);
    tap(B_PLAY);assert(!song.playing);
    mini_loop=0;mini_select_section(0);mini_set_bars(16);go_home();
    tap(B_REC);assert(song.playing && song.rec==1);
    key(7,1);advance_step();advance_step();key(7,0);assert(mini_used==1 && ms.event[0].gate==2);
    tap(B_PLAY);assert(!song.playing && !song.rec);
    tap(B_PLAY);assert(song.playing);assert(mini_seq_has(0,ms.event[0].note));advance_step();advance_step();assert(!mini_seq_has(0,ms.event[0].note));
    tap(B_PLAY);assert(!song.playing);
    /* A key released after selecting another track still releases its owner. */
    key(7,1);turn(EN_SELECT,1);key(7,0);assert(trk[0].nheld==0 && trk[1].nheld==0);
    for(uint32_t t=0;t<NTRK;t++){trk_all_off(&trk[t]);trk[t].nheld=0;}
    render(10000);
    for(uint32_t t=0;t<NTRK;t++)for(uint32_t i=0;i<NVOICE;i++)assert(!trk[t].v[i].active);
    assert(audio_quiet());
    /* A recorded note must sustain across an ordinary bar boundary. */
    song.sel=0;mini_loop=0;mini_section=0;ms.bars[0]=16;
    memset(ms.enabled,0,sizeof ms.enabled);ms.enabled[0]=1;
    memset(ms.event,0,sizeof ms.event);mini_reindex();mini_start();
    for(uint32_t i=0;i<14;i++)advance_step();
    song.rec=1;key(7,1);for(uint32_t i=0;i<4;i++)advance_step();key(7,0);
    assert(ms.event[0].gate==4 && mini_bar==1);mini_stop();mini_start();
    for(uint32_t i=0;i<14;i++)advance_step();
    assert(mini_seq_has(0,ms.event[0].note));
    advance_step();advance_step();assert(mini_bar==1 && mini_seq_has(0,ms.event[0].note));
    advance_step();advance_step();assert(!mini_seq_has(0,ms.event[0].note));
    /* Every sixteenth through the final step of bar 16 is addressable. */
    while(mini_bar!=15 || mini_step!=15)advance_step();
    ui_draw();check_position();
    song.rec=1;key(9,1);key(9,0);assert(ms.event[1].step==255);
    advance_step();assert(mini_bar==0 && mini_step==0 && mini_section==0);ui_draw();check_position();mini_stop();
    /* Outside SEL a section press switches at once; bar edits follow the new section. */
    mini_loop=0;mini_start();mini_select_section(2);mini_set_bars(8);
    assert(mini_section==2 && mini_section_req==-1 && ms.bars[2]==8 && ms.bars[0]==16);mini_stop();
    /* Arpeggios retain the fractional clock remainder across many cycles. */
    set_engine_of(&trk[0],0);render(16);trk[0].p[P_AMODE]=1;key(7,1);
    uint32_t before=trk[0].arp_idx;render(5000);assert(trk[0].arp_idx>before+10);
    key(7,0);render(16);assert(!trk[0].arp_note && !trk[0].nheld);trk[0].p[P_AMODE]=0;
    /* Kit octave belongs to the track, independently of its preset's tuning. */
    set_engine_of(&trk[0],ENGI_DRUM);render(16);apply_preset_to(&trk[0],0);render(16);
    int16_t fine=trk[0].p[P_E1];tap(B_OCTUP);assert(trk[0].p[P_E1]==fine);
    int8_t oct=mini_octave[0];apply_preset_to(&trk[0],1);render(16);assert(mini_octave[0]==oct);
    fine=trk[0].p[P_E1];tap(B_OCTDN);assert(trk[0].p[P_E1]==fine);
    /* Full storage reports failure while preserving existing events. */
    for(uint32_t i=0;i<MINI_EVENTS;i++){ms.event[i].vel=100;ms.event[i].section=0;ms.event[i].step=0;ms.event[i].track=1;ms.event[i].note=60;ms.event[i].gate=1;}
    mini_reindex();mini_section=0;mini_bar=0;mini_step=1;
    assert(mini_record(0,61,100)==MINI_NONE && mini_full && mini_used==MINI_EVENTS);
    memset(ms.event,0,sizeof ms.event);mini_reindex();mini_full=0;mini_bar=mini_step=0;
    /* Eight light tracks must actually render together. Full32 compact admission
     * and explicit denials are covered separately by additive_admission_test. */
    for(uint32_t ti=0;ti<NTRK;ti++){trk_all_off(&trk[ti]);set_engine_of(&trk[ti],6);}
    render(12000);
    for(uint32_t ti=0;ti<NTRK;ti++){
        apply_preset_to(&trk[ti],0);
        trk[ti].p[P_AON]=1;trk[ti].p[P_SUS]=127;trk[ti].p[P_REL]=20;
        trk[ti].p[P_ITYPE]=0;trk[ti].p[P_DIST]=0;
    }
    render(16);
    for(uint32_t ti=0;ti<NTRK;ti++)mini_input_on(ti,48+ti*3,100);
    double mix_energy=0;
    for(uint32_t b=0;b<200;b++){block();for(uint32_t j=0;j<CTL*2;j++){assert(audio[j]>=-32768&&audio[j]<=32768);mix_energy+=(double)audio[j]*audio[j];}}
    assert(mix_energy>0);
    for(uint32_t ti=0;ti<NTRK;ti++){
        uint32_t sounding=0;for(uint32_t v=0;v<NVOICE;v++)sounding+=trk[ti].v[v].active&&trk[ti].v[v].gate;
        assert(sounding>0);mini_input_off(ti,48+ti*3);
    }
    render(12000);assert(audio_quiet());
    mini_page(MP_HOME);ui_draw();
    printf("PASS: 8 tracks, 9 categories, all pages, fixed controls, gestures, looping, recording, release, audio\n");
    printf("sizes: tracks=%zu arena=%zu song=%zu canvas=%zu\n",sizeof trk,sizeof a_voices,sizeof ms,sizeof cv_px);
    return 0;
}
