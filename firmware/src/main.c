/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* FELUCCA boot and main loop. Boot order: WDT first, boot-loop guard, fatal
 * vectors, guards; then LCD, input (TIMER5 IRQ, 10 kHz), audio (ALNK0 IRQ). */
#ifndef UI_SMALL                 /* (2.7) compiled for size: not the audio path (gfx.c UI_SMALL); the host tests: nothing */
#define UI_SMALL
#endif
#include "service_hold.h"
extern uint32_t _data_start[], _data_end[], _data_load[], _bss_start[], _bss_end[];
extern uint32_t _pool_start[], _pool_end[], _rt_start[], _rt_end[], _rt_load[];
extern uint32_t _c1_start[], _c1_end[], _c1_load[];
extern uint32_t _lr_start[], _lr_end[], _hp_start[], _hp_end[];

/* .lowram (app.ld): the SRAM between the second core's loop and the boot status words at 0x01C07F00, which no
 * FM-1 firmware had used before (Felucca's map keeps it for RAM-run debug, which SLOOP has no build for). It holds
 * the reverb lines, the second core's stacks and the render split's scratch (fx.c), so the split costs the RAM
 * region nothing. Proved once at boot: every word takes and gives back a pattern, then the region is zeroed as
 * .pool is. Console: lowram (1 proved, 2 a word failed: the build must not rely on this SRAM). */
static uint8_t lowram_ok;
UI_SMALL static uint8_t lowram_test(void)
{
    uint32_t *d, bad = 0;
    for (d = _lr_start; d < _lr_end; d++)
        *d = ~(uint32_t)(uintptr_t)d;
    for (d = _lr_start; d < _lr_end; d++)
        bad |= *d != ~(uint32_t)(uintptr_t)d;
    for (d = _lr_start; d < _lr_end; d++)
        *d = 0;
    return bad ? 2u : 1u;
}
UI_SMALL static uint32_t lowram_state(void) { return lowram_ok; }   /* console.c */

/* core 0's two stacks (app.ld: 24 KB from _ustack_lo, 8 KB from _sstack_lo), never measured before: painted at boot
 * with a mark up to 512 B below whichever of sp / ssp / usp sits in each region (the live frames), so the console
 * can say how deep each has gone since (stack_free, sstack_free: bytes above the guard band never reached) and which
 * region the main loop runs on (sp). What they say decides whether _guard0 may move up and the pool grow. */
extern char _ustack_top[];
#define STACK_MARK 0x4B4D5453u                  /* "STMK" */
UI_SMALL static void stack_paint(char *lo, char *top)
{
    uint32_t a = (uint32_t)(uintptr_t)lo, lim = (uint32_t)(uintptr_t)top, p[3], i, *d;
    p[0] = fm1_sp();                            /* (fm1_guard.h) */
    p[1] = fm1_ssp();
    p[2] = fm1_usp();
    for (i = 0; i < 3u; i++)
        if (p[i] >= a + 512u && p[i] < lim + 512u && p[i] - 512u < lim)
            lim = p[i] - 512u;
    for (d = (uint32_t *)lo; (uint32_t)(uintptr_t)d < lim; d++)
        *d = STACK_MARK;
}
UI_SMALL static uint32_t stack_free(const char *lo, const char *top)   /* bytes of marks still in place, from the guard band up */
{
    const uint32_t *d = (const uint32_t *)lo;
    while ((const char *)d < top && *d == STACK_MARK)
        d++;
    return (uint32_t)((const char *)d - lo);
}
UI_SMALL static uint32_t stack_free_main(void) { return stack_free(_ustack_lo, _ustack_top); }   /* console.c */
UI_SMALL static uint32_t stack_free_sup(void) { return stack_free(_sstack_lo, _sstack_top); }
UI_SMALL static uint32_t stack_sp(void) { return fm1_sp(); }


/* TIMER5 outranks ALNK0 (timer5_start): the scan keeps its pace while a half buffer renders. Nested in
 * the render it only scans and counts ms; the USB and UART polls wait for the first tick after the
 * render, so usb_poll never runs nested. The USB audio stream cannot wait (one packet per 1 ms frame, a
 * render takes up to a few ms): uac_service also runs nested. It touches only EP4 (INDEX set on every
 * access) and the consumer side of the audio ring, and usb_poll never runs nested, so the two never
 * interleave. The time spent nested is handed to the audio ISR: its load figures stay render-only.
 * (After Felucca 1.0.) */
