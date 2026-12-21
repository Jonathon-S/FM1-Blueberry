/* SPDX-License-Identifier: GPL-3.0-only */
static uint8_t mini_header_invalid = 1;
static const char *mini_header_instrument(void)
{
    if(mini_user_track_slot(TSEL)>=0)return "USER";
    uint32_t category=mini_track_category(TSEL);
    return category==8u?"BASC":category==MINI_CAT_SNARE?"SNAR":MINI_ENGINE_LABELS[category];   /* 4 letters fit the header */
}
static void mini_header_field(uint32_t field,const char *text)
{
    static const uint16_t x[]={8,64,168},width[]={48,96,64};
    draw_text_box(x[field],MINI_HEADER_Y,width[field],&FONT_M,text,field==2u?C_WHITE:C_HI,field==2u?2:0);
}
static void mini_header_home(void)
{
    char preset[12];mini_preset_label(preset,mini_preset_name(TSEL));
    mini_header_field(0,mini_header_instrument());mini_header_field(1,preset);
    mini_header_field(2,MINI_PAGES[MP_HOME].name);
}
static void mini_header_draw(void)
{
    static char previous[3][12];
    char preset[12], page[4];
    mini_preset_label(preset, mini_preset_name(TSEL));
    int numbered = !str_eq(mini_page_number(), "1/1");
    str_cpy(page,control_all_held ? "ALL" : dd_selected(TSEL->eng_req,(uint32_t)TSEL->p[P_E7]) && (ui.page==MP_SOUND1 || ui.page==MP_VOICE) ? (ui.page==MP_SOUND1?"ED1":"ED2") : numbered || ui.page == MP_ARP ? MINI_PAGES[ui.page].name : "",sizeof page);
    const char *text[] = {mini_header_instrument(), preset,
                         page};
    for (uint32_t field = 0; field < 3u; field++) {
        if (!mini_header_invalid && str_eq(previous[field],text[field])) continue;
        str_cpy(previous[field],text[field],sizeof previous[field]);
        mini_header_field(field,text[field]);
    }
    mini_header_invalid = 0;
}
