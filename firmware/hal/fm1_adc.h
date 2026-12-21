/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* FM-1 SARADC: PA7/PA8 = key rows (ch0/1), PA10 = LED probe (ch2),
 * PB6 = MASTER pot (ch4), PB1 = battery divider (ch3). 10 bit, scan-ISR owned.
 *
 *   fm1_adc_init()        both pins analog inputs, no pulls
 *   fm1_adc_start(ch)     asynchronous conversion
 *   fm1_adc_take()        0..1023, -1 if not finished; always leaves ADC idle
 */
#pragma once
#include <stdint.h>
#include "fm1_gpio.h"

#ifndef FM1_ADC_CON
#define FM1_ADC_CON (*(volatile uint32_t *)0x13100u)
#define FM1_ADC_RES (*(volatile uint32_t *)0x13104u)
#define FM1_WLA_CON0 (*(volatile uint32_t *)0x11900u)
#endif
enum { FM1_ADC_BATT = 3, FM1_ADC_MASTER = 4 };
#define FM1_ADC_FAST 0x200Fu /* Velo measured divider 7, start delay 2. */

/* Both are only ever analog inputs: PB1 held low for 8 s would reset the
 * chip (isd_config). */
static void fm1_adc_init(void)
{
    uint32_t m = (1u << 6) | (1u << 1);
    FM1_PR(FM1_PB, FM1_DIE) &= ~m;
    FM1_PR(FM1_PB, FM1_PU) &= ~m;
    FM1_PR(FM1_PB, FM1_PD) &= ~m;
    FM1_PR(FM1_PB, FM1_DIR) |= m;
}

/* The input ISR is the sole ADC owner; results are consumed on the following tick. */
static void fm1_adc_start(uint32_t ch)
{
    FM1_ADC_CON = 0;
    if (FM1_WLA_CON0 & (1u << 14)) FM1_WLA_CON0 &= ~(1u << 14);
    FM1_ADC_CON = FM1_ADC_FAST | ((ch & 15u) << 8) | 0x40u;
    FM1_ADC_CON |= 0x10u;
    FM1_ADC_CON |= 0x40u;
}
static int32_t fm1_adc_take(void)
{
    int32_t value = FM1_ADC_CON & 0x80u ? (int32_t)(FM1_ADC_RES & 1023u) : -1;
    FM1_ADC_CON = 0x40u;
    FM1_ADC_CON = 0;
    return value;
}
