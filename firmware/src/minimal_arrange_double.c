/* SPDX-License-Identifier: GPL-3.0-only */
/* Replace the new half with a repeat, including empty source bars. */
static int mini_edit_double(void)
{
    uint32_t section = mini_edit_section, bars = ms.bars[section], count = 0, removed = 0, dst = 0;
    mini_double_warning = 0;
    if (bars > MINI_BARS / 2u) {
        return 0;
    }
    for (uint32_t i = 0; i < mini_extent; i++) {
        const mini_event_t *e = &ms.event[i];
        if (!e->vel || e->section != section) continue;
        if (e->step < bars * 16u) count++;
        else if (e->step < bars * 32u) removed++;
    }
    if (mini_used - removed + count > MINI_EVENTS) {
        mini_double_warning = "SONG MEMORY FULL";
        return 0;
    }
    mini_history_reset();
    mini_finish_recordings();
    for (uint32_t i = 0; i < mini_extent; i++) {
        mini_event_t *e = &ms.event[i];
        if (e->vel && e->section == section && e->step >= bars * 16u && e->step < bars * 32u) {
            e->vel = 0;
        }
    }
    for (uint32_t i = 0; i < mini_extent; i++)
        if (ms.event[i].vel && ms.event[i].section == section && ms.event[i].step < bars * 16u) {
            while (ms.event[dst].vel) dst++;
            ms.event[dst] = ms.event[i];
            mini_timing[dst] = mini_timing[i];
            if (mini_extent <= dst) mini_extent = dst + 1u;
            ms.event[dst].step += (uint8_t)(bars * 16u);
        }
    uint32_t mask = (1u << bars) - 1u;
    ms.bar_off[section] = (uint16_t)((ms.bar_off[section] & ~(mask << bars)) |
                                  ((ms.bar_off[section] & mask) << bars));
    ms.bars[section] = (uint8_t)(bars * 2u);
    mini_loop = 0;
    mini_edit_resume(song.playing && mini_section == section && mini_bar >= bars && mini_bar < bars * 2u);
    mini_changed();
    return 1;
}

/* Keep the first half, with the discarded notes/locks in the existing undo journal. */
static int mini_edit_half(void)
{
    uint32_t section = mini_edit_section, bars = ms.bars[section], keep = bars / 2u;
    mini_double_warning = 0;
    if (!keep) { mini_double_warning = "1 BAR MINIMUM"; return 0; }
    mini_finish_recordings();
    mini_history_halve(section);
    for (uint32_t i = 0; i < mini_extent; i++) {
        mini_event_t *e = &ms.event[i];
        if (!e->vel || e->section != section || e->step < keep * 16u || e->step >= bars * 16u) continue;
        mini_history_event(i, NTRK);
        e->vel = 0;
    }
    mini_history_end();
    ms.bars[section] = (uint8_t)keep;
    uint32_t mask = (1u << keep) - 1u;
    if ((ms.bar_off[section] & mask) == mask) ms.bar_off[section] &= (uint16_t)~1u;
    mini_loop = 0;
    int changed_playback = mini_section == section && mini_bar >= keep;
    if (changed_playback) mini_bar = (uint8_t)mini_first_bar(section);
    mini_edit_resume(changed_playback);
    mini_changed();
    return 1;
}
