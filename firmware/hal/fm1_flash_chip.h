/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>

enum { FL_CHIP_UNKNOWN, FL_CHIP_PUYA, FL_CHIP_UCUN };

static inline uint8_t fl_chip_kind(uint32_t id)
{
    if (id == 0x856014u) return FL_CHIP_PUYA;
    if (id == 0xB36014u) return FL_CHIP_UCUN;
    return FL_CHIP_UNKNOWN;
}
