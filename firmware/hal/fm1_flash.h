/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* FM-1 SPI NOR at runtime: erase / program / read. Used only when
 * FELUCCA_FLASH is 1.
 *
 * Everything that executes while the SFC (XIP) is switched off lives in
 * .ram_text and touches only SFRs, the stack and RAM buffers: no .rodata, no
 * libcalls, no XIP-resident helpers. Call the fl_*_ram() entry points with
 * interrupts disabled. Same sequence as the AC79 SDK flash driver
 * (enter_spi_code, norflash_erase, norflash_wait_ok, exit_spi_code).
 */
#pragma once
#include <stdint.h>
#include "fm1_flash_chip.h"
#include "fm1_xip.h"

#ifdef FM1_FLASH_HOST_TEST
#define RAMFN __attribute__((noinline))
#elif defined(FELUCCA_LOADER)
#define RAMFN  __attribute__((section(".ram_text"), noinline, used))
#else
#define RAMFN  __attribute__((section(".ram_text"), noinline, used, minsize))
#endif
#define RAMINL static inline __attribute__((always_inline))

/* XIP (0x02xxxxxx) -> RAM (0x01C0xxxx) is beyond the 23-bit call range:
 * call RAM code through a pointer the compiler cannot fold back. */
static inline void *fl_far(void *p) { void *volatile q = p; return q; }
#define FL_FAR(fn) ((__typeof__(&fn))fl_far((void *)&fn))

#ifndef FM1_FLASH_HOST_TEST
#define REG32(a) (*(volatile uint32_t *)(a))
#define SFC_CON         REG32(0x40200u)            /* bit31 busy; [11:8] read mode */
#define SFCENC_CON      (*(volatile uint8_t *)0x40300u)  /* b0 decrypt, b1 plain window */
#define SFCENC_UNENC_H  REG32(0x40308u)            /* WO, XIP (CPU) address */
#define SFCENC_UNENC_L  REG32(0x4030Cu)            /* WO, XIP (CPU) address */
#define SPI0_CON        REG32(0x11C00u)            /* b15 PND, b14 PCLR, b12 DIR=rx */
#define SPI0_BUF        REG32(0x11C08u)
#define IOMAP_CON0      REG32(0x5101Cu)            /* b5: 1 = SFC owns the flash pins */
#define PORTD_OUT       REG32(0x500C0u)            /* PD0 = flash CS# */
#define PORTD_DIR       REG32(0x500C8u)
#define CACHE_CON       REG32(0x1EEE008u)          /* b14 = cache idle */
#define T4_CNT          REG32(0x10804u)            /* TIMER4, 24 MHz free-running */

#endif

#define FL_XIP(off)     FM1_XIP(off)              /* fm1_xip.h */
/* The flash map. [0, 0x4000) is the bootloader and is never written. The program area (stub, body, commit
 * marker, package files) is [0x4000, FL_APP_END): only an installer writes it. The saves are packed at the top:
 *   0xC2000..0xCFFFF  working song, bank 0 (14 sectors)      minimal_store.c
 *   0xD0000..0xDDFFF  working song, bank 1 (14 sectors)
 *   0xDE000..0xE3FFF  user presets, three A / B pairs        minimal_user_presets.c
 *   0xE4000..0xFAFFF  named songs: two directories, blocks   minimal_projects_store.c
 *   0xFB000           not used: left as found
 *   0xFC000..0xFEFFF  named songs, the last three blocks
 *   0xFF000           the bootloader's key sector: never written
 * There is no update-loader staging area: firmware is installed by the bootloader (M-Flasher). */
#define FL_APP_END      0x000C2000u                /* the program area's end; flash from here reads plain through XIP */
#define FL_SAVE_LO      FL_APP_END
#define FL_SAVE_HI      0x000FB000u
#define FL_TOP_LO       0x000FC000u
#define FL_TOP_HI       0x000FF000u
/* [off, off + n) inside [lo, hi), without wrapping: off + n can overflow, and
 * the 1 MiB part ignores the high address bits, so a wrapped range lands low. */
#define FL_IN(off, n, lo, hi) ((uint32_t)(off) >= (lo) && (uint32_t)(off) <= (hi) && \
                               (uint32_t)(n) <= (hi) - (uint32_t)(off))
/* The save areas */
#define FL_STORE_OK(off, n) (FL_IN(off, n, FL_SAVE_LO, FL_SAVE_HI) || FL_IN(off, n, FL_TOP_LO, FL_TOP_HI))
/* Where the RAM driver may erase / program: the save areas only. */
#ifndef FL_RANGE_OK
#define FL_RANGE_OK(off, n) FL_STORE_OK(off, n)
#endif

typedef struct { uint32_t sfc_con, spi_con; } fl_saved_t;

