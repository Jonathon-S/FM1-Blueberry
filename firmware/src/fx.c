/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Effects: per-track DIST insert, then pre/post-fader sends into shared chorus, tempo delay and reverb buses.
 * Stereo dry mix; the chorus and the reverb come back in stereo, the delay in the middle. */
#define SL_SLOPE 256
#define DLY_LEN 65536u           /* 1.49 s: 1/4 down to 41 BPM, 1/8 dotted down to 31, 1/4 dotted down to 61 (clamped below) */
#define DLY_FADE 512u           /* 11.6 ms between stationary taps; no pitch sweep. */
#define CHO_LEN 256u
_Static_assert(CHO_LEN > 154u + 82u + 1u && !(CHO_LEN & (CHO_LEN - 1u)), "chorus interpolation history fits the ring");
static int16_t dly_buf[DLY_LEN] __attribute__((section(".pool")));
static int16_t cho_buf[CHO_LEN] __attribute__((section(".pool")));
/* the reverb: two input diffusers, then four delay lines mixed by a Hadamard matrix (a feedback delay
 * network: every echo feeds all four, so it thickens instead of ringing like a comb), damped in the
 * loop, one line slowly modulated (no metallic tone on long tails); left and right take different lines */
#define REV_MOD 12               /* samples the modulated line moves (+-) */
static const uint16_t REV_LINE[4] = {1559, 1931, 2389, 2791};   /* 35..63 ms, coprime */
static const uint16_t REV_AP[2] = {556, 441};
static int16_t rev_line[1559 + 1931 + 2389 + 2791 + REV_MOD + 2] __attribute__((section(".pool")));
static int16_t rev_ap[556 + 441] __attribute__((section(".pool")));   /* (was .lowram: that SRAM holds RAM code now, app.ld) */
static struct {
    uint32_t dly_w, cho_w, cho_ph, rev_ph;
    uint32_t dly_from, dly_to, dly_pos, dly_key;   /* (dly_key: TIME and tempo when fx_delay_begin last ran) */
    int32_t dly_lp, cho_lp[2];
    uint16_t line_i[4], ap_i[2];
    uint8_t cho_quiet;              /* the chorus' blocks of silence */
    uint8_t rev_live;               /* a send has reached the reverb since its lines were last cleared */
    int32_t line_lp[4];
    int32_t dly_hp;                 /* Q6 */
} fx;
static volatile uint8_t rev_frz;         /* punch-in FREEZE (punch.c): the reverb holds, no loss, no damping */
/* Zero is the uninitialised marker in NOLOAD pool RAM; gain is stored +1. */
static int32_t rev_return_q15 __attribute__((section(".pool")));
static int32_t rev_l[CTL], rev_r[CTL];   /* the reverb's own return of this block (FREEZE plays it) */
static volatile uint32_t audio_last_signal_ms; /* output activity between main-loop quiet checks */

#include "lal_drive.h"
/* DRIVE (P_DIST): the Laleuca-style drive on the track's summed voices, before the
 * INSERT, FILTER and send taps. Zero is an exact bypass; see lal_drive.h. */
static void track_dist(track_t *t, int32_t *b, uint32_t n)
{
    uint32_t previous = lal_drive_ramp(&t->dist, (uint32_t)t->p[P_DIST]);
    MINI_FAR(lal_drive_run)(&t->dist, previous, b, n, LAL_DRIVE_TRACK);
}

/* master: peak limiter in front of the soft clipper, a 35 ms hold then ~46 ms release (2.6), threshold where tanh is still nearly linear,
 * so chords get quieter instead of crushed. SLOOP 2.6: it looks one block ahead (lim_block): the output is the mix
 * CTL samples late (0.73 ms) and the gain glides over each block to what the loudest sample of it and of the next one
 * needs, so a hot kick or bass is already turned down when it comes. Before, the gain caught up in ~4 samples and the
 * first ones went through the tanh knee at up to 4x: a crackle on the beats with the MASTER up (in headphones most) */
#define LIM_T 18000
typedef struct {
    int32_t dl[CTL], dr[CTL];           /* the mix of the last block (the delay) */
    uint32_t w;                         /* its oldest sample (the next out) */
    int32_t env;                        /* the peak the gain fits under LIM_T (LIM_T: none) */
    int32_t g;                          /* the gain at the end of the last block, Q15 (32768: 1) */
    int32_t peak;                      /* raw delay peak; -1 after a partial write */
    uint32_t hold;                      /* blocks before the release starts (LIM_HOLD after a peak near env) */
} lim_t;
/* (2.6, a whistle on loud basses) the release waits LIM_HOLD blocks after the last peak near the envelope: a held bass
 * (down to ~29 Hz, a period under 35 ms) keeps one gain, instead of the gain dipping and creeping back at every cycle
 * (a sawtooth at the bass's pitch with a corner at every block: tones around 1.4 kHz and up) */
#define LIM_HOLD 48u
#define LIM_REL 11                      /* the release after the hold: ~46 ms (12 before the hold: ~93 ms; the same loudness) */
static lim_t lim_dac = {.env = LIM_T, .g = 32768}, lim_usb = {.env = LIM_T, .g = 32768};
/* l, r: n (<= CTL) samples in; out: the n samples of CTL before, limited (before the knee) */
static void lim_block(lim_t *s, int32_t *l, int32_t *r, uint32_t n)
{
    uint32_t i, w = s->w;
    int32_t pk = s->peak, input_peak = 0, a, g0 = s->g, g1, dg, e = s->env;
    if (pk < 0) {
        pk = 0;
        for (i = 0; i < CTL; i++) {
            a = s->dl[i] < 0 ? -s->dl[i] : s->dl[i], pk = a > pk ? a : pk;
            a = s->dr[i] < 0 ? -s->dr[i] : s->dr[i], pk = a > pk ? a : pk;
        }
    }
    for (i = 0; i < n; i++) {
        a = l[i] < 0 ? -l[i] : l[i], input_peak = a > input_peak ? a : input_peak;
        a = r[i] < 0 ? -r[i] : r[i], input_peak = a > input_peak ? a : input_peak;
    }
    s->peak = n == CTL ? input_peak : -1;
    if (input_peak > pk) pk = input_peak;
    if ((int64_t)pk * 17 >= (int64_t)e * 16)           /* a peak within ~0.5 dB of the envelope: the hold again */
        s->hold = LIM_HOLD;
    if (s->hold)
        s->hold--;
    else if (e > LIM_T)                                 /* the release (after the hold), a block at a time */
        e -= (int32_t)((((int64_t)(e - LIM_T) * (int32_t)n) >> LIM_REL) + 1);
    if (e < LIM_T)
        e = LIM_T;
    if (pk > e)
        e = pk, s->hold = LIM_HOLD;
    s->env = e;
    g1 = e > LIM_T ? (int32_t)(((uint32_t)LIM_T << 15) / (uint32_t)e) : 32768;
    s->g = g1;
    dg = (g1 - g0) / (int32_t)(n ? n : 1u);             /* (towards 0: the gain never above both ends' bound) */
    for (i = 0; i < n; i++) {
        int32_t xl = s->dl[w], xr = s->dr[w], g = g0 + dg * (int32_t)(i + 1u);
        s->dl[w] = l[i], s->dr[w] = r[i];
        w = (w + 1u) & (CTL - 1u);
        if (i + 1u == n)
            g = g1;
        if (g < 32768) {                                /* (64-bit: |x| may be far above Q15. 2.6 fix: x >> 4 first cut
                                                         * the limited signal to 12 bits, a whistle on loud basses) */
            xl = (int32_t)(((int64_t)xl * g) >> 15);
            xr = (int32_t)(((int64_t)xr * g) >> 15);
        }
        l[i] = xl, r[i] = xr;
    }
    s->w = w;
}
static volatile uint8_t fx_lowcut;     /* settings: 12 dB/oct ~110 Hz for the small speaker */
static int32_t lc_l1, lc_l2, lc_r1, lc_r2, dc_l, dc_r, dce_l, dce_r;

/* DC blocker (~2 Hz), always on: a leaky integrator of the input (Q6 state) subtracted from it.
 * The >> 12 step keeps its remainder (error feedback, 0..4095) and adds it to the next one, so no
 * part of the step is lost: the state follows the input exactly, down to 0 after the sound stops.
 * (It was rounded, and a rounded step of (x - dc) / 4096 stops moving at |x - dc| < 2048: a
 * constant offset of up to +-31 stayed at the output after silence.) */
static inline int32_t dc_block(int32_t x, int32_t *dc, int32_t *err)
{
    int32_t e = (x << 6) - *dc + *err, d = e >> 12;
    *err = e - (d << 12);
    *dc += d;
    return x - ((*dc + 32) >> 6);
}

static int32_t lce[4];
static inline int32_t lowcut1(int32_t x, int32_t *lc, int32_t *err)   /* x minus its one-pole low-pass */
{
    int32_t e = x - *lc + *err, d = e >> 6;
    *err = e - (d << 6);
    *lc += d;
    return x - *lc;
}

