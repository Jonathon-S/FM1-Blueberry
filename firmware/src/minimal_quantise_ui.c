/* SPDX-License-Identifier: GPL-3.0-only */
/* QNT (GLOBAL K3) and VEL (GLOBAL2 K2) share the MET-style gesture and one edit window (one GLOBAL page
 * shows at a time; mini_page clears it): after 2 s idle a right turn snaps ON at the remembered level and a
 * left turn is OFF; inside the window turning moves the level 1..100, and below 1 is OFF. */
static void mini_toggle_turn(uint32_t slot, int32_t delta, int *on, uint32_t *level)
{
    if (!mini_quantise_edit || fm1_ms - mini_quantise_since >= 2000u) {
        mini_knob_remainder[slot] = 0;
        *on = delta > 0;
        mini_quantise_edit = (uint8_t)*on;
        delta = *on ? delta - 1 : 0;
    }
    mini_quantise_since = fm1_ms;
    if (delta) {
        int32_t next = (int32_t)*level + mini_knob_scale(slot, delta * 3);
        if (next <= 0) { *on = 0; mini_quantise_edit = 0; }
        else *level = (uint32_t)clamp(next, 1, 100);
        if (next <= 0 || (*level == 100u && delta > 0)) mini_knob_remainder[slot] = 0;
    }
}
static int16_t mini_quantise_now(void) { return control_all_qnt ? (int16_t)(control_all_qnt - 1) : ms.quantise; }
/* The next QNT / VEL setting from value (also turned on Control All's overlays). */
static MINI_LATE_CODE int16_t mini_quantise_next(int16_t value, int32_t delta)
{
    int on = value & 1;
    uint32_t level = mini_quantise_level(value);
    mini_toggle_turn(2, delta, &on, &level);
    return mini_quantise_setting(on, level);
}
static MINI_LATE_CODE uint8_t mini_vel_next(uint8_t value, int32_t delta)
{
    int on = value & 1u;
    uint32_t level = mini_vel_level(value);
    mini_toggle_turn(1, delta, &on, &level);
    return mini_vel_setting(on, level);
}
static void mini_quantise_turn(int32_t delta)
{
    int16_t *value = mini_quantise_value(song.sel), next = mini_quantise_next(*value, delta);
    if (next != *value) { *value = next; mini_changed(); }
}
static void mini_vel_turn(int32_t delta)
{
    uint8_t now = mini_vel_stored(song.sel), next = mini_vel_next(now, delta);   /* Settings VEL TRACK: the selected track's own */
    if (next != now) {
        if (ms.vel_scope) ms.track_vel[song.sel] = (uint8_t)(next + 1u); else ms.velocity_sensitivity = next;
        mini_touch_settings(); mini_changed();
    }
}
/* GLOBAL2 K4 RATE: DIV 1/4 1/8 1/8T 1/16 1/16T 1/32, FREE 1..20 Hz (mini_repeat). The turn sets the song value
 * (and the base under any playing lock) and the mode's remembered rate; turned while holding during REC, the
 * following repeats lock it. */
static void mini_repeat_set(int16_t next)
{
    if (mini_repeat_mode() == MINI_RPT_OFF || next == song.g[G_ROLL]) return;
    mini_lock_set(0, MINI_LOCAL_PARAMS + G_ROLL, next, 0);
    mini_repeat_keep(mini_repeat_mode(), next);
    int held = 0;
    for (uint32_t k = 0; k < 27u; k++) held |= key_on[k];
    mini_repeat_locked = (uint8_t)(next && held && song.rec && song.playing);
    mini_changed();
}
/* GLOBAL2 K3 RPT: OFF / DIV / FREE. RATE becomes the new mode's remembered rate (0 while OFF). */
static void mini_repeat_mode_set(int16_t next)
{
    static const uint8_t code[3] = {0u, 2u, 3u};
    uint32_t mode = (uint32_t)clamp(next, MINI_RPT_OFF, MINI_RPT_FREE);
    if (mode == mini_repeat_mode()) return;
    ms.repeat_mode = (uint8_t)((ms.repeat_mode & ~3u) | code[mode]);
    /* RATE step locks hold a rate of the mode they were written in (a DIV list index or a FREE 1..100): drop them. */
    uint32_t removed = 0;
    for (uint32_t i = 0; i < mini_extent; i++)
        if (ms.event[i].vel && mini_is_lock(&ms.event[i]) && ms.event[i].note == MINI_LOCAL_PARAMS + G_ROLL) { ms.event[i].vel = 0; removed++; }
    if (removed) mini_reindex_limit(mini_extent);
    mini_lock_set(0, MINI_LOCAL_PARAMS + G_ROLL, (int32_t)mini_repeat_mode_rate(mode), 0);
    mini_repeat_locked = 0;
    mini_changed();
}