#ifndef FM1_FLASH_HOST_TEST
RAMINL void fl_csync(void) { __asm__ volatile("csync" ::: "memory"); }
RAMINL void fl_cache_idle(void) { while (!(CACHE_CON & 0x4000u)) ; }
RAMINL void fl_delay(uint32_t n) { volatile uint32_t i = n; while (i--) ; }

#endif

RAMINL void fl_cs(int high)
{
    PORTD_DIR &= ~1u;
    if (high) PORTD_OUT |= 1u; else PORTD_OUT &= ~1u;
    fl_delay(10);
#ifdef FM1_FLASH_HOST_TEST
    flash_test_cs(high);
#endif
}
RAMINL int fl_spi_wait(void)
{
    uint32_t n = 50000000u;
#ifdef FM1_FLASH_HOST_TEST
    n = 4u; flash_test_transfer();
#endif
    fl_csync();
    while (!(SPI0_CON & 0x8000u))
        if (--n == 0) break;
    SPI0_CON |= 0x4000u;
    return n ? 0 : -1;
}
/* -5 is an unconfirmed SPI byte, distinct from a NOR ready timeout (-4). */
RAMINL int fl_tx(uint8_t b)
{
    int rc;
    SPI0_CON |= 8u; SPI0_CON &= ~0x1000u;
    SPI0_BUF = b; rc = fl_spi_wait();
    SPI0_CON &= ~8u;
    return rc ? -5 : 0;
}
RAMINL int fl_rx(uint8_t *v)
{
    int rc;
    SPI0_CON |= 8u; SPI0_CON |= 0x1000u;
    SPI0_BUF = 0xFFu; rc = fl_spi_wait();
    if (!rc) *v = (uint8_t)SPI0_BUF;
    SPI0_CON &= ~8u;
    return rc ? -5 : 0;
}
RAMINL int fl_addr(uint32_t a)
{
    if (fl_tx((uint8_t)(a >> 16)) || fl_tx((uint8_t)(a >> 8)) || fl_tx((uint8_t)a)) return -5;
    return 0;
}
RAMINL int fl_rdsr(uint8_t cmd, uint8_t *v)
{
    int rc;
    fl_cs(0); rc = fl_tx(cmd);
    if (!rc) rc = fl_rx(v);
    fl_cs(1);
    return rc;
}
RAMINL int fl_wren(void) { int rc; fl_cs(0); rc = fl_tx(0x06); fl_cs(1); return rc; }

RAMINL int fl_enter(fl_saved_t *s)
{
    uint32_t mode;
    fl_cache_idle();
    s->sfc_con = SFC_CON;
    s->spi_con = SPI0_CON;
    mode = (s->sfc_con >> 8) & 0xFu;
    if (mode == 6u || mode == 7u)                 /* continuous-read XIP: not handled here */
        return -1;
    fl_csync();
    while ((int32_t)SFC_CON < 0) ;                /* SFC idle */
    SFC_CON = 0;                                  /* XIP OFF from here on */
    IOMAP_CON0 &= ~0x20u;                         /* pins -> SPI0 / GPIO */
    SPI0_CON = 0;
    SPI0_CON = 0x1029u;                           /* SDK default */
    fl_csync();
    return 0;
}
RAMINL void fl_exit(const fl_saved_t *s)
{
    SPI0_CON = s->spi_con;
    IOMAP_CON0 |= 0x20u;
    fl_csync();
    while ((int32_t)SFC_CON < 0) ;
    SFC_CON = s->sfc_con;                         /* XIP back on */
    fl_csync();
}
RAMINL void fl_inval(uint32_t off, uint32_t len)
{
#ifdef FM1_FLASH_HOST_TEST
    flash_test_inval(off, len);
#else
    uint32_t a = FL_XIP(off) & ~31u, e = FL_XIP(off) + len;
    fl_cache_idle();
    for (; a < e; a += 32u) {
        fl_csync();
        __asm__ volatile("flushinv [%0]" :: "r"(a) : "memory");
        fl_csync();
        fl_cache_idle();
    }
#endif
}
/* Called in the busy wait (RAM, interrupts off, XIP off): the firmware keeps its LED multiplex going here, or the
 * column lit when the erase began would stay lit for its whole ~40 ms (felucca.c fl_led_step). RAM-only code. */
#ifndef FL_BUSY_HOOK
#define FL_BUSY_HOOK() ((void)0)
#endif
RAMINL int fl_wait_ready(uint32_t max_us, uint32_t *took_us)
{
    uint32_t t0 = T4_CNT, dt;
    uint8_t sr;
    for (;;) {
        FL_BUSY_HOOK();
        dt = (T4_CNT - t0) / 24u;
        if (fl_rdsr(0x05, &sr)) { *took_us = dt; return -5; }
        if (!(sr & 1u)) { *took_us = dt; return 0; }
        if (dt > max_us) { *took_us = dt; return -4; }
    }
}

