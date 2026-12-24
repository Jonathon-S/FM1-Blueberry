/* SPDX-License-Identifier: GPL-3.0-only */
/* SEQ's action knob never changes the three instrument-selection knobs. */
enum { MA_TOGGLE, MA_ADD, MA_DELETE, MA_COPY, MA_CLEAR, MA_MOVE, MA_COUNT };
static uint8_t mini_action;
static int8_t mini_source = -1, mini_target = -1;
static int8_t mini_copy_done_source = -1, mini_copy_done_target = -1; /* the last copy, shown while "COPIED" is up */
static uint32_t mini_copy_since;
static const char *mini_double_warning;
#include "minimal_section_move.c"
static void ui_message(const char *text);
static void mini_edit_reset(void) { mini_source = mini_target = -1; mini_double_warning = 0; }
/* SEQ page black key: only the section shown for editing; playback never changes. */
static void mini_edit_select_section(uint32_t section)
{
    mini_edit_section = (uint8_t)section;
    mini_edit_reset();
    ui_message("SECTION SELECTED TO EDIT");
}
/* SONG section/bar membership: a black key turns that section on/off; a white key a bar of section. */
static void mini_edit_toggle(uint32_t section, int white, int black)
{
    if (black >= 0) {
        section = (uint32_t)black;
        uint32_t enabled = 0;
        for (uint32_t i = 0; i < MINI_SECTIONS; i++) enabled += ms.enabled[i];
        if (ms.enabled[section] && enabled == 1u) { ui_message("KEEP ONE SECTION ON"); return; }
        ms.enabled[section] ^= 1u;
        if (!ms.enabled[section] && (mini_section_req == (int)section || section == mini_section)) mini_cancel_section_request();
        ui_message(ms.enabled[section] ? "SECTION ON" : "SECTION OFF / NOTES KEPT");
    } else {
        uint32_t bar = (uint32_t)white;
        if (mini_bar_enabled(section, bar) &&
            (((1u << ms.bars[section]) - 1u) & ~ms.bar_off[section]) == (1u << bar)) {
            ui_message("KEEP ONE BAR ON"); return;
        }
        if (bar >= ms.bars[section]) {
            /* Enable just the tapped bar, leaving the intervening bars off. */
            ms.bar_off[section] |= (uint16_t)(((1u << bar) - 1u) & ~((1u << ms.bars[section]) - 1u));
            ms.bars[section] = (uint8_t)(bar + 1u);
            ms.bar_off[section] &= (uint16_t)~(1u << bar);
        } else ms.bar_off[section] ^= (uint16_t)(1u << bar);
        mini_trim_section_bars(section);
        ui_message(mini_bar_enabled(section, bar) ? "BAR ON" : "BAR OFF / NOTES KEPT");
    }
    mini_loop = 0;
    mini_changed();
}
static void mini_edit_action(int32_t delta)
{
    static const uint8_t order[] = {MA_TOGGLE, MA_COPY, MA_MOVE, MA_CLEAR};
    uint32_t at = 0;
    for (uint32_t i = 0; i < NELEM(order); i++) if (order[i] == mini_action) at = i;
    int32_t count = (int32_t)NELEM(order);
    mini_move_reset();
    mini_action = order[((int32_t)at + delta % count + count) % count];
    mini_edit_reset();
    if (mini_action == MA_MOVE) mini_move_select(mini_edit_section);
}
/* Targets 0..15 are bars in the current section; 16..26 are section letters. */
static int mini_edit_has(const mini_event_t *e, uint32_t target)
{
    return e->vel && (target >= MINI_BARS ? e->section == target - MINI_BARS :
           e->section == mini_edit_section && e->step / 16u == target);
}
/* Dimension limits select ALL; one track leaves shared locks intact. */
static void mini_clear_events(uint32_t section, uint32_t bar, uint32_t track)
{
    mini_history_reset();
    mini_finish_track_recordings(track);
    int playing_target = (section >= MINI_SECTIONS || section == mini_section) &&
                         (bar >= MINI_BARS || bar == mini_bar);
    if (playing_target) {
        if (track >= NTRK) { mini_locks_restore(); mini_release_sequence(); }
        else { mini_locks_release_track(track); mini_release_track_sequence(track); }
    }
    uint32_t removed=0;
    for (uint32_t i = 0; i < mini_extent; i++)
        if (ms.event[i].vel && (section >= MINI_SECTIONS || ms.event[i].section == section) &&
            (bar >= MINI_BARS || ms.event[i].step / 16u == bar) &&
            (track >= NTRK || (ms.event[i].track == track &&
             (!mini_is_lock(&ms.event[i]) || ms.event[i].note < MINI_LOCAL_PARAMS)))) { ms.event[i].vel = 0; removed++; }
    if(removed || mini_index_unordered())mini_reindex_limit(mini_extent);
    if (song.playing && playing_target) {
        mini_locks_step();
        mini_play_due = mini_play_from;
    }
    mini_changed();
}
static void mini_edit_clear(uint32_t target)
{
    mini_clear_events(target >= MINI_BARS ? target - MINI_BARS : mini_edit_section,
                      target >= MINI_BARS ? MINI_BARS : target, NTRK);
    ui_message(target >= MINI_BARS ? "SECTION CLEARED" : "BAR CLEARED");
}
static void mini_next_bar(void);
static void mini_edit_resume_playback(int changed_playback)
{
    if (!song.playing) mini_jump(mini_section, 0);
    else if (changed_playback) {
        mini_cancel_section_request();
        mini_release_sequence();
        mini_apply_mutes();
        mini_locks_step();
        /* Resume future onsets without replaying this step or resetting the clock. */
        mini_play_due = mini_play_from;
    }
}
static void mini_edit_resume(int changed_playback)
{
    mini_reindex_limit(mini_extent);
    mini_edit_resume_playback(changed_playback);
}
#include "minimal_arrange_double.c"
static void mini_edit_delete(uint32_t target)
{
    uint32_t i, section = mini_edit_section;
    int changed_playback = target >= MINI_BARS ? target - MINI_BARS == mini_section :
                           section == mini_section && target == mini_bar;
    uint32_t old_bars = ms.bars[section];
    mini_history_reset();
    mini_finish_recordings();
    for (i = 0; i < mini_extent; i++) {
        mini_event_t *e = &ms.event[i];
        if (mini_edit_has(e, target)) e->vel = 0;
        else if (target < MINI_BARS && ms.bars[section] > 1u && e->vel && e->section == section && e->step / 16u > target)
            e->step -= 16u;
    }
    if (target >= MINI_BARS) {
        section = target - MINI_BARS;
        ms.enabled[section] = 0;
        ms.bars[section] = 1;
        ms.bar_off[section] = 0;
        ms.section_mute[section] = 0;
        if (section == mini_section) {
            for (i = 1; i <= MINI_SECTIONS; i++)
                if (ms.enabled[mini_order_next(section, i)]) break;
            if (i <= MINI_SECTIONS) mini_section = (uint8_t)mini_order_next(section, i);
            else ms.enabled[section] = 1; /* A song always has one playable section. */
            if (song.playing) mini_bar = (uint8_t)mini_first_bar(mini_section);
        }
        if (mini_section_req == (int)section || changed_playback) mini_cancel_section_request();
    } else if (ms.bars[section] > 1u) {
        uint32_t mask = (1u << target) - 1u;
        ms.bar_off[section] = (uint16_t)((ms.bar_off[section] & mask) | ((ms.bar_off[section] >> 1u) & ~mask));
        ms.bars[section]--;
        if ((((1u << ms.bars[section]) - 1u) & ~ms.bar_off[section]) == 0) ms.bar_off[section] &= (uint16_t)~1u;
    }
    mini_loop = 0;
    if (song.playing && target < MINI_BARS && section == mini_section && old_bars > 1u) {
        if (target < mini_bar) mini_bar--;
        else if (target == mini_bar && !mini_bar_enabled(section, mini_bar)) mini_next_bar();
    }
    if (!song.playing) mini_cancel_section_request();
    mini_edit_resume(changed_playback);
    mini_changed();
    ui_message(target >= MINI_BARS ? (ms.enabled[section] ? "LAST SECTION CLEARED" : "SECTION DELETED") :
               ms.bars[section] == 1u && target == 0u ? "BAR DELETED / 1 BAR REMAINS" : "BAR DELETED");
}
/* Source records and destination holes are consumed in ascending physical slot order.
 * COPY leaves muted tracks alone: their source events are not copied and their
 * destination events stay (count/first_id/end_id cover unmuted tracks only). */
