/* USB SYNC (Settings BETA): two FM-1s clocked over a USB-C to USB-C cable, no USB protocol.
 * The D+ / D- pads run as open-drain GPIO (JL_USB_IO CON0 IO_MODE): both ends pull them up
 * (1.5 k), a sender only ever pulls low, so two senders cannot fight and nothing drives high.
 *
 *   D+  clock pulses, 24 per beat, low for 0.8 ms; the beat's first pulse 2.5 ms; STOP 4.5 ms
 *   D-  run: held low while the sender plays. START = D- low + a beat pulse, at the same tick.
 *       STOP = D- released + a STOP pulse. D- released with no STOP pulse: the cable came out.
 *
 * Times are TIMER4 ticks (24 MHz). A pulse leaves at the render time of the sample it marks,
 * t_half + USYNC_LEAD + offset (t_half: the audio ISR's entry for that half buffer), and the
 * follower reads its own blocks on the same scale, so both ends' output latency cancels.
 * Pure logic: usb_sync.c owns the registers; tests/usb_sync_test.c runs this file on the host. */
#pragma once
#include <stdint.h>

#define USYNC_PPQN 24u
#define USYNC_BEAT_U ((uint32_t)FS * 60u)
#define USYNC_PULSE_U (USYNC_BEAT_U / USYNC_PPQN)
#define USYNC_TPS_Q16 ((uint32_t)((24000000ull << 16) / FS))   /* TIMER4 ticks per sample, Q16 */
#define USYNC_LEAD (1500u * 24u)                               /* 1.5 ms: a block renders before its pulse is due */
#define USYNC_TICK_T (100u * 24u)                              /* the 10 kHz ISR, in ticks */
enum { USYNC_TICK, USYNC_BEAT, USYNC_START, USYNC_STOP, USYNC_RUN, USYNC_LOST, USYNC_HOST };
/* pulse widths in ISR ticks, and the reader's limits between them */
static const uint8_t USYNC_WIDTH[4] = { 8u, 25u, 25u, 45u };
#define USYNC_W_BEAT 16u      /* >= : a beat pulse */
#define USYNC_W_STOP 35u      /* >= : a STOP pulse */
#define USYNC_W_BAD 60u       /* >= : not ours (a host's bus reset is >= 10 ms) */
#define USYNC_LOST_TICKS 20u  /* D- up with no STOP pulse within 2 ms: unplugged */
#define USYNC_MUTE_TICKS 10000u   /* 1 s quiet after a host's bus reset, then try again */

/* the ISR and the render share core 0 (as the MIDI rings, RING_PUBLISH): a compiler barrier is enough */
#define USYNC_FENCE() __asm__ volatile("" ::: "memory")
typedef struct { uint32_t t; uint8_t kind; } usync_ev_t;
#define USYNC_Q 16u

/* ---------- sender ---------- */
typedef struct {
    usync_ev_t q[USYNC_Q];
    volatile uint32_t w, r;   /* w: render side, r: ISR side */
    uint32_t free_pos;        /* the pulse grid while stopped (units into the beat) */
    uint8_t was_playing;
    uint8_t low_left, dm_low; /* ISR: D+ held low for low_left more ticks; D- level */
    uint8_t gap;              /* ISR: ticks D+ stays up before the next pulse (pulses never merge) */
    uint8_t busy_seen;        /* ISR: D+ low while we let it go: another sender, or a host */
    uint16_t foreign;         /* ISR: consecutive foreign-low ticks */
    uint16_t mute;            /* ISR: ticks left with the pads let go (a host was seen) */
} usync_tx_t;

static void usync_tx_push(usync_tx_t *x, uint32_t t, uint32_t kind)
{
    if (x->w - x->r >= USYNC_Q) return;                 /* (cannot fill: <= 2 pulses per half buffer) */
    x->q[x->w % USYNC_Q].t = t;
    x->q[x->w % USYNC_Q].kind = (uint8_t)kind;
    USYNC_FENCE();
    x->w++;
}
/* One render block: n samples at bpm units per sample, from pos units into the beat (clk_pos
 * while playing). t_blk: the block's first sample on the render time scale. */
