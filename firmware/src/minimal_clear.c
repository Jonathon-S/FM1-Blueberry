/* SPDX-License-Identifier: GPL-3.0-only */
#define MINI_CLEAR_HOLD_MS 900u
#define MINI_REC_PROMPT_MS 350u
static uint8_t mini_rec_all;
static uint8_t mini_rec_hit_key, mini_rec_hit, mini_rec_hit_track;
static uint32_t mini_rec_locks_up __attribute__((section(".lowram")));
static uint8_t mini_rec_locks_seen __attribute__((section(".lowram")));
static uint8_t mini_rec_section;
static uint32_t mini_rec_progress = 0xFFFFFFFFu;
static uint32_t mini_rec_since;
static uint32_t mini_clear_release_mask;
static uint8_t mini_clear_section, mini_clear_bar, mini_clear_track;
static uint8_t mini_clear_warning, mini_clear_draw_mode;
static uint8_t mini_clear_seq;
static uint8_t mini_clear_done; /* 1 while ui.msg is this menu's "... CLEARED" confirmation */
static void mini_play_release(void);
static void mini_select_track(uint32_t next);
static void mini_clear_key(int white,int black)
{
    if(!mini_clear_seq)return;
    if(black>=0 && black<(int)MINI_SECTIONS)mini_clear_section=(uint8_t)black;
    else if(white>=0 && white<(int)MINI_BARS)mini_clear_bar=(uint8_t)(white+1);
    else return;
    mini_clear_warning=0;mini_clear_done=0;ui.force=1;
}
static void mini_clear_open(int from_seq)
{
    mini_clear_section = mini_seq_edit ? mini_edit_section : mini_section;
    mini_clear_bar = 0;
    mini_clear_track = song.sel;
    mini_clear_warning = 0;mini_clear_done = 0;
    mini_clear_active = 1;
    if (ui.page != MP_SEQ || mini_clear_draw_mode == 2u) mini_seq_frame_invalid = 1;
    mini_clear_draw_mode = 0;
    mini_rec_pending = 0;
    mini_clear_seq = (uint8_t)from_seq;
    mini_edit_reset();
    ui.force = 1;
}
static void mini_clear_close(void)
{
    if (mini_clear_active || mini_clear_draw_mode) {
        if (ui.page != MP_SEQ || mini_clear_draw_mode == 2u) mini_draw_page = MP_COUNT;
        ui.force = 1;
    }
    mini_clear_draw_mode = 0;
    mini_clear_active = mini_rec_pending = 0;
    mini_rec_hit_key = 0;
    if (mini_rec_locks & 1u) mini_rec_locks++;
    if (mini_clear_seq && mini_action == MA_CLEAR) mini_action = MA_TOGGLE;
    mini_clear_seq = 0;
}
/* Hold-REC scope for one track: the active bars (present, not toggled off) of the
 * shown section, narrowed to the loop while it repeats. Clear-all keeps every enabled section. */
static int mini_clear_in_scope(const mini_event_t *e, int all)
{
    uint32_t bar = e->step / 16u;
    if (mini_loop == 2u && (e->section != mini_section || bar < mini_lo || bar > mini_hi)) return 0;
    if (all) return mini_loop == 2u || ms.enabled[e->section];
    uint32_t section = mini_seq_edit && mini_loop != 2u ? mini_edit_section : mini_section;
    return e->section == section && mini_bar_enabled(section, bar);
}
/* A track's own locks: its parameters, and the RATE (G_ROLL) locks its repeats wrote (mini_repeat_key stores the
 * track); other song-wide locks are left to clear-all. RPT mode itself is not a parameter code, so it never locks. */
