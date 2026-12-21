/* SPDX-License-Identifier: GPL-3.0-only */
/* USB SYNC (Settings BETA): the glue around usb_sync_core.h. OFF / SEND / FOLLOW, RAM only: every
 * power-on starts OFF, so USB MIDI and audio are never lost to a forgotten setting. Not OFF: the
 * USB device is detached and the pads become open-drain GPIO; back to OFF, usb_retry brings it back.
 *   usync_tick       TIMER5, 10 kHz (also nested in the render): drives or reads the pads
 *   usync_block      events_block, after the transport requests: FOLLOW starts / stops here
 *   usync_adv        events_block, the block's clock advance: SEND queues pulses, FOLLOW sets it
 *   usync_service    main loop: status messages (the reader says them)
 * (the end of usb.c includes it: the firmware and the host tests both get it) */
#include "usb_sync_core.h"
enum { USYNC_OFF, USYNC_SEND, USYNC_FOLLOW };
static uint8_t usync_mode;                     /* the Settings row */
static volatile uint8_t usync_on;              /* what the pads do now: the ISR reads it */
static volatile uint32_t usync_t_half;         /* audio ISR entry of the half being rendered */
static uint8_t usync_blk;                      /* block index in that half */
static usync_tx_t usync_tx;
static usync_rx_t usync_rx;
static usync_f_t usync_f;
static void ui_say(const char *a, const char *b);   /* minimal_ui.c */
static void mini_start(void);                        /* minimal_seq.c */
static void mini_stop(void);

#ifndef USYNC_PADS                             /* the host tests swap in their own pads */
#define USYNC_PADS 1
#define usync_pads_io() fm1_usb_sync_io()
#define usync_pads_drive(low) fm1_usb_sync_drive(low)
#define usync_pads_read() fm1_usb_sync_read()
#define usync_pads_off() fm1_usb_off()
#endif

static void usync_tick(uint32_t now)
{
    uint32_t in;
    if (!usync_on) return;
    in = usync_pads_read();
    if (usync_on == USYNC_SEND) usync_pads_drive(usync_tx_tick(&usync_tx, now, in & 1u));
    else usync_rx_tick(&usync_rx, now, in & 1u, in >> 1 & 1u);
}
static void usync_half(uint32_t t0) { usync_t_half = t0; usync_blk = 0; }   /* audio.c, each half */

/* main loop: the Settings row turned */
static MINI_RARE void usync_set(uint32_t mode)
{
    if (mode == usync_mode) return;
    fm1_irq_off();
    usync_on = 0;
    memset(&usync_tx, 0, sizeof usync_tx);
    memset(&usync_rx, 0, sizeof usync_rx);
    memset(&usync_f, 0, sizeof usync_f);
    usync_rx.dp = usync_rx.dm = 1;
    if (mode != USYNC_OFF) {
        if (!usb.detached) {                           /* usb_detach(), the pads then set by usync_pads_io */
            usb.detached = 1;
            usb.up = 0;
            usb.config = 0;
            mo_r = mo_w;
            midi_in_dropped[0]++;                      /* notes held from USB MIDI are let go */
        }
        usync_pads_io();
        usync_on = (uint8_t)mode;
    } else {
        usync_pads_off();                              /* pads back to the PHY's reset state */
        usb.detached = 0;                              /* usb_retry attaches within a second */
    }
    usync_mode = (uint8_t)mode;
    fm1_irq_on();
}

/* events_block, after the transport requests */
static __attribute__((noinline)) void usync_block(uint32_t n)
{
    uint32_t t_blk = usync_t_half + USYNC_LEAD + (uint32_t)(((uint64_t)usync_blk * n * USYNC_TPS_Q16) >> 16);
    if (usync_on != USYNC_FOLLOW) return;
    while (usync_rx.r != usync_rx.w) {
        USYNC_FENCE();
        usync_f_event(&usync_f, &usync_rx.q[usync_rx.r % USYNC_Q], song.playing, clk_pos, t_blk);
        usync_rx.r++;
    }
    if (usync_f.start_req) {
        usync_f.start_req = 0;
        if (!song.playing) {
            mini_start();
            clk_beat = usync_f.start_skip / USYNC_BEAT_U;   /* where the sender is by this block */
            clk_pos = usync_f.start_skip % USYNC_BEAT_U;
        }
    }
    if (usync_f.stop_req) {
        usync_f.stop_req = 0;
        if (song.playing) mini_stop();
    }
}
/* events_block: this block's clock advance (adv: n x the song tempo) */
static __attribute__((noinline)) uint32_t usync_adv(uint32_t n, uint32_t adv)
{
    uint32_t t_blk = usync_t_half + USYNC_LEAD + (uint32_t)(((uint64_t)usync_blk * n * USYNC_TPS_Q16) >> 16);
    usync_blk++;
    if (usync_on == USYNC_SEND) usync_tx_block(&usync_tx, song.playing, clk_pos, adv / n, n, t_blk);
    else if (usync_on == USYNC_FOLLOW && usync_f.locked) {
        int32_t shown = song.g[G_BPM], q = (int32_t)((usync_f.bpm_q16 + 32768u) >> 16);
        int32_t diff = (int32_t)usync_f.bpm_q16 - (shown << 16);
        if (diff > 39322 || diff < -39322) song.g[G_BPM] = (int16_t)q;   /* the tempo shown: 0.6 BPM hysteresis */
        return usync_f_adv(&usync_f, n);
    }
    return adv;
}

/* main loop: say what changed. */
static MINI_RARE void usync_service(uint32_t now_ms)
{
    static uint8_t said;
    static uint32_t quiet_since, seen_w, seen_ms;
    uint32_t state = 0;                                 /* 0 nothing to say */
    if (!usync_on) { said = 0; return; }
    if (usync_rx.w != seen_w) seen_w = usync_rx.w, seen_ms = now_ms;
    if (usync_on == USYNC_SEND) {
        if (usync_tx.busy_seen == 2u) state = 4;
        else if (usync_tx.busy_seen) state = 3;
        if (state) quiet_since = now_ms, usync_tx.busy_seen = 0;
        else if (said >= 3u && now_ms - quiet_since < 1500u) state = said;   /* hold the warning a moment */
    } else {
        if (usync_f.host) state = 4, usync_f.host = 0, quiet_since = now_ms;
        else if (said == 4u && now_ms - quiet_since < 1500u) state = 4;
        else if (usync_f.lost) state = 5;
        else if (usync_f.locked && seen_w && now_ms - seen_ms < 1000u) state = 2;
        else state = 1;
    }
    if (state == said) return;
    said = (uint8_t)state;
    static const char *const words[] = { "", "WAITING", "SYNCED", "TWO SENDERS", "UNPLUG COMPUTER", "CABLE OUT" };
    if (state) ui_say("USB SYNC ", words[state]);
}
