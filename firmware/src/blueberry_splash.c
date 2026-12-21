/* SPDX-License-Identifier: GPL-3.0-only */
#include "blueberry_icon.h"
static void sloop_splash(void) {
    lcd_fill(0,0,240,240,C_BLACK);
    cv_begin(96,72,C_BLACK);
    for (uint32_t i=0;i<48u*36u;i++) {
        uint16_t colour=swap16(blueberry_colours[(blueberry_icon[i/2u] >> (4u-4u*(i%2u))) & 7u]);
        uint32_t pixel=(i/48u)*192u+(i%48u)*2u;
        cv_px[pixel]=cv_px[pixel+1u]=cv_px[pixel+96u]=cv_px[pixel+97u]=colour;
    }
    cv_blit(72,64);
    draw_text_box(8,152,224,&FONT_M,"Blueberry",blueberry_colours[5],1);
}