/* the output stage: linear up to KNEE (a clean low end: no tanh harmonics on a loud sine), above it
 * a tanh knee with the same slope at the joint, to full scale */
#define KNEE 16384
static inline int32_t knee(int32_t x)
{
    int32_t a = x < 0 ? -x : x;
    if (a <= KNEE)
        return x;
    a = KNEE + (softclip((a - KNEE) * 2) >> 1);
    return x < 0 ? -a : a;
}

/* the USB audio input at full level (menu USB AUDIO = FULL): the same output stage with its own state,
 * fed as if MASTER were all the way up, so the recording level does not follow the knob. The DAC path
 * (master_pre, lim_dac) is untouched. audio.c sets usb_full_now for a render while the computer records. */
#include "minimal_master.h"
#include "kick_sidechain.c"

static uint8_t usb_full;                 /* menu USB AUDIO: 0 MASTER (follows the knob), 1 FULL (panel.c lights_word) */
static uint8_t usb_full_now;             /* this render fills usb_out (audio.c) */
static int32_t usb_out[2u * CTL];
static struct { int32_t dc[2], dce[2], lc[4], lce[4]; } uo;
static void master_pre_usb(int32_t *l, int32_t *r, int lowcut)  /* (USB AUDIO = FULL: its own state) */
{
    *l = dc_block(*l, &uo.dc[0], &uo.dce[0]);
    *r = dc_block(*r, &uo.dc[1], &uo.dce[1]);
    if (lowcut) {
        *l = lowcut1(*l, &uo.lc[0], &uo.lce[0]);
        *l = lowcut1(*l, &uo.lc[1], &uo.lce[1]);
        *r = lowcut1(*r, &uo.lc[2], &uo.lce[2]);
        *r = lowcut1(*r, &uo.lc[3], &uo.lce[3]);
    }
}

/* the output stage before the limiter: the DC blocker, the low cut (lowcut: fx_lowcut read once per block) */
static inline void master_pre(int32_t *l, int32_t *r, int lowcut)
{
    *l = dc_block(*l, &dc_l, &dce_l);
    *r = dc_block(*r, &dc_r, &dce_r);
    if (lowcut) {                  /* two one-pole high-passes, error feedback as dc_block (the */
        *l = lowcut1(*l, &lc_l1, &lce[0]);          /* rounded step stopped at |x - lc| < 32: an offset) */
        *l = lowcut1(*l, &lc_l2, &lce[1]);
        *r = lowcut1(*r, &lc_r1, &lce[2]);
        *r = lowcut1(*r, &lc_r2, &lce[3]);
    }
}



static uint32_t delay_samples(void)
{
    uint32_t s = dly_samples((uint32_t)control_global(G_DTIME));
    return s < 16u ? 16u : s >= DLY_LEN ? DLY_LEN - 1u : s;
}

/* One sample into the delay. The feedback is low-passed (COLR), then high-passed at 110 Hz, so repeats
 * shed their low end instead of piling it up as mud, and no DC stays in the loop: the echoes end in
 * silence. A hot sum bends into the top quarter of the range instead of clipping flat: past 3/4 of full
 * scale it follows a parabola that is level at full scale, reached at 5/4. */
typedef struct { int32_t lp, hp; uint32_t w; } fx_dly_t;   /* fx.dly_lp, dly_hp, dly_w for a loop's length */
static inline int32_t fx_delay_write(fx_dly_t *d, int32_t input, int32_t x, int32_t fb, int32_t col, int32_t mix)
{
    int32_t y, v;
    d->lp += mulq15(x - d->lp, col);
    y = d->lp - (d->hp >> 6);
    d->hp += y;
    y *= fb;
    v = (input >> 1) + ((y + ((y >> 31) & 32767)) >> 15);   /* towards zero: a last LSB does not go round for ever */
    if (__builtin_expect((uint32_t)(v + 24576) > 49152u, 0)) {
        int32_t m = v < 0 ? -v : v, u;
        if (m > 40960) m = 40960;
        u = m - 24576;
        m -= (u * u) >> 15;
        if (m > 32767) m = 32767;                       /* (the square is rounded down: 1 over, close to the top) */
        v = v < 0 ? -m : m;
    }
    dly_buf[d->w++ & (DLY_LEN - 1u)] = (int16_t)v;
    return mulq15(x << 1, mix);
}

/* Per-block TIME bookkeeping, kept in flash so the RAM loops below stay small. FADE retargets the
 * stationary crossfade. Settings DELAY TIME CHANGE: PITCH is tape style: the tap length glides to the
 * new TIME (one pole, about 190 ms) and the read is linearly interpolated, so the echoes bend in pitch.
 * There dly_to holds the whole samples and dly_pos the 1/4096 fraction; only a moving tap is rendered
 * here. Returns the samples already written. */
static __attribute__((noinline)) uint32_t fx_delay_begin(const int32_t *input, int32_t *out, uint32_t n,
                                                         int32_t fb, int32_t col, int32_t mix)
{
    uint32_t target = delay_samples(), i = 0;
    if (!fx.dly_to) fx.dly_from = fx.dly_to = target;
    if (!mix && !fb) { fx.dly_from = fx.dly_to = target; fx.dly_pos = 0; }
    /* Finish the current blend before accepting the latest target: a new knob
     * contact must never discard an audible tap midway through its fade. */
    if (fx.dly_from != fx.dly_to) return 0;
    if (!ms.delay_glide) {
        if (target != fx.dly_to) { fx.dly_from = fx.dly_to; fx.dly_to = target; fx.dly_pos = 0; }
        return 0;
    }
    int32_t cur = (int32_t)(fx.dly_to << 12 | fx.dly_pos), want = (int32_t)(target << 12);
    fx_dly_t st = {fx.dly_lp, fx.dly_hp, fx.dly_w};
    for (; i < n && cur != want; i++) {
        int32_t d = want - cur;
        cur += (d >> 13) + (d > 0);                     /* never zero, never past the target */
        uint32_t at = st.w - ((uint32_t)cur >> 12);
        int32_t a = dly_buf[at & (DLY_LEN - 1u)], b = dly_buf[(at - 1u) & (DLY_LEN - 1u)];
        out[i] = fx_delay_write(&st, input[i], a + (((b - a) * (cur & 4095)) >> 12), fb, col, mix);
    }
    fx.dly_lp = st.lp, fx.dly_hp = st.hp, fx.dly_w = st.w;
    fx.dly_from = fx.dly_to = (uint32_t)cur >> 12; fx.dly_pos = (uint32_t)cur & 4095u;
    return i;
}

/* A block with the tap not settled, in flash (rare): fx_delay_begin, then FADE's crossfade between the two
 * stationary taps. key: TIME and the tempo now. Returns the samples already written. */
static __attribute__((noinline)) uint32_t fx_delay_moving(const int32_t *input, int32_t *out, uint32_t n,
                                                          int32_t fb, int32_t col, int32_t mix, uint32_t key)
{
    uint32_t i = fx_delay_begin(input, out, n, fb, col, mix), to = fx.dly_to;
    fx.dly_key = fx.dly_from == to && !fx.dly_pos ? key : ~key;   /* (seen, once the tap has settled on it) */
    if (fx.dly_from != to) {
        fx_dly_t d = {fx.dly_lp, fx.dly_hp, fx.dly_w};
        for (; i < n && fx.dly_pos < DLY_FADE; i++, fx.dly_pos++) {
            int32_t a = dly_buf[(d.w - fx.dly_from) & (DLY_LEN - 1u)];
            int32_t b = dly_buf[(d.w - to) & (DLY_LEN - 1u)];
            out[i] = fx_delay_write(&d, input[i], a + (((b - a) * (int32_t)fx.dly_pos) >> 9), fb, col, mix);
        }
        if (fx.dly_pos == DLY_FADE) { fx.dly_from = to; fx.dly_pos = 0; }
        fx.dly_lp = d.lp, fx.dly_hp = d.hp, fx.dly_w = d.w;
    }
    return i;
}
static inline void fx_delay(const int32_t *input, int32_t *out, uint32_t n, int32_t fb, int32_t col, int32_t mix)
{
    /* (a settled tap, and TIME and the tempo as fx_delay_begin last saw them: nothing for it to do, and no
     * call into flash) */
    uint32_t i = 0, to, key = (uint32_t)control_global(G_DTIME) << 16 ^ (uint32_t)(uint16_t)control_global(G_BPM);
    if (key != fx.dly_key || fx.dly_from != fx.dly_to || fx.dly_pos || !fx.dly_to || !(mix | fb) || ms.delay_glide)
        i = MINI_FAR(fx_delay_moving)(input, out, n, fb, col, mix, key);
    to = fx.dly_to;
    fx_dly_t d = {fx.dly_lp, fx.dly_hp, fx.dly_w};
    /* Stable TIME keeps the original single read/filter/write, with no fade work. */
    for (; i < n; i++)
        out[i] = fx_delay_write(&d, input[i], dly_buf[(d.w - to) & (DLY_LEN - 1u)], fb, col, mix);
    fx.dly_lp = d.lp, fx.dly_hp = d.hp, fx.dly_w = d.w;
}