typedef struct {
    uint16_t section, first_bar, end_bar, first_id, end_id, count, kept;
} mini_copy_range_t;
#define MINI_COPY_GATHER 48u            /* sparse sources: copy from a sorted id list, no slot scan */

/* The mute mask COPY honours: the source section's mutes (MUTE SCOPE) or the global ones. */
static uint8_t mini_copy_mutes(uint32_t source)
{
    uint32_t section = source >= MINI_BARS ? source - MINI_BARS : mini_edit_section;
    return ms.mute_scope ? ms.section_mute[section] : ms.global_mute;
}
static int mini_copy_muted(const mini_event_t *e, uint8_t mutes)
{
    return e->track < NTRK && (mutes >> e->track & 1u);
}
static mini_copy_range_t mini_copy_range(uint32_t target, int locate_slots, uint8_t mutes)
{
    int whole_section = target >= MINI_BARS;
    mini_copy_range_t r = {
        .section = whole_section ? target - MINI_BARS : mini_edit_section,
        .first_bar = whole_section ? 0 : target,
        .end_bar = whole_section ? MINI_BARS : target + 1u,
        .first_id = MINI_EVENTS
    };
    for (uint32_t bar = r.first_bar; bar < r.end_bar; bar++)
        for (uint16_t id = mini_head[r.section][bar]; id != MINI_NONE; id = mini_event_next(&ms.event[id])) {
            if (mini_copy_muted(&ms.event[id], mutes)) { r.kept++; continue; }
            if (locate_slots) {
                if (id < r.first_id) r.first_id = id;
                if (id >= r.end_id) r.end_id = id + 1u;
            }
            r.count++;
        }
    return r;
}

