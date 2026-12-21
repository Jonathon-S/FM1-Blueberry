/* SPDX-License-Identifier: GPL-3.0-only */
/* ATMO KEY: one resonator tuned to the note, so a bed or texture takes the pitch of the key the way breath
 * does in a pipe. KEY 0 never reaches this file: the bed is exactly as before.
 *
 * A Chamberlin state-variable band-pass, f = 2 sin(pi fc / fs) from the voice's own phase increment (glide,
 * PITCH and vibrato included), in Q24 so the lowest notes stay in tune. The input is scaled by 1/Q (unity gain
 * at the centre), and the band is brought back up by sqrt(2 / (f q)): the gain that keeps white noise at the
 * same level whatever the note and whatever the resonance. The band is never narrower than 6 Hz (low notes
 * would otherwise ring like a struck bar), and the centre stops at 6 kHz (stable; the top keys stop rising).
 * Per sample: two 64-bit and three 32-bit multiplies. Per block: the coefficients, one integer square root. */
#pragma once
#include <stdint.h>

typedef struct { int32_t bp, lp; } atmo_key_state_t;   /* Q8 above the signal */

static inline uint32_t atmo_key_isqrt(uint32_t x)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > x) b >>= 2;
    while (b) { if (x >= r + b) { x -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return r;
}
static inline int32_t atmo_key_clamp(int32_t x, int32_t limit) { return x < -limit ? -limit : x > limit ? limit : x; }

/* key: 1..63 (the knob above its stored 64); inc: f / fs * 2^32; pcm: the texture, replaced in place. */
static void atmo_key_block(atmo_key_state_t *s, uint32_t key, uint32_t inc, int32_t *pcm, uint32_t n)
{
    if (!s || !pcm || !key || !n) return;
    if (key > 63u) key = 63u;
    if (inc < 1947001u) inc = 1947001u;              /* 20 Hz */
    if (inc > 584115552u) inc = 584115552u;          /* 6 kHz */
    uint32_t w = (uint32_t)(((uint64_t)inc * 105414357u) >> 32);          /* 2 pi fc / fs, Q24 */
    uint32_t w2 = (uint32_t)(((uint64_t)w * w) >> 24);
    int32_t f = (int32_t)(w - (uint32_t)(((uint64_t)w2 * w) >> 24) / 24u);   /* 2 sin(pi fc / fs), Q24 */
    uint32_t q = (65536u * 3969u) / (3u * 3969u + key * key * 42u);       /* 1 / Q, Q16: Q 3 (KEY 1) .. 45 (KEY 63) */
    uint32_t widest = (uint32_t)(38296000000ull / inc);                   /* 6 Hz / fc, Q16 */
    if (q < widest) q = widest;
    if (q > 21845u) q = 21845u;                                           /* (never above the KEY 1 damping) */
    uint32_t fq = (uint32_t)(((uint64_t)(uint32_t)f * q) >> 16);          /* f / Q, Q24 */
    if (fq < 2048u) fq = 2048u;
    uint32_t norm = atmo_key_isqrt((uint32_t)((1ull << 41) / fq));        /* sqrt(2 / (f q)), Q8 */
    if (norm > 16384u) norm = 16384u;
    /* KEY blends the tuned band in and the bed out; a little breath (15 %) stays under the note at the top.
     * A pitched band sounds louder than a bed of the same level: it enters at 0.7. */
    int32_t wet = (int32_t)(key * 32767u / 63u), dry = 32767 - ((wet * 27853) >> 15);
    int32_t gain = (int32_t)((norm * (uint32_t)((wet * 22938) >> 15)) >> 15);   /* Q8 */
    int32_t bp = s->bp, lp = s->lp, damping = (int32_t)q;
    for (uint32_t i = 0; i < n; i++) {
        int32_t in = atmo_key_clamp(pcm[i], 32767);
        int32_t x = (in * damping) >> 8;                                  /* the input over Q, Q8 */
        lp += (int32_t)(((int64_t)bp * f) >> 24);
        int32_t hp = x - lp - (((bp >> 8) * damping) >> 8);
        bp += (int32_t)(((int64_t)hp * f) >> 24);
        bp = atmo_key_clamp(bp, 8000000);
        lp = atmo_key_clamp(lp, 8000000);
        pcm[i] = ((in * dry) >> 15) + (((bp >> 8) * gain) >> 8);
    }
    s->bp = bp;
    s->lp = lp;
}
