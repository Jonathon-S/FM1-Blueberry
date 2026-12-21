/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include "additive_quality_state.h"

/* Include after tsvf_t, a_filter(), softclip(), and clamp(). There are no
 * track/global/recipe reads. The caller latches eligibility from the owning
 * voice recipe and supplies rate-correct coefficients.
 * Oscillators, source bands/noise, envelopes and final VCA remain elsewhere.
 *
 * This is a NEW sound profile, not an exact replacement for the old path.
 * Both modes have six source-sample latency. The 11-tap halfband FIR has
 * finite rejection; reduced-rate nonlinear drive can generate aliases even
 * with input anti-aliasing. High-register/drive quality and full-rate fallback
 * CPU must be measured; this helper does not assert either is acceptable. */
enum {
    A_QUALITY_INVALID = 0,
    A_QUALITY_HALF = 1,
    A_QUALITY_FULL = 2,
    A_QUALITY_TRANSITION = 4
};

typedef struct {
    const tsvf_t *coef;             /* Selected rate: 44.1k or 22.05k. */
    int32_t *ic1, *ic2;             /* Existing owning-voice SVF state. */
    int32_t damping;
    uint32_t previous_drive, target_drive; /* Q11, each 2048..32768. */
    uint8_t filter_type;            /* 0 bypass, existing types 1..4. */
    uint8_t full_rate;              /* Explicit, externally priced fallback. */
} a_quality_params_t;

static inline void a_quality_reset(a_quality_state_t *s,
                                  int32_t source_seed, int32_t output_seed,
                                  uint32_t full_rate)
{
    source_seed = clamp(source_seed, -65535, 65535);
    output_seed = clamp(output_seed, -65535, 65535);
    for (uint32_t i = 0; i < 11; ++i) s->history[i] = source_seed;
    s->reduced_previous = output_seed;
    s->last_output = s->fade_from = output_seed;
    s->next = 0;
    s->ready = 1;
    s->full_rate = full_rate != 0;
    s->fade_remaining = 0;
}

static inline void a_quality_push(a_quality_state_t *s, int32_t x)
{
    s->history[s->next] = clamp(x, -65535, 65535);
    if (++s->next == 11) s->next = 0;
}

/* age 0 is the most recently pushed sample; age is always a constant 0..10. */
static inline int32_t a_quality_past(const a_quality_state_t *s, uint32_t age)
{
    uint32_t at = (uint32_t)s->next + 10u - age;
    if (at >= 11u) at -= 11u;
    return s->history[at];
}

static inline int32_t a_quality_decimate(const a_quality_state_t *s)
{
    /* Symmetric halfband [1,0,-5,0,20,32,20,0,-5,0,1]/64.
     * DC gain is exactly one, Nyquist response zero, group delay five.
     * With input <=65535, even the sum of absolute products is <=5,504,940
     * (84*65535), well inside int32. Use multiplication, not signed shifts. */
    int32_t a = a_quality_past(s, 0) + a_quality_past(s, 10);
    int32_t b = a_quality_past(s, 2) + a_quality_past(s, 8);
    int32_t c = a_quality_past(s, 4) + a_quality_past(s, 6);
    return (a - 5*b + 20*c + 32*a_quality_past(s, 5)) >> 6;
}

static inline int32_t a_quality_drive(int32_t value, int32_t gain)
{
    int32_t x = clamp(value, -65535, 65535);
    if (gain <= 2048) return x;
    /* |x*gain|<=65535*32768<INT32_MAX. Same waveshaper/near-unity blend
     * formula as the old path, sampled at the selected physical times. */
    int32_t clipped = softclip((x*gain) >> 11);
    if (gain >= 2304) return clipped;
    int32_t wet = (gain-2048)*128;
    /* Positive saturation preserves sign: |clipped-x|<=65535. */
    return x + (((clipped-x)*wet) >> 15);
}

