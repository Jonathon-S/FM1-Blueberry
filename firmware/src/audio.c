/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* I2S output (ALNK0 -> external codec) and the audio ISR: each half buffer is
 * rendered in blocks of CTL samples by mix_block (fx.c: events -> each synth part
 * -> dist -> level / pan + pre/post-fader sends -> drums -> buses -> master), then scaled to 24-bit stereo. */
/* registers: hal/fm1_audio.h */
#define HALF_WORDS (HALF_FRAMES * 2u)
#define OUT_SHIFT 7               /* Q15 -> 24-bit, -6 dBFS ceiling */

static int32_t abuf[2u * HALF_WORDS] __attribute__((aligned(4)));

/* diagnostics, kept across resets and UBOOT entry: read with `fm1t memr` */
#define DBG_MAGIC 0x44424731u                       /* "DBG1" */
struct felucca_dbg {
    uint32_t magic, halves, max_us, nested;
    volatile uint32_t in_audio;           /* TIMER5 reads it to decide what may nest in the render */
    uint32_t late, timer_irqs, ui_frames;
    uint32_t last_us, cpu_q8, boots;
    uint32_t stage, page, home;           /* where the main loop is (breadcrumbs) */
    uint32_t prev_stage, prev_page, prev_home, prev_rst, prev_frames;   /* as found at boot */
} felucca_dbg __attribute__((section(".noinit")));

/* Read-only emulator ABI: target-compiled geometry, never host sizeof guesses. */
#if defined(FM1_TRACK_LIMIT_POLICY) && defined(FM1_CPU_ADMISSION_POLICY) && defined(FM1_BUDGET_SHED_POLICY)
#define FM1_NATIVE_POLICY_FLAGS ((!FM1_TRACK_LIMIT_POLICY ? 1u : 0u) | (!FM1_CPU_ADMISSION_POLICY ? 2u : 0u) | (!FM1_BUDGET_SHED_POLICY ? 4u : 0u))
#else
#define FM1_NATIVE_POLICY_FLAGS 0u /* This source snapshot retains legacy policies. */
#endif
const uint32_t fm1_native_layout[] __attribute__((used)) = {
    0x31494241u, 1u, 1u, 21u,
    NPART, sizeof(track_t), __builtin_offsetof(track_t,engine),
    __builtin_offsetof(struct felucca_dbg,in_audio),
    __builtin_offsetof(struct felucca_dbg,halves), HALF_FRAMES,
    __builtin_offsetof(song_t,playing),
    NVOICE, __builtin_offsetof(track_t,v), sizeof(voice_t),
    __builtin_offsetof(voice_t,active), __builtin_offsetof(voice_t,gate),
    __builtin_offsetof(voice_t,stage), 0u, 0u, 0u, FM1_NATIVE_POLICY_FLAGS
};
_Static_assert(sizeof(fm1_native_layout)==84u,"emulator ABI1 descriptor is 21 target words");
#ifdef MINI_RECORD_INPUT_TIMING
/* Read-only record geometry for compiled-image regression observers. */
const uint32_t fm1_record_layout[] __attribute__((used)) = {
    0x31514552u,1u,__builtin_offsetof(mini_store_t,event),sizeof(mini_event_t),
    __builtin_offsetof(mini_event_t,step),__builtin_offsetof(mini_event_t,note),
    __builtin_offsetof(mini_event_t,vel),__builtin_offsetof(mini_event_t,gate),
    sizeof(mini_timing[0]),MINI_EVENTS,__builtin_offsetof(song_t,rec)
};
_Static_assert(sizeof(fm1_record_layout)==44u,"record descriptor is target compiled");
#endif