void fm1_timer5_irq(void)
{
    static uint32_t sub, owed;
    uint32_t t0 = fm1_ticks(), usb_due = sub == 0u || sub == 5u;
    fm1_timer5_ack();
    felucca_dbg.timer_irqs++;
    fm1_input_tick();
    usync_tick(t0);                             /* USB SYNC: the pads, 10 kHz (usb_sync.c) */
    fm1_ms += fm1_time_advance(t0);
    if (usb_due)
        owed |= 1u;                             /* 2 kHz: all USB SIE traffic lives here */
#if FELUCCA_UART
    if (sub == 2u || sub == 7u)
        owed |= 2u;                             /* 2 kHz: <= ~7 bytes per call at 31250 baud */
#endif
    if (++sub == 10u)
        sub = 0;
    if (felucca_dbg.in_audio) {
        felucca_dbg.nested++;
#if FELUCCA_UAC
        if (usb_due && uac_stream_open())            /* (uac_service's own test: no call with no stream) */
            uac_service();
#endif
        t5_nested_ticks += fm1_ticks() - t0;
        return;
    }
    if (owed & 1u)
        usb_poll();
#if FELUCCA_UART
    if (owed & 2u)
        uart_midi_poll();
#endif
    owed = 0;
}
extern void isr_timer5(void);

UI_SMALL static void timer5_start(void)                 /* OSC /4 = 6 MHz, PRD 600 -> 10 kHz */
{
    /* above ALNK0 (3): the tick may nest into the audio render (a few us; plain registers, the
     * MIDI rings are single-producer / single-consumer). Below it, a tick waited for the render
     * and the column it had lit stayed on longer: the LEDs shimmered, beating against the audio
     * blocks (1378 / s against the 909 / s scan) */
    fm1_timer5_start(isr_timer5, 4);
}

UI_SMALL static void hexs(char *b, uint32_t v)
{
    uint32_t i;
    for (i = 0; i < 8u; i++)
        b[i] = "0123456789ABCDEF"[(v >> (28u - 4u * i)) & 15u];
    b[8] = 0;
}

UI_SMALL static void fm1_fault(const fm1_crash_t *c)
{
    char b[12];
    uint32_t t0;
    fm1_audio_stop();
    lcd_fill(0, 0, 240, 240, RGB(160, 0, 0));
    draw_text_box(0, 4, 240, &FONT_L, "FM1 CRASH", C_WHITE, 1);
    hexs(b, c->vec);
    draw_text_box(10, 40, 220, &FONT_M, b, C_WHITE, 0);
    hexs(b, c->pc);
    draw_text_box(10, 66, 220, &FONT_M, b, C_WHITE, 0);
    hexs(b, c->emu);
    draw_text_box(10, 92, 220, &FONT_M, b, C_WHITE, 0);
    hexs(b, c->dbg);
    draw_text_box(10, 118, 220, &FONT_M, b, C_WHITE, 0);
    hexs(b, c->rets);
    draw_text_box(10, 144, 220, &FONT_M, b, C_WHITE, 0);
    hexs(b, c->sp);                                     /* (2.7.1) more to read on a photo of it: the stack, */
    draw_text_box(10, 170, 220, &FONT_M, b, C_WHITE, 0);
    {                                                   /* the second core (state 3 = running, how many late jobs) */
        char t[28];
        str_cpy(t, "C1 ", sizeof t);
        fmt_int(t + str_len(t), (int32_t)cpu1_state);
        str_cpy(t + str_len(t), " LATE ", 7);
        fmt_int(t + str_len(t), (int32_t)(cpu1_timeouts > 99u ? 99u : cpu1_timeouts));
        draw_text_box(10, 208, 220, &FONT_C, t, C_WHITE, 0);
    }
    t0 = fm1_ticks();
    while ((uint32_t)(fm1_ticks() - t0) < 10000u * 1000u * FM1_TICKS_PER_US)   /* (2.7.1: 10 s, time for a photo) */
        ;
    fm1_reboot();
}

UI_SMALL static void felucca_init(void)
{
    if (ms.magic != MINI_MAGIC || ms.preset_order == 1u || mini_song_empty()) rng_state ^= fm1_ticks();
    mini_power_on();
}

