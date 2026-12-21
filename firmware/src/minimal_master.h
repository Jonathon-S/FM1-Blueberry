/* SPDX-License-Identifier: GPL-3.0-only */
/* Final stereo bus, before output volume and the existing protective limiter. */
#include "minimal_master_coefficients.h"
#define MINI_MASTER_UNITY 16384        /* makeup gain Q14 */
static struct {
    lal_drive_t sat[2];             /* MAKEUP SAT, left/right (lal_drive.h) */
    int32_t envelope, gain, applied, fraction;
    int32_t threshold, slope, makeup;   /* smoothed COMP controls: log2 Q16, Q16, Q14 */
    uint32_t attack_alpha, release_alpha;
    uint16_t attack, release, samples;
} mini_master __attribute__((section(".pool")));
/* Core0 bus writer; foreground snapshots only while the MASTER page is open. */
static volatile int32_t mini_master_input_peak, mini_master_gr;
static void mini_master_reset(void)
{
    memset(&mini_master, 0, sizeof mini_master);
    mini_master.gain = mini_master.applied = 32768;
    mini_master.threshold = (int32_t)MINI_COMP_THR_LOG2[12];mini_master.makeup = MINI_MASTER_UNITY;
    mini_master_input_peak = mini_master_gr = 0;
}
/* MAKEUP 0..12 is clean gain in dB; 13..24 keeps +12 dB and adds SAT 1..100 %. */
static int32_t mini_master_makeup_db(uint32_t makeup) { return makeup > 12u ? 12 : (int32_t)makeup; }
static int32_t mini_master_sat_percent(uint32_t makeup) { return makeup > 12u ? 1 + ((int32_t)clamp(makeup, 13, 24) - 13) * 9 : 0; }
/* SAT request 0..127: the MAKEUP saturation pushed by punch-in DRIVE. */
static uint32_t mini_master_sat_request(void)
{
    return (uint32_t)mini_punch_drive((mini_master_sat_percent(ms.master_makeup) * 127 + 50) / 100);
}
static int mini_master_comp_requested(void) { return ms.master_ratio || ms.master_makeup; }
/* log2 in Q16 for x > 0, from a 257-point table: one normalise and one interpolation. */
static int32_t mini_log2_q16(uint32_t x)
{
    uint32_t e = 31u - (uint32_t)__builtin_clz(x), f = (x << (31u - e)) & 0x7FFFFFFFu;
    uint32_t i = f >> 23, r = (f >> 15) & 255u;
    return (int32_t)((e << 16) + MINI_LOG2_FRAC[i] + (((MINI_LOG2_FRAC[i + 1u] - MINI_LOG2_FRAC[i]) * r) >> 8));
}
/* 2^(y/65536) in Q15 for y <= 0. */
static int32_t mini_exp2_q15(int32_t y)
{
    uint32_t a = (uint32_t)-y, n = a >> 16, f = a & 0xFFFFu, i = f >> 8, r = f & 255u;
    if (n >= 16u) return 0;
    int32_t v = MINI_EXP2_NEG[i] - (int32_t)(((uint32_t)(MINI_EXP2_NEG[i] - MINI_EXP2_NEG[i + 1u]) * r) >> 8);
    return v >> n;
}
/* Move a smoothed control toward its request by at most step per block. */
static int32_t mini_master_glide(int32_t current, int32_t target, int32_t step)
{
    return current + clamp(target - current, -step, step);
}
static int mini_master_active(void)
{
    return mini_master_sat_request() || mini_master_comp_requested() || mini_master.sat[0].amount || mini_master.envelope ||
           mini_master.applied != 32768 || mini_master.slope || mini_master.makeup != MINI_MASTER_UNITY;
}
/* exp(-n/(tau*fs)), without floating point or per-block transcendental work. */
static uint32_t mini_master_alpha(uint32_t ms, uint32_t n)
{
    uint32_t pole=MINI_MASTER_POLE[ms], power=1u<<30;
    while(n) {
        if(n&1u)power=(uint32_t)(((uint64_t)power*pole)>>30);
        pole=(uint32_t)(((uint64_t)pole*pole)>>30);n>>=1;
    }
    return (1u<<30)-power;
}
/* Exact Q16 blend for the bus: one wide product rather than two split
 * multiplies. Master wet is bounded to 0..65536. */
static inline int32_t mini_master_mulq16(int32_t a,uint32_t wet)
{
    return (int32_t)(((int64_t)a*wet)>>16);
}
/* Signed division rounds toward zero, including negative products with a residue.
 * Legal sample/gain products fit in 48 bits, leaving room for the bias. */