/* Juno-style opposing triangle sweeps; see docs/chorus.md for the measured delay range. */
static int32_t fx_chorus_triangle(uint32_t phase)
{
    int32_t p = (int32_t)(phase >> 16);
    return p < 32768 ? p * 2 - 32768 : 98303 - p * 2;
}
/* One block's settings. */
typedef struct {
    int32_t rv0, rv1;               /* the reverb's return gain at both ends of the block, Q15 */
    int32_t fb, col, dmix, g, lpk, frnd;
    int32_t ma, mb;                 /* line 0's extra length (Q8 samples) at both ends of the block */
    int32_t ca0, cb0, dca, dcb;     /* the chorus' two read points (Q8 samples back) and their steps */
    uint8_t cho_rest, rev_rest;     /* nothing in the bus and nothing coming: skipped */
} fx_block_t;
/* Set-up that seldom runs, in flash: the punch-ins' pull on the reverb and the chorus (PUNCH = SENSITIVE
 * only). */
static __attribute__((noinline)) void fx_begin_punch(int32_t *v)   /* g, lpk, cdepth, frnd */
{
    v[0] += (31600 - v[0]) * punch.rsize / 32767;         /* glided REVERB / CHORUS depths: no zipper steps */
    v[2] += (82 - v[2]) * punch.chorus / 32767;
    if (rev_frz) {
        int32_t freeze = punch.depth[PX_FREEZE];
        v[3] = freeze == 32767 ? 128 : 0;
        v[0] += (32767 - v[0]) * freeze / 32767;
        v[1] += (32767 - v[1]) * freeze / 32767;
    }
}
/* The reverb's set-up for a block, in flash (the RAM below the RAM region is full, and the reverb's two
 * diffusers live there): line 0's extra length (Q8 samples) at both ends of the block, two sines. The
 * reverb's tail never reaches zero, so it never rests again once a send has reached it; until then (from
 * boot or a project's load, which clear it) every line and filter is zero and so is its output. */
static __attribute__((noinline)) void fx_begin_rev(fx_block_t *q, const int32_t *rev_in, uint32_t n)
{
    int32_t m0 = osc_sine(fx.rev_ph), m1;
    uint32_t k, any;
    fx.rev_ph += LFO_INC[30];
    m1 = osc_sine(fx.rev_ph);
    q->ma = (REV_MOD << 8) + ((m0 * REV_MOD) >> 7), q->mb = (REV_MOD << 8) + ((m1 * REV_MOD) >> 7);
    if (!fx.rev_live) {
        for (any = k = 0; k < n && !any; k++) any = (uint32_t)rev_in[k];
        if (any) fx.rev_live = 1;
    }
    q->rev_rest = !fx.rev_live;
}
static inline __attribute__((always_inline)) void fx_begin(fx_block_t *q, const int32_t *cho_in, const int32_t *rev_in, uint32_t n)
{
    uint32_t k, any;
    int32_t rv1=control_global(G_RVOL)*32768/127;
    q->rv0=rev_return_q15?rev_return_q15-1:rv1;
    q->rv1=rv1;
    rev_return_q15=rv1+1;
    int32_t fb = control_global(G_DFDBK) * 230;
    if (thr_dly && fb < 89 * 230)                       /* ECHO THROW: FDBK at least 70 %, gliding with it (2.6) */
        fb += ((89 * 230 - fb) * thr_dly) >> 15;
    q->fb = fb, q->col = 2000 + control_global(G_DCOLOR) * 240, q->dmix = control_global(G_DMIX) * 258;
    int32_t v[4], cdepth;
    v[0] = 17000 + control_global(G_RSIZE) * 104;       /* loop gain (RT60 ~0.4..4 s) */
    v[1] = 32767 - control_global(G_RDAMP) * 200;       /* damping */
    v[2] = control_global(G_CDEPTH) * 82 / 127;
    v[3] = rev_frz ? 128 : 0;                           /* FREEZE: what is in the lines stays there (fx_reverb: no
                                                         * loss, rounded to nearest; 0: as always, bit for bit) */
    if (mini_punch_sensitive()) MINI_FAR(fx_begin_punch)(v);
    q->g = v[0], q->lpk = v[1], cdepth = v[2], q->frnd = v[3];
    {   /* the chorus' two read points (Q8 samples back), at both ends of the block */
        int32_t s0 = fx_chorus_triangle(fx.cho_ph), s1;
        fx.cho_ph += LFO_INC[control_global(G_CRATE) & 127];
        s1 = fx_chorus_triangle(fx.cho_ph);
        q->ca0 = (154 << 8) + ((s0 * cdepth) >> 7), q->cb0 = (154 << 8) - ((s0 * cdepth) >> 7);
        q->dca = ((154 << 8) + ((s1 * cdepth) >> 7) - q->ca0) >> CTL_LOG2;
        q->dcb = ((154 << 8) - ((s1 * cdepth) >> 7) - q->cb0) >> CTL_LOG2;
    }
    /* The chorus ring is all zero after CHO_LEN samples of zero input from zero filters: then so is its output. */
    any = (uint32_t)(fx.cho_lp[0] | fx.cho_lp[1]);
    for (k = 0; k < n && !any; k++) any = (uint32_t)cho_in[k];
    if (any) fx.cho_quiet = 0;
    else if (fx.cho_quiet <= CHO_LEN / CTL) fx.cho_quiet++;
    q->cho_rest = fx.cho_quiet > CHO_LEN / CTL;
    MINI_FAR(fx_begin_rev)(q, rev_in, n);
}
#define HALF0(v) (((v) - ((v) >> 31)) >> 1)             /* v / 2 towards zero */
/* The reverb for one block, a function of its own in RAM (as the chorus: a loop alone keeps more in
 * registers): two diffusers, then the four lines. The return is added to the wet pair and left in
 * rev_l/rev_r. */