static volatile uint32_t audio_halves, audio_max_us;
static volatile uint32_t t5_nested_ticks;              /* TIMER4 ticks TIMER5 spent nested in this ISR (main.c) */
static void audio_block(int32_t *out, uint32_t n)       /* mix (fx.c), then Q15 -> 24 bit */
{
    uint32_t i;
    mix_block(out, n);
#if FELUCCA_UAC
    if (uac.feed) uac_tap(usb_full_now ? usb_out : out, n);           /* the USB audio input: the master output, or at full level */
#endif
    for (i = 0; i < n; i++) {
        out[2u * i] <<= OUT_SHIFT;
        out[2u * i + 1u] <<= OUT_SHIFT;
    }
}

/* overload: shed_voice (voice.c) */
static volatile uint8_t shed_req;
static uint8_t shed_over;                      /* bit k: the half k halves ago was over 85 % */

void fm1_alnk0_irq(void)                       /* via isr_alnk0 (hal/fm1_isr.S) */
{
    uint8_t p;
    uint32_t t0;
    felucca_dbg.in_audio = 1;                   /* first: TIMER5 nests from here on (main.c) */
    p = fm1_audio_pending();
    t0 = fm1_ticks();
    t5_nested_ticks = 0;
    fm1_audio_ack_aux(p);
    if (p & FM1_AUDIO_HALF) {
        uint32_t half = fm1_audio_free_half(), b, us;
        int32_t *o = &abuf[half * HALF_WORDS];
        budget_begin_half();
        usync_half(t0);                                 /* USB SYNC: the render time scale (usb_sync.c) */
        budget_work_ticks[0] = budget_work_ticks[1] = 0;
        budget_wait_ticks = budget_fallback_ticks = 0;
        budget_fault = 0;
        if (shed_req) {
            shed_req = 0;
            shed_voice();
        }
#if FELUCCA_UAC
        uac_render_start();
        usb_full_now = (uint8_t)(usb_full && uac.feed);  /* menu USB AUDIO = FULL, while the computer records */
#endif
        for (b = 0; b < HALF_FRAMES; b += CTL)
            audio_block(o + 2u * b, CTL);
        fm1_audio_ack_half();
        audio_halves++;
#if FELUCCA_CPU1
        cpu1_load_half(HALF_FRAMES * 1000000u / FS);     /* core 1's load and core 0's wait for it (fx.c) */
#endif
        {   /* the deadline sees the render and TIMER5 nested in it (the USB audio stream); the load
             * figures the render alone (after Felucca 1.0) */
            uint32_t all = fm1_ticks() - t0;
            audio_budget_time.valid = !budget_fault;
            audio_budget_time.core0 = budget_work_ticks[0] + budget_fallback_ticks;
            audio_budget_time.core1 = budget_work_ticks[1] - budget_fallback_ticks;
            audio_budget_time.nested = t5_nested_ticks;
            audio_budget_time.inclusive = all;
            uint32_t accounted = t5_nested_ticks + audio_budget_time.core0 + budget_wait_ticks;
            audio_budget_time.shared = all > accounted ? all-accounted : 0;
            if (all > audio_budget_time.max_inclusive) audio_budget_time.max_inclusive = all;
            if (t5_nested_ticks > audio_budget_time.max_nested) audio_budget_time.max_nested = t5_nested_ticks;
            if (!budget_fault && audio_budget_time.core0 > audio_budget_time.max_core0) audio_budget_time.max_core0 = audio_budget_time.core0;
            if (!budget_fault && audio_budget_time.core1 > audio_budget_time.max_core1) audio_budget_time.max_core1 = audio_budget_time.core1;
            if (!budget_fault && audio_budget_time.shared > audio_budget_time.max_shared) audio_budget_time.max_shared = audio_budget_time.shared;
#if FM1_DIAGNOSTICS
            grand_diag_irq(all / FM1_TICKS_PER_US,HALF_FRAMES * 1000000u / FS);
#endif
            us = (all - t5_nested_ticks) / FM1_TICKS_PER_US;
            voice_load_tick(all / FM1_TICKS_PER_US * 100u > (HALF_FRAMES * 1000000u / FS) * 85u);
            shed_over = (uint8_t)(shed_over << 1 | (all / FM1_TICKS_PER_US * 100u > (HALF_FRAMES * 1000000u / FS) * 85u));
        }
        if (us > audio_max_us)
            audio_max_us = us;
        if ((shed_over & 3u) == 3u)
            shed_req = 1;                               /* two in a row */
        song.cpu_q8 = (song.cpu_q8 * 15u + (us * 256u) / (HALF_FRAMES * 1000000u / FS)) / 16u;
        if (fm1_audio_free_half() != half) {
#if FM1_DIAGNOSTICS
            if(grand_diag.active && grand_diag.dma_late!=UINT32_MAX)grand_diag.dma_late++;
#endif
            felucca_dbg.late++;                         /* the DMA moved on while we rendered */
        }
        felucca_dbg.halves++;
        felucca_dbg.last_us = us;
        if (us > felucca_dbg.max_us)
            felucca_dbg.max_us = us;
        felucca_dbg.cpu_q8 = song.cpu_q8;
    }
    felucca_dbg.in_audio = 0;
}
extern void isr_alnk0(void);