/* A partially sent program/erase may start when CS rises. Reset only the
 * SPI controller, then require a confirmed ready status before restoring XIP.
 * If that bounded recovery fails, use the existing core-reset sequence in RAM. */
RAMINL void fl_reset_unsafe(void)
{
#ifdef FM1_FLASH_HOST_TEST
    flash_test_reset();
#else
    REG32(0x1EEE004u) |= 2u;
    REG32(0x1EEE004u) &= ~8u;
    REG32(0x10000u) |= 0x10u;
#endif
    for (;;) ;
}
RAMINL int fl_finish_write(int rc, uint32_t off, uint32_t n, uint32_t max_us, uint32_t *took_us)
{
    fl_cs(1);
    fl_inval(off, n);
    if (!rc) rc = fl_wait_ready(max_us, took_us);
    if (rc) {
        uint32_t recovery_us;
        SPI0_CON = 0;
        SPI0_CON = 0x1029u;
        fl_csync();
        if (fl_wait_ready(500000u, &recovery_us)) fl_reset_unsafe();
    }
    return rc;
}

/* ---- entry points: IRQs OFF, args/buffers in RAM ---- */

static RAMFN uint32_t fl_jedec_ram(void)
{
    fl_saved_t s; uint8_t a, b, c; int rc;
    if (fl_enter(&s)) return 0;
    fl_cs(0);
    rc = fl_tx(0x9F) || fl_rx(&a) || fl_rx(&b) || fl_rx(&c);
    fl_cs(1);
    fl_exit(&s);
    return rc ? 0 : ((uint32_t)a << 16) | ((uint32_t)b << 8) | c;
}

static RAMFN uint32_t fl_status_ram(void)                /* SR1 | SR2 << 8 */
{
    fl_saved_t s; uint8_t a, b; int rc;
    if (fl_enter(&s)) return 0xFFFFFFFFu;
    rc = fl_rdsr(0x05, &a) || fl_rdsr(0x35, &b);
    fl_exit(&s);
    return rc ? 0xFFFFFFFFu : a | ((uint32_t)b << 8);
}

#ifndef FL_SLICED_ERASE_ONLY   /* (the firmware erases through fl_erase4k_slice_ram only: no RAM spent on this one) */
static RAMFN int fl_erase4k_ram(uint32_t off, uint32_t *took_us)
{
    fl_saved_t s; int rc; uint8_t sr;
    *took_us = 0;
    if (!FL_RANGE_OK(off, 0x1000u) || (off & 0xFFFu)) return -1;
    if (fl_enter(&s)) return -2;
    rc = fl_wren();
    if (!rc) rc = fl_rdsr(0x05, &sr);
    if (!rc && !(sr & 2u)) rc = -3;
    if (!rc) {
        fl_cs(0);
        rc = fl_tx(0x20);
        if (!rc) rc = fl_addr(off);
        rc = fl_finish_write(rc, off, 4096u, 500000u, took_us);
    }
    fl_exit(&s);
    return rc;
}
#endif

/* A 4 KiB erase in slices, with erase suspend (75h) and resume (7Ah) (Puya P25Q, JEDEC 0x856014: SR2 bit 7 SUS1
 * erase suspended, bit 2 SUS2; read array is allowed while suspended). resume 0 starts the erase, 1 resumes it; it runs
 * for slice_us (the LED hook keeps the keys right meanwhile), then is suspended, so the caller can give the CPU back to
 * XIP (the input tick, the audio) before the next slice: a 40 ms erase never freezes the unit. Returns 0 when the erase
 * finished, 1 when it is suspended (call again with resume 1), <0 on an error. A chip that ignores 75h simply finishes
 * in the first slice's wait: as fl_erase4k_ram, no worse.
 * A zero slice waits for completion with XIP off, without using suspend. */