static int mini_clear_track_lock(const mini_event_t *e)
{ return e->note < MINI_LOCAL_PARAMS || e->note == MINI_LOCAL_PARAMS + G_ROLL; }
/* After a clear: RATE back to its base, and no roll keeps writing locks. */
static void mini_clear_repeat_state(void)
{
    uint32_t index = mini_lock_index(0, MINI_LOCAL_PARAMS + G_ROLL);
    mini_lock_restore_range(index, index + 1u, 0);
    mini_repeat_locked = 0;
}
static void mini_clear_loop_track(void)
{
    if (mini_rec_section < MINI_SECTIONS) {
        mini_clear_events(mini_rec_section, MINI_BARS, NTRK);
        return;
    }
    mini_finish_track_recordings(mini_rec_all ? NTRK : song.sel);
    mini_history_end();
    mini_history_reset();
    mini_history_end();
    if (mini_rec_all) { mini_locks_restore(); mini_release_sequence(); }
    else { mini_locks_release_track(song.sel); mini_release_track_sequence(song.sel); }
    for (uint32_t i = 0; i < mini_extent; i++) {
        mini_event_t *e = &ms.event[i];
        if (!e->vel || (!mini_rec_all && (e->track != song.sel || (mini_is_lock(e) && !mini_clear_track_lock(e))))) continue;
        if (mini_clear_in_scope(e, mini_rec_all)) e->vel = 0;
    }
    mini_clear_repeat_state();
    mini_reindex_limit(mini_extent);
    mini_changed();
}
/* A hit has note ownership; track-wide locks are shared by its other hits. */
static void mini_clear_loop_hit(void)
{
    mini_history_end();mini_history_reset();mini_history_end();
    for (uint32_t i = 0; i < mini_extent; i++) {
        mini_event_t *e = &ms.event[i];
        if (!e->vel || mini_is_lock(e) || e->track != mini_rec_hit_track ||
            brk_key_of(0,e->note) != mini_rec_hit || !mini_clear_in_scope(e,0)) continue;
        mini_record_claim(i); /* A held panel/MIDI owner must not rewrite the removed event. */
        e->vel = 0;
    }
    mini_reindex_limit(mini_extent);mini_changed();
}
static void mini_clear_loop_locks(void)
{
    mini_history_end();mini_history_reset();mini_history_end();
    for (uint32_t i = 0; i < mini_extent; i++) {
        mini_event_t *e = &ms.event[i];
        if (!mini_is_lock(e) || e->track != song.sel || !mini_clear_track_lock(e)) continue;
        if (!mini_clear_in_scope(e, 0)) continue;
        mini_history_release_lock(e,mini_timing[i]);
        if ((mini_timing[i]&MINI_LOCK_ENV)) {
            uint32_t index = mini_lock_index(song.sel,P_AON);
            mini_lock_restore_range(index,index+1u,0);
        }
        e->vel = 0;
    }
    mini_clear_repeat_state();
    mini_reindex_limit(mini_extent);mini_changed();
}
/* Deliberate global clear ignores every arrangement filter and keeps notes/owners intact. */
static void mini_clear_all_locks(void)
{
    mini_history_reset();
    mini_locks_restore();
    mini_repeat_locked = 0;
    uint32_t removed = 0;
    for (uint32_t i = 0; i < mini_extent; i++) if (mini_is_lock(&ms.event[i])) {
        mini_history_event(i, NTRK);
        ms.event[i].vel = 0;
        removed++;
    }
    mini_history_end();
    if (removed) { mini_reindex_limit(mini_extent); mini_changed(); }
}
static int mini_clear_input(uint32_t buttons, uint32_t pressed, uint32_t released)
{
    uint32_t rec_mask = 1u << panel.btn[B_REC], glo_mask = 1u << panel.btn[B_GLO], seq_mask = 1u << panel.btn[B_SEQ];
    uint32_t chord = rec_mask | (1u << panel.btn[B_PLAY]), all = chord | glo_mask;
    if (!mini_rec_locks && mini_rec_locks_seen && fm1_ms-mini_rec_locks_up < 50u && ((pressed | released) & chord))
        mini_rec_locks = ((buttons | released) & all) == all ? 4 : 2;
    /* Upgrade either pair before its expiry; the complete triple gets a fresh hold. */
    if ((!mini_rec_locks || mini_rec_locks == 1u) && (buttons & all) == all && !(buttons & ~all)) {
        mini_clear_close();
        mini_rec_locks = 3;mini_rec_pending = 1;
        mini_rec_all = 0;mini_rec_section = MINI_SECTIONS;
        mini_rec_since = fm1_ms;mini_rec_progress = 0xFFFFFFFFu;ui.force = 1;
    }
    if (!mini_rec_locks && (pressed & chord) && ((buttons | released) & chord) == chord) {
        mini_clear_close();
        mini_rec_locks = 1;mini_rec_pending = 1;
        mini_rec_all = 0;mini_rec_section = MINI_SECTIONS;
        mini_rec_since = fm1_ms;mini_rec_progress = 0xFFFFFFFFu;
    }
    if (mini_rec_locks) {
        if (mini_rec_locks >= 3u) chord = all;
        mini_clear_release_mask |= chord;
        mini_gesture &= (uint8_t)~1u;
        if (mini_rec_locks & 1u) {
            if (pressed & ~chord) mini_clear_close();
            else if (fm1_ms-mini_rec_since >= MINI_CLEAR_HOLD_MS) {
                fm1_irq_off();
                if (mini_rec_locks == 3u) mini_clear_all_locks();else mini_clear_loop_locks();
                fm1_irq_on();
                mini_clear_close();
                if (chord == all) ui_message("ALL LOCKS CLEARED");
            } else if ((released & chord) || (buttons & chord) != chord) mini_clear_close();
        }
        if (!(buttons & chord)) { mini_rec_locks = 0;mini_rec_locks_up = fm1_ms;mini_rec_locks_seen = 1; }
        for (uint32_t role = 0; role < NE; role++) (void)panel_enc(role);
        return 1;
    }
    if (mini_rec_pending && !mini_rec_hit_key && (mini_button(B_GLO) || mini_button(B_SEQ)) && !mini_rec_all) {
        mini_rec_all = 1;
        mini_rec_section = mini_button(B_GLO) ? MINI_SECTIONS : mini_seq_edit ? mini_edit_section : mini_section;
        mini_rec_since = fm1_ms;
        ui.force = mini_clear_draw_mode != 0;
    }
    if (mini_rec_all && mini_rec_pending) {
        uint32_t modifier_mask = mini_rec_section < MINI_SECTIONS ? seq_mask : glo_mask;
        mini_clear_release_mask |= modifier_mask;
        if (!(fm1_in.buttons & modifier_mask)) {
            mini_clear_release_mask |= rec_mask;
            mini_clear_close();
            return 1;
        }
    }
    static const uint8_t nav[] = {B_HOME, B_ENV, B_FX, B_EDIT, B_LFO, B_GLO, B_SEQ, B_SCL, B_SAVE};
    if (mini_clear_active || mini_rec_pending) for (uint32_t i = 0; i < NELEM(nav); i++)
        if ((pressed & (1u << panel.btn[nav[i]])) && !(mini_rec_pending && (nav[i] == B_GLO || nav[i] == B_SEQ))) {
            mini_clear_release_mask |= 1u << panel.btn[B_REC];
            mini_clear_close();
            return 0;
        }
    if (!mini_clear_active && !mini_rec_pending && (pressed & (1u << panel.btn[B_REC]))) {
        mini_rec_pending = 1;
        mini_rec_since = fm1_ms;
        mini_rec_all = mini_button(B_GLO) || mini_button(B_SEQ);
        mini_rec_section = !mini_button(B_GLO) && mini_button(B_SEQ) ?
                           (mini_seq_edit ? mini_edit_section : mini_section) : MINI_SECTIONS;
        mini_rec_progress = 0xFFFFFFFFu;
        mini_rec_hit_key = 0;
        if (!mini_rec_all && brk_track_kit(TSEL) && !mini_seq_edit && !mini_mute_edit) {
            uint32_t held = fm1_in.notes;
            for (uint32_t k = 0; k < 27u; k++) if ((held & (1u << k)) && brk_black_index(k) >= 0) {
                if (held != (1u << k)) {
                    mini_clear_release_mask |= rec_mask;mini_clear_close();return 1;
                }
                mini_rec_hit_key = (uint8_t)(k+1u);mini_rec_hit_track = song.sel;
                mini_rec_hit = (uint8_t)(brk_seq_on() ? (uint32_t)brk_black_index(k) :
                    brk_key_of(0,(uint32_t)clamp(53+(int32_t)k+12*mini_octave[song.sel],0,127)));
                break;
            }
        }
        if (mini_rec_all) mini_clear_release_mask |= mini_rec_section < MINI_SECTIONS ? seq_mask : glo_mask;
    }
    if (mini_rec_pending) {
        if (mini_rec_hit_key && (!(fm1_in.notes & (1u << (mini_rec_hit_key-1u))) || song.sel != mini_rec_hit_track)) {
            mini_clear_release_mask |= rec_mask;mini_clear_close();return 1;
        }
        if (fm1_ms - mini_rec_since >= MINI_CLEAR_HOLD_MS) {
            fm1_irq_off();
            if (mini_rec_hit_key) mini_clear_loop_hit();
            else mini_clear_loop_track();
            fm1_irq_on();
            mini_clear_release_mask |= 1u << panel.btn[B_REC];
            mini_clear_close();
            return 1;
        }
        if (released & (1u << panel.btn[B_REC])) {
            int all = mini_rec_all || mini_rec_hit_key;
            if (all) mini_clear_release_mask |= rec_mask;
            if (mini_rec_all) mini_clear_release_mask |= mini_rec_section < MINI_SECTIONS ? seq_mask : glo_mask;
            mini_clear_close();
            return all; /* A short solo REC tap toggles recording on release. */
        }
        mini_clear_release_mask |= pressed & ~(1u << panel.btn[B_REC]);
        for (uint32_t role = 0; role < NE; role++) (void)panel_enc(role);
        return 1;
    }
    if (!mini_clear_active) return 0;
    /* PLAY taps still start/stop the transport here (the menu stays open); the REC+PLAY chord took
     * its path above and masked both buttons, so a chord's PLAY release never toggles the transport. */
    uint32_t play_mask = 1u << panel.btn[B_PLAY];
    mini_clear_release_mask |= pressed & ~(1u << panel.btn[B_REC]) & ~play_mask;
    if ((released & play_mask) && !(mini_clear_release_mask & play_mask)) mini_play_release();
    if (mini_clear_active && mini_button(B_REC)) mini_clear_release_mask |= 1u << panel.btn[B_REC];
    if (pressed || released) ui_input_ms = fm1_ms;
    for (uint32_t role = 0; role < NE; role++) {
        int32_t delta = panel_enc(role);
        if (!mini_clear_active || !delta) continue;
        if (role == EN_K1) {
            if (!mini_seq_edit) mini_page(MP_SEQ);
            mini_clear_seq = 1;
            mini_action = MA_CLEAR;
            mini_edit_action(delta);
            if (mini_action != MA_CLEAR) mini_clear_close();
            ui.force = 1;
            return 1;
        }
        if (role == EN_K2 || role == EN_SELECT) {
            /* SELECT and K2 step the one target: tracks 1..8, then ALL. A single target is also the selected track. */
            mini_clear_track = (uint8_t)mini_wrap(mini_clear_track + delta, NTRK + 1);
            if (mini_clear_track < NTRK) mini_select_track(mini_clear_track);
        }
        if (role == EN_K3) mini_clear_section = (uint8_t)mini_wrap(mini_clear_section + delta, MINI_SECTIONS + 1);
        if (role == EN_K4) mini_clear_bar = (uint8_t)mini_wrap(mini_clear_bar + delta, MINI_BARS + 1);
        ui.force = 1;
    }
    if (mini_clear_active && (pressed & (1u << panel.btn[B_OCTDN]))) mini_clear_close();
    else if (mini_clear_active && !mini_button(B_REC) && (pressed & (1u << panel.btn[B_OCTUP]))) {
        fm1_irq_off();
        mini_clear_warning = transport_req ? 1 : fm1_in.notes ? 2 : 0;
        for (uint32_t i = 0; i < NTRK; i++) if (trk[i].nheld) mini_clear_warning = 2;
        uint32_t before = mini_used;
        if (!mini_clear_warning) {
            mini_clear_events(mini_clear_section, mini_clear_bar ? mini_clear_bar - 1u : MINI_BARS,
                              mini_clear_track);
        }
        fm1_irq_on();
        mini_clear_done = 0;
        if (!mini_clear_warning) {
            /* Confirm what went, in the menu's own font: TRACK 3 CLEARED / ALL TRACKS CLEARED. A section or bar
             * scope never fits that font's 18 characters beside these words, so the confirmation names the track. */
            char text[28];
            if (mini_used == before) str_cpy(text, "NOTHING TO CLEAR", sizeof text);
            else {
                str_cpy(text, mini_clear_track < NTRK ? "TRACK " : "ALL TRACKS", sizeof text);
                if (mini_clear_track < NTRK) fmt_int(text + str_len(text), mini_clear_track + 1u);
                str_cpy(text + str_len(text), " CLEARED", sizeof text - str_len(text));
            }
            ui_message(text);mini_clear_done = 1;
        }
        ui.force = 1;
    }
    return 1;
}
static void mini_clear_position(int refresh)
{
    uint32_t stamp = (mini_section << 16) | (mini_bar << 8) | mini_step;
    if (refresh || stamp != mini_draw_tick || (mini_section_req >= 0 && fm1_ms - mini_draw_ms >= 200u)) {
        mini_position(mini_section, mini_bar, mini_step);
        mini_draw_tick = stamp;
        mini_draw_ms = fm1_ms;
    }
}
static void mini_clear_draw(void)
{
    static uint8_t previous[5];
    int frame = mini_clear_draw_mode != 1u;
    if (frame && mini_draw_page == MP_SCOPES) { lcd_fill(0,0,240,240,C_BLACK); ui.force = 1; }
    if (frame && (mini_draw_page == MP_SETTINGS || mini_draw_page == MP_SCOPES)) mini_track_invalid = mini_position_invalid = 1;
    mini_tracks();
    if (frame) {
        mini_seq_frame("CLEAR");
        mini_seq_commands("", "+ CLEAR");
    }
    mini_clear_position(frame);
    static const char *const labels[] = {"TRACK", "SECTION", "BAR"};
    uint8_t confirm = mini_clear_done && (int32_t)(ui.msg_until - fm1_ms) > 0;
    if (!confirm) mini_clear_done = 0;
    uint8_t state[] = {mini_clear_track, mini_clear_section, mini_clear_bar, mini_clear_warning, confirm};
    for (uint32_t row = 0; row < NELEM(labels); row++) {
        if (!frame && previous[row] == state[row]) continue;
        char value[8];
        str_cpy(value, "ALL", sizeof value);
        if (row == 0 && mini_clear_track < NTRK) fmt_int(value, mini_clear_track + 1u);
        if (row == 1 && mini_clear_section < MINI_SECTIONS) { value[0] = 'A' + mini_clear_section; value[1] = 0; }
        if (row == 2 && mini_clear_bar) fmt_int(value, mini_clear_bar);
        if (frame) mini_seq_text(8,64 + row * 28u,88,labels[row],C_GRAY);
        mini_seq_text(104,64 + row * 28u,128,value,C_HI);
    }
    if (frame || previous[3] != mini_clear_warning || previous[4] != confirm) {
        if (mini_clear_warning) mini_seq_text(8,148,224,
                                             mini_clear_warning == 1 ? "WAIT FOR TRANSPORT" : "RELEASE KEYS",C_WHITE);
        else if (confirm) mini_seq_text(8,148,224,ui.msg,C_WHITE); /* the confirmation in the command row */
        else mini_seq_commands("","+ CLEAR");
    }
    memcpy(previous, state, sizeof previous);
    mini_clear_draw_mode = 1;
    ui.force = 0;
}