static inline __attribute__((always_inline)) void fx_reverb_do(const int32_t *rev_in, int32_t *wet_l, int32_t *wet_r, uint32_t n,
                                                               const fx_block_t *q, const int32_t frnd)
{
    const uint32_t L0 = REV_LINE[0] + REV_MOD + 2u, B1 = L0, B2 = B1 + REV_LINE[1], B3 = B2 + REV_LINE[2];
    int16_t *const c = rev_line, *const ap = rev_ap;
    int32_t g = q->g, lpk = q->lpk, ma = q->ma, dm = q->mb - q->ma;
    int32_t lp0 = fx.line_lp[0], lp1 = fx.line_lp[1], lp2 = fx.line_lp[2], lp3 = fx.line_lp[3];
    uint32_t i, i0 = fx.line_i[0], i1 = fx.line_i[1], i2 = fx.line_i[2], i3 = fx.line_i[3], a0 = fx.ap_i[0], a1 = fx.ap_i[1];
    for (i = 0; i < n; i++) {
        int32_t a, b, v, o0, o1, o2, o3, s0, s1, d0, d1, r, l;
        uint32_t ri, rj;
        a = (int32_t)(((int64_t)rev_in[i] * 13000) >> 15);
        b = ap[a0], v = a + (b >> 1);
        ap[a0] = (int16_t)clamp(v, -32768, 32767);
        a = b - (v >> 1);
        if (++a0 >= 556u) a0 = 0;
        b = ap[556u + a1], v = a + (b >> 1);
        ap[556u + a1] = (int16_t)clamp(v, -32768, 32767);
        a = b - (v >> 1);
        if (++a1 >= 441u) a1 = 0;
        r = ma + ((dm * (int32_t)i) >> CTL_LOG2);         /* (between the two: never below 0) */
        ri = i0 + ((uint32_t)r >> 8);
        if (ri >= L0)                                   /* (the oldest sample is at line_i: reading */
            ri -= L0;                                   /* past it shortens line 0 by 0..2 REV_MOD) */
        rj = ri + 1u >= L0 ? 0u : ri + 1u;
        o0 = c[ri] + (((c[rj] - c[ri]) * (r & 255) + frnd) >> 8);
        o1 = c[B1 + i1];
        o2 = c[B2 + i2];
        o3 = c[B3 + i3];
        s0 = o0 + o1, d0 = o0 - o1, s1 = o2 + o3, d1 = o2 - o3;   /* Hadamard / 2: each feeds all four */
        if (!frnd) {
            lp0 += (int32_t)(((int64_t)(((s0 + s1) >> 1) - lp0) * lpk) >> 15);
            lp1 += (int32_t)(((int64_t)(((d0 + d1) >> 1) - lp1) * lpk) >> 15);
            lp2 += (int32_t)(((int64_t)(((s0 - s1) >> 1) - lp2) * lpk) >> 15);
            lp3 += (int32_t)(((int64_t)(((d0 - d1) >> 1) - lp3) * lpk) >> 15);
            c[i0] = (int16_t)clamp(mulq15(lp0, g) + a, -32768, 32767);
            c[B1 + i1] = (int16_t)clamp(mulq15(lp1, g) - a, -32768, 32767);
            c[B2 + i2] = (int16_t)clamp(mulq15(lp2, g) + a, -32768, 32767);
            c[B3 + i3] = (int16_t)clamp(mulq15(lp3, g) - a, -32768, 32767);
        } else {                                        /* FREEZE: a loop gain of exactly 1, so no rounding that
                                                         * leans one way (a DC that would grow while held): the
                                                         * halves towards zero, no damping or gain multiply */
            lp0 = HALF0(s0 + s1), lp1 = HALF0(d0 + d1);
            lp2 = HALF0(s0 - s1), lp3 = HALF0(d0 - d1);
            c[i0] = (int16_t)clamp(lp0 + a, -32768, 32767);
            c[B1 + i1] = (int16_t)clamp(lp1 - a, -32768, 32767);
            c[B2 + i2] = (int16_t)clamp(lp2 + a, -32768, 32767);
            c[B3 + i3] = (int16_t)clamp(lp3 - a, -32768, 32767);
        }
        if (++i0 >= L0) i0 = 0;
        if (++i1 >= 1931u) i1 = 0;
        if (++i2 >= 2389u) i2 = 0;
        if (++i3 >= 2791u) i3 = 0;
        l = o0 + o2, r = o1 - o3;
        rev_l[i] = l, rev_r[i] = r;
        wet_l[i] += l, wet_r[i] += r;
    }
    fx.line_lp[0] = lp0, fx.line_lp[1] = lp1, fx.line_lp[2] = lp2, fx.line_lp[3] = lp3;
    fx.line_i[0] = (uint16_t)i0, fx.line_i[1] = (uint16_t)i1, fx.line_i[2] = (uint16_t)i2, fx.line_i[3] = (uint16_t)i3;
    fx.ap_i[0] = (uint16_t)a0, fx.ap_i[1] = (uint16_t)a1;
}
static MINI_RAM_CODE void fx_reverb(const int32_t *rev_in, int32_t *wet_l, int32_t *wet_r, uint32_t n, const fx_block_t *q)
{
    fx_reverb_do(rev_in, wet_l, wet_r, n, q, 0);
}
/* In flash, what is rare: a FREEZE block; REVERB VOL below 100 % (or moving): the return scaled where it lies,
 * a ramp over the block; and a block before the first send (all zero: only the rings' places move on). */
static __attribute__((noinline)) void fx_reverb_freeze(const int32_t *rev_in, int32_t *wet_l, int32_t *wet_r, uint32_t n, const fx_block_t *q)
{
    fx_reverb_do(rev_in, wet_l, wet_r, n, q, 128);
}
static __attribute__((noinline)) void fx_rev_vol(int32_t *wet_l, int32_t *wet_r, uint32_t n, int32_t rv, int32_t rv1)
{
    int32_t rvstep = (rv1 - rv) / (int32_t)n;
    for (uint32_t i = 0; i < n; i++) {
        int32_t l, r;
        rv = i + 1u == n ? rv1 : rv + rvstep;
        if (rv == 32768) continue;
        l = (int32_t)(((int64_t)rev_l[i] * rv) >> 15), r = (int32_t)(((int64_t)rev_r[i] * rv) >> 15);
        wet_l[i] += l - rev_l[i], wet_r[i] += r - rev_r[i];
        rev_l[i] = l, rev_r[i] = r;
    }
}
static __attribute__((noinline)) void fx_rev_idle(uint32_t n)
{
    static const uint16_t len[6] = {1559 + REV_MOD + 2, 1931, 2389, 2791, 556, 441};
    uint32_t i;
    for (i = 0; i < n; i++) rev_l[i] = rev_r[i] = 0;
    for (i = 0; i < 4u; i++) {
        uint32_t p = fx.line_i[i] + n;
        fx.line_i[i] = (uint16_t)(p >= len[i] ? p - len[i] : p);
    }
    for (i = 0; i < 2u; i++) {
        uint32_t p = fx.ap_i[i] + n;
        fx.ap_i[i] = (uint16_t)(p >= len[4u + i] ? p - len[4u + i] : p);
    }
}
_Static_assert(sizeof rev_ap == 2 * (556 + 441) && sizeof rev_line == 2 * (1559 + 1931 + 2389 + 2791 + REV_MOD + 2), "fx_reverb's ring lengths");
/* The chorus for one block, onto the delay's return in wet_l (also in RAM on its own, as the reverb's loops). */
static MINI_RAM_CODE void fx_chorus(const int32_t *cho_in, int32_t *wet_l, int32_t *wet_r, uint32_t n, const fx_block_t *q)
{
    uint32_t i;
    int32_t ca0 = q->ca0, cb0 = q->cb0, dca = q->dca, dcb = q->dcb;
    if (q->cho_rest) {
        fx.cho_w += n;
        for (i = 0; i < n; i++) wet_r[i] = wet_l[i];
    } else {
        int32_t lp0 = fx.cho_lp[0], lp1 = fx.cho_lp[1];
        uint32_t w = fx.cho_w;
        int32_t r0 = ca0, r1 = cb0;
        for (i = n; i; i--, w++, r0 += dca, r1 += dcb) {
            int32_t yl, yr, x = *wet_l;
            /* Short BBD-style delays (1.6..5.35 ms), opposite sweeps and a two-pole input low-pass. */
            lp0 += (int32_t)(((int64_t)((*cho_in++ >> 1) - lp0) * 18000) >> 15);
            lp1 += (int32_t)(((int64_t)(lp0 - lp1) * 18000) >> 15);
            cho_buf[w & (CHO_LEN - 1u)] = (int16_t)clamp(lp1, -32768, 32767);
            {
                uint32_t i0 = (uint32_t)r0 >> 8, i1 = (uint32_t)r1 >> 8;
                int32_t c0 = cho_buf[(w - i0) & (CHO_LEN - 1u)], c1 = cho_buf[(w - i0 - 1u) & (CHO_LEN - 1u)];
                int32_t d0 = cho_buf[(w - i1) & (CHO_LEN - 1u)], d1 = cho_buf[(w - i1 - 1u) & (CHO_LEN - 1u)];
                yl = (c0 + (((c1 - c0) * (r0 & 255)) >> 8)) << 1;
                yr = (d0 + (((d1 - d0) * (r1 & 255)) >> 8)) << 1;
            }
            *wet_l++ = yl + x;
            *wet_r++ = yr + x;
        }
        fx.cho_lp[0] = lp0, fx.cho_lp[1] = lp1, fx.cho_w = w;
    }
}
/* process the three buses for one block; sends in, wet out (stereo). The LFOs (chorus, reverb line) are
 * computed per block and ramped: no sine per sample. The chorus is skipped while its ring is zero, the
 * reverb until its first send. */
static MINI_RAM_CODE void fx_buses(const int32_t *cho_in, const int32_t *dly_in, const int32_t *rev_in, int32_t *wet_l,
                     int32_t *wet_r, uint32_t n)
{
    uint32_t i;
    fx_block_t q;
    fx_begin(&q, cho_in, rev_in, n);
    fx_delay(dly_in, wet_l, n, q.fb, q.col, q.dmix);          /* delay with a filtered feedback (in the middle) */
    fx_chorus(cho_in, wet_l, wet_r, n, &q);
    if (q.rev_rest)
        MINI_FAR(fx_rev_idle)(n);
    else {
        if (q.frnd) MINI_FAR(fx_reverb_freeze)(rev_in, wet_l, wet_r, n, &q);
        else fx_reverb(rev_in, wet_l, wet_r, n, &q);
        if (q.rv0 != 32768 || q.rv1 != 32768)
            MINI_FAR(fx_rev_vol)(wet_l, wet_r, n, q.rv0, q.rv1);
    }
}

/* one block of the whole mix (shared with tests/hostsim.c): events -> each part
 * -> dist -> SLICER -> level / pan / sends -> drums (-> SLICER) -> buses -> master; out: stereo Q15.
 * The parts and the drums are render units (mix_units below), each adding into an accumulator set: the dry
 * mix and the three sends. Core 0 renders its units into acc[0] and core 1 (cpu1.h) its share into acc[1],
 * added before the buses (mix_bus, which runs one block later beside core 1): integer sums commute, so the output is the same, bit for bit, whatever the split
 * (tests/regress.c gives the golden hashes under every mode of the host double: tests/cpu1_modes.sh). */
