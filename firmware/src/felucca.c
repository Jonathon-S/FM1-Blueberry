/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* SLOOP (based on FELUCCA): one compilation unit (the HAL is header-only). Order matters. */
#include <stdint.h>
#include "fm1_time.h"
#include "fm1_sys.h"
#include "fm1_irq.h"
#include "fm1_guard.h"
#include "fm1_input.h"
#include "fm1_timer.h"
#include "fm1_audio.h"
#include "fm1_adc.h"
#include "fm1_lcd_hw.h"
#include "fm1_cpu1.h"      /* the second core (X0X): started in main.c, used by the render later */
#include "felucca_tables.h"

#include "libc.c"
#include "lcd.c"
#include "gfx.c"
#include "core.h"
#include "minimal_song.h"
#include "cpu1.h"           /* the second core's job API (defined in cpu1.c; the host tests have their own) */
#include "engines.c"
#include "drums.c"
#include "params.c"
#include "voice.c"
#include "fx.c"
#ifndef FELUCCA_OTA
#define FELUCCA_OTA 1            /* M-UPGRADE update entry; needs FELUCCA_FLASH */
#endif
#ifndef FELUCCA_OTA_DRYRUN
#define FELUCCA_OTA_DRYRUN 0     /* 1 = stage, ask "success", then undo: no record, no reset */
#endif
#ifndef FELUCCA_CPU1
#define FELUCCA_CPU1 1          /* the second core (cpu1.c); 0: one core, as SLOOP 2.5 */
#endif
#ifndef FELUCCA_ID
#define FELUCCA_ID "FM-1_900"    /* package identity (build.py: the .fwsc marker string) */
#endif
#ifndef FELUCCA_CDC
#define FELUCCA_CDC 0            /* USB CDC-ACM serial console, a developer's tool (menu USB SERIAL). 2.7: out of the FM-1
                                  * build (its 6-8 KB: the flash is full); FELUCCA_CDC=1 builds it back */