static void mini_hold_circle(uint32_t progress)
{
        cv_begin(64,64,C_BLACK);
        int32_t end_x = SINE[(progress * 16u) & 1023u];
        int32_t end_y = -SINE[(progress * 16u + 256u) & 1023u];
        /* Fill the sector by area; discrete radial lines leave gaps between spokes. */
        for (int32_t y = -27; y <= 27; y++) for (int32_t x = -27; x <= 27; x++) {
            int32_t radius = x*x + y*y;
            if (radius > 27*27) continue;
            int32_t cross = x*end_y - y*end_x;
            int filled = progress == 64u || (progress && (progress <= 32u ?
                x >= 0 && cross >= 0 : x >= 0 || cross >= 0));
            /* Match the knobs' four-pixel band and one-pixel edge ramps. */
            uint32_t inner = clamp((radius - 22*22) * 16 / 45, 0, 16);
            uint32_t outer = clamp((27*27 - radius) * 16 / 53, 0, 16);
            uint16_t colour = rgb565_blend(C_LINE,filled ? C_HI : C_BLACK,inner,16);
            cv_pset(32+x,32+y,rgb565_over(colour,outer,16));
        }
        cv_blit(88,108);
}

static void mini_rec_draw(void)
{
    uint32_t elapsed = fm1_ms - mini_rec_since;
    uint32_t progress = elapsed > MINI_REC_PROMPT_MS ?
        (elapsed - MINI_REC_PROMPT_MS) * 64u / (MINI_CLEAR_HOLD_MS - MINI_REC_PROMPT_MS) : 0;
    if (progress > 64u) progress = 64u;
    int first = mini_clear_draw_mode != 2u, frame = first || ui.force;
    if (first && mini_draw_page == MP_SCOPES) { lcd_fill(0,0,240,240,C_BLACK); ui.force = 1; }
    if (first && (mini_draw_page == MP_SETTINGS || mini_draw_page == MP_SCOPES)) mini_track_invalid = mini_position_invalid = 1;
    mini_tracks();
    if (frame) {
        if (first) lcd_fill(0,36,240,136,C_BLACK);
        mini_header_home();
        char section_prompt[] = "HOLD TO CLEAR SECTION A";
        section_prompt[sizeof section_prompt - 2u] += mini_rec_section;
        mini_text_wrap(8,60,224,&FONT_M,mini_rec_locks >= 3u ? "HOLD TO CLEAR ALL LOCKS" : mini_rec_locks ? "HOLD TO CLEAR TRACK LOCKS" : mini_rec_hit_key ? "HOLD TO CLEAR\nTHIS HIT" : mini_rec_section < MINI_SECTIONS ? section_prompt :
                       mini_rec_all ? "HOLD TO CLEAR\nALL TRACKS" : "HOLD TO CLEAR CURRENT TRACK",C_WHITE,2);
        mini_rec_progress = 0xFFFFFFFFu;
    }
    mini_clear_draw_mode = 2;
    if (progress != mini_rec_progress) {
        mini_hold_circle(progress);
        mini_rec_progress = progress;
    }
    mini_clear_position(frame);
    ui.force = 0;
}