static void events_block(uint32_t n);                    /* seq.c */
typedef struct { int32_t l[CTL], r[CTL], sc[CTL], sd[CTL], sr[CTL]; } mixacc_t;   /* dry L, R; chorus, delay, reverb sends */
static mixacc_t acc[2];          /* core 0's, core 1's */
static mixacc_t bus_in;          /* the merged sums of the previous block (mix_bus) */
static int32_t wet_l[CTL], wet_r[CTL];
static int32_t part_buf[2][CTL];   /* a part's scratch, one per core */

/* ---- mute / solo: a track that goes silent fades out over ~6 ms (and back in) */
#define MUTE_STEP 4096                                  /* Q15 per block: 8 blocks */
static int32_t gain_next(track_t *t)                    /* the track's mute gain at the end of this block */
{
    int32_t to = trk_silent(t) ? 32767 : 0, a = t->att;
    t->att = a < to ? (to - a > MUTE_STEP ? a + MUTE_STEP : to) : (a - to > MUTE_STEP ? a - MUTE_STEP : to);
    return 32767 - t->att;
}

/* ---- the DJ filter: v < 0 a low-pass closing, > 0 a high-pass opening, 0 off. The cutoff glides
 * to the knob (no zipper); at 0 it opens fully, then the filter is bypassed. On the master (G_FILT)
 * and, SLOOP 2.4, on each track (P_TFLT: a synth part's mono signal, the drum track's left, right,
 * reverb send and, 2.5, delay send) */
typedef struct {int32_t cut;int8_t mode;uint8_t seed;int32_t z[4][2];} djf_t;
static djf_t djf, tflt[NTRK];

/* the knob v -> this block's coefficients in *c; 0 = bypassed (nothing to do) */
static int djf_block(djf_t *f, int32_t v, tsvf_t *c)
{
    int32_t to;
    if (v < 0 && f->mode >= 0) {                        /* (switching side: from open) */
        f->mode = -1;
        f->cut = 127 << 8;
        memset(f->z, 0, sizeof f->z);
        f->seed = 15;                                   /* (2.6) the low-pass starts where the signal is: from rest
                                                         * its output began at 0 under a sounding note (a click) */
    } else if (v > 0 && f->mode <= 0) {
        f->mode = 1;
        f->cut = 0;
        memset(f->z, 0, sizeof f->z);
    }
    if (!f->mode)
        return 0;
    /* high-pass span: a track's +63 reaches index ~125.5 (-3 dB ~10 kHz, a DJ mixer's top; the output is the input
     * less the low-pass, so -3 dB sits about an octave under the index's own frequency). Up to +48 (-3 dB 1.3 kHz)
     * the sweep is as it always was, 482 a step, so every setting and preset below that sounds the same; the last
     * 15 steps add 118 each (the top was index ~119, 6 kHz). REVERB TONE (djf) keeps ~89 (2.4 kHz) */
    to = f->mode < 0 ? (v < 0 ? (127 << 8) + v * 90 * 4 : 127 << 8) :
         (v > 0 ? (f == &djf ? v * 90 * 4 : v * 482 + (v > 48 ? (v - 48) * 118 : 0)) : 0);
    f->cut += clamp(to - f->cut, -384, 384);            /* ~1.5 index a block */
    if (!v && f->cut == to) {
        f->mode = 0;                                    /* fully open again: off */
        return 0;
    }
    tsvf_coef(c, f->cut, 40);
    return 1;
}
/* n samples of channel ch through the filter (x within +-140000) */
static void djf_run(djf_t *f, const tsvf_t *c, int32_t *b, uint32_t n, uint32_t ch)
{
    uint32_t i;
    int32_t *z = f->z[ch];
    if ((f->seed >> ch) & 1u) {
        f->seed &= (uint8_t)~(1u << ch);
        if (f->mode < 0 && n) {
            z[0] = 0;                                   /* at rest on this input: the output is it (DC: exact) */
            z[1] = clamp(b[0], -140000, 140000);
        }
    }
    for (i = 0; i < n; i++) {
        int32_t x = clamp(b[i], -140000, 140000), y = tsvf_lp(c, x, &z[0], &z[1]);
        b[i] = f->mode < 0 ? y : x - y;
    }
}
/* a track's filter on a signal at 4x its level (b >> 2 into the filter's range, back << 2) */
static void tflt_run(djf_t *f, const tsvf_t *c, int32_t *b, uint32_t n, uint32_t ch)
{
    int32_t *z = f->z[ch];
    if ((f->seed >> ch) & 1u) {
        f->seed &= (uint8_t)~(1u << ch);
        if (f->mode < 0 && n) {
            z[0] = 0;
            z[1] = clamp(b[0] >> 2, -140000, 140000);
        }
    }
    /* State and mode in locals: b may alias f, which would force a reload every sample. */
    int32_t z0 = z[0], z1 = z[1];
    if (f->mode < 0) for (uint32_t i = 0; i < n; i++) {
        int32_t x = clamp(b[i] >> 2, -140000, 140000);
        b[i] = tsvf_lp(c, x, &z0, &z1) << 2;
        CPU1_CHECKPOINT(94, i);
    } else for (uint32_t i = 0; i < n; i++) {
        int32_t x = clamp(b[i] >> 2, -140000, 140000), y = tsvf_lp(c, x, &z0, &z1);
        b[i] = (x - y) << 2;
        CPU1_CHECKPOINT(94, i);
    }
    z[0] = z0; z[1] = z1;
}

/* INSERT (SLOOP 2.6, after Felucca 1.5 by Leo Kuroshita, Discussions #78 and #177): one effect per track, after DIST
 * and before the SLICER, with a dry / wet MIX. TYPE (P_ITYPE, N_ITYPE; stored ids unchanged) and its three values A B C
 * (P_IA .. P_IC, params.c ins_desc). The UI only selects CRUSH: BITS (3 .. 12 of a voice's full scale, fractional: every
 * knob value its own mid-tread step, INS_STEP), RATE (a held sample, 689 Hz .. 44.1 kHz from a phase accumulator, INS_INC:
 * aliasing as the old samplers), LPF (two one-pole low-passes at F_CUTOFF after them; 127 is a true bypass, crossfaded
 * over the block it changes in). Every other stored type (the retired drives and swept effects) runs dry, as OFF.
 * MIX (P_IMIX) blends dry and wet linearly; MIX 0 or TYPE OFF: the track bit for bit as before (nothing runs). MIX glides
 * (2.9 ms, SL_SLOPE); a TYPE change fades the old one out, clears the state, fades the new one in; so does a start from
 * MIX 0 (no stale filter). State in RAM (.bss): 20 B a track; noinline, its own loop */
_Static_assert(IT_N == sizeof N_ITYPE / sizeof N_ITYPE[0], "the INSERT's types as params.c names them");
typedef struct {
    int32_t w;                          /* the wet share now, Q15 */
    uint8_t type;                       /* the type running */
    uint8_t open;                       /* CRUSH: the LPF is bypassed (LPF 127) */
    uint16_t ph;                        /* CRUSH: the held sample's phase, Q16 (a new sample when it wraps) */
    int32_t lp1, lp2, hold;             /* the two low-passes, CRUSH's held sample */
} ins_t;
/* (in .bss, not the pool: tools/build.py keeps 8 KiB of the pool spare; RAM has room) */
static ins_t ins[NPART];
static ins_t *mini_track_insert_worker(const track_t *t,uint32_t worker)
{(void)worker;return &ins[t-trk];}
static ins_t *mini_track_insert(const track_t *t){return mini_track_insert_worker(t,0);}
_Static_assert(sizeof(ins_t) == 20 && sizeof ins == NPART * 20, "insert transient state footprint");

static inline int32_t ins_mixq(int32_t m) { return m >= 127 ? 32768 : m <= 0 ? 0 : m * 258; }   /* MIX -> Q15 */
/* Insert coefficients are bounded to 0..65536; retain floor rounding for negatives. */
static inline int32_t ins_mulq16(int32_t a, uint32_t k)
{
    return (int32_t)(((int64_t)a * (int32_t)k) >> 16);
}
/* the one-pole low-pass (topology-preserving) coefficient of cutoff index c, Q16: G = g / (1 + g), g = tan(pi fc / FS) */
static int32_t ins_lpk(int32_t c)
{
    uint32_t g = SVF_G[clamp(c, 0, 127)];
    return (int32_t)((g << 16) / (4096u + g));
}
/* CRUSH's bit reduction to the nearest step, mid-tread (0 stays 0): q = round(v / step) by the step's reciprocal
 * (recip = 2^36 / INS_STEP, rsh = 28 - e), then q * step (Q12). Whole bits (step a power of two) are exact shifts.
 * The former SOFT/HARD/FOLD/FUZZ insert drives are retired: the track DRIVE (lal_drive.h) is the one per-track drive. */
static inline int32_t ins_crush(int32_t v, uint32_t recip, uint32_t rsh, uint32_t step)
{
    int32_t q = (int32_t)(((int64_t)v * (int32_t)recip + ((int64_t)1 << (rsh - 1u))) >> rsh);
    return (q * (int32_t)step + 2048) >> 12;
}

