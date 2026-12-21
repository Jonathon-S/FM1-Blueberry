/* SPDX-License-Identifier: GPL-3.0-only */
#include "../hal/fm1_flash_chip.h"
/* Application-level recovery, not a second firmware bank. The intact app's
 * startup, RAM flash driver and USB stack are still required. TIMER5, audio,
 * settings, samples, projects, editor and normal UI are never started here. */
static uint32_t recovery_usb_last;

static void recovery_poll(void)
{
    uint32_t now = fm1_ticks();
    fm1_ms += fm1_time_advance(now);
    fm1_wdt_feed();
    if (now - recovery_usb_last >= 500u * FM1_TICKS_PER_US) {
        recovery_usb_last = now;
        mi_r = mi_w;                       /* recovery has no MIDI/audio consumer */
        usb_poll();
    }
}

static void recovery_step(void)
{
    recovery_poll();
    usb_retry(fm1_ms);
    if (usb.uboot_req) {
        usb_detach();
        fm1_delay_ms(30);
        bootguard_clear(&bootguard);
        fm1_enter_uboot();
        return;
    }
    ota_service();
    usb.ota_req = 0;                         /* no in-app update: leave through usb.uboot_req (M-Flasher) */
}

static int recovery_key(void)
{
    uint32_t start = fm1_ticks();
    fm1_input_init();
    do {
        fm1_wdt_feed();
        fm1_input_scan();
    } while ((uint32_t)(fm1_ticks() - start) < 50u * 1000u * FM1_TICKS_PER_US);
    return bootguard_manual(fm1_in.buttons);
}

static void recovery_main(void)
{
    recovery_active = 1;
    bootguard.pending = 2;                   /* WDT/exception here falls back to ROM */
    recovery_usb_last = fm1_ticks();
    fm1_time_advance(recovery_usb_last);
    fm1_ms = 0;
    /* No persist_boot or OTA cleanup: no flash write just for entering rescue. */
    flash_ok = fl_chip_kind(FL_FAR(fl_jedec_ram)());
    lcd_init();
    lcd_fill(0, 0, 240, 240, C_BLACK);
    draw_text_box(0, 64, 240, &FONT_M, "SLOOP USB RESCUE", C_WHITE, 1);
    draw_text_box(0, 96, 240, &FONT_M, "CONNECT USB", C_WHITE, 1);
    draw_text_box(0, 124, 240, &FONT_M,
                  flash_ok ? "OPEN THE INSTALLER" : "UNKNOWN FLASH", C_WHITE, 1);
    draw_text_box(0, 164, 240, &FONT_M, "AUDIO OFF", C_WHITE, 1);
    lcd_sync();
    usb_start();
    for (;;) recovery_step();
}
