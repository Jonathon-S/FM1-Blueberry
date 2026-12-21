/* SPDX-License-Identifier: GPL-3.0-only */
static uint8_t mini_scope_horizontal = 2, mini_scope_vertical;
static uint32_t mini_scope_ms;
#define MINI_SCOPE_POINTS 120u
/* Header ink ends54; first knob ink107. Centre81 is nearest-pixel symmetry. */
#define MINI_COMPACT_SCOPE_Y 60u
#define MINI_COMPACT_SCOPE_HEIGHT 42u
#define MINI_COMPACT_SCOPE_CENTRE 21
#define MINI_COMPACT_SCOPE_AMPLITUDE 18u
static int16_t mini_scope_view[MINI_SCOPE_CHANNELS][MINI_SCOPE_POINTS] __attribute__((section(".noinit.scope")));
static uint32_t mini_scope_previous[MINI_SCOPE_CHANNELS];
static void mini_scope_snapshot(uint32_t first, uint32_t count)
{
    uint32_t span = MINI_SCOPE_SAMPLES >> mini_scope_horizontal;
    int16_t samples[MINI_SCOPE_SAMPLES];
    for (uint32_t t = first; t < first + count; t++) {
        /* Only copy one ring with IRQs off; searching/resampling must not delay audio or LEDs. */
        fm1_irq_off();
        uint32_t head = mini_scope_head[t], start = head - span;
        memcpy(samples, mini_scope_samples[t], sizeof samples);
        fm1_irq_on();
        /* Align rising zero crossings when there is history outside the visible window. */
        uint32_t search = (MINI_SCOPE_SAMPLES - span) / 2u;
        for (uint32_t i = 0; i < search; i++) {
            uint32_t at = start - i;
            if (samples[(at - 1u) & (MINI_SCOPE_SAMPLES - 1u)] <= 0 &&
                samples[at & (MINI_SCOPE_SAMPLES - 1u)] > 0) { start = at; break; }
        }
        for (uint32_t x = 0; x < MINI_SCOPE_POINTS; x++)
            mini_scope_view[t][x] = samples[(start + x * (span - 1u) / (MINI_SCOPE_POINTS - 1u)) & (MINI_SCOPE_SAMPLES - 1u)];
    }
}
static void mini_scope_draw(int full, int refresh)
{
    if (!refresh && fm1_ms - mini_scope_ms < 50u) return;
    mini_scope_ms = fm1_ms;
    uint32_t first = full == 1 ? 0u : full == 2 ? MINI_SCOPE_MASTER : song.sel;
    uint32_t count = full == 1 ? NTRK : 1u;
    mini_scope_snapshot(first, count);
    uint32_t dirty = 0;
    for (uint32_t t = first; t < first + count; t++) {
        uint32_t hash = 5381u;
        for (uint32_t x = 0; x < MINI_SCOPE_POINTS; x++) hash = hash * 33u + (uint16_t)mini_scope_view[t][x];
        if (refresh || mini_scope_previous[t] != hash) dirty |= 1u << (t - first);
        mini_scope_previous[t] = hash;
    }
    if (!dirty) return;
    uint32_t height = full == 1 ? 240u : full == 0 ? MINI_COMPACT_SCOPE_HEIGHT : 24u;
    /* At default height each full-screen lane draws only its own track. Taller
     * (K2) full-screen traces may cross into neighbouring lanes, so every lane
     * repaints every track, clipped to the screen. Other scopes ignore K2. */
    int overlap = full == 1 && mini_scope_vertical;
    for (uint32_t y = 0; y < height; y += full == 1 ? 30u : height) {
        /* The compact trace is one canvas and one transfer (no strip of the old trace left beside the new one). */
        uint32_t tile_height = full == 1 ? 30u : height;   /* the canvas holds 240 x 42 (gfx.c CV_MAX) */
        uint32_t lane = full == 1 ? y / 30u : 0u;
        if (full == 1 && !overlap && !(dirty & (1u << lane))) continue;
        cv_begin(240,tile_height,C_BLACK);
        if (full == 1) {
            first = overlap ? 0u : lane;
            count = overlap ? NTRK : 1u;
        }
        for (uint32_t t = first; t < first + count; t++) {
            /* Quiet Additive tracks otherwise round to a flat line; bound gain above the noise floor. */
            uint32_t peak = full == 2 ? 1024u : 64u;
            for (uint32_t x = 0; x < MINI_SCOPE_POINTS; x++) {
                int32_t sample = mini_scope_view[t][x];
                uint32_t magnitude = (uint32_t)(sample < 0 ? -sample : sample);
                if (magnitude > peak) peak = magnitude;
            }
            uint32_t amplitude = full == 0 ? MINI_COMPACT_SCOPE_AMPLITUDE : full == 2 ? 9u : 12u;
            uint32_t scale = (amplitude << (full == 1 ? mini_scope_vertical : 0u)) * 32768u / peak;
            int32_t centre = full == 1 ? 15 + (int32_t)t * 30 : full == 0 ? MINI_COMPACT_SCOPE_CENTRE : 12;
            /* The whole width, always: a quiet stretch (before a hit, or a short decay gone) is the flat line.
             * Trimming quiet edges left short hits as a lone segment on a blank row. */
            uint32_t left = 0, right = MINI_SCOPE_POINTS - 1u;
            for (uint32_t x = left + 1u; x <= right; x++) {
                int32_t a = centre - (mini_scope_view[t][x-1u] * (int32_t)scale) / 32768;
                int32_t b = centre - (mini_scope_view[t][x] * (int32_t)scale) / 32768;
                int32_t top = (int32_t)y, bottom = top + (int32_t)tile_height - 1;
                if ((a < top && b < top) || (a > bottom && b > bottom)) continue;
                /* Preserve the line's slope across strips; cv_pset crops this tile. */
                int32_t clip_top = full == 1 && !overlap ? top : 0, clip_bottom = full == 1 && !overlap ? bottom : (int32_t)height - 1;
                a = clamp(a, clip_top, clip_bottom); b = clamp(b, clip_top, clip_bottom);
                cv_line((int32_t)(x-1u)*239/(MINI_SCOPE_POINTS-1u),a-top,(int32_t)x*239/(MINI_SCOPE_POINTS-1u),b-top,full == 1 ? C_HI : C_WHITE);
            }
        }
        cv_blit(0,full == 1 ? y : MINI_COMPACT_SCOPE_Y + y);
    }
}
