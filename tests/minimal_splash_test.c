/* SPDX-License-Identifier: GPL-3.0-only */
#define main minimal_controls_main
#include "minimal_test.c"
#undef main
#include "../firmware/src/blueberry_splash.c"
int main(void) {
    mini_init();
    uint32_t before=fm1_ms;
    memset(screen,0xff,sizeof screen);
    sloop_splash();
    assert(fm1_ms==before);
    assert(sizeof blueberry_icon==864);
    assert(blueberry_colours[5]==RGB(93,87,169));
    uint32_t counts[8]={0};
    for(uint32_t i=0;i<48u*36u;i++) {
        uint32_t index=(blueberry_icon[i/2]>>(4-4*(i%2)))&7;
        counts[index]++;
        for(uint32_t y=0;y<2;y++)for(uint32_t x=0;x<2;x++)
            assert(screen[(64+(i/48)*2+y)*240+72+(i%48)*2+x]==swap16(blueberry_colours[index]));
    }
    for(uint32_t i=0;i<8;i++)assert(counts[i]);
    uint16_t expected[240*32];
    memcpy(expected,screen+152*240,sizeof expected);
    lcd_fill(0,152,240,32,C_BLACK);
    draw_text_box(8,152,224,&FONT_M,"Blueberry",blueberry_colours[5],1);
    assert(!memcmp(expected,screen+152*240,sizeof expected));
    for(uint32_t y=0;y<240;y++)for(uint32_t x=0;x<240;x++)
        if(!((x>=72&&x<168&&y>=64&&y<136)||(y>=152&&y<184)))
            assert(screen[y*240+x]==swap16(C_BLACK));
    assert(FONT_M.h==24 && mini_text_font("Blueberry",224)==&FONT_M);
    assert(text_w(&FONT_M,"Blueberry")<224);
    puts("Blueberry splash: 2x icon, unchanged palette, stock FONT_M, bounds and no delay PASS");
    return 0;
}
