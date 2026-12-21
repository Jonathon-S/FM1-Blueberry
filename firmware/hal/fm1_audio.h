/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * Silent-I2S settling sequence: Copyright (C) 2026 Kerem Kilic (Ellic Studio). */
/* FM-1 audio out: ALNK0 I2S -> external codec, double-buffered DMA
 * The application owns the buffer: two halves
 * of half_words int32 (L, R, 24-bit left-justified), zeroed before init.
 *
 *   fm1_audio_mute()      codec control line low: first thing at power-on
 *   fm1_audio_init(buf, half_words, isr, prio, settle_ms)  codec and ALNK0 bring-up;
 *                         isr = asm wrapper (fm1_isr.S) for FM1_IRQ_ALNK0
 *   in the ISR:   p = fm1_audio_pending();  fm1_audio_ack_aux(p);
 *                 if (p & FM1_AUDIO_HALF) { fill fm1_audio_free_half();
 *                                           fm1_audio_ack_half(); }
 *   fm1_audio_stop()      DMA off (crash screen, UBOOT): no looping buzz
 *   fm1_audio_pause() / fm1_audio_resume()  consumer off/on only: codec and DMA keep running
 */
#pragma once
#include <stdint.h>
#include "fm1_cc.h"
#include "fm1_time.h"
#include "fm1_irq.h"
#include "fm1_gpio.h"

#ifndef FM1_AUDIO_REG
#define FM1_AUDIO_REG(type, addr) (*(volatile type *)(addr))
#endif
#define FM1_ALNK 0x12E00u
#define FM1_ALNK_CON0 FM1_AUDIO_REG(uint16_t, FM1_ALNK + 0x00u)
#define FM1_ALNK_CON1 FM1_AUDIO_REG(uint16_t, FM1_ALNK + 0x04u)
#define FM1_ALNK_CON2 FM1_AUDIO_REG(uint8_t, FM1_ALNK + 0x08u)
#define FM1_ALNK_CON3 FM1_AUDIO_REG(uint8_t, FM1_ALNK + 0x0Cu)
#define FM1_ALNK_ADR3 FM1_AUDIO_REG(uint32_t, FM1_ALNK + 0x1Cu)
#define FM1_ALNK_LEN FM1_AUDIO_REG(uint16_t, FM1_ALNK + 0x20u)
#define FM1_CLK_CON2 FM1_AUDIO_REG(uint32_t, 0x10014u)
#define FM1_IOMAP_CON5 FM1_AUDIO_REG(uint32_t, 0x51030u)
#define FM1_AUDIO_HALF 0x80u      /* CON2 pending: a half buffer is free */

static void fm1__pc_out(uint32_t bit, int v)   /* codec control lines on PC0/1/2/6 */
{
    uint32_t m = 1u << bit;
    FM1_PR(FM1_PC, FM1_DIE) |= m;
    if (v)
        FM1_PR(FM1_PC, FM1_OUT) |= m;
    else
        FM1_PR(FM1_PC, FM1_OUT) &= ~m;
    FM1_PR(FM1_PC, FM1_DIR) &= ~m;
}

FM1_INLINE void fm1_audio_mute(void) { fm1__pc_out(6, 0); }

/* settle_ms: at least 50 (Melodee's sequence); a cold boot waits longer for the codec. */
FM1_INLINE void fm1_audio_init(int32_t *buf, uint32_t half_words, void (*isr)(void), uint32_t prio, uint32_t settle_ms)
{
    fm1_audio_mute();
    fm1_irq_mask(FM1_IRQ_ALNK0);
    fm1_delay_ms(5);
    FM1_ALNK_CON0 = 0;
    FM1_ALNK_CON1 = 0;
    FM1_ALNK_CON2 = 0;
    FM1_ALNK_CON3 = 0;
    FM1_IOMAP_CON5 &= ~0xC0u;
    FM1_ALNK_CON3 |= 3u;
    fm1__pc_out(0, 1);
    FM1_ALNK_CON0 |= 0x100u;
    fm1__pc_out(2, 1);
    fm1__pc_out(1, 1);
    FM1_ALNK_CON0 |= 0x80u;
    FM1_ALNK_CON0 &= ~0x40u;
    FM1_ALNK_LEN = half_words;
    FM1_ALNK_CON0 &= ~0x400u;
    FM1_ALNK_CON0 &= ~0x200u;
    FM1_CLK_CON2 &= 0xFFFFF0FFu;
    FM1_ALNK_CON3 &= ~0x1Cu;
    FM1_ALNK_CON3 = (uint8_t)((FM1_ALNK_CON3 & 0x1Fu) | 0x80u);
    FM1_ALNK_CON1 |= 1u << 12;
    FM1_ALNK_CON1 |= 1u << 14;
    FM1_ALNK_ADR3 = (uint32_t)(uintptr_t)buf;
    FM1_ALNK_CON1 &= ~(1u << 15);
    FM1_ALNK_CON2 = 0x0Fu;
    FM1_ALNK_CON0 |= 0x800u;
    /* Melodee's settled silent I2S sequence. Defer the consumer too, so queued
     * intentional notes start after unmute, including an aborted-update resume. */
    fm1_delay_ms(settle_ms);
    fm1__pc_out(6, 1);
    FM1_ALNK_CON2 = 0x0Fu;
    fm1_irq_attach(FM1_IRQ_ALNK0, isr, prio);
}

FM1_INLINE uint8_t fm1_audio_pending(void) { return FM1_ALNK_CON2; }
FM1_INLINE void fm1_audio_ack_aux(uint8_t p)   /* the other three pendings */
{
    if (p & 0x10u)
        FM1_ALNK_CON2 |= 1u;
    if (p & 0x20u)
        FM1_ALNK_CON2 |= 2u;
    if (p & 0x40u)
        FM1_ALNK_CON2 |= 4u;
}
FM1_INLINE uint32_t fm1_audio_free_half(void) { return ((FM1_ALNK_CON0 >> 15) & 1u) ^ 1u; }   /* 0 / 1 */
FM1_INLINE void fm1_audio_ack_half(void) { FM1_ALNK_CON2 |= 0x08u; }
FM1_INLINE void fm1_audio_pause(void) { fm1_irq_mask(FM1_IRQ_ALNK0); }
FM1_INLINE void fm1_audio_resume(void) { fm1_irq_unmask(FM1_IRQ_ALNK0); }   /* after init: vector kept */
FM1_INLINE void fm1_audio_stop(void) { fm1__pc_out(6, 0);fm1_irq_mask(FM1_IRQ_ALNK0);FM1_ALNK_CON0 &= ~0x800u; }