/* Up to MINI_COPY_GATHER unmuted source ids from the bar lists, ascending; 0 if more. */
static uint32_t mini_copy_gather(const mini_copy_range_t *src, uint8_t mutes, uint16_t *ids)
{
    uint32_t n = 0;
    if (src->count > MINI_COPY_GATHER) return 0;
    for (uint32_t bar = src->first_bar; bar < src->end_bar; bar++)
        for (uint16_t id = mini_head[src->section][bar]; id != MINI_NONE; id = mini_event_next(&ms.event[id])) {
            if (mini_copy_muted(&ms.event[id], mutes)) continue;
            uint32_t j = n++;
            while (j && ids[j - 1u] > id) { ids[j] = ids[j - 1u]; j--; }
            ids[j] = id;
        }
    return n;
}
static void mini_copy_one(uint32_t i, uint32_t target, const mini_copy_range_t *dst, uint32_t *slot)
{
    *slot = mini_find_free(*slot);
    mini_event_t *e = &ms.event[*slot];
    *e = ms.event[i];
    mini_timing[*slot] = mini_timing[i];
    e->section = dst->section;
    if (target < MINI_BARS) e->step = (uint8_t)(target * 16u + (e->step & 15u));
    uint32_t bar = e->step >> 4;
    mini_step_mask[dst->section][bar][!!mini_is_lock(e)] |= (uint16_t)(1u << (e->step & 15u));
    mini_event_link(e, mini_head[dst->section][bar]);
    mini_head[dst->section][bar] = (uint16_t)(*slot)++;
}
/* Fast path: every destination event is replaced (no muted ones kept). */
static void mini_copy_events(uint32_t source, uint32_t target, const mini_copy_range_t *src, const mini_copy_range_t *dst,
                             uint8_t mutes)
{
    uint32_t slot = mini_free < dst->first_id ? mini_free : dst->first_id;
    for (uint32_t bar = dst->first_bar; bar < dst->end_bar; bar++) {
        for (uint16_t id = mini_head[dst->section][bar]; id != MINI_NONE; id = mini_event_next(&ms.event[id]))
            ms.event[id].vel = 0;
        mini_head[dst->section][bar] = MINI_NONE;
        mini_step_mask[dst->section][bar][0] = mini_step_mask[dst->section][bar][1] = 0;
    }
    uint16_t ids[MINI_COPY_GATHER];
    uint32_t n = mini_copy_gather(src, mutes, ids);
    if (n) for (uint32_t k = 0; k < n; k++) mini_copy_one(ids[k], target, dst, &slot);
    else for (uint32_t i = src->first_id; i < src->end_id; i++)
        if (mini_edit_has(&ms.event[i], source) && !mini_copy_muted(&ms.event[i], mutes)) mini_copy_one(i, target, dst, &slot);
    if (src->count && mini_extent < slot) mini_extent = slot;
    mini_used = mini_used - dst->count + src->count;
    for (uint32_t bar = dst->first_bar; bar < dst->end_bar; bar++)
        if (mini_head[dst->section][bar] != MINI_NONE) mini_group_bar(dst->section, bar);
    while (mini_extent && !ms.event[mini_extent - 1u].vel) mini_extent--;
    mini_free = mini_used == MINI_EVENTS ? MINI_EVENTS : mini_find_free(slot);
    mini_step_invalidate();
}