#endif
#ifndef FELUCCA_UAC                      /* (before usb.c: it defaults to 0) */
#define FELUCCA_UAC 1            /* USB audio input: the master output, 16-bit stereo 44.1 kHz (usb.c, after Felucca 1.0) */
#endif
#ifndef FELUCCA_UAC_TONE
#define FELUCCA_UAC_TONE 0       /* bench: the USB input sends test triangles instead of the music */
#endif
#if !defined(FELUCCA_FLASH) || FELUCCA_FLASH
#define BLUEBERRY_USB_PROJECTS 1
static int usb_project_control(uint16_t block, uint16_t index, uint16_t length);
#endif
#include "usb.c"
#ifndef FELUCCA_UART
#define FELUCCA_UART 1           /* TRS MIDI IN on UART1 (3.5 mm jack) */
#endif
#if FELUCCA_UART
#include "midi_uart.c"
#endif
#define FELUCCA_ARRANGER 0
#include "audio.c"
#include "cpu1.c"
static uint8_t rec_tempo, rec_count, rec_quant_off;
#include "panel.c"
#include "minimal_seq.c"
#if !defined(FELUCCA_FLASH) || FELUCCA_FLASH
#define FELUCCA_PROJECTS 1
#endif
#include "minimal_ui.c"
#include "minimal_calibration.c"
#ifndef FELUCCA_FLASH
#define FELUCCA_FLASH 1          /* flash driver + storage.c */
#endif
#if FELUCCA_OTA && !FELUCCA_FLASH
#error "FELUCCA_OTA needs FELUCCA_FLASH"
#endif
#if FELUCCA_FLASH
#define FL_SLICED_ERASE_ONLY 1
#include "fm1_led_hold.h"   /* the LED multiplex while the flash is busy (fl_led_begin/step/end) */
#include "fm1_flash.h"
static uint8_t flash_ok;                 /* FL_CHIP_UNKNOWN or the recognized chip kind */
#define MINI_STORE_UNSLICED_ERASE (flash_ok == FL_CHIP_UCUN)
static int st_read(uint32_t off, void *dst, uint32_t n)   /* 256-byte IRQ-off windows: audio keeps up */
{
    uint8_t *d = dst;
    while (n) {
        uint32_t k = n > 256u ? 256u : n, f = irq_save();
        int rc = FL_FAR(fl_read_ram)(off, d, k);
        irq_restore(f);
        if (rc)
            return rc;
        off += k;
        d += k;
        n -= k;
    }
    return 0;
}
static uint32_t usb_project_next; /* any erase or program invalidates a USB snapshot */
static volatile uint32_t usb_store_epoch; /* odd during a write, read by the control endpoint */
static int st_erase_impl(uint32_t off)
{
    usb_project_next = 0;
    if (!flash_ok || !FL_STORE_OK(off, 0x1000u))
        return -8;
    /* ~1 ms slices (fm1_flash.h fl_erase4k_slice_ram, erase suspend/resume); between them XIP runs and the interrupts
     * are on for ~1 ms, so the input tick (keys, LEDs), the audio and the UI keep going: the erase never freezes the
     * keys (the flicker at STOP) or holds the audio interrupt. A finish is checked by reading the sector back blank: a
     * suspend the status bits did not show is resumed, a chip without suspend ends in the first slice. */
    int resume = 0;
    for (uint32_t n = 0; n < 400u; n++) {
        uint32_t f = irq_save();
        fl_led_begin();
        /* UCUN waits for completion. Automatic callers wait for quiet; explicit writes fade the output. */
        uint32_t slice = MINI_STORE_UNSLICED_ERASE ? 0u : song.playing ? 300u : 1000u;
        int rc = FL_FAR(fl_erase4k_slice_ram)(off, resume, slice);
        fl_led_end();
        irq_restore(f);
        if (rc < 0) return rc;
        if (!rc) {
            uint8_t b[256];
            int blank = 1;
            for (uint32_t i = 0; i < 0x1000u && blank; i += sizeof b) {
                if (st_read(off + i, b, sizeof b)) return -9;
                for (uint32_t j = 0; j < sizeof b; j++) if (b[j] != 255u) { blank = 0; break; }
            }
            if (blank) return 0;
            if (!slice || resume > 1) return -9;
            resume = 2;                                       /* (a missed suspend: resume it) */
            continue;
        }
        resume = 1;
        for (uint32_t t0 = fm1_ticks(); fm1_ticks() - t0 < 1000u * FM1_TICKS_PER_US; ) ;   /* the interrupts run */
    }
    return -9;
}
static int st_prog_impl(uint32_t off, const void *src, uint32_t n)
{
    usb_project_next = 0;
    if (!flash_ok || !FL_STORE_OK(off, n))
        return -8;
    /* 64-byte pieces, each with the interrupts off for well under a millisecond (release tails keep playing). */
    for (const uint8_t *s = src; n; ) {
        uint32_t k = n > 64u ? 64u : n, took;
        uint32_t f = irq_save();
        fl_led_begin();
        int rc = FL_FAR(fl_prog_ram)(off, s, k, &took);
        fl_led_end();
        irq_restore(f);
        if (rc) return rc;
        off += k; s += k; n -= k;
    }
    return 0;
}
static int st_erase(uint32_t off)
{
    usb_store_epoch++;
    int rc = st_erase_impl(off);
    usb_store_epoch++;
    return rc;
}
static int st_prog(uint32_t off, const void *src, uint32_t n)
{
    usb_store_epoch++;
    int rc = st_prog_impl(off,src,n);
    usb_store_epoch++;
    return rc;
}
#define ST_XIP_PTR(off) fm1_xip_ptr(off)   /* sloop-lab: storage.c st_xip, an object read where it is (fm1_xip.h) */
#include "storage.c"
#include "usb_project_control.c"
#endif
// #include "upreset.c"          /* user presets (read in the XIP window; the host test keeps a RAM mirror) */
#include "minimal_project.c"
#if FELUCCA_OTA
static uint8_t recovery_active;
#define OTA_IDENTITY (recovery_active ? "FM-1_000" : FELUCCA_ID)
/* 2.7 beta: the update (ota.c) keeps its own buffers, as in 2.6: the update path never shares RAM */
#include "ota.c"
#include "usb_projects.c"
static void recovery_poll(void);
static uint32_t ota_now_ms(void) { return fm1_ms; }
static void ota_idle(void)
{
    fm1_wdt_feed();
    if (recovery_active) recovery_poll();
}
#endif
#if FELUCCA_OTA
// #include "editor.c"          /* web editor SysEx (needs the OTA SysEx plumbing) */
#endif
#if FELUCCA_CDC
#include "console.c"
#endif
#if FELUCCA_OTA
#include "recovery.c"        /* early, polled USB updater; no synth or settings */
#endif
#include "blueberry_splash.c"
#include "main.c"