UI_SMALL static void fm1_main(void)
{
    int32_t knob = 512 * 16;
    uint32_t healthy_since;
    fm1_audio_mute();            /* before first-boot storage cleanup, LCD and logo: no unmuted window */
    persist_boot();
    settings_init();
    lcd_init();
    sloop_splash();                                     /* Blueberry startup; no added hold or delay */
    if (felucca_dbg.magic != DBG_MAGIC) {
        memset(&felucca_dbg, 0, sizeof felucca_dbg);
        felucca_dbg.magic = DBG_MAGIC;
    }
    felucca_dbg.boots++;
    felucca_dbg.max_us = 0;
    felucca_dbg.in_audio = 0;                       /* .noinit: a reset inside the audio ISR left it set, and
                                                       TIMER5 would treat every tick as nested (no USB poll) */
    felucca_dbg.prev_stage = felucca_dbg.stage;     /* a WDT reset leaves the last breadcrumb here */
    felucca_dbg.prev_page = felucca_dbg.page;
    felucca_dbg.prev_home = felucca_dbg.home;
    felucca_dbg.prev_frames = felucca_dbg.ui_frames;
    felucca_dbg.prev_rst = fm1_boot.p3_rst;
    fm1_input_init();
    fm1_adc_init();
    panel_init();
    felucca_init();
    if(!a_map_init_before_audio()) {
#if FELUCCA_OTA
        recovery_main();                         /* Invalid typed maps: existing audio-off rescue, no boot flash write. */
#else
        fm1_enter_uboot();
#endif
    }
    cpu1_boot();                                        /* the second core: at power-on, before the audio and the
                                                         * timers (X0X: started later it never reaches its entry);
                                                         * if it does not answer, SLOOP runs on one core (cpu1.c) */
    audio_init_settled(AUDIO_BOOT_SETTLE_MS);
#if FELUCCA_CDC
    usb_cdc_on = usb_serial;                            /* menu USB SERIAL (persist_boot read it): before USB starts */
#endif
#if FELUCCA_UAC && FELUCCA_UAC_48K
    usb_rate_mode = usb_rate;                           /* menu USB RATE (2.7 beta), the same way */
#endif
    usb_start();
#if FELUCCA_UART
    uart_midi_init();
#endif
    timer5_start();
    fm1_guard_lock_top();
    fm1_irq_enable_all();
    fm1_delay_ms(30);
    if ((fm1_in.buttons & 3u) == 3u) {
        panel_setup();                        /* OCT- + OCT+ held at power-on */
        settings_save();
    }
    fm1_delay_ms(900u - (AUDIO_BOOT_SETTLE_MS - AUDIO_WARM_SETTLE_MS));   /* (the logo stays a moment) */
    lcd_fill(0, 0, 240, 240, C_BLACK);

    healthy_since = fm1_ms;
    for (;;) {
        uint32_t m = fm1_ms;
        fm1_wdt_feed();
        usb_retry(fm1_ms);
        usync_service(fm1_ms);
        if ((uint32_t)(m - healthy_since) >= 30000u && bootguard.pending) {
            bootguard_clear(&bootguard);     /* 30 s of this boot, even if TIMER4 survived reset */
        }
        {
            int32_t b = fm1_adc_read(FM1_ADC_BATT);     /* battery: slow IIR */
            if (b > 0)
                song.batt_raw = song.batt_raw ? song.batt_raw + (b - song.batt_raw) / 32 : b;
        }
        {
            int32_t a = fm1_adc_read(FM1_ADC_MASTER);
            if (a >= 0) {
                uint32_t k10;
                knob += (a * 16 - knob) / 8;
                k10 = (uint32_t)(knob / 16);
                if (ed_master) {                               /* (2.7) the LIVE page's level, until the knob turns */
                    if (ed_master_k == 0xFFFFu)
                        ed_master_k = (uint16_t)k10;
                    if (k10 + 48u < ed_master_k || k10 > ed_master_k + 48u)
                        ed_master = 0;
                    else
                        k10 = (ed_master - 1u) * 1023u / 126u;
                }
                song.master_q12 = (k10 * k10) >> 8;            /* 0 .. ~4096 */
            }
        }
        {   /* Pair first, then GLO; hold all three 5 s while stopped for update.
             * The octave pair alone belongs to momentary Control All. */
            static service_hold_t hold;
            uint32_t required=(1u<<panel.btn[B_OCTDN])|(1u<<panel.btn[B_OCTUP])|(1u<<panel.btn[B_GLO]);
            int event=service_hold_step(&hold,fm1_ms,fm1_in.buttons,required,song.playing);
            if(event==SERVICE_HOLD_CANCEL)ui_say("UPDATE MODE ","CANCELLED");
            else if(event==SERVICE_HOLD_COUNT) {
                char d[4]={(char)('0'+hold.shown),'.','.',0};
                ui_say("UPDATE MODE IN ",d);
            } else if(event==SERVICE_HOLD_ENTER) {
                if(persist_prepare_exit()){hold.started=fm1_ms;hold.shown=0;continue;}
                lcd_fill(0,0,240,240,C_BLACK);
                draw_text_box(0,104,240,&FONT_L,"UBOOT",RGB(80,120,255),1);
                usb_detach();
                fm1_delay_ms(30);
                bootguard.pending=0;                    /* intentional reset: not a failed boot */
                fm1_enter_uboot();
            }
        }
#if FELUCCA_OTA
        if (sx_ready) {
            usb_projects_poll();
            mini_reader_receive(fm1_ms);
            ed_service();                                   /* web editor SysEx */
            ota_service();                                  /* M-UPGRADE handshake */
        }
        usb.ota_req = 0;                                /* no in-app update: the bootloader installs firmware */
#endif
        if (usb.uboot_req) {                            /* SysEx F0 22 24 35 7D F7 from the host */
            usb.uboot_req = 0;
            if (persist_prepare_exit()) continue;
            lcd_fill(0, 0, 240, 240, C_BLACK);
            draw_text_box(0, 104, 240, &FONT_L, "UBOOT (USB)", C_WHITE, 1);
            fm1_delay_ms(20);
            usb_detach();
            fm1_delay_ms(30);
            bootguard.pending = 0;
            fm1_enter_uboot();
        }
#if FELUCCA_CDC
        cdc_task();
#endif
        felucca_dbg.ui_frames++;
        felucca_dbg.page = ui.page;
        felucca_dbg.home = ui.home;
        felucca_dbg.stage = 1;
        ui_input();
        felucca_dbg.stage = 2;
        ui_leds();
        ui_draw();
        mini_reader_tick(fm1_ms);
        felucca_dbg.stage = 8;
        autosave_tick();                                /* the working project into flash, when quiet */
#if FELUCCA_ARRANGER
        sections_flush();                               /* live sections / the recorded song, when quiet */
#endif
        felucca_dbg.stage = 9;
        while (fm1_ms - m < 15u) {                               /* ~60 UI frames/s at most */
            ui_input();
#if FELUCCA_OTA
            usb_projects_poll();
            ed_service();                       /* editor replies without waiting for the next frame */
#endif
        }
    }
}

