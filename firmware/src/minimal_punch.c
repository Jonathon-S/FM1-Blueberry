/* SPDX-License-Identifier: GPL-3.0-only */
/* Buffer-free performance effects, adapted from SLOOP's punch.c. */
#define PX_FRZ_CAP 8192u
static int32_t mini_punch_glide(int32_t value, int32_t target)
{
    if (value < target) return value + 1928 > target ? target : value + 1928;
    return value - 1928 < target ? target : value - 1928;
}
/* OCT UP / OCT DOWN: momentary +-1 octave on every track, the same pitch path as
 * Control All PITCH (voice.c). Glides 12 semitones in 8 blocks (~6 ms): no click,
 * no audible swoop. Both held cancel out. */
#define PX_OCT_STEP (12 * 4096 / 8)
static void mini_punch_octave(void)
{
    int32_t target = ((mini_punch_on(PX_OCTUP) ? 12 : 0) - (mini_punch_on(PX_OCTDN) ? 12 : 0)) * 4096;
    punch.pitch_q += clamp(target - punch.pitch_q, -PX_OCT_STEP, PX_OCT_STEP);
}
/* Latch before dispatching render jobs so both cores see the same overlays. */
static void mini_punch_block(uint32_t n)
{
    punch.want = punch.req;
    for (uint32_t i = 0; i < PUNCH_NFX; i++) punch.depth[i] = (int16_t)mini_punch_target(i);
    punch.chorus = mini_punch_glide(punch.chorus, punch.depth[PX_CHORUS]);
    punch.rsize = (int16_t)mini_punch_glide(punch.rsize, punch.depth[PX_REVERB]);
    punch.drive = mini_punch_glide(punch.drive, punch.depth[PX_DRIVE]);
    int trem = 0;
    for (uint32_t i = 0; i < 4u; i++) {
        punch.trem[i] = mini_punch_glide(punch.trem[i], punch.depth[i]);
        trem |= punch.trem[i];
    }
    punch.trem_active = trem;
    mini_punch_octave();
    if (trem) {
        if (song.playing) punch.phase = (uint32_t)(((uint64_t)clk_pos << 32) / BEAT_U);
        else punch.phase += (uint32_t)(((uint64_t)n * (uint32_t)control_global(G_BPM) << 32) / BEAT_U);
    }
    if (trem) for (uint32_t i = 0; i < 4u; i++) {
        if (!punch.trem[i]) continue;
        int32_t rhythmic = (32767 - osc_sine(punch.phase << i)) >> 1;
        punch.trem_gain[i] = (int16_t)(32767 - (((32767 - rhythmic) * punch.trem[i]) >> 15));
    }
}
static void punch_start(mini_punch_state_t *state, uint32_t effect)
{
    memset(state, 0, sizeof *state);
    if (effect <= PX_TEL) state->cut = 127 << 8;
}

/* FREEZE, before the buses (fx.c mix_block): while it plays the reverb holds (no loss); for its first
 * PX_FRZ_CAP samples the dry mix pours into it, then nothing does (the sends too: a held reverb fed
 * for ever would only get louder). rev: the reverb send; l, r: the dry mix */
static void punch_freeze_feed(int32_t *rev, const int32_t *l, const int32_t *r, uint32_t n)
{
    uint32_t i;
    mini_punch_state_t *state = &punch.effect[PX_FREEZE - PX_LPF];
    int frz = mini_punch_on(PX_FREEZE) || state->g;
    if (frz && !rev_frz) {                              /* (2.6) held from now on: the lines at half, their gain
                                                         * doubled (no step), so the loop's peaks have room (a big
                                                         * reverb held hard clipped on its int16 lines, losing level) */
        for (i = 0; i < sizeof rev_line / sizeof rev_line[0]; i++)
            rev_line[i] = (int16_t)HALF0(rev_line[i]);
        for (i = 0; i < 4u; i++)
            fx.line_lp[i] = HALF0(fx.line_lp[i]);
        punch.fg = 8192;                                /* x 8: the old x 4 on the full lines */
    }
    rev_frz = (uint8_t)frz;
    if (!rev_frz)
        return;
    for (i = 0; i < n; i++)
        rev[i] = state->t + i < PX_FRZ_CAP ? clamp(HALF0(rev[i]) + ((l[i] + r[i]) >> 4), -165000, 165000) : 0;   /* (fx_buses'
                                                         * mulq15(rev_in, 13000): no overflow) */
}