/* A stale mask or noncanonical FIFO already requires rebuilding every index.
 * Use the published sequential mutation and leave all links to that rebuild. */
static void mini_copy_and_reindex(uint32_t source, uint32_t target, uint32_t count, uint32_t replaced, uint8_t mutes)
{
    uint32_t dst = 0;
    if (replaced) for (uint32_t i = 0; i < mini_extent; i++)
        if (mini_edit_has(&ms.event[i], target) && !mini_copy_muted(&ms.event[i], mutes)) ms.event[i].vel = 0;
    if (count) for (uint32_t i = 0; i < mini_extent; i++)
        if (mini_edit_has(&ms.event[i], source) && !mini_copy_muted(&ms.event[i], mutes)) {
        while (ms.event[dst].vel) dst++;
        ms.event[dst] = ms.event[i];
        mini_timing[dst] = mini_timing[i];
        if (mini_extent <= dst) mini_extent = dst + 1u;
        if (target >= MINI_BARS) ms.event[dst].section = (uint8_t)(target - MINI_BARS);
        else ms.event[dst].step = (uint8_t)(target * 16u + ms.event[i].step % 16u);
    }
    mini_reindex_limit(mini_extent);
}

static int mini_edit_copy(uint32_t source, uint32_t target)
{
    uint8_t mutes = mini_copy_mutes(source);
    int rebuild = mini_index_unordered() || mini_step_mask_maybe_stale;
    mini_copy_range_t src = mini_copy_range(source, !rebuild, mutes), dst = mini_copy_range(target, !rebuild, mutes);
    /* Kept muted destination events: the full rebuild orders them with the copies. */
    if (dst.kept) rebuild = 1;
    if (mini_used - dst.count + src.count > MINI_EVENTS) {
        ui_message("SONG MEMORY FULL / NO COPY");
        return 0;
    }
    mini_history_reset();
    mini_finish_recordings();
    if (src.count || dst.count) {
        if (rebuild) mini_copy_and_reindex(source, target, src.count, dst.count, mutes);
        else mini_copy_events(source, target, &src, &dst, mutes);
    } else if (mini_index_unordered()) mini_reindex_limit(mini_extent);
    if (target >= MINI_BARS) {
        if(ms.instrument_scope)mini_instruments_copy(source-MINI_BARS,target-MINI_BARS,mutes);
        ms.bars[target - MINI_BARS] = ms.bars[source - MINI_BARS];
        ms.bar_off[target - MINI_BARS] = ms.bar_off[source - MINI_BARS];
        /* The destination keeps its own per-section mutes (COPY skips muted tracks). */
        ms.enabled[target - MINI_BARS] = 1;
    } else {
        if (target >= ms.bars[mini_edit_section]) {
            ms.bar_off[mini_edit_section] |= (uint16_t)(((1u << target) - 1u) & ~((1u << ms.bars[mini_edit_section]) - 1u));
            ms.bars[mini_edit_section] = (uint8_t)(target + 1u);
        }
        ms.bar_off[mini_edit_section] &= (uint16_t)~(1u << target);
    }
    mini_loop = 0;
    int changed_playback = target >= MINI_BARS ? target - MINI_BARS == mini_section :
                           mini_edit_section == mini_section && target == mini_bar;
    if (song.playing && changed_playback && !mini_bar_enabled(mini_section, mini_bar))
        mini_bar = (uint8_t)mini_first_bar(mini_section);
    mini_edit_resume_playback(changed_playback);
    mini_changed();
    mini_copy_done_source = (int8_t)source;mini_copy_done_target = (int8_t)target;
    ui_message("COPIED");
    return 1;
}
static void mini_edit_key(int white, int black)
{
    if (mini_action == MA_MOVE) return;
    uint32_t target = black >= 0 ? MINI_BARS + (uint32_t)black : (uint32_t)white;
    /* TOGGLE: a black key picks the shown section, a white key toggles its bars, in both PLAY MODEs.
     * The other actions use black keys as their section targets. */
    if (mini_action == MA_TOGGLE) {
        if (black >= 0) mini_edit_select_section((uint32_t)black);
        else mini_edit_toggle(mini_edit_section, white, -1);
        return;
    }
    if (song.playing && mini_action != MA_COPY && mini_action != MA_DELETE) {
        mini_edit_reset(); ui_message("STOP PLAYBACK TO EDIT"); return;
    }
    if (mini_action == MA_ADD) {
        if (black >= 0) {
            if (ms.enabled[black]) { ui_message("SECTION ALREADY EXISTS"); return; }
            mini_select_section((uint32_t)black);
            mini_edit_section = (uint8_t)black;
            ui_message("SECTION ON / NOTES KEPT");
        } else {
            uint32_t i, section = mini_edit_section;
            if ((uint32_t)white >= ms.bars[section]) { ui_message("PICK AN EXISTING BAR"); return; }
            if (ms.bars[section] == MINI_BARS) { ui_message("SECTION FULL / 16 BARS"); return; }
            /* Shortened sections retain hidden notes; never shift those off the end. */
            for (i = 0; i < mini_extent; i++)
                if (ms.event[i].vel && ms.event[i].section == section && ms.event[i].step >= 240u) {
                    ui_message("HIDDEN BAR 16 / SET 16 BARS"); return;
                }
            mini_history_reset();
            mini_finish_recordings();
            mini_release_sequence();
            for (i = 0; i < mini_extent; i++)
                if (ms.event[i].vel && ms.event[i].section == section && ms.event[i].step / 16u > (uint32_t)white)
                    ms.event[i].step += 16u;
            uint32_t mask = (1u << ((uint32_t)white + 1u)) - 1u;
            ms.bar_off[section] = (uint16_t)((ms.bar_off[section] & mask) | ((ms.bar_off[section] & ~mask) << 1u));
            ms.bars[section]++;
            mini_loop = 0;
            mini_jump(section, (uint32_t)white + 1u);
            mini_reindex_limit(mini_extent);
            mini_changed();
            ui_message("BLANK BAR INSERTED AFTER");
        }
        return;
    }
    if (mini_action == MA_COPY && mini_source < 0) {
        if (white >= 0 && (uint32_t)white >= ms.bars[mini_edit_section]) {
            ui_message("PICK AN EXISTING SOURCE"); return;
        }
        mini_source = (int8_t)target;
        mini_copy_since = fm1_ms;
        mini_target = -1;
        ui_message("");
        return;
    }
    if (mini_action == MA_COPY && ((target >= MINI_BARS) != (mini_source >= (int)MINI_BARS))) {
        ui_message("USE THE SAME KEY COLOUR"); return;
    }
    if (mini_action == MA_COPY && target == (uint32_t)mini_source) {
        mini_edit_reset(); ui_message("COPY CANCELLED"); return;
    }
    if ((mini_action == MA_DELETE || mini_action == MA_CLEAR) && ((mini_action == MA_DELETE && black >= 0 && !ms.enabled[black]) ||
        (white >= 0 && (uint32_t)white >= ms.bars[mini_edit_section]))) {
        ui_message("PICK AN EXISTING TARGET"); return;
    }
    if (mini_action != MA_COPY && mini_target != (int)target) {
        mini_target = (int8_t)target;
        ui_message("ALL 8 TRACKS");
        return;
    }
    if (mini_action == MA_CLEAR) mini_edit_clear(target);
    else if (mini_action == MA_DELETE) mini_edit_delete(target);
    else {
        if(mini_edit_copy((uint32_t)mini_source,target))mini_edit_reset();
        return;
    }
    mini_edit_reset();
}