UI_SMALL void fm1_cstart(void)
{
    uint32_t *s, *d, p3, src, wdt, boot_mode, boot_ticks;
    fm1_time_init();
    boot_ticks = fm1_ticks();
    fm1_supplies_stock();                       /* (2.7) VDC14 1.60 V, SYSVDD 1.38 V, as M-VAVE's firmware: both cores
                                                 * read the flash and SRAM right on every unit (fm1_sys.h) */
    fm1_reset_reason();
    p3 = fm1_boot.p3_rst;
    src = fm1_boot.rst_src;
    wdt = fm1_boot.wdt_con;
    fm1_wdt_arm(0x0D);
    if ((p3 & 1u) && !(p3 & (4u | 0x40u)))
        bootguard_clear(&bootguard);           /* a power-on (not a watchdog or soft reset): no failed boot to count */
    boot_mode = bootguard_begin(&bootguard);
    if (boot_mode == BOOT_ROM) {
        fm1_enter_uboot();
    }
    fm1_irq_init();
    for (d = _bss_start; d < _bss_end; d++)
        *d = 0;
    for (d = _pool_start; d < _pool_end; d++)
        *d = 0;
    for (d = _hp_start; d < _hp_end; d++)       /* .hipool (app.ld) */
        *d = 0;
    fm1_time_seed(boot_ticks);
    lowram_ok = lowram_test();                  /* .lowram proved and zeroed (app.ld) */
    stack_paint(_ustack_lo, _ustack_top);       /* the stacks painted below their live frames (console: stack_free) */
    stack_paint(_sstack_lo, _sstack_top);
    for (s = _data_load, d = _data_start; d < _data_end; s++, d++)
        *d = *s;
    for (s = _rt_load, d = _rt_start; d < _c1_start; s++, d++)
        *d = *s;                                /* flash driver code that must run from RAM */
    for (s = _c1_load, d = _c1_start; d < _c1_end; s++, d++)
        *d = *s;                                /* the second core's waiting loop (fm1_cpu1.h) */
    fm1_mailbox_clear();
    fm1_guard_enable(FM1_GUARD_STACK | FM1_GUARD_WRITE | FM1_GUARD_BUS | FM1_GUARD_PC);
    fm1_boot.p3_rst = (uint8_t)p3;
    fm1_boot.rst_src = src;
    fm1_boot.wdt_con = (uint8_t)wdt;
#if FELUCCA_OTA
    if (lowram_ok == 2u || boot_mode == BOOT_RECOVERY || recovery_key())
        recovery_main();
#else
    if (lowram_ok == 2u || boot_mode == BOOT_RECOVERY) fm1_enter_uboot();
#endif
    fm1_main();
    for (;;)
        ;
}
