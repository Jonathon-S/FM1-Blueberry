/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>

/* NEW count==0, compact==0 recipes only. May overlay phase[16], never
 * va_phase, noise/VA envelopes, ic1/ic2, or the final-output de-click state.
 * Copy this entire object in the existing voice interruption journal. */
typedef struct {
    int32_t history[11];
    int32_t reduced_previous;
    int32_t last_output;
    int32_t fade_from;
    uint8_t next, ready, full_rate, fade_remaining;
} a_quality_state_t;

_Static_assert(sizeof(a_quality_state_t) <= 64,
               "new quality history must fit the unused partial-phase array");
