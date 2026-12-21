/* SPDX-License-Identifier: GPL-3.0-only */
/* Momentary overlays: never write track parameters, locks or saved settings. */
enum { PX_TREM4, PX_TREM8, PX_TREM16, PX_TREM32, PX_LPF, PX_HPF, PX_TEL,
       PX_CRUSH, PX_DOWN, PX_OCTUP, PX_OCTDN, PX_FREEZE, PX_REVERB, PX_ECHO,
       PX_CHORUS, PX_DRIVE, PUNCH_NFX };
static const char *const PUNCH_NAME[PUNCH_NFX] = {
    "TREM 1/4", "TREM 1/8", "TREM 1/16", "TREM 1/32", "LOW PASS", "HIGH PASS", "BAND PASS",
    "BIT CRUSH", "DOWNSAMPLE", "OCT UP", "OCT DOWN", "FREEZE", "REVERB", "DELAY", "CHORUS", "DRIVE"
};
typedef struct {
    int32_t g;
    union {
        struct { int32_t f1l, f2l, f1r, f2r, f3l, f4l, cut; };
        struct { int32_t held_l, held_r, hn; };
        uint32_t t;
    };
} mini_punch_state_t;
_Static_assert(sizeof(mini_punch_state_t) == 32u, "effect-tagged punch history");
static struct {
    volatile uint16_t req;
    volatile uint8_t hold, used;
    uint32_t keybit;
    uint16_t want;
    volatile uint8_t pressure[PUNCH_NFX];
    int16_t depth[PUNCH_NFX];
    uint16_t glide;                     /* lanes whose held pressure is gliding (minimal_seq.c hysteresis) */
    int16_t rsize;                      /* REVERB depth as it reaches the size, gliding (fx_buses) */
    int32_t chorus, drive, trem[4], trem_active;
    uint32_t phase;
    int16_t trem_gain[4];
    int32_t mabs, fg;
    int32_t pitch_q;                    /* OCT UP/DOWN: every track's pitch, 1/4096 semitone, glided */
    mini_punch_state_t effect[PX_FREEZE - PX_LPF + 1u];
} punch = {.fg = 8192};
static int mini_punch_on(uint32_t fx) { return (punch.want & (1u << fx)) != 0; }
static int32_t mini_punch_target(uint32_t fx)
{
    if (!mini_punch_on(fx)) return 0;
    return mini_punch_sensitive() && punch.pressure[fx] ? (int32_t)punch.pressure[fx] * 32767 / 127 : 32767;
}
static int32_t mini_punch_drive(int32_t value)
{
    return value < 108 ? value + (((108 - value) * punch.drive) >> 15) : value;
}
/* Transient DSP values; stored track/global parameters remain untouched. */
static int32_t mini_punch_parameter(uint32_t fx, int32_t neutral, int32_t full)
{
    return neutral + (full - neutral) * punch.depth[fx] / 32767;
}
