/* SPDX-License-Identifier: GPL-3.0-only */
/* Start with scheme 1 so boot/rescue drawing also has a valid palette. */
static uint16_t mini_palette[8] = {
    RGB(0,0,0), RGB(72,32,120), RGB(112,64,160), RGB(172,112,240),
    RGB(232,184,255), RGB(252,244,255), RGB(255,48,48), RGB(184,0,0)
};
#undef C_BLACK
#undef C_LINE
#undef C_DIM
#undef C_GRAY
#undef C_HI
#undef C_WHITE
#undef C_REC
#undef C_REC_INK
#define C_BLACK (mini_palette[0])
#define C_LINE (mini_palette[1])
#define C_DIM (mini_palette[2])
#define C_GRAY (mini_palette[3])
#define C_HI (mini_palette[4])
#define C_WHITE (mini_palette[5])
#define C_REC (mini_palette[6])
#define C_REC_INK (mini_palette[7])