/* CRUSH: held sample -> bits -> LPF. The state in locals for the block (b may alias it as far as
 * the compiler knows: no load / store a sample), written back */
static __attribute__((noinline)) void ins_crush_run(ins_t *s, const int16_t *p, int32_t *b, uint32_t n, int32_t tw)
{
    uint32_t i, a = (uint32_t)clamp(p[P_IA], 0, 127), e = a / 14u, rsh = 28u - e;
    uint32_t recip = INS_RECIP[a % 14u], step = ((INS_STEP[a % 14u] << 4) + ((1u << e) >> 1)) >> e;
    uint32_t inc = INS_INC[clamp(p[P_IB], 0, 127)] + 1u, ph = s->ph;
    uint32_t open = p[P_IC] >= 127;
    int32_t w = s->w, lp1 = s->lp1, lp2 = s->lp2, x, y, v;
    int32_t hd = s->hold;
    if (!n)
        return;
    if (open && s->open) {                              /* LPF 127: no filter at all */
        for (i = 0; i < n; i++) {
            x = b[i];
            w += clamp(tw - w, -SL_SLOPE, SL_SLOPE);
            if (ph < inc)                               /* the phase wrapped (or starts): the next held sample */
                hd = ins_crush(clamp(x, -262144, 262143), recip, rsh, step);
            ph = (ph + inc) & 65535u;
            b[i] = w == 32768 ? hd : x + ins_mulq16(hd - x, (uint32_t)w << 1);
            CPU1_CHECKPOINT(95, i);
        }
        lp1 = lp2 = hd << 4;                            /* the filter follows: no step when it comes back */
    } else {
        uint32_t k = (uint32_t)ins_lpk(p[P_IC]);
        /* the block the bypass changes in crossfades filtered <-> held (xf: the held share, Q15; a whole
         * block of CTL samples, as the mixer runs it: no division) */
        int32_t xf = s->open ? 32768 : 0, xs = open == s->open ? 0 : open ? 32768 / CTL : -(32768 / CTL);
        for (i = 0; i < n; i++) {
            x = b[i];
            w += clamp(tw - w, -SL_SLOPE, SL_SLOPE);
            if (ph < inc)
                hd = ins_crush(clamp(x, -262144, 262143), recip, rsh, step);
            ph = (ph + inc) & 65535u;
            y = hd << 4;                                /* (x16: the low cutoffs' rounding leaves no offset) */
            v = ins_mulq16(y - lp1, k);                 /* LPF: two one-pole low-passes */
            y = v + lp1;
            lp1 = y + v;
            v = ins_mulq16(y - lp2, k);
            y = v + lp2;
            lp2 = y + v;
            y = (y + 8) >> 4;
            if (xs) {
                xf += xs;
                y += ins_mulq16(hd - y, (uint32_t)xf << 1);
            }
            b[i] = w == 32768 ? y : x + ins_mulq16(y - x, (uint32_t)w << 1);
            CPU1_CHECKPOINT(95, i);
        }
        if (open)
            lp1 = lp2 = hd << 4;
    }
    s->open = (uint8_t)open;
    s->ph = (uint16_t)ph;
    s->hold = hd;
    s->w = w;
    s->lp1 = lp1;
    s->lp2 = lp2;
}

/* the INSERT of the settings p on one channel b through state s: 1 while it runs (or fades out); 0: dry, bit for bit */
static __attribute__((noinline)) int ins_run(ins_t *s, const int16_t *p, int32_t *b, uint32_t n)
{
    int32_t ty = p[P_ITYPE] == IT_CRUSH ? IT_CRUSH : IT_OFF, tw;   /* every other stored type: dry */
    if (s->type != ty && !s->w)                         /* faded out: the new type from rest */
        s->type = (uint8_t)ty;
    tw = s->type == ty && ty ? ins_mixq(p[P_IMIX]) : 0;
    if (!s->w) {
        if (!tw)
            return 0;                                   /* dry: bit for bit */
        memset(s, 0, sizeof *s);                        /* starting: no stale filter */
        s->type = (uint8_t)ty;
    }
    ins_crush_run(s, p, b, n, tw);
    return s->w != 0;
}
/* A silent CRUSH equilibrium stays silent for every future zero-input sample.
 * Do not infer this from one output block: held samples/filter history may wake later. */
static int ins_quiet_state(const ins_t *s,uint32_t running,uint32_t tail,uint32_t residual,int32_t type,int32_t mix,int32_t cutoff)
{
    if(!running)return 1;
    if(tail || residual || type!=IT_CRUSH || s->type!=IT_CRUSH || s->w!=ins_mixq(mix) || s->hold)return 0;
    int32_t k=ins_lpk(cutoff);
    int32_t v1=mulq16(-s->lp1,(uint32_t)k),y1=s->lp1+v1;
    int32_t v2=mulq16(y1-s->lp2,(uint32_t)k),y2=s->lp2+v2;
    return !v1 && !v2 && !((y2+8)>>4);
}
static int ins_quiet(const track_t *t)
{
    return ins_quiet_state(mini_track_insert(t),t->ins_run,t->tail,t->ins_res,t->p[P_ITYPE],t->p[P_IMIX],t->p[P_IC]);
}
/* a part's INSERT on its block b (mix_part): nothing while TYPE is OFF or MIX is 0 and faded */
static void track_insert_worker(track_t *t,int32_t *b,uint32_t n,uint32_t worker)
{
    t->ins_run = (uint8_t)MINI_FAR(ins_run)(mini_track_insert_worker(t,worker),t->p,b,n);
}
static void track_insert(track_t *t,int32_t *b,uint32_t n){track_insert_worker(t,b,n,0);}
/* the INSERT at rest at once (mix_part: TYPE turned OFF while the part was silent, its fade never ran) */
static __attribute__((noinline)) void ins_rest_worker(track_t *t,uint32_t worker)
{
    CPU1_CHECKPOINT(52, 0);
    memset(mini_track_insert_worker(t,worker),0,sizeof(ins_t));
    CPU1_CHECKPOINT(52, 1);
    t->ins_run = 0;
    CPU1_CHECKPOINT(52, 2);
}

static void ins_rest(track_t *t){ins_rest_worker(t,0);}

/* one synth part into the dry mix and the sends; a part with no voice sounding costs
 * the LFO tick and a cleared buffer only (after the DIST tail has run out) */
static void mix_part_run(track_t *t,uint32_t n,mixacc_t *mx,int32_t *b,int32_t g0,int32_t g1);

static MINI_RAM_CODE void mix_part_legacy(track_t *t,uint32_t n,mixacc_t *mx,int32_t *b)
{
    int32_t g0=32767-t->att,g1=gain_next(t);mix_part_run(t,n,mx,b,g0,g1);
}
/* (2.6) a preset's fade (voice.c sound_change): the whole part rendered with the sound it had, then the new one back.
 * The sound set aside per core, as part_buf is (a part may fade on each core at once) */
