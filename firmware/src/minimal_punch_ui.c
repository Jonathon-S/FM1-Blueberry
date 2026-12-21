/* SPDX-License-Identifier: GPL-3.0-only */
#define MINI_FX_HOLD_MS 350u
#define MINI_FX_LABEL_X 8u
#define MINI_FX_COL_W 120u
#define MINI_FX_ROW_H 30u
static uint32_t mini_fx_since;
static uint8_t mini_fx_pending, mini_fx_was_open;
static uint32_t mini_fx_shown = 0xFFFFFFFFu;
static uint8_t mini_fx_width[PUNCH_NFX];
static void mini_punch_close(void)
{
    mini_fx_pending = mini_fx_open = 0;
    punch.hold = punch.used = 0;
    punch.req = 0;
    punch.keybit = 0;
    mini_draw_page = MP_COUNT;
    mini_position_invalid = mini_track_invalid = 1;
    ui.force = 1;
}
static int mini_punch_input(uint32_t pressed, uint32_t released)
{
    uint32_t mask = 1u << panel.btn[B_FX];
    if (pressed & mask) {
        if (!punch.hold) punch.used = 0;
        punch.hold = 1;
        mini_fx_was_open = mini_fx_open;
        mini_fx_pending = 1;
        mini_fx_since = fm1_ms;
        if (mini_clear_active || mini_rec_pending) mini_clear_close();
    }
    if (!mini_fx_pending && !mini_fx_open) return 0;
    static const uint8_t nav[] = {B_HOME,B_ENV,B_EDIT,B_LFO,B_GLO,B_SEQ,B_SCL,B_SAVE,B_ARP};
    if (mini_fx_open && !mini_fx_pending) for (uint32_t i = 0; i < NELEM(nav); i++)
        if (pressed & (1u << panel.btn[nav[i]])) { mini_punch_close(); return 0; }
    /* PLAY, REC and OCT-/OCT+ keep working over the punch-in overlay; they never close it. */
    uint32_t play = 1u << panel.btn[B_PLAY], rec = 1u << panel.btn[B_REC];
    uint32_t down = 1u << panel.btn[B_OCTDN], up = 1u << panel.btn[B_OCTUP];
    if ((released & play) && !(mini_clear_release_mask & play)) mini_play_release();
    if ((released & rec) && !(mini_clear_release_mask & rec)) mini_rec_toggle();
    if ((pressed & down) && !(pressed & up)) mini_octave_step(0);
    else if ((pressed & up) && !(pressed & down)) mini_octave_step(1);
    /* Swallow other releases too, so a blocked control cannot fire after navigation. */
    mini_clear_release_mask |= (pressed | fm1_in.buttons) & ~(mask | play | rec);
    if (mini_button(B_GLO)) mini_global_held = 1;
    for (uint32_t role = 0; role < NE; role++) (void)panel_enc(role);
    if (mini_fx_pending && mini_button(B_FX)) {
        if (!mini_fx_open && (punch.used || fm1_ms - mini_fx_since >= MINI_FX_HOLD_MS)) {
            mini_fx_open = 1;
            mini_fx_shown = 0xFFFFFFFFu;
            ui.force = 1;
        }
        return 1;
    }
    if (released & mask) {
        mini_fx_pending = 0;
        if (mini_fx_was_open) {
            mini_punch_close();
            mini_page(mini_fx_page);
        } else if (!mini_fx_open && !punch.used) {
            punch.hold = 0;
            mini_fx_page = mini_is_fx_page(ui.page) ? (uint8_t)mini_fx_next(ui.page) : mini_fx_page;
            mini_page(mini_fx_page);
        }
    }
    return 1;
}
static void mini_punch_draw(void)
{
    uint32_t active = punch.req, changed = mini_fx_shown ^ active;
    for (uint32_t i = 0; i < PUNCH_NFX; i++) {
        uint32_t width = (active & (1u << i)) ? MINI_FX_COL_W : 0u;
        uint8_t pressure = punch.pressure[i];
        if (width && mini_punch_sensitive() && pressure && i != PX_OCTUP && i != PX_OCTDN)   /* OCT ignores pressure */
            width = (pressure * MINI_FX_COL_W + 126u) / 127u;
        if (mini_fx_width[i] != width) changed |= 1u << i;
        mini_fx_width[i] = (uint8_t)width;
    }
    if (!ui.force && !changed) return;
    if (mini_fx_shown == 0xFFFFFFFFu) lcd_fill(0,0,240,240,C_BLACK);
    for (uint32_t row = 0; row < 8u; row++) {
        if (!ui.force && !(changed & ((1u << row) | (1u << (row + 8u))))) continue;
        cv_begin(240,MINI_FX_ROW_H,C_BLACK);
        for (uint32_t col = 0; col < 2u; col++) {
            uint32_t index = col * 8u + row, x = col * MINI_FX_COL_W;
            int on = (active & (1u << index)) != 0;
            if (on) cv_rect((int32_t)x,0,mini_fx_width[index],MINI_FX_ROW_H,C_HI);
            if (ms.fx_note_names) {   /* the white key that holds it: lanes 0..15 are F G A B C D E F .., whatever the octave */
                const char letter[2] = {"FGABCDE"[index % 7u], 0};
                cv_text((int32_t)x + 2,(MINI_FX_ROW_H-FONT_S.h)/2u,&FONT_S,letter,C_GRAY);
                cv_text((int32_t)x + 18,(MINI_FX_ROW_H-FONT_C.h)/2u,&FONT_C,PUNCH_NAME[index],on ? C_WHITE : C_GRAY);   /* a space (8 px) after the letter; DOWNSAMPLE ends at 118 of 120 */
            } else
            cv_text((int32_t)x + MINI_FX_LABEL_X,(MINI_FX_ROW_H-FONT_C.h)/2u,&FONT_C,PUNCH_NAME[index],on ? C_WHITE : C_GRAY);
        }
        uint16_t grid = C_LINE;
        if (!row) cv_rect(0,0,240,1,grid);
        cv_rect(MINI_FX_COL_W-1u,0,1,MINI_FX_ROW_H,grid);
        cv_rect(0,MINI_FX_ROW_H-1u,240,1,grid);
        cv_blit(0,row * MINI_FX_ROW_H);
    }
    mini_fx_shown = active;
    ui.force = 0;
}