static inline int32_t mini_master_gain_sample(int32_t sample, int32_t gain)
{
    int64_t product = (int64_t)sample * gain;
    return (int32_t)((product + (product < 0 ? 32767 : 0)) >> 15);
}
static MINI_RAM_CODE void mini_master_process(int32_t *l, int32_t *r, uint32_t n)
{
    int32_t peak = 0;                                    /* COMP -> MAKEUP gain -> SAT */
    int32_t target = 32768, previous = mini_master.applied;
    int comp = mini_master_comp_requested();
    if (comp || mini_master_scope_open) {
        for (uint32_t i = 0; i < n; i++) {
            int32_t a = l[i] < 0 ? -l[i] : l[i], b = r[i] < 0 ? -r[i] : r[i];
            if (a > peak) peak = a;
            if (b > peak) peak = b;
        }
    }
    /* Control glides: <=0.25 dB threshold and 1/64 slope per block; no zipper on knob steps. */
    mini_master.threshold = mini_master_glide(mini_master.threshold, (int32_t)MINI_COMP_THR_LOG2[clamp(ms.master_threshold, 0, 36)], 2722);
    mini_master.slope = mini_master_glide(mini_master.slope, (int32_t)MINI_COMP_SLOPE[clamp(ms.master_ratio, 0, 8)], 1024);
    mini_master.makeup = mini_master_glide(mini_master.makeup, (int32_t)MINI_DB_GAIN_Q14[mini_master_makeup_db(ms.master_makeup)], 256);
    if (comp || mini_master.slope) {
        if(mini_master.attack!=ms.master_attack || mini_master.release!=ms.master_release || mini_master.samples!=n) {
            mini_master.attack=ms.master_attack;mini_master.release=ms.master_release;mini_master.samples=(uint16_t)n;
            mini_master.attack_alpha=mini_master_alpha(ms.master_attack,n);
            mini_master.release_alpha=mini_master_alpha(ms.master_release,n);
        }
        uint32_t alpha=peak>mini_master.envelope?mini_master.attack_alpha:mini_master.release_alpha;
        /* Carry the fractional envelope error: long releases must not stall above silence. */
        int64_t delta=(int64_t)(peak-mini_master.envelope)*alpha+mini_master.fraction;
        int32_t advance=(int32_t)(delta>>30);
        mini_master.fraction=(int32_t)(delta-(int64_t)advance*(1u<<30));
        mini_master.envelope+=advance;
        /* Log-domain ratio: gain = -(level - threshold) * (1 - 1/ratio) above the threshold. */
        if (mini_master.envelope > 0 && mini_master.slope) {
            int32_t over = mini_log2_q16((uint32_t)mini_master.envelope) - mini_master.threshold;
            if (over > 0) target = mini_exp2_q15(-(int32_t)(((int64_t)over * mini_master.slope) >> 16));
        }
    } else mini_master.envelope = mini_master.fraction = 0;
    if(mini_master_scope_open) {
        if(peak>mini_master_input_peak)mini_master_input_peak=peak;
        int32_t reduction=32768-(target<mini_master.gain?target:mini_master.gain);
        if(reduction>mini_master_gr)mini_master_gr=reduction;
    }
    mini_master.gain = target;
    /* MAKEUP: 0..+12 dB after the gain-reduction meter. */
    target = (int32_t)(((int64_t)target * mini_master.makeup) >> 14);
    mini_master.applied=target;
    if (target != 32768 || previous != 32768) {
        int32_t step = (target - previous) / (int32_t)(n ? n : 1u);
        for (uint32_t i = 0; i < n; i++) {
            int32_t gain = i + 1u == n ? target : previous + step * (int32_t)(i + 1u);
            l[i] = mini_master_gain_sample(l[i], gain);
            r[i] = mini_master_gain_sample(r[i], gain);
        }
    }
    /* SAT after makeup, one shared ramp so both channels stay matched. */
    uint32_t sat = mini_master_sat_request();
    if (lal_drive_active(&mini_master.sat[0], sat)) {
        uint32_t ramp = lal_drive_ramp(&mini_master.sat[0], sat);
        (void)lal_drive_ramp(&mini_master.sat[1], sat);
        lal_drive_run(&mini_master.sat[0], ramp, l, n, LAL_DRIVE_COEF);
        lal_drive_run(&mini_master.sat[1], ramp, r, n, LAL_DRIVE_COEF);
    }
}
