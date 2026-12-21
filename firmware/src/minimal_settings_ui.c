/* SPDX-License-Identifier: GPL-3.0-only */
static void mini_settings_draw(void)
{
    static uint8_t previous_page = 255, previous_track = 255, previous_value[4];
    int frame = mini_settings_frame_invalid || previous_page != mini_setting || previous_track != song.sel;
    char number[16];
    uint32_t position=0,total=0;
    for(uint32_t page=0;page<NELEM(MINI_SETTING_PAGES);page++)if(mini_setting_visible(page)) {
        total++;if(page<=mini_setting)position++;
    }
    fmt_int(number,position);
    str_cpy(number+str_len(number),"/",sizeof number-str_len(number));
    fmt_int(number+str_len(number),total);
    if (MINI_GRAND_PAGE(mini_setting)) {
        mini_grand_draw(number,frame);
    } else {
        if (MINI_GRAND_PAGE(previous_page) && !mini_settings_frame_invalid)
            lcd_fill(0,0,240,37,C_BLACK);
        if (frame || MINI_GRAND_PAGE(previous_page))
            draw_text_box(8,MINI_TITLE_Y,160,&FONT_C,MINI_SETTING_PAGES[mini_setting].name,C_GRAY,0);
        if (frame) {
            draw_text_box(176,MINI_TITLE_META_Y,56,&FONT_C,number,C_GRAY,2);
            lcd_fill(0,37,240,203,C_BLACK);
            lcd_fill(8,37,224,1,C_LINE);
        }
        for (uint32_t row = 0; row < 4u; row++) {
            uint32_t index = mini_setting_at(mini_setting,row), y = 46u+row*46u;
            if (index >= NELEM(MINI_SETTINGS)) continue;
            uint8_t value = mini_setting_value(index);
            if (frame) {
                char label[24];
                const char *name = mini_setting_name(index,label);
                uint32_t name_y = y + (text_w(&FONT_C,name) <= MINI_SETTING_LABEL_W ? 12u : 3u);
                mini_text_wrap(MINI_SETTING_LEFT,name_y,MINI_SETTING_LABEL_W,&FONT_C,name,C_WHITE,2);
                if (row < 3u && mini_setting_at(mini_setting,row+1u) < NELEM(MINI_SETTINGS)) {
                    cv_begin(224,1,C_BLACK);
                    for (uint32_t x = 0; x < 224u; x++) {
                        uint32_t edge = x < 112u ? x : 223u-x;
                        cv_pset(x,0,rgb565_over(C_LINE,edge < 32u ? edge : 32u,32u));
                    }
                    cv_blit(8,y+45u);
                }
            }
            if (frame || value != previous_value[row]) {
                char formatted[32];
                draw_text_box(MINI_SETTING_VALUE_X,y+12u,MINI_SETTING_VALUE_W,&FONT_C,mini_setting_display_text(index,formatted),C_HI,2);
            }
            previous_value[row] = value;
        }
    }
    previous_page = mini_setting;
    previous_track = song.sel;
    mini_settings_frame_invalid = 0;
}