static void usync_tx_block(usync_tx_t *x, int playing, uint32_t pos, uint32_t bpm, uint32_t n, uint32_t t_blk)
{
    uint32_t adv = n * bpm, k, fresh = playing && !x->was_playing;
    if (!playing) pos = x->free_pos;
    if (playing != x->was_playing) {
        x->was_playing = (uint8_t)playing;
        usync_tx_push(x, t_blk, playing ? USYNC_START : USYNC_STOP);
    }
    k = (pos + USYNC_PULSE_U - 1u) / USYNC_PULSE_U;      /* the first pulse at or after pos */
    for (; k * USYNC_PULSE_U < pos + adv; k++) {
        uint32_t at = k * USYNC_PULSE_U, s = (at - pos + bpm - 1u) / bpm;
        if (fresh && at == pos) continue;               /* START is that beat's pulse */
        usync_tx_push(x, t_blk + (uint32_t)(((uint64_t)s * USYNC_TPS_Q16) >> 16),
                      k % USYNC_PPQN ? USYNC_TICK : USYNC_BEAT);
    }
    x->free_pos = (pos + adv) % USYNC_BEAT_U;
}
/* 10 kHz ISR: dp_in is D+ as read. Returns the wanted drive: bit 0 D+ low, bit 1 D- low. */
static uint32_t usync_tx_tick(usync_tx_t *x, uint32_t now, uint32_t dp_in)
{
    if (x->low_left) {
        if (!--x->low_left) x->gap = 3u;
    } else if (x->gap) x->gap--;
    else if (!dp_in) {                                  /* low and not by us */
        if (++x->foreign >= USYNC_W_BAD) x->busy_seen = 2, x->mute = USYNC_MUTE_TICKS;   /* held: a host's reset */
        else if (x->busy_seen < 1) x->busy_seen = 1;
    } else x->foreign = 0;
    if (x->mute) {                                      /* a computer: drive nothing, drop the pulses */
        x->mute--;
        x->r = x->w;
        x->low_left = 0;
        return 0;
    }
    if (!x->low_left && !x->gap && x->r != x->w) {
        usync_ev_t *e = &x->q[x->r % USYNC_Q];
        if ((int32_t)(now - e->t) >= 0) {
            x->low_left = USYNC_WIDTH[e->kind];
            if (e->kind == USYNC_START) x->dm_low = 1;
            if (e->kind == USYNC_STOP) x->dm_low = 0;
            x->r++;
        }
    }
    return (x->low_left ? 1u : 0u) | (x->dm_low ? 2u : 0u);
}

/* ---------- follower: the ISR side reads the wire ---------- */
typedef struct {
    usync_ev_t q[USYNC_Q];
    volatile uint32_t w, r;
    uint32_t fall_t, up_t, run_t;
    uint16_t low;             /* ticks D+ has been low */
    uint8_t dp, dm, up_wait;  /* last levels; D- went up, waiting for a STOP pulse */
    uint8_t run_wait;         /* D- went down: a START if a beat pulse fell with it (a host's reset is longer) */
} usync_rx_t;

static void usync_rx_push(usync_rx_t *x, uint32_t t, uint32_t kind)
{
    if (x->w - x->r >= USYNC_Q) return;
    x->q[x->w % USYNC_Q].t = t;
    x->q[x->w % USYNC_Q].kind = (uint8_t)kind;
    USYNC_FENCE();
    x->w++;
}
static void usync_rx_tick(usync_rx_t *x, uint32_t now, uint32_t dp, uint32_t dm)
{
    if (x->dm && !dm) { x->run_wait = 1; x->run_t = now; }
    if (!x->dm && dm) { x->up_wait = 1; x->up_t = now; }
    x->dm = (uint8_t)dm;
    if (!dp) {
        if (x->dp) { x->fall_t = now; x->low = 0; x->up_wait = 0; }   /* (a STOP pulse with D- up) */
        if (x->low < 0xFFFFu && ++x->low == USYNC_W_BAD) usync_rx_push(x, now, USYNC_HOST);
    } else if (!x->dp && x->low < USYNC_W_BAD) {
        uint32_t kind = x->low >= USYNC_W_STOP ? USYNC_STOP : x->low >= USYNC_W_BEAT ? USYNC_BEAT : USYNC_TICK;
        if (x->run_wait && kind == USYNC_BEAT && x->fall_t - x->run_t + 2u * USYNC_TICK_T <= 4u * USYNC_TICK_T)
            usync_rx_push(x, x->fall_t, USYNC_RUN);      /* (falls within one ISR tick of D-) */
        x->run_wait = 0;
        usync_rx_push(x, x->fall_t, kind);
    }
    x->dp = (uint8_t)dp;
    if (x->up_wait && now - x->up_t >= USYNC_LOST_TICKS * USYNC_TICK_T) {
        x->up_wait = 0;
        usync_rx_push(x, now, USYNC_LOST);
    }
}

/* ---------- follower: the render side keeps the tempo and the phase ---------- */
typedef struct {
    uint32_t bpm_q16;         /* followed tempo, units per sample, Q16 */
    uint32_t per;             /* ticks per pulse, Q8 */
    uint32_t last_t;          /* last clock pulse */
    uint32_t frac;            /* Q16 remainder of the advance */
    int32_t err;              /* phase error still to take up, units */
    uint8_t n, j, odd;        /* pulses measured; pulse index in the beat; outliers in a row */
    uint8_t have_beat, have_last, locked;
    uint8_t start_req, stop_req, lost, host;
    uint32_t start_skip;      /* units already behind at a START */
} usync_f_t;