static void mix_part(track_t *t, uint32_t n, mixacc_t *mx, int32_t *b)   /* into the set mx, through the scratch b */
{
    uint32_t worker = mx != &acc[0];
    int16_t *pn = render_swap[worker].pnew;

    if (!(t->pold && t->xf_on && t->xf)) {
        MINI_FAR(mix_part_legacy)(t,n,mx,b);
        return;
    }
    for (uint32_t i = 0; i < P_COUNT; i++) {
        pn[i] = t->p[i];
        CPU1_CHECKPOINT(1, i);
    }
    cpu1_sync();
    render_swap[worker].mix_owner = t;
    cpu1_sync();
    CPU1_CHECKPOINT(2, 0);
    for (uint32_t i = 0; i < P_COUNT; i++) {
        t->p[i] = t->p_old[i];
        CPU1_CHECKPOINT(3, i);
    }
    if(control_all_track_mask & (1u<<(uint32_t)(t-trk)))control_all_patch(t,0);
    MINI_FAR(mix_part_legacy)(t,n,mx,b);
    CPU1_CHECKPOINT(4, 0);
    for (uint32_t i = 0; i < P_COUNT; i++) {
        t->p[i] = pn[i];
        CPU1_CHECKPOINT(5, i);
    }
    cpu1_sync();
    render_swap[worker].mix_owner = 0;
    CPU1_CHECKPOINT(6, 0);
}
static void mix_part_run(track_t *t,uint32_t n,mixacc_t *mx,int32_t *b,int32_t g0,int32_t g1)
{
    uint32_t i,worker=mx!=&acc[0];
    if (track_render_worker(t, b, n, mx != &acc[0]))
        t->tail = t->p[P_ITYPE] ? 64 : 16, t->ins_xt = 0;              /* blocks of DIST / INSERT state to run out after the last
                                                         * voice (the INSERT's: 46 ms, a flanger's feedback) */
    else if ((!t->tail || !(lal_drive_active(&t->dist,(uint32_t)t->p[P_DIST]) | t->p[P_ITYPE]) || !--t->tail) &&
             !(t->ins_run && t->ins_res > 16u && t->ins_xt < 255u && ++t->ins_xt)) {   /* (2.6: the INSERT's DC
                                                         * blocker run out first, up to 255 blocks more: no step) */
        MINI_FAR(mini_scope_silence)((uint32_t)(t - trk), n);
        if (t->ins_run && !t->p[P_ITYPE])
            MINI_FAR(ins_rest_worker)(t,worker);                                /* TYPE OFF while silent: no fade-out left for the next note */
        return;
    }
    if (!g0 && !g1) {                                   /* silent (MUTE / SOLO): the voices run, nothing is heard */
        MINI_FAR(mini_scope_silence)((uint32_t)(t - trk), n);
        return;
    }
    {
        int32_t lvl = track_level(t), pan = t->p[P_PAN];
        int32_t gl = 4096 - (pan > 0 ? pan * 64 : 0), gr = 4096 + (pan < 0 ? pan * 64 : 0);
        int32_t c = send_thr(t->p[P_CHOR] * 258, punch.chorus), d = send_thr(t->p[P_DLY] * 258, thr_dly), r = send_thr(t->p[P_REV] * 258, thr_rev);
        int send_from_mix = ms.fx_send_post, sends = c | d | r;
        int32_t send_lvl = sends && !send_from_mix ? track_level_at(t, TP[P_LEVEL].def) : 0; /* preserve factory send balances at the default VOL */
        int32_t pk = t->peak;
        int32_t xmax = c > d ? c : d;
        int32_t ga = g0, gb = g1;                       /* mute x kick SIDE, ramped over the block */
        if(kick_sidechain.running && !(kick_sidechain.exclude & (1u<<(uint32_t)(t-trk)))) {
            int32_t s0=kick_sidechain.g0,s1=kick_sidechain.g1,f=t->p[P_PRIO];   /* DUCK: stored follow - 127, 0 full */
            if(f<0){f=(f+127)*258;s0=32768-mulq15(32768-s0,f);s1=32768-mulq15(32768-s1,f);}
            ga=(int32_t)(((int64_t)ga*s0+16384)>>15);
            gb=(int32_t)(((int64_t)gb*s1+16384)>>15);
        }
        xmax = sends ? 0x7FFFFFFF / ((xmax > r ? xmax : r) | 1) : 0;   /* sends: loud chords at a high LEVEL */
        track_dist(t, b, n);
        if (t->p[P_ITYPE] | t->ins_run) {
            track_insert_worker(t,b,n,worker);                      /* the INSERT (2.6): off, nothing */
            t->ins_res = (uint16_t)(b[n - 1u] < 0 ? (-b[n - 1u] > 65535 ? 65535 : -b[n - 1u])
                                                  : (b[n - 1u] > 65535 ? 65535 : b[n - 1u]));   /* (its tail's end) */
        }
        {
            tsvf_t fc;                                  /* the track's FILTER (P_TFLT), after the SLICER */
            djf_t *f = &tflt[(uint32_t)(t-trk)%NTRK];
            if (MINI_FAR(djf_block)(f, mod_filter(t), &fc))
                tflt_run(f, &fc, b, n, 0);
        }
        int32_t lvl0, dl, gl0, dgl, gr0, dgr;          /* (2.7) LEVEL (and a new sound's trim) and PAN glide (drums.c
                                                         * mix_glide), ramped sample by sample inside the block */
        if (!t->mix_on)
            t->lvl = lvl, t->gpl = gl, t->gpr = gr, t->mix_on = 1;
        lvl0 = t->lvl, gl0 = t->gpl, gr0 = t->gpr;
        t->lvl = mix_glide(lvl0, lvl), t->gpl = mix_glide(gl0, gl), t->gpr = mix_glide(gr0, gr);
        dl = (t->lvl - lvl0) >> CTL_LOG2, dgl = t->gpl - gl0, dgr = t->gpr - gr0;
        int centre_pan=gl0==4096 && gr0==4096 && !dgl && !dgr;
        /* Reuse identical pre-fader gain and mute/duck rounding at settled VOL. */
        send_from_mix |= !dl && lvl0==send_lvl;
        for (i = 0; i < n; i++) {
            /* Quiet presets can need more gain than the knob table alone allows. */
            int32_t x = (int32_t)(((int64_t)b[i] * (lvl0 + dl * (int32_t)i)) >> 12), a;
            int32_t xs, g = ga + (((gb - ga) * (int32_t)i) >> CTL_LOG2);
            if (g < 32767)
                x = (int32_t)(((int64_t)x * g + 16384) >> 15);
            a = x < 0 ? -x : x;
            if (a > pk)
                pk = a;
            if (sends) {
                /* Pre-fader retains preset trim, mute and ducking, independently of VOL. */
                xs = send_from_mix ? x : (int32_t)(((int64_t)b[i] * send_lvl) >> 12);
                if (!send_from_mix && g < 32767)
                    xs = (int32_t)(((int64_t)xs * g + 16384) >> 15);
                xs = clamp(xs, -xmax, xmax);
                if (c)
                    mx->sc[i] += mulq15(xs, c);
                if (d)
                    mx->sd[i] += mulq15(xs, d);
                if (r)
                    mx->sr[i] += mulq15(xs, r);
            }
            /* Keep the low bits until after multiplication: shifting x first
             * gives quiet hits a 16-count step even at the centre pan. */
            if(centre_pan){mx->l[i]+=x;mx->r[i]+=x;}
            else {
                gl = gl0 + ((dgl * (int32_t)i) >> CTL_LOG2), gr = gr0 + ((dgr * (int32_t)i) >> CTL_LOG2);
                mx->l[i] += (int32_t)(((int64_t)x * gl) >> 12);
                mx->r[i] += (int32_t)(((int64_t)x * gr) >> 12);
            }
            b[i]=x; /* Sends already consumed the original scratch sample. */
            CPU1_CHECKPOINT(50, i);
        }
        MINI_FAR(mini_scope_audio_block)((uint32_t)(t-trk),b,n);
        t->peak = pk;
    }
}


/* REVERB TONE (G_FILT): the HOME TONE filter on the reverb's stereo return, after the
 * tail; delay and chorus in wet are untouched. Centre 0 is bypassed: no work. */
static void reverb_tone(int32_t *wet_l, int32_t *wet_r, uint32_t n)
{
    tsvf_t c;
    if (!djf_block(&djf, control_global(G_FILT), &c))
        return;
    for (uint32_t i = 0; i < n; i++) { wet_l[i] -= rev_l[i]; wet_r[i] -= rev_r[i]; }
    djf_run(&djf, &c, rev_l, n, 0);
    djf_run(&djf, &c, rev_r, n, 1);
    for (uint32_t i = 0; i < n; i++) { wet_l[i] += rev_l[i]; wet_r[i] += rev_r[i]; }
}

/* Render units are whole tracks. Voice, LFO and insert state belong to each
 * track, and each core has its own accumulation and scratch buffers. Shared
 * bus effects, master processing and the metronome stay on core 0. */
#define U_DRUMS 0u /* Kits are normal per-track engines in this firmware. */
#define U_ALL ((1u << NPART) - 1u)

#include "additive_budget.c"
#include "voice_limits.c"
#include "voice_quotas.c"
#include "additive_balance.c"
#include "mix_recovery.c"

/* the units of mask into the set mx, in their order */
static void mix_units(uint32_t mask, uint32_t n, mixacc_t *mx, int32_t *scratch)
{
    uint32_t k;
    for (mask &= U_ALL, k = 0; mask; k++, mask >>= 1u)
        if (mask & 1u) {
            uint32_t start=cpu1_ticks(), nested=t5_nested_ticks;
            if (mx == &acc[1]) mix_recovery_begin(k);
            mix_part(&trk[k], n, mx, scratch);
            CPU1_CHECKPOINT(31, k);
            if (mx == &acc[1]) mix_recovery_commit(k);
            uint32_t elapsed=cpu1_ticks()-start;
            uint32_t exclusive=elapsed-(mx==&acc[0]?t5_nested_ticks-nested:0u);
            budget_work_ticks[mx != &acc[0]] += exclusive;
            wurli_work_ticks[k]=(uint16_t)(exclusive>65535u?65535u:exclusive);
            wt_work_note(k,mx!=&acc[0],exclusive);
            /* Prospective scheduling no longer consumes the legacy layout stamp. */
        }
}

/* the load figures: core 1's time in its job and core 0's time waiting for it, in ticks over a half (cpu1.h
 * cpu1_ticks; the job's are written by core 1, read and cleared by core 0 while core 1 is idle), then as 1/256
 * of the half, smoothed as song.cpu_q8 is (audio.c calls cpu1_load_half after each half; console.c shows them) */
