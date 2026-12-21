/* SPDX-License-Identifier: GPL-3.0-only */
#include "minimal_punch.h"
#include "minimal_scope.h"
/* Separate sine oscillators leave preset LFO modulation intact. */
static void mod_tick(track_t *t)
{
    for (uint32_t i = 0; i < MOD_COUNT / 2u; i++)
        t->mod_ph[i] += LFO_INC[(uint32_t)t->mod[i * 2u] & 127u];
}
static int32_t mod_trem_gain(const track_t *t)
{
    int32_t wave = (osc_sine(t->mod_ph[0]) + 32768) >> 1;
    int32_t normal = 32767 - mulq15(wave, t->mod[MOD_TREM_DEPTH] * 258);
    for (uint32_t i = 0; i < 4u; i++) {
        if (!punch.trem[i]) continue;
        normal = mulq15(normal, punch.trem_gain[i]);
    }
    return normal;
}
static int32_t mod_pitch(const track_t *t)
{
    /* Pitch uses 4096 units per semitone. Depth is cubic in the knob position so the lower
     * half stays subtle: 32 ~ +/-1.6, 64 ~ +/-12.6, 96 ~ +/-43 and 127 ~ +/-99 cents. */
    uint32_t phase=t->engine==6u ? t->mod_ph[1]&0xE0000000u : t->mod_ph[1];
    int32_t depth=t->mod[MOD_VIB_DEPTH], cubed=depth*depth*depth/127;
    return osc_sine(phase) * cubed / (127 << 10);
}

/* ENV 2/2 CUT and AMT and the filter LFO (FDEP): the sound's own per-voice low-pass, apart from the track's DJ
 * filter (TONE), which stays the user's manual tone. */
static int32_t mod_tone(const track_t *t) {(void)t;return 64;}
/* Whether the filter is switched in from the user's side: CUT below 127 (a recipe with its own filter loads below
 * 127), AMT or the filter LFO. All open leaves it out (no cost). */
static int mod_filter_on(const track_t *t)
{
    return t->p[P_FCUT]<127 || t->p[P_ED_FLT] || t->mod[MOD_FILTER_DEPTH] || t->p[P_LD_FLT];
}
/* The resting cutoff (0..127 << 8, unclamped). CUT is absolute: 0 fully closed, 127 fully open, and a preset loads
 * with CUT at its recipe's own rest (wt_rest_cut). The one floor left: a recipe authored brighter than 127 (recipe
 * argument above 127; one CHIP sound, 128) keeps that extra at CUT 127, so it loads exactly as authored. FDEP sweeps
 * centred on CUT (+-FDEP/4 steps). */
static int32_t mod_filter_cut(const track_t *t,int32_t recipe)
{
    int32_t cut=t->p[P_FCUT];if(cut>=127 && recipe>127)cut=recipe;
    return cut*256-((osc_sine(t->mod_ph[2])*t->mod[MOD_FILTER_DEPTH])>>9);
}
/* AMT: the envelope (Q15, 32768 at its peak) moves the cutoff from CUT, up (positive) or down; either end spans the
 * whole range at the peak (+63 from CUT 0: fully open), so a closed CUT and a positive AMT pluck every note. */
static int32_t mod_filter_env(const track_t *t,int32_t env)
{
    return env*t->p[P_ED_FLT]*127/(t->p[P_ED_FLT]>0?63*128:64*128);
}
static int32_t mod_filter(const track_t *t)
{
    int32_t v=t->p[P_TFLT]+t->p[P_E0]-64;
    if(v<=0)v-=t->vel_tone; /* VEL: a softer note closes below HOME TONE; the high-pass side keeps its setting */
    return clamp(v,-64,63);
}