static inline int32_t a_quality_filter(int32_t value,
                                     const a_quality_params_t *p)
{
    if (!p->filter_type) return clamp(value, -65535, 65535);
    int32_t y = a_filter(p->coef, p->damping, clamp(value, -30000, 30000),
                         p->ic1, p->ic2, p->filter_type);
    /* Explicit NEW-profile headroom before full-rate reconstruction/VCA.
     * This differs from old low-velocity/high-resonance clipping order. */
    return clamp(y, -65535, 65535);
}

static inline int32_t a_quality_transition(a_quality_state_t *s, int32_t value)
{
    if (s->fade_remaining) {
        uint32_t elapsed = 32u-s->fade_remaining;
        /* Values and difference are bounded by 65535 and 131070. */
        value = s->fade_from + ((value-s->fade_from)*(int32_t)elapsed)/32;
        --s->fade_remaining;
    }
    s->last_output = value;
    return value;
}

/* Exactly one complete 32-physical-frame block. Returns the executed mode,
 * plus TRANSITION if a fallback/rate change was smoothed in this block.
 * INVALID leaves all supplied state and samples untouched. The caller must
 * treat that as an invariant failure, not silently drop a voice.
 *
 * Call reset explicitly on voice allocation/reuse before the first block.
 * Preserve history, reduced_previous, filter states and mode across blocks
 * and journal restores. Do not use final-output s->last as this history.
 * The caller still advances all full-rate VCA/ADSR/last-sample ramps by 32. */
static inline uint32_t a_quality_process(a_quality_state_t *s, int32_t *mix,
                                        uint32_t n,
                                        const a_quality_params_t *p)
{
    if (!s || !mix || !p || n != 32u || s->ready != 1u || s->next >= 11u ||
        s->fade_remaining > 32u || s->full_rate > 1u || p->full_rate > 1u ||
        p->filter_type > 4u || p->previous_drive < 2048u ||
        p->previous_drive > 32768u || p->target_drive < 2048u ||
        p->target_drive > 32768u ||
        (p->filter_type && (!p->coef || !p->ic1 || !p->ic2 ||
                           p->damping < 0 || p->damping > 8192)))
        return A_QUALITY_INVALID;

    if (p->full_rate != s->full_rate) {
        s->full_rate = p->full_rate;
        s->fade_from = s->last_output;
        s->fade_remaining = 32;
    }
    uint32_t result = p->full_rate ? A_QUALITY_FULL : A_QUALITY_HALF;
    if (s->fade_remaining) result |= A_QUALITY_TRANSITION;
    int32_t step = (int32_t)p->target_drive-(int32_t)p->previous_drive;
    int32_t drive = (int32_t)p->previous_drive*32;

    /* Select the rate once per block. The params are immutable and none of
     * the loop's state updates can change the selected mode. */
    if (p->full_rate) {
        for (uint32_t i = 0; i < n; i += 2u) {
            a_quality_push(s, mix[i]);
            a_quality_push(s, mix[i+1u]);
            mix[i] = a_quality_filter(a_quality_drive(a_quality_past(s, 7),
                                                      drive >> 5), p);
            drive += step;
            mix[i+1u] = a_quality_filter(a_quality_drive(a_quality_past(s, 6),
                                                         drive >> 5), p);
            drive += step;
            s->reduced_previous = mix[i+1u];
        }
    } else {
        for (uint32_t i = 0; i < n; i += 2u) {
            a_quality_push(s, mix[i]);
            a_quality_push(s, mix[i+1u]);
            int32_t current = a_quality_filter(
                a_quality_drive(a_quality_decimate(s), (2*drive+step) >> 6), p);
            drive += 2*step;
            mix[i] = s->reduced_previous;
            mix[i+1u] = (s->reduced_previous+current) >> 1;
            s->reduced_previous = current;
        }
    }
    /* Transition output never feeds the FIR, SVF or reduced_previous.
     * Applying the SAME blend after processing is therefore exact. Settled
     * blocks avoid all 32 transition branches and 31 redundant last stores.
     * Transition blocks pay the additional pass; that cost must be priced. */
    if (s->fade_remaining) {
        for (uint32_t i = 0; i < n; ++i)
            mix[i] = a_quality_transition(s, mix[i]);
    } else {
        s->last_output = mix[n-1u];
    }
    return result;
}
