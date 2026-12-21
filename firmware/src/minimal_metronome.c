/* SPDX-License-Identifier: GPL-3.0-only */
/* The next MET on / level (also turned on Control All's overlay). */
static MINI_LATE_CODE void mini_metronome_next(uint32_t slot,int32_t delta,int16_t *on_out,int16_t *level_out)
{
    int16_t on = *on_out, level = *level_out;
    if (!mini_metro_edit || fm1_ms - mini_metro_since >= 2000u) {
        mini_knob_remainder[slot] = 0;
        on = delta > 0;
        if (on) {
            if (!level) level = 32;
            mini_metro_edit = 1;
            delta--;
        } else { delta = 0; mini_metro_edit = 0; }
    }
    mini_metro_since = fm1_ms;
    if (delta) {
        int32_t next = level + mini_knob_scale(slot, delta * 3);
        if (next <= 0) { on = 0; mini_metro_edit = 0; }
        else level = (int16_t)clamp(next, 1, 127);
        if (next <= 0 || (level == 127 && delta > 0)) mini_knob_remainder[slot] = 0;
    }
    *on_out = on; *level_out = level;
}
static void mini_metronome_turn(uint32_t slot,int32_t delta)
{
    int16_t on = song.g[G_CLOCK], level = song.g[G_DRLVL];
    mini_metronome_next(slot, delta, &on, &level);
    if (on != song.g[G_CLOCK] || level != song.g[G_DRLVL]) {
        song.g[G_CLOCK] = on;
        song.g[G_DRLVL] = level;
        mini_changed();
    }
}
