/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>
#include "minimal_device_settings.h"
/* Carbon-contact sensing adapted from Charles Vestal's Velo / MONK-1 (GPL-3.0-only):
 * DRIVE 2, two landing samples; PA6 uses the PA10 LED probe.
 * No floating point or capture UI in the scan interrupt. */
static volatile uint8_t mini_touch_enabled;
/* The keys are switches in this view (held SEQ, the SEQ page, mutes), so an off one must be dark: no idle key floor
 * (ui_leds) and no PA10 probe, whose own current glows keys 34..40 (hal/fm1_touch.h). Sensing resumes on leaving. */
static volatile uint8_t mini_touch_dark;
typedef struct {
    uint16_t pull, minimum, baseline16;
    uint8_t active, drive_next, samples, up, serial;
    uint8_t velocity, force, ready, baseline_valid;
} mini_touch_key_t;
static volatile mini_touch_key_t mini_touch[27];
/* Fixed generic ranges (per-key calibration is archived in archive/touch-calibration/).
 * Keys 1-20 (matrix): raw strength 1023-reading, soft 0 / hard 460. Keys 21-27 (probe rise): soft 22 / hard 44.
 * Strength at or below soft is 1, at or above hard 127, linear between; note velocity and held force share it. */
#define MINI_TOUCH_MATRIX_KEYS 20u
#define MINI_VEL_CURVE_LIGHT 0xC0u   /* Settings VEL CURVE codes in mini_store_t vel_curve (minimal_seq.c mini_vel_curve) */
#define MINI_VEL_CURVE_HEAVY 0xC2u
static uint8_t mini_touch_scaled(uint32_t key, uint32_t strength)
{
    uint32_t lo = key < MINI_TOUCH_MATRIX_KEYS ? 0u : 22u, hi = key < MINI_TOUCH_MATRIX_KEYS ? 460u : 44u;
    if (strength <= lo) return 1;
    if (strength >= hi) return 127;
    return (uint8_t)(1u + (strength - lo) * 126u / (hi - lo));
}
static void mini_touch_clear(uint32_t key)
{
    volatile mini_touch_key_t *s = &mini_touch[key];
    s->active = s->ready = s->drive_next = s->force = s->samples = s->up = 0;
}
static void mini_touch_sample(uint32_t key, uint32_t value, int driven)
{
    if (key >= 20u || value > 1023u) return;
    volatile mini_touch_key_t *s = &mini_touch[key];
    if (driven) {
        s->drive_next = 0;
        if (!s->active) return;
        s->force = mini_touch_scaled(key, 1023u - value);
        if (!s->ready) {
            if (value < s->minimum) s->minimum = (uint16_t)value;
            if (s->samples < 2u) s->samples++;
            if (s->samples == 2u && s->pull < 400u) {
                s->velocity = mini_touch_scaled(key, 1023u - s->minimum);
                s->serial++;
                s->ready = 1;
            }
        }
        return;
    }
    s->pull = (uint16_t)value;
    if (!s->active && value < 900u) {
        s->active = 1; s->ready = s->samples = s->up = 0; s->minimum = 1023;
    }
    if (s->active) {
        if (value >= 600u) {
            if (++s->up >= 2u) { mini_touch_clear(key); return; }
        } else s->up = 0;
        s->drive_next = 1;
    }
}
static void mini_touch_probe(uint32_t key, uint32_t value, int pressed)
{
    if (key < 20u || key >= 27u || value > 1023u) return;
    volatile mini_touch_key_t *s = &mini_touch[key];
    if (!pressed) {
        mini_touch_clear(key);
        if (!s->baseline_valid) { s->baseline16 = (uint16_t)(value * 16u); s->baseline_valid = 1; }
        else s->baseline16 = (uint16_t)(s->baseline16 + ((int32_t)value * 16 - s->baseline16) / 8);
        return;
    }
    /* A probe needs an open-key baseline; use fixed velocity until one is available. */
    if (!s->baseline_valid) return;
    uint32_t base = s->baseline16 / 16u, rise = value > base ? value - base : 0;
    s->active = 1;
    s->force = mini_touch_scaled(key, rise);
    if (!s->ready) {
        if (!s->samples || rise > s->minimum) s->minimum = (uint16_t)rise;
        s->velocity = mini_touch_scaled(key, s->minimum);
        if (++s->samples >= 2u) { s->serial++; s->ready = 1; }
    }
}
