/* SPDX-License-Identifier: GPL-3.0-only */
/* A 270-degree sweep in the existing 60 x 44 tile; all coverage math is integer. centred: the arc fills from the top (the
 * middle of the sweep) to the pointer, for a bipolar control. */
static void mini_knob_at(int32_t value, int32_t min, int32_t max, int centred);
static void mini_knob(int32_t value, int32_t min, int32_t max){mini_knob_at(value,min,max,0);}
static void mini_knob_bipolar(int32_t value, int32_t min, int32_t max){mini_knob_at(value,min,max,1);}
static void mini_knob_at(int32_t value, int32_t min, int32_t max, int centred)
{
    uint32_t pos = (uint32_t)(clamp(value, min, max) - min) * 128u / (uint32_t)(max - min);
    uint32_t phase = (384u + pos * 6u) & 1023u;
    int32_t ux = SINE[(phase + 256u) & 1023u], uy = SINE[phase];
    for (int32_t y = -19; y <= 19; y++) {
        for (int32_t x = -19; x <= 19; x++) {
            int32_t radius2 = x*x + y*y, alpha;
            if (radius2 >= 219 && radius2 <= 392) {
                /* Four-pixel band, with a one-pixel coverage ramp at each edge. */
                alpha = clamp((radius2 - 219) * 16 / 31, 0, 16);
                int32_t outer = clamp((392 - radius2) * 16 / 39, 0, 16);
                if (outer < alpha) alpha = outer;
                if (y > 0) {
                    int32_t ax = x < 0 ? -x : x;
                    alpha = alpha * clamp(8 + (ax - y) * 11, 0, 16) / 16;
                }
                /* Split the sweep at 180 degrees so the fill never wraps backwards. */
                int32_t cross = x*uy - y*ux;
                int filled = pos && (pos <= 85u ? -x-y >= 0 && cross >= 0 : -x-y >= 0 || cross >= 0);
                if (centred) filled = pos >= 64u ? cross >= 0 && x >= 0 : cross <= 0 && x <= 0;   /* between the top and the pointer */
                if (alpha) cv_pset(30+x,22+y,rgb565_over(filled ? C_HI : C_LINE,alpha,16));
            } else if (radius2 < 200) {
                /* Distance to a capped 12-pixel needle, in squared 1/256-pixel units. */
                int32_t along = x*ux + y*uy, distance2;
                if (along <= 0) distance2 = radius2 * 65536;
                else if (along >= 12*32767) {
                    int32_t dx = x*256 - ux*12/128, dy = y*256 - uy*12/128;
                    distance2 = dx*dx + dy*dy;
                } else {
                    int32_t across = (x*uy - y*ux)/128;
                    distance2 = across*across;
                }
                /* 2.8-pixel width, including smooth edges and rounded ends. */
                alpha = clamp((236585 - distance2) / 11469, 0, 16);
                if (alpha) cv_pset(30+x,22+y,rgb565_over(C_WHITE,alpha,16));
            }
        }
    }
}
