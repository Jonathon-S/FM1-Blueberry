/* SPDX-License-Identifier: GPL-3.0-only */
/* Boot-relative milliseconds; sample at least once per 32-bit TIMER4 period. */
#pragma once
#include <stdint.h>
static uint32_t fm1_time_last, fm1_time_fraction, fm1_time_ms;
static inline void fm1_time_seed(uint32_t now)
{
    fm1_time_last = now;
    fm1_time_fraction = fm1_time_ms = 0;
}
static inline uint32_t fm1_time_advance(uint32_t now)
{
    uint32_t elapsed = now - fm1_time_last, ms = elapsed / 24000u;
    fm1_time_last = now;
    fm1_time_fraction += elapsed % 24000u;
    /* Each remainder is below 24000, so at most one millisecond carries. */
    if (fm1_time_fraction >= 24000u) {
        fm1_time_fraction -= 24000u;
        ms++;
    }
    fm1_time_ms += ms;
    return ms;
}
static inline uint32_t fm1_time_uptime(uint32_t now)
{
    uint32_t elapsed = now - fm1_time_last;
    return fm1_time_ms + elapsed / 24000u + (fm1_time_fraction + elapsed % 24000u) / 24000u;
}