/* the followed position at tick t, given block start clk (units into the beat) at t_blk */
/* No 64-bit divide on the chip (no __udivdi3 / __moddi3): 64-bit only in multiplies and shifts. */
static int32_t usync_wrap(int32_t e, uint32_t m)   /* into -m/2 .. m/2 (|e| < a few m) */
{
    while (e > (int32_t)(m / 2u)) e -= (int32_t)m;
    while (e < -(int32_t)(m / 2u)) e += (int32_t)m;
    return e;
}
#define USYNC_SPT_Q32 ((uint32_t)(((uint64_t)FS << 32) / 24000000u))  /* samples per tick, Q32 (folded at compile time) */
static uint32_t usync_units(uint32_t dt_ticks, uint32_t bpm_q16)  /* ticks -> units; dt <= 0.1 s */
{
    uint64_t samples_q16 = ((uint64_t)dt_ticks * USYNC_SPT_Q32) >> 16;
    return (uint32_t)((samples_q16 * bpm_q16) >> 32);
}
static uint32_t usync_div(uint64_t n, uint32_t d)  /* n / d, shift and subtract; once per pulse */
{
    uint64_t q = 0, r = 0;
    for (int b = 63; b >= 0; b--) {
        r = r << 1 | (n >> b & 1u);
        if (r >= d) r -= d, q |= (uint64_t)1 << b;
    }
    return q > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)q;
}
static void usync_f_event(usync_f_t *f, const usync_ev_t *e, int playing, uint32_t clk, uint32_t t_blk)
{
    switch (e->kind) {
    case USYNC_RUN:
        f->lost = 0;
        if (!playing) {
            int32_t late = (int32_t)(t_blk - e->t);
            f->start_req = 1;
            f->start_skip = late > 0 && late < 2400000 && f->bpm_q16 ? usync_units((uint32_t)late, f->bpm_q16) : 0;
            f->err = 0;
            f->j = 0; f->have_beat = 1;
        }
        return;
    case USYNC_STOP: f->stop_req = 1; f->have_last = 0; f->lost = 0; return;
    case USYNC_LOST: f->lost = 1; f->have_last = 0; f->have_beat = 0; return;
    case USYNC_HOST: f->host = 1; return;
    }
    /* a clock pulse: TICK or BEAT */
    f->lost = 0;
    uint32_t m = 1;
    if (f->have_last) {
        uint32_t dt = e->t - f->last_t;
        if (dt >= (1u << 24)) m = 9;                                     /* > 0.7 s: a gap (and dt << 8 fits) */
        else if (f->per) {
            m = ((dt << 8) + f->per / 2u) / f->per;
            if (m < 1u) m = 1;
        }
        if (m <= 3u) {
            uint32_t p = (dt << 8) / m;
            int32_t d = (int32_t)(p - f->per);
            if (f->n < 2u || !f->per) f->per = p, f->n++;
            else if ((uint32_t)(d < 0 ? -d : d) * 5u > f->per) {          /* > 20 %: a jump, or noise */
                if (++f->odd >= 3u) f->per = p, f->n = 1, f->odd = 0;
            } else {
                f->odd = 0;
                f->per = (uint32_t)((int32_t)f->per + d / (f->n < 8u ? (int32_t)f->n + 1 : 8));
                if (f->n < 255u) f->n++;
            }
        } else m = 1, f->n = 0, f->have_beat = 0;                        /* a gap: start over */
    }
    f->last_t = e->t;
    f->have_last = 1;
    if (f->n >= 1u && f->per) {
        uint64_t q = usync_div(60000000ull << 24, f->per);                /* BPM Q16 = 6e7 / per */
        if (q >= (20ull << 16) && q <= (300ull << 16)) f->bpm_q16 = (uint32_t)q, f->locked = f->n >= 2u;
    }
    if (e->kind == USYNC_BEAT) f->j = 0, f->have_beat = 1;
    else f->j = (uint8_t)((f->j + m) % USYNC_PPQN);
    if (playing && f->locked) {
        int32_t dt = (int32_t)(e->t - t_blk);
        if (dt > 2400000) dt = 2400000;                                  /* (0.1 s: never, events are ms old) */
        if (dt < -2400000) dt = -2400000;
        int32_t at = (int32_t)clk + (dt >= 0 ? (int32_t)usync_units((uint32_t)dt, f->bpm_q16) : -(int32_t)usync_units((uint32_t)-dt, f->bpm_q16));
        f->err = f->have_beat ? usync_wrap((int32_t)(f->j * USYNC_PULSE_U) - at, USYNC_BEAT_U)
                              : usync_wrap(-(at % (int32_t)USYNC_PULSE_U), USYNC_PULSE_U);
    }
}
/* this block's advance (units); clk: units into the beat at the block start */
static uint32_t usync_f_adv(usync_f_t *f, uint32_t n)
{
    uint64_t a = (uint64_t)n * f->bpm_q16 + f->frac;
    uint32_t base = (uint32_t)(a >> 16), lim = base / 16u;              /* <= 6 %: unheard */
    int32_t c = f->err / 4;
    f->frac = (uint32_t)a & 0xFFFFu;
    if (c > (int32_t)lim) c = (int32_t)lim;
    if (c < -(int32_t)lim) c = -(int32_t)lim;
    f->err -= c;
    return base + (uint32_t)c;
}