/* Whole-mix effects crossfade in/out over 64 samples; throws use the existing buses. */
static void punch_process(int32_t *l, int32_t *r, uint32_t n)
{
    int32_t want = punch.want;
    if (!rev_frz) {
        int32_t a = 0;
        for (uint32_t i = 0; i < n; i += 4u)
            a += (l[i] < 0 ? -l[i] : l[i]) + (r[i] < 0 ? -r[i] : r[i]);
        punch.mabs += (a / (int32_t)((n + 3u) / 4u) - punch.mabs) >> 7;
    } else {
        int32_t a = 0;
        for (uint32_t i = 0; i < n; i += 4u)
            a += (rev_l[i] < 0 ? -rev_l[i] : rev_l[i]) + (rev_r[i] < 0 ? -rev_r[i] : rev_r[i]);
        a = (int32_t)(((int64_t)(a / (int32_t)((n + 3u) / 4u)) * punch.fg) >> 10);
        if (a > punch.mabs + (punch.mabs >> 4)) punch.fg -= punch.fg >> 6;
        else if (a < punch.mabs - (punch.mabs >> 4) && punch.effect[PX_FREEZE - PX_LPF].t >= PX_FRZ_CAP) punch.fg += (punch.fg >> 6) + 1;
        punch.fg = clamp(punch.fg, 1024, 16384);
    }
    for (uint32_t effect = PX_LPF; effect <= PX_FREEZE; effect++) {
        if (effect == PX_OCTUP || effect == PX_OCTDN) continue;   /* pitch, not audio: mini_punch_octave */
        mini_punch_state_t *state = &punch.effect[effect - PX_LPF];
        int on = (want & (1u << effect)) != 0;
        if (!state->g) {
            if (!on) continue;
            punch_start(state, effect);
        }
        uint32_t crush = 0;
        int32_t down = 0;
        if (effect == PX_CRUSH) crush = (1u << mini_punch_parameter(PX_CRUSH, 0, 11)) - 1u;
        else if (effect == PX_DOWN) down = mini_punch_parameter(PX_DOWN, 1, 8);
        tsvf_t c1, c2;
        if (effect <= PX_TEL && (state->g > 0 || effect == PX_TEL)) {
            /* Every filter cutoff glides (BAND PASS too: its low edge follows the same glide). */
            int32_t target = mini_punch_parameter(effect, 127 << 8, (effect == PX_LPF ? 52 : effect == PX_HPF ? 88 : 96) << 8);
            /* BAND PASS keeps its instant full-depth shape when pressure is off. */
            state->cut = effect == PX_TEL && !mini_punch_sensitive() ? target : state->cut + clamp(target - state->cut, -64, 64);
        }
        if (effect >= PX_LPF && effect <= PX_TEL) {
            tsvf_coef(&c1, effect == PX_HPF ? (167 << 8) - state->cut : state->cut, 90);
            if (effect == PX_TEL) tsvf_coef(&c2, ((127 << 8) - state->cut) * 58 / 31, 40);
        }
        /* LOW PASS, HIGH PASS, CRUSH, DOWN: pressure sets how far they go, and they are fully in (PUNCH FX VELOCITY ON
         * scaled both, so the audible depth followed pressure squared). BAND PASS and FREEZE keep their blend. */
        int32_t target = punch.depth[effect];
        if (target && effect != PX_TEL && effect != PX_FREEZE) target = 32767;
        for (uint32_t i = 0; i < n; i++) {
            int32_t x = l[i], y = r[i], wl = x, wr = y, m = (x + y) >> 1;
            switch (effect) {
            case PX_LPF:
                wl = tsvf_lp(&c1, x >> 1, &state->f1l, &state->f2l) << 1;
                wr = tsvf_lp(&c1, y >> 1, &state->f1r, &state->f2r) << 1;
                break;
            case PX_HPF:
                wl = x - (tsvf_lp(&c1, x >> 1, &state->f1l, &state->f2l) << 1);
                wr = y - (tsvf_lp(&c1, y >> 1, &state->f1r, &state->f2r) << 1);
                break;
            case PX_TEL: {
                int32_t b = tsvf_lp(&c1, m >> 1, &state->f1l, &state->f2l);
                b -= tsvf_lp(&c2, b, &state->f3l, &state->f4l);
                wl = wr = softclip(b << 2) >> 1;
                break;
            }
            case PX_CRUSH:
                wl = x >= 0 ? (int32_t)((uint32_t)x & ~crush) : -(int32_t)((uint32_t)-x & ~crush);
                wr = y >= 0 ? (int32_t)((uint32_t)y & ~crush) : -(int32_t)((uint32_t)-y & ~crush);
                break;
            case PX_DOWN:
                if (state->hn > down) state->hn = down;
                if (--state->hn <= 0) { state->hn = down; state->held_l = x; state->held_r = y; }
                wl = state->held_l; wr = state->held_r;
                break;
            case PX_FREEZE: {
                int32_t c = state->t < PX_FRZ_CAP ? (int32_t)(state->t << 2) : 32767;
                int32_t fl = (rev_l[i] * punch.fg) >> 10, fr = (rev_r[i] * punch.fg) >> 10;
                wl = x + ((((fl - x) >> 3) * (c >> 3)) >> 9);
                wr = y + ((((fr - y) >> 3) * (c >> 3)) >> 9);
                break;
            }
            default: break;
            }
            if (state->g < target) state->g = state->g + 512 > target ? target : state->g + 512;
            else if (state->g > target) state->g = state->g - 512 < target ? target : state->g - 512;
            l[i] = x + ((((wl - x) >> 3) * (state->g >> 3)) >> 9);
            r[i] = y + ((((wr - y) >> 3) * (state->g >> 3)) >> 9);
            if (effect == PX_FREEZE) state->t++;
        }
    }
}