static RAMFN int fl_erase4k_slice_ram(uint32_t off, int resume, uint32_t slice_us)
{
    fl_saved_t s; int rc; uint8_t sr; uint32_t took, t0;
    if (!FL_RANGE_OK(off, 0x1000u) || (off & 0xFFFu)) return -1;
    if (!slice_us && resume) return -1;
    if (fl_enter(&s)) return -2;
    if (resume) {
        fl_cs(0); rc = fl_tx(0x7A); fl_cs(1);
    } else {
        rc = fl_wren();
        if (!rc) rc = fl_rdsr(0x05, &sr);
        if (!rc && !(sr & 2u)) rc = -3;
        if (!rc) { fl_cs(0); rc = fl_tx(0x20); if (!rc) rc = fl_addr(off); fl_cs(1); }
    }
    if (!slice_us) {
        rc = fl_finish_write(rc, off, 4096u, 500000u, &took);
        fl_exit(&s);
        return rc;
    }
    t0 = T4_CNT;
    while (!rc) {
        FL_BUSY_HOOK();
        if (fl_rdsr(0x05, &sr)) { rc = -5; break; }
        if (!(sr & 1u)) break;                                    /* finished */
        if ((T4_CNT - t0) / 24u >= slice_us) {
            fl_cs(0); rc = fl_tx(0x75); fl_cs(1);                 /* suspend */
            if (!rc) rc = fl_wait_ready(500000u, &took);          /* suspended (~30 us), or finished meanwhile */
            if (!rc && !fl_rdsr(0x35, &sr) && (sr & 0x84u)) rc = 1;
            break;
        }
    }
    fl_inval(off, 0x1000u);
    if (rc < 0 && fl_wait_ready(500000u, &took)) fl_reset_unsafe();
    fl_exit(&s);
    return rc;
}

static RAMFN int fl_prog_ram(uint32_t off, const uint8_t *src, uint32_t n, uint32_t *took_us)
{
    fl_saved_t s; int rc; uint32_t i; uint8_t sr;
    *took_us = 0;
    if (!FL_RANGE_OK(off, n) ||
        n == 0 || n > 256u || ((off & 0xFFu) + n) > 256u) return -1;
    if (fl_enter(&s)) return -2;
    rc = fl_wren();
    if (!rc) rc = fl_rdsr(0x05, &sr);
    if (!rc && !(sr & 2u)) rc = -3;
    if (!rc) {
        fl_cs(0);
        rc = fl_tx(0x02);
        if (!rc) rc = fl_addr(off);
        for (i = 0; i < n && !rc; i++) rc = fl_tx(src[i]);
        rc = fl_finish_write(rc, off, n, 10000u, took_us);
    }
    fl_exit(&s);
    return rc;
}

static RAMFN int fl_read_ram(uint32_t off, uint8_t *dst, uint32_t n)
{
    fl_saved_t s; uint32_t i; int rc;
    if (fl_enter(&s)) return -2;
    fl_cs(0);
    rc = fl_tx(0x0B);
    if (!rc) rc = fl_addr(off);
    if (!rc) rc = fl_tx(0xFF);
    for (i = 0; i < n && !rc; i++) rc = fl_rx(dst + i);
    fl_cs(1);
    fl_exit(&s);
    return rc;
}

#ifndef FM1_FLASH_HOST_TEST
/* ---- XIP side (normal .text) ---- */

/* Once at boot, before any XIP read of the data region: map the data area
 * as an unencrypted XIP window (as the SDK's IOCTL_SET_VM_INFO does). */
static void fl_plain_window_init(void)
{
    SFCENC_CON &= (uint8_t)~2u;
    SFCENC_UNENC_L = FL_XIP(FL_APP_END);
    SFCENC_UNENC_H = 0x07FFFFFFu;
    SFCENC_CON |= 2u;
    __asm__ volatile("cli" ::: "memory");
    fl_inval(FL_APP_END, 0x100000u - FL_APP_END);  /* drop any decrypted lines */
    __asm__ volatile("csync\n\tsti" ::: "memory");
}

static inline uint32_t irq_save(void) { __asm__ volatile("cli" ::: "memory"); return 0; }
static inline void irq_restore(uint32_t f) { (void)f; __asm__ volatile("csync\n\tsti" ::: "memory"); }

#ifndef FL_SLICED_ERASE_ONLY
static int fl_erase4k(uint32_t off, uint32_t *took_us)
{
    uint32_t f = irq_save();
    int rc = FL_FAR(fl_erase4k_ram)(off, took_us);
    irq_restore(f);
    return rc;
}
#endif

static int fl_write(uint32_t off, const uint8_t *src_ram, uint32_t n)
{
    uint32_t took;
    while (n) {
        uint32_t chunk = 256u - (off & 0xFFu);
        int rc;
        uint32_t f;
        if (chunk > n) chunk = n;
        f = irq_save();
        rc = FL_FAR(fl_prog_ram)(off, src_ram, chunk, &took);
        irq_restore(f);
        if (rc) return rc;
        off += chunk; src_ram += chunk; n -= chunk;
    }
    return 0;
}

/* Read back through XIP (needs fl_plain_window_init) and compare. */
static int fl_verify_xip(uint32_t off, const uint8_t *ref, uint32_t n)
{
    const volatile uint8_t *p = (const volatile uint8_t *)FL_XIP(off);
    uint32_t i;
    for (i = 0; i < n; i++) if (p[i] != ref[i]) return -(int)(i + 1);
    return 0;
}

#endif
