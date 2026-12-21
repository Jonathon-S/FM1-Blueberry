/* SPDX-License-Identifier: GPL-3.0-only */
/* Laleuca-style drive (App - Laleuca/LaleucaDriveDSP.hpp), fixed point, one channel.
 * Biased tanh shaper -> DC blocker -> low-mid "body" lift -> closing high cut ->
 * dry/wet blend with trim. Cheaper than the original: one shaper evaluation per
 * sample (no midpoint average or level-dependent drive), all curves precomputed in
 * LAL_DRIVE_COEF, and the linear stages run at half scale so every product fits in
 * 32 bits. Amount 0 with a settled ramp is an exact bypass. */
#include "lal_drive_coefficients.h"
#define LAL_DRIVE_DC 32604          /* 0.995 Q15, as Laleuca's DC blocker */
#define LAL_DRIVE_STEP 2u           /* amount steps per block: full travel in 64 blocks (~50 ms at 32 samples) */
static void lal_drive_reset(lal_drive_t *s) { memset(s, 0, sizeof *s); }
/* 32767*tanh(x/32768) for |x| up to 4.0, saturating beyond (Laleuca's curve keeps rising past 2). */
static inline int32_t lal_drive_tanh(int32_t x)
{
    int32_t a = x < 0 ? -x : x, i = a >> 8, y;
    if (i >= 512) y = LAL_DRIVE_TANH[512];
    else y = LAL_DRIVE_TANH[i] + (((LAL_DRIVE_TANH[i + 1] - LAL_DRIVE_TANH[i]) * (a & 255)) >> 8);
    return x < 0 ? -y : y;
}
static int lal_drive_active(const lal_drive_t *s, uint32_t request) { return request || s->amount; }
/* Advance the ramp once per block; returns the previous amount. Every channel of one
 * bus shares the result, so stereo stays matched. */
static uint32_t lal_drive_ramp(lal_drive_t *s, uint32_t request)
{
    uint32_t previous = s->amount, next = previous;
    if (request > 127u) request = 127u;
    if (next < request) next = next + LAL_DRIVE_STEP < request ? next + LAL_DRIVE_STEP : request;
    else if (next > request) next = next > request + LAL_DRIVE_STEP ? next - LAL_DRIVE_STEP : request;
    if (!previous && next) {                    /* coming on: no stale filter state */
        s->dc_x = s->dc_y = s->low = s->lowmid = s->high = 0;
    }
    s->amount = (uint8_t)next;
    return previous;
}
/* Process n samples from the ramp previous -> s->amount. Gains glide per sample,
 * shaper coefficients step once per block (at most LAL_DRIVE_STEP of 127). */
static MINI_RAM_CODE void lal_drive_run(lal_drive_t *s, uint32_t previous, int32_t *b, uint32_t n, const lal_drive_coef_t *table)
{
    const lal_drive_coef_t *c = &table[s->amount], *p = &table[previous];
    if (!s->amount && !previous) return;
    int32_t drive = c->drive, bias = c->bias, body = c->body, high = c->high;
    int32_t b0 = lal_drive_tanh(bias);
    int32_t wet = (int32_t)p->wet << 8, dry = (int32_t)p->dry << 8;
    int32_t wet_step = (((int32_t)c->wet << 8) - wet) / (int32_t)(n ? n : 1u);
    int32_t dry_step = (((int32_t)c->dry << 8) - dry) / (int32_t)(n ? n : 1u);
    int32_t dc_x = s->dc_x, dc_y = s->dc_y, low = s->low, lowmid = s->lowmid, hi = s->high;
    if (previous == s->amount) {            /* settled: constant gains, same arithmetic */
        int32_t wq = c->wet, dq = c->dry;
        for (uint32_t i = 0; i < n; i++) {
            int32_t x = b[i], xc = clamp(x, -131072, 131071);
            int32_t y = (lal_drive_tanh((((xc >> 2) * drive) >> 10) + bias) - b0) >> 1;
            int32_t o = y - dc_x + mulq15(dc_y, LAL_DRIVE_DC);
            dc_x = y; dc_y = o;
            low += mulq15(o - low, LAL_DRIVE_LOW);
            lowmid += mulq15(o - lowmid, LAL_DRIVE_LOWMID);
            int32_t w = clamp(o + mulq15(lowmid - low, body), -65535, 65535);
            hi += mulq15(w - hi, high);
            b[i] = (int32_t)(((int64_t)x * dq) >> 15) + (mulq15(hi, wq) << 1);
        }
        s->dc_x = dc_x; s->dc_y = dc_y; s->low = low; s->lowmid = lowmid; s->high = hi;
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        int32_t x = b[i], xc = clamp(x, -131072, 131071);
        /* Q12 drive; >>2 first keeps 131072*22528 inside 32 bits. Half-scale shaped output. */
        int32_t y = (lal_drive_tanh((((xc >> 2) * drive) >> 10) + bias) - b0) >> 1;
        int32_t o = y - dc_x + mulq15(dc_y, LAL_DRIVE_DC);
        dc_x = y; dc_y = o;
        low += mulq15(o - low, LAL_DRIVE_LOW);
        lowmid += mulq15(o - lowmid, LAL_DRIVE_LOWMID);
        int32_t w = clamp(o + mulq15(lowmid - low, body), -65535, 65535);
        hi += mulq15(w - hi, high);
        wet += wet_step; dry += dry_step;
        /* Full-scale dry may exceed 16 bits: one wide product. Wet is half scale, x2 in the gain. */
        b[i] = (int32_t)(((int64_t)x * (dry >> 8)) >> 15) + (mulq15(hi, wet >> 8) << 1);
    }
    s->dc_x = dc_x; s->dc_y = dc_y; s->low = low; s->lowmid = lowmid; s->high = hi;
}
