/* SPDX-License-Identifier: GPL-3.0-only */
/* Velo / MONK-1 matrix sensing (Charles Vestal), adapted to Minimal's LED scan.
 * One ADC owner avoids the scan interrupt corrupting MASTER/battery conversions. */
#pragma once
#include "fm1_adc.h"
static struct {
    uint8_t pending, col, row, driven, probe, channel, phase, enabled;
    int16_t master, battery;
    uint32_t timeouts;
} fm1_touch_adc = {.master = -1, .battery = -1};
static void fm1_touch_drive(uint32_t row, uint32_t strength)
{
    uint32_t mask = 1u << (row + 4u);
    if (strength) FM1_PR(FM1_PA, FM1_HD0) |= mask;
    else FM1_PR(FM1_PA, FM1_HD0) &= ~mask;
    FM1_PR(FM1_PA, FM1_HD) &= ~mask;
    FM1_PR(FM1_PA, FM1_OUT) |= mask;
    FM1_PR(FM1_PA, FM1_DIR) &= ~mask;
}
static void fm1_touch_restore(void)
{
    if (fm1_touch_adc.driven || fm1_touch_adc.probe) {
        uint32_t mask = 1u << (fm1_touch_adc.row + 4u);
        FM1_PR(FM1_PA, FM1_DIR) |= mask;
        FM1_PR(FM1_PA, FM1_OUT) &= ~mask;
        FM1_PR(FM1_PA, FM1_HD0) &= ~mask;
        FM1_PR(FM1_PA, FM1_HD) &= ~mask;
        if (fm1_touch_adc.probe) {
            FM1_PR(FM1_PA, FM1_PU) &= ~(1u << 10);
            FM1_PR(FM1_PA, FM1_DIR) &= ~(1u << 10);
        }
        /* A driven row can lift the shared column; settle before digital reads. */
        fm1__wait(FM1_SETTLE_US);
    }
}
static void fm1_touch_finish(void)
{
    if (!fm1_touch_adc.pending) return;
    int32_t value = fm1_adc_take();
    fm1_touch_restore();
    fm1_touch_adc.pending = 0;
    if (value < 0) { fm1_touch_adc.timeouts++; return; }
    uint32_t row = fm1_touch_adc.row, col = fm1_touch_adc.col;
    if (!row) {
        if (fm1_touch_adc.channel == FM1_ADC_MASTER) fm1_touch_adc.master = (int16_t)value;
        else fm1_touch_adc.battery = (int16_t)value;
    } else if (mini_touch_enabled) {
        int key = FM1_KEYMAP[row][col] - 14;
        if (key < 0) return;
        if (fm1_touch_adc.probe) {
            fm1__led_lines(0);
            mini_touch_probe((uint32_t)key, (uint32_t)value, (fm1__rows() >> row) & 1u);
        } else mini_touch_sample((uint32_t)key, (uint32_t)value, fm1_touch_adc.driven);
    }
}
/* Called with the next column latched and its digital state still undisturbed. */
static void fm1_touch_begin(uint32_t col)
{
    if (fm1_touch_adc.enabled != mini_touch_enabled) {
        fm1_touch_adc.enabled = mini_touch_enabled;
        for (uint32_t key = 0; key < 27u; key++) {
            mini_touch_clear(key);
            mini_touch[key].baseline_valid = 0;
        }
    }
    /* Keep one full LED frame: sensing blanks the shared lines for the whole tick. */
    if (!col) fm1_touch_adc.phase = (uint8_t)((fm1_touch_adc.phase + 1u) % 4u);
    uint32_t row = 0, channel = FM1_ADC_MASTER, driven = 0, probe = 0;
    if (mini_touch_enabled) {
        uint32_t phase = fm1_touch_adc.phase;
        row = phase == 0u ? 3u : phase == 1u ? 4u : phase == 2u && col < 7u && !mini_touch_dark ? 2u : 0u;   /* no probe glow in a dark view */
        if (row && FM1_KEYMAP[row][col] >= 14) {
            uint32_t key = (uint32_t)FM1_KEYMAP[row][col] - 14u;
            /* Shared LED current shifts the analog reading. */
            fm1__led_lines(0);
            if (row == 2u) {
                probe = 1; channel = 2;
                FM1_PR(FM1_PA, FM1_OUT) &= ~(1u << 10);
                FM1_PR(FM1_PA, FM1_PU) |= 1u << 10;
                FM1_PR(FM1_PA, FM1_DIR) |= 1u << 10;
                fm1_touch_drive(row, 0); /* PA10 probe uses DRIVE 1. */
            } else {
                channel = row - 3u;
                driven = mini_touch[key].drive_next;
                if (driven) fm1_touch_drive(row, 1); /* DRIVE 2. */
            }
        } else row = 0;
    }
    if (!row) {
        /* Unused matrix slots sample the existing controls; no main-loop ADC access. */
        if (col != 0u && col != 7u && col != 8u) return;
        channel = col == 7u ? FM1_ADC_BATT : FM1_ADC_MASTER;
    }
    fm1_touch_adc.col = (uint8_t)col;
    fm1_touch_adc.row = (uint8_t)row;
    fm1_touch_adc.channel = (uint8_t)channel;
    fm1_touch_adc.driven = (uint8_t)driven;
    fm1_touch_adc.probe = (uint8_t)probe;
    fm1_adc_start(channel);
    fm1_touch_adc.pending = 1;
}
static int32_t fm1_adc_read(uint32_t channel)
{
    return channel == FM1_ADC_MASTER ? fm1_touch_adc.master : fm1_touch_adc.battery;
}
