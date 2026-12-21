/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include "fm1_input.h"
/* The LED multiplex while the flash is busy. An erase (~40 ms) or a page program (~0.5 ms) runs from RAM with the
 * interrupts and XIP off, so the 10 kHz input tick (fm1_input_tick, in flash) cannot run: the column it had lit stayed
 * lit for the whole operation, a bright flash of those keys after STOP (the autosave). fl_led_begin copies what the
 * tick would show (lit rows, PWM steps, 595 words) into RAM; fl_led_step, called from the flash driver's busy wait,
 * steps one column every 100 us exactly as the tick does (dark, shift, latch, light); fl_led_end puts back the column
 * the tick had selected, so the next tick and its key read find the matrix as they left it.
 * The glow and backlight layers are drawn too: left dark, every glowing key (landmarks, the key floor) and lit
 * button blinked off for each erase: the slow flash after STOP. */
static struct {
    uint16_t word[FM1_NCOL];
    uint8_t led[FM1_NCOL], mask[FM1_NCOL], step[FM1_NCOL], acc[FM1_NCOL];
    uint8_t dim[FM1_NCOL], bg[FM1_NCOL];   /* the glow and backlight layers, as the tick computes them */
    uint32_t bl[FM1_NCOL];                 /* the button backlight: mask << 16 | its pulse ticks */
    uint32_t t, ta, tb;
    uint8_t col, first, on;
} fl_led;
/* fm1__led_lines, always inline: the RAM code below must not call into flash. */
static inline __attribute__((always_inline)) void fl_led_lines(uint32_t rowmask)
{
    uint32_t pa = ((rowmask & 2u) << 8) | ((rowmask & 4u) << 8);
    uint32_t ph = ((rowmask & 8u) << 3) | ((rowmask & 16u) << 5);
    FM1_PR(FM1_PA, FM1_OUT) = (FM1_PR(FM1_PA, FM1_OUT) & ~((1u << 9) | (1u << 10))) | pa;
    FM1_PR(FM1_PH, FM1_OUT) = (FM1_PR(FM1_PH, FM1_OUT) & ~((1u << 6) | (1u << 9))) | ph;
}
/* One column, as the tick shows it: dark, shift, latch, lit; then the glow / backlight pulses on top for their
 * time (a few us). One copy in RAM, called from the busy waits (tools/build.py allows this one RAM-to-RAM call). */
static __attribute__((section(".ram_text"), noinline, used)) void fl_led_show_ram(uint32_t c)
{
    fl_led_lines(0);
    for (uint32_t i = 0; i < 16u; i++) {
        if (fl_led.word[c] & (0x8000u >> i)) FM1_PR(FM1_PA, FM1_OUT) |= 1u << 4;
        else FM1_PR(FM1_PA, FM1_OUT) &= ~(1u << 4);
        FM1_PR(FM1_PA, FM1_OUT) |= 1u << 3;
        FM1_PR(FM1_PA, FM1_OUT) &= ~(1u << 3);
    }
    FM1_PR(FM1_PA, FM1_OUT) |= 1u << 1;
    FM1_PR(FM1_PA, FM1_OUT) &= ~(1u << 1);
    uint32_t sum = fl_led.acc[c] + fl_led.step[c];
    fl_led.acc[c] = (uint8_t)sum;
    uint32_t lit = (fl_led.led[c] & ~fl_led.mask[c]) | (sum >= 256u ? fl_led.mask[c] : 0u);
    uint32_t bm = fl_led.bl[c] >> 16, a = fl_led.dim[c] & ~lit, b = fl_led.bg[c] & ~lit & ~a & ~bm, d = bm & ~lit & ~a;
    uint32_t ta = a ? fl_led.ta : 0u, tb = b ? fl_led.tb : 0u, tc = d ? fl_led.bl[c] & 0xFFFFu : 0u, t0 = FM1_T4_CNT, dt;
    while ((dt = FM1_T4_CNT - t0) < ta || dt < tb || dt < tc)
        fl_led_lines(lit | (dt < ta ? a : 0u) | (dt < tb ? b : 0u) | (dt < tc ? d : 0u));
    fl_led_lines(lit);
}
static __attribute__((section(".ram_text"), noinline, used)) void fl_led_step_ram(void)
{
    if (!fl_led.on || FM1_T4_CNT - fl_led.t < 100u * FM1_TICKS_PER_US) return;
    fl_led.t += 100u * FM1_TICKS_PER_US;
    if (FM1_T4_CNT - fl_led.t > 1000u * FM1_TICKS_PER_US) fl_led.t = FM1_T4_CNT;   /* (never more than a step behind) */
    fl_led.col = (uint8_t)(fl_led.col + 1u == FM1_NCOL ? 0u : fl_led.col + 1u);
    fl_led_show_ram(fl_led.col);
}
#define FL_BUSY_HOOK() fl_led_step_ram()
static void fl_led_begin(void)   /* interrupts off */
{
    /* The touch probe the last tick began drives a key row high (DRIVE, or the PA10 probe), and with the column
     * selected that key's LED lights: normally for one ~95 us tick. Left on through an erase or a program it lit
     * that key (and, with the columns stepping below, its whole row) for the whole operation: the flash at STOP.
     * End it now and drop its sample. */
    if (fm1_touch_adc.pending) { fm1_touch_restore(); fm1_touch_adc.pending = 0; }
    for (uint32_t c = 0; c < FM1_NCOL; c++) {
        uint32_t pwm = fm1_led_key_pwm[c];
        fl_led.word[c] = (uint16_t)fm1__scan_word(c);
        fl_led.led[c] = fm1_led[c]; fl_led.mask[c] = (uint8_t)(pwm >> 16); fl_led.step[c] = (uint8_t)pwm; fl_led.acc[c] = fm1_led_pwm_acc[c];
        fl_led.dim[c] = fm1_led_dim[c]; fl_led.bg[c] = fm1_led_bg[c]; fl_led.bl[c] = fm1_led_key_backlight[c];
    }
    fl_led.ta = FM1__NS_T(fm1_led_dim_ns); fl_led.tb = FM1__NS_T(fm1_led_bg_ns);
    fl_led.col = fl_led.first = fm1__tick_col;
    fl_led.t = FM1_T4_CNT;
    fl_led.on = 1;
}
static void fl_led_end(void)     /* interrupts off */
{
    fl_led.on = 0;
    if (fl_led.col == fl_led.first) return;   /* (short: nothing moved) */
    for (uint32_t c = 0; c < FM1_NCOL; c++) fm1_led_pwm_acc[c] = fl_led.acc[c];
    void (*volatile show)(uint32_t) = fl_led_show_ram;   /* flash -> RAM is beyond a direct call's reach */
    show(fl_led.first);                       /* the tick's column, as it left it */
}
