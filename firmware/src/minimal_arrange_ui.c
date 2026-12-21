/* SPDX-License-Identifier: GPL-3.0-only */
static void mini_edit_name(char *text, int target)
{
    if (target >= (int)MINI_BARS) {
        str_cpy(text, "SECTION A", 16);
        text[8] = (char)('A' + target - MINI_BARS);
    } else {
        str_cpy(text, "BAR ", 16);
        fmt_int(text + 4, target + 1);
    }
}
/* All SEQ subpages share a header; movement uses the existing position strip. */
static uint8_t mini_seq_frame_invalid = 1;
static void mini_seq_frame(const char *title)
{
    static const char *previous;
    if (!mini_seq_frame_invalid && previous == title) return;
    previous = title;
    if (mini_seq_frame_invalid) {
        lcd_fill(0,36,240,136,C_BLACK);
        draw_text_box(8,36,48,&FONT_M,"SEQ",C_WHITE,0);
    } else {
        lcd_fill(0,60,240,112,C_BLACK);
    }
    draw_text_box(64,36,168,&FONT_M,title,C_HI,0);
    mini_seq_frame_invalid = 0;
}
static void mini_seq_commands(const char *minus, const char *plus)
{
    cv_begin(224,24,C_BLACK);
    cv_text(0,0,&FONT_M,minus,C_WHITE);
    cv_text(224-text_w(&FONT_M,plus),0,&FONT_M,plus,C_WHITE);
    cv_blit(8,148);
}
UI_SMALL static void __attribute__((noinline)) mini_edit_draw(uint32_t refresh)
{
    static uint32_t previous = 0xFFFFFFFFu;
    uint32_t pulse = mini_action == MA_COPY ? (fm1_ms % 1600u) / 200u : 0;
    uint32_t message=mini_action==MA_COPY && ui.msg[0] && (int32_t)(ui.msg_until-fm1_ms)>0;
    uint32_t state = mini_action | mini_edit_section << 3 | ms.bars[mini_edit_section] << 7 |
                     (uint32_t)(mini_source + 1) << 12 | pulse << 17 | message << 21;
    if (!refresh && state == previous) return;
    uint32_t old = previous;
    previous = state;
    char text[16];
    mini_seq_frame(mini_action == MA_COPY ? "COPY" : mini_action == MA_MOVE ? "SECTION MOVE" : "EDIT");
    if((old^state)&(1u<<21))lcd_fill(8,92,224,48,C_BLACK);
    if (mini_action == MA_COPY) {
        /* Two fixed rows: COPY <source> / TO <destination>; values in one column at x=68. */
        const uint16_t glow[] = {C_DIM,C_GRAY,C_HI,C_WHITE,C_WHITE,C_HI,C_GRAY,C_DIM};
        uint32_t done = message && mini_copy_done_target >= 0 && str_eq(ui.msg, "COPIED");
        char target[24];
        mini_seq_text(8,92,56,"COPY",C_GRAY);
        if (done) mini_edit_name(text,mini_copy_done_source);
        else if (mini_source >= 0) mini_edit_name(text,mini_source);
        else str_cpy(text,"TAP KEY",sizeof text);
        mini_seq_text(68,92,164,text,done || mini_source >= 0 ? C_HI : glow[pulse]);
        const char *command = done || mini_source < 0 ? "" : "- CANCEL";
        if (done) {
            mini_edit_name(target,mini_copy_done_target);
            mini_seq_text(8,120,56,"TO",C_GRAY);
            uint32_t w = text_w(&FONT_M,target), room = 68u + w + text_w(&FONT_M," COPIED") <= 232u;
            mini_seq_text(68,120,w,target,C_HI);
            /* COPIED follows the name when it fits; otherwise it moves to the command line. */
            mini_seq_text(68u + w,120,164u - w,room ? " COPIED" : "",C_WHITE);
            if (!room) command = "COPIED";
        } else if (message) {
            mini_seq_text(8,120,224,ui.msg,C_WHITE); /* another message (a refusal) takes the TO row */
        } else {
            mini_seq_text(8,120,56,"TO",C_GRAY);
            mini_seq_text(68,120,164,mini_source < 0 ? "__" : "TAP KEY",mini_source < 0 ? C_DIM : glow[pulse]);
        }
        if (refresh || ((old ^ state) & ~(7u << 17))) mini_seq_commands(command,"");
    } else if (mini_action == MA_MOVE) {
        mini_seq_text(8,76,224,"K2 SELECT",C_GRAY);
        mini_seq_text(8,108,224,"K3 MOVE",C_HI);
    } else if (mini_action == MA_TOGGLE) {
        if (mini_double_warning) mini_seq_text(8,148,224,mini_double_warning,C_WHITE);
        else mini_seq_commands("- HALF","+ DOUBLE");
    }
}
