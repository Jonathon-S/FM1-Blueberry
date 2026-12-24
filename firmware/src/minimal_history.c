/* SPDX-License-Identifier: GPL-3.0-only */
/* One track take: capture an event's prior value only on its first write. */
static uint8_t mini_history[MINI_EVENTS][__builtin_offsetof(mini_event_t, next)] __attribute__((section(".pool")));
static uint16_t mini_history_timing[MINI_EVENTS];
static uint8_t mini_history_touched[MINI_EVENTS / 8u];
static uint8_t mini_history_count, mini_history_pos, mini_history_group, mini_history_track;
static uint32_t mini_history_extent;
static uint8_t mini_history_section = MINI_SECTIONS, mini_history_bars;
static uint16_t mini_history_bar_off;
static void mini_capture(void)
{
    uint32_t i;
    ms.magic = MINI_MAGIC;
    ms.selected = song.sel;
    ms.section = mini_section;
    for (i = 0; i < NTRK; i++) {
        if(ms.instrument_scope)mini_patch_save(&ms.instrument[mini_section][i],i);
        ms.engine[i] = trk[i].eng_req;
        ms.preset[i] = trk[i].preset;
        ms.octave[i] = mini_octave[i];
        for (uint32_t p = 0; p < P_COUNT; p++) ms.param[i][p] = mini_lock_base_value(i,p,trk[i].p[p]);
        for (uint32_t p = 0; p < MOD_COUNT; p++) ms.mod[i][p] = mini_lock_base_value(i, P_COUNT+p, trk[i].mod[p]);
    }
    ms.reverb_volume=mini_lock_base_value(0,MINI_LOCAL_PARAMS+G_RVOL,song.g[G_RVOL]);
    for (i = 0; i < G_RVOL; i++) ms.global[i] = mini_lock_base_value(0, MINI_LOCAL_PARAMS+i, song.g[i]);
    mini_repeat_keep(mini_repeat_mode(), ms.global[G_ROLL]);
    memcpy(ms.panel_btn, panel.btn, sizeof panel.btn);
    memcpy(ms.panel_enc, panel.enc, sizeof panel.enc);
    memcpy(ms.panel_dir, panel.dir, sizeof panel.dir);
}

static void mini_history_end(void) { mini_history_group = 0; }
static void mini_history_reset(void)
{
    mini_history_count = mini_history_pos = mini_history_extent = 0;
    mini_history_section = MINI_SECTIONS;
    mini_history_end();
}
static void mini_history_event(uint32_t id, uint32_t track)
{
    mini_record_skip_remove(id);
    mini_voice_remember(&ms.event[id]);
    if (!mini_history_group || mini_history_track != track) {
        memset(mini_history_touched, 0, sizeof mini_history_touched);
        mini_history_extent = 0;
        mini_history_section = MINI_SECTIONS;
        mini_history_track = (uint8_t)track;
        mini_history_group = mini_history_count = mini_history_pos = 1;
    }
    uint8_t bit = (uint8_t)(1u << (id % 8u));
    if (mini_history_touched[id / 8u] & bit) return;
    mini_history_touched[id / 8u] |= bit;
    memcpy(mini_history[id], &ms.event[id], sizeof mini_history[id]);
    mini_history_timing[id] = mini_timing[id];
    if (mini_history_extent <= id) mini_history_extent = id + 1u;
}
static void mini_history_halve(uint32_t section)
{
    mini_history_reset();
    memset(mini_history_touched, 0, sizeof mini_history_touched);
    mini_history_track = NTRK;
    mini_history_group = mini_history_count = mini_history_pos = 1;
    mini_history_section = (uint8_t)section;
    mini_history_bars = ms.bars[section];
    mini_history_bar_off = ms.bar_off[section];
}
static void mini_history_release_lock(const mini_event_t *e,uint16_t timing)
{
    (void)timing;if (!mini_is_lock(e)) return;

    uint32_t index = mini_lock_index(e->track, e->note);
    mini_lock_restore_range(index, index + 1u, 0);
}
static void mini_history_move(int redo)
{
    const char *message = redo ? "REDO TAKE" : "UNDO TAKE";
    fm1_irq_off();
    if (transport_req) { message = "WAIT FOR TRANSPORT"; goto done; }
    for (uint32_t i = 0; i < NTRK; i++)
        if (trk[i].nheld) { message = "RELEASE KEYS TO UNDO/REDO"; goto done; }
    if (fm1_in.notes) { message = "RELEASE KEYS TO UNDO/REDO"; goto done; }
    if (redo ? mini_history_pos == mini_history_count : !mini_history_pos) {
        message = redo ? "NOTHING TO REDO" : "NOTHING TO UNDO";
        goto done;
    }
    mini_finish_recordings();mini_record_skip_reset();
    mini_history_end();
    if (mini_history_section < MINI_SECTIONS) {
        if (mini_history_section == mini_section) {
            mini_locks_restore();
            mini_release_sequence();
        }
        uint8_t bars = ms.bars[mini_history_section];
        uint16_t off = ms.bar_off[mini_history_section];
        ms.bars[mini_history_section] = mini_history_bars;
        ms.bar_off[mini_history_section] = mini_history_bar_off;
        mini_history_bars = bars;
        mini_history_bar_off = off;
        if (mini_section == mini_history_section && !mini_bar_enabled(mini_section, mini_bar))
            mini_bar = (uint8_t)mini_first_bar(mini_section);
        mini_loop = 0;
    } else if (mini_history_track == NTRK) {
        mini_locks_restore(); /* All-lock clear owns no note gates. */
    } else {
        mini_locks_release_track(mini_history_track);
        mini_release_track_sequence(mini_history_track);
    }
    int reindex=mini_index_unordered();
    for (uint32_t base = 0; base < mini_history_extent; base += 8u) {
        uint32_t touched = mini_history_touched[base / 8u];
        while (touched) {
            uint32_t i = base + (uint32_t)__builtin_ctz(touched);
            touched &= touched - 1u;
            mini_event_t saved = {0};
            memcpy(&saved, mini_history[i], sizeof mini_history[i]);
            const mini_event_t *current=&ms.event[i];
            if(!!current->vel!=!!saved.vel || (saved.vel && (current->section!=saved.section || current->step!=saved.step)))reindex=1;
            if (mini_is_lock(current) != mini_is_lock(&saved)) mini_step_mask_maybe_stale = 1;
            if(saved.vel) {
                mini_step_mask[saved.section][saved.step>>4][!!mini_is_lock(&saved)]|=(uint16_t)(1u<<(saved.step&15u));
                mini_voice_remember(&saved);
            }
            if (mini_history_section >= MINI_SECTIONS || mini_history_section == mini_section) {
                mini_history_release_lock(&ms.event[i],mini_timing[i]);
                mini_history_release_lock(&saved,mini_history_timing[i]);
            }
            memcpy(mini_history[i], &ms.event[i], sizeof mini_history[i]);
            memcpy(&ms.event[i], &saved, sizeof mini_history[i]);
            uint16_t timing = mini_timing[i];
            mini_timing[i] = mini_history_timing[i];
            mini_history_timing[i] = timing;
        }
    }
    mini_history_pos = (uint8_t)redo;
    if(reindex)mini_reindex_limit(mini_extent > mini_history_extent ? mini_extent : mini_history_extent);
    if (song.playing) {
        mini_locks_step();
        mini_play_due = mini_play_from;
    }
    mini_full = 0;
    mini_changed();
done:
    fm1_irq_on();
    ui_message(message);
}