static uint32_t cpu1_job_ticks, cpu1_wait_ticks, cpu1_busy_q8, cpu1_wait_q8;
static void cpu1_load_half(uint32_t half_us)
{
    uint32_t per = half_us * CPU1_TICKS_PER_US / 256u;  /* ticks per 1/256 of the half */
    if (!per)
        per = 1;
    cpu1_busy_q8 = (cpu1_busy_q8 * 15u + cpu1_job_ticks / per) / 16u;
    cpu1_wait_q8 = (cpu1_wait_q8 * 15u + cpu1_wait_ticks / per) / 16u;
    cpu1_job_ticks = cpu1_wait_ticks = 0;
}

static void cpu1_units_job(uint32_t arg)                /* core 1's job: the units of arg & 0xFF, n = arg >> 8 */
{
    uint32_t t0 = cpu1_ticks();
    mix_units(arg & 0xFFFFu, arg >> 16, &acc[1], part_buf[1]);
    cpu1_job_ticks += cpu1_ticks() - t0;
}

/* Balance independent tracks by measured work; explicit diagnostic masks win. */
static uint32_t units_split(void)
{
    uint32_t mask = 0, k;
    if (cpu1_units < 0) {
        for (k = 0; k < NPART; k++)
            if (trk[k].engine == ENGI_DRUM)
                mask |= 1u << k;
        if (!mask)
            mask = U_ALL;
        if(wurli_balance_active())mask=U_ALL;
    } else {
        mask = (uint32_t)cpu1_units & U_ALL;
    }
    if (!mask)
        return 0;
    if(cpu1_units<0&&wurli_balance_active()) {
        uint32_t eligible=mask;
        for(k=0;k<NPART;k++)if(eligible&(1u<<k)) {
            const track_t *t=&trk[k];
            if(!(wurli_work_stamp(t)&15u)&&!t->tail&&!t->ins_run&&!t->xf_on)eligible&=~(1u<<k);
        }
        mask=wurli_balanced_units(eligible);
    }
    return mask;
}

static int32_t master_cur = -1;                        /* the volume knob, ramped per sample (no zipper) */
#include "minimal_punch.c"

/* Bus stage of the previous block (bus_in): metronome, shared FX, punch, master
 * filter, COMP and the output chain. It runs on core 0 while core 1 renders its tracks of
 * the current block, so the output is one block (0.73 ms) behind the track render. It
 * owns its state: tracks read only what the block's front set before the hand-off. */
static void mix_bus(int32_t *out, uint32_t n)
{
    uint32_t i;
    int32_t m0, m1, *mix_l = bus_in.l, *mix_r = bus_in.r;
    click_render(mix_l, mix_r, n);
    punch_freeze_feed(bus_in.sr, mix_l, mix_r, n);
    MINI_FAR(fx_buses)(bus_in.sc, bus_in.sd, bus_in.sr, wet_l, wet_r, n);
    reverb_tone(wet_l, wet_r, n);
    for (i = 0; i < n; i++) {
        mix_l[i] += wet_l[i];
        mix_r[i] += wet_r[i];
    }
    punch_process(mix_l, mix_r, n);
    if (mini_master_active() || mini_master_scope_open) MINI_FAR(mini_master_process)(mix_l, mix_r, n);
    m1 = (int32_t)song.master_q12;
    m0 = master_cur < 0 ? m1 : master_cur;
    master_cur = m1;
    if (n > CTL)
        n = CTL;                                        /* (the buffers' size) */
    {
        /* Wet returns and the chorus/delay send sums are consumed. */
        int32_t *ol = wet_l, *orr = wet_r, *ul = bus_in.sc, *ur = bus_in.sd;
        static uint8_t usb_was;
        uint32_t signal = 0;
        /* One snapshot per block: the foreground may change the setting; it applies next block. */
        const int lowcut = fx_lowcut, usb_full = usb_full_now;
        for (i = 0; i < n; i++) {
            int32_t m = m0 + (((m1 - m0) * (int32_t)i) >> CTL_LOG2);
            ol[i] = (int32_t)(((int64_t)mix_l[i] * m) >> 12);
            orr[i] = (int32_t)(((int64_t)mix_r[i] * m) >> 12);
            master_pre(&ol[i], &orr[i], lowcut);
            if (usb_full) {                             /* USB AUDIO = FULL: MASTER all the way up (4096) */
                ul[i] = (mix_l[i] >> 2) << 2, ur[i] = (mix_r[i] >> 2) << 2;
                master_pre_usb(&ul[i], &ur[i], lowcut);
            }
        }
        lim_block(&lim_dac, ol, orr, n);
        for (i = 0; i < n; i++) {
            out[2u * i] = knee(ol[i]);
            out[2u * i + 1u] = knee(orr[i]);
            signal |= (uint32_t)(out[2u * i] + 8) | (uint32_t)(out[2u * i + 1u] + 8);
        }
        /* After DC removal/limiting: ignore -8..7 residue, retain short tails between UI polls. */
        if (signal & ~15u) audio_last_signal_ms = fm1_ms;
        if (mini_master_scope_open) mini_scope_master_audio(out, n);
        if (usb_full_now && !usb_was) {                 /* (a new recording: no old block in its delay) */
            memset(&lim_usb, 0, sizeof lim_usb);
            lim_usb.env = LIM_T, lim_usb.g = 32768, lim_usb.hold = 0;
        }
        usb_was = usb_full_now;
        if (usb_full_now) {
            lim_block(&lim_usb, ul, ur, n);
            for (i = 0; i < n; i++) {
                usb_out[2u * i] = knee(ul[i]);
                usb_out[2u * i + 1u] = knee(ur[i]);
            }
        }
    }
}
static void mix_block(int32_t *out, uint32_t n)
{
    uint32_t i, c1;
    budget_begin_block();
    for (i = 0; i < n; i++)
        acc[0].l[i] = acc[0].r[i] = acc[0].sc[i] = acc[0].sd[i] = acc[0].sr[i] = 0;
    events_block(n);
    mini_punch_block(n);
    control_all_block();
    if(control_all_count || punch.req)voice_work_dirty=255u;
    if(control_all_track_mask)control_all_borrow();
    {   /* REV / ECHO THROW (2.6): the sends glide to full and back over ~12 ms (17 blocks); set before the hand-off:
         * the units on both cores read them (send_thr) */
        uint32_t q = thr_req | thr_ed;
        thr_rev = mini_punch_glide(thr_rev, q & 1u ? 32767 : punch.depth[PX_REVERB]);
        thr_dly = mini_punch_glide(thr_dly, q & 2u ? 32767 : punch.depth[PX_ECHO]);
    }
    kick_sidechain_block(n);
    wt_move_block(n);
    a_map_control_boundary();
    c1 = cpu1_on() ? units_split() : 0;                 /* core 1's whole-track jobs */
    a_parallel.worker_mask=c1;
    a_map_render_workers(c1);
    if (c1) {
        for (i = 0; i < n; i++)
            acc[1].l[i] = acc[1].r[i] = acc[1].sc[i] = acc[1].sd[i] = acc[1].sr[i] = 0;
        mix_recovery.owner = mix_recovery.done = 0;
        cpu1_sync();
        if (!cpu1_run(cpu1_units_job, c1 | n << 16))
            c1 = 0;
    }
    {   /* the previous block's buses, while core 1 renders */
        uint32_t bus0 = cpu1_ticks();
        mix_bus(out, n);
        wt_work_bus(cpu1_ticks() - bus0);
    }
    mix_units(U_ALL & ~c1, n, &acc[0], part_buf[0]);    /* then this core's units */
    if (c1) {
        uint32_t w0 = cpu1_ticks(), nested = t5_nested_ticks;
        int late = cpu1_wait();
        uint32_t waited = cpu1_ticks() - w0;
        cpu1_wait_ticks += waited;
        budget_wait_ticks += waited - (t5_nested_ticks - nested);
        if (late) {                                     /* wait has held/fenced the worker before any recovery read */
            budget_fault = 1;
            render_swap_recover(1);
            mix_recovery_restore();
            uint32_t fallback_work = budget_work_ticks[1];
            cpu1_units_job((c1 & ~mix_recovery.done) | n << 16);
            budget_fallback_ticks += budget_work_ticks[1]-fallback_work;
        }
        for (i = 0; i < n; i++) {                       /* the sum, and straight on into the next block's bus stage */
            bus_in.l[i] = acc[0].l[i] += acc[1].l[i];
            bus_in.r[i] = acc[0].r[i] += acc[1].r[i];
            bus_in.sc[i] = acc[0].sc[i] += acc[1].sc[i];
            bus_in.sd[i] = acc[0].sd[i] += acc[1].sd[i];
            bus_in.sr[i] = acc[0].sr[i] += acc[1].sr[i];
        }
    } else
        bus_in = acc[0];
    if(control_all_track_mask)control_all_restore();
}