#define AUDIO_WARM_SETTLE_MS 50u
#define AUDIO_BOOT_SETTLE_MS 300u              /* cold power-on: the codec's first start, inside the logo hold */
static void audio_init_settled(uint32_t settle_ms)   /* hal/fm1_audio.h */
{
    uint32_t i;
    /* A warm restart (after a save, load or update) re-attaches the audio vector, which lives
     * in the top of RAM that boot write-protects (fm1_guard_lock_top): writing it locked is a
     * FELUCCA CRASH (DBG_MSG bit 13). Reopen it for the attach, then lock it again. */
    int locked = fm1_guard_top_locked();
    fm1_audio_stop(); /* A warm restart cannot consume the buffer while it is cleared. */
    for (i = 0; i < 2u * HALF_WORDS; i++)
        abuf[i] = 0;
    if (locked) fm1_guard_unlock_top();
    fm1_audio_init(abuf, HALF_WORDS, isr_alnk0, 3, settle_ms);
    if (locked) fm1_guard_lock_top();
}
static void audio_init(void) { audio_init_settled(AUDIO_WARM_SETTLE_MS); }   /* warm restart */

/* Save, load, rename, delete and user-preset writes pause the audio consumer only: the codec stays
 * unmuted and I2S keeps running, so the mute line never toggles (that toggle pops). The queued half
 * fades out, then each half is zeroed once the DMA has left it, so the DMA loops silence while flash
 * is busy. Costs about two halves (~12 ms) per pause and nothing in the audio path. */
static void audio_wait_half(uint32_t free)
{
    uint32_t t0 = fm1_ticks();
    while (fm1_audio_free_half() == free && fm1_ticks() - t0 < 20000u * FM1_TICKS_PER_US) {}
}
static void audio_hold(void)
{
    fm1_irq_off();
    fm1_audio_pause();
    uint32_t h = fm1_audio_free_half();
    int stale = (fm1_audio_pending() & FM1_AUDIO_HALF) != 0;   /* h was played, not rendered */
    fm1_irq_on();
    int32_t *q = &abuf[h * HALF_WORDS];
    for (uint32_t i = 0; i < HALF_WORDS; i++)
        q[i] = stale ? 0 : ((q[i] >> 8) * (int32_t)(HALF_FRAMES - 1u - i / 2u) / (int32_t)HALF_FRAMES) * 256;   /* 24-bit x 8-bit fits */
    audio_wait_half(h);                              /* the DMA now plays h */
    memset(&abuf[(h ^ 1u) * HALF_WORDS], 0, HALF_WORDS * sizeof abuf[0]);
    audio_wait_half(h ^ 1u);                         /* the DMA now plays the zeroed half */
    memset(q, 0, HALF_WORDS * sizeof abuf[0]);
}
static void audio_resume(void) { fm1_audio_resume(); }   /* the pending half renders at once */
