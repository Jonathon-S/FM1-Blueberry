/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>
typedef struct {uint32_t started,shown;} service_hold_t;
enum {SERVICE_HOLD_NONE,SERVICE_HOLD_CANCEL,SERVICE_HOLD_COUNT,SERVICE_HOLD_ENTER};
/* Main-loop update countdown; musical octave holds never arm it alone. */
static int service_hold_step(service_hold_t *s,uint32_t now,uint32_t buttons,uint32_t required,int playing)
{
    if((buttons&required)!=required || playing) {
        int event=s->shown?SERVICE_HOLD_CANCEL:SERVICE_HOLD_NONE;
        s->shown=0;s->started=now;return event;
    }
    uint32_t elapsed=now-s->started;
    if(elapsed>5000u)return SERVICE_HOLD_ENTER;
    if(elapsed>2000u) {
        uint32_t left=(5000u-elapsed+999u)/1000u;
        if(left!=s->shown){s->shown=left;return SERVICE_HOLD_COUNT;}
    }
    return SERVICE_HOLD_NONE;
}
