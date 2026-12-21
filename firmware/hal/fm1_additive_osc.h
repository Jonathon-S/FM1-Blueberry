/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>

#ifdef __PI32V2__
#define FM1_SINE_STEADY(at) \
    "%0 = %1 >> 18\n\t%0 = h[%4+%0<<1] (s)\n\t" \
    "%0 *= %5\n\t%0 = %0 >>> 15\n\t[%2+" #at "] += %0\n\t%1 += %6\n\t"
#define FM1_SINE_RAMP(at) \
    "%0 = %2 >> 18\n\t%0 = h[%7+%0<<1] (s)\n\t" \
    "%1 = %3 >>> 5\n\t%0 *= %1\n\t%0 = %0 >>> 15\n\t[%4+" #at "] += %0\n\t" \
    "%3 += %8\n\t%2 += %6\n\t"
#endif

/* Indexed halfword loads avoid the compiler's separate index scaling. */
static inline __attribute__((always_inline)) void fm1_additive_sine(int32_t *mix,const int16_t *sine,
    uint32_t phase,uint32_t increment,int32_t amplitude,int32_t step,uint32_t n)
{
    if(!n)return;
    phase+=0x40020000u;
#ifdef __PI32V2__
    int32_t sample,gain;
    if(!step) {
        gain=amplitude>>5;
        uint32_t rounds=n>>4;n&=15u;
        if(rounds)__asm__ volatile(
            "1:\n\t"
            FM1_SINE_STEADY(0)
            FM1_SINE_STEADY(4)
            FM1_SINE_STEADY(8)
            FM1_SINE_STEADY(12)
            FM1_SINE_STEADY(16)
            FM1_SINE_STEADY(20)
            FM1_SINE_STEADY(24)
            FM1_SINE_STEADY(28)
            FM1_SINE_STEADY(32)
            FM1_SINE_STEADY(36)
            FM1_SINE_STEADY(40)
            FM1_SINE_STEADY(44)
            FM1_SINE_STEADY(48)
            FM1_SINE_STEADY(52)
            FM1_SINE_STEADY(56)
            FM1_SINE_STEADY(60)
            "%2 += 64\n\tif (--%3 != 0) goto 1b\n\t"
            : "=&r"(sample),"+&r"(phase),"+&r"(mix),"+&r"(rounds)
            : "r"(sine),"r"(gain),"r"(increment):"memory");
        if(n)__asm__ volatile(
            "1:\n\t%0 = %1 >> 18\n\t%0 = h[%4+%0<<1] (s)\n\t"
            "%0 *= %5\n\t%0 = %0 >>> 15\n\t[%2+0] += %0\n\t"
            "%1 += %6\n\t%2 += 4\n\tif (--%3 != 0) goto 1b\n\t"
            : "=&r"(sample),"+&r"(phase),"+&r"(mix),"+&r"(n)
            : "r"(sine),"r"(gain),"r"(increment):"memory");
    } else {
        uint32_t rounds=n>>4;n&=15u;
        if(rounds)__asm__ volatile(
            "1:\n\t"
            FM1_SINE_RAMP(0)
            FM1_SINE_RAMP(4)
            FM1_SINE_RAMP(8)
            FM1_SINE_RAMP(12)
            FM1_SINE_RAMP(16)
            FM1_SINE_RAMP(20)
            FM1_SINE_RAMP(24)
            FM1_SINE_RAMP(28)
            FM1_SINE_RAMP(32)
            FM1_SINE_RAMP(36)
            FM1_SINE_RAMP(40)
            FM1_SINE_RAMP(44)
            FM1_SINE_RAMP(48)
            FM1_SINE_RAMP(52)
            FM1_SINE_RAMP(56)
            FM1_SINE_RAMP(60)
            "%4 += 64\n\tif (--%5 != 0) goto 1b\n\t"
            : "=&r"(sample),"=&r"(gain),"+&r"(phase),"+&r"(amplitude),"+&r"(mix),"+&r"(rounds)
            : "r"(increment),"r"(sine),"r"(step):"memory");
        if(n)__asm__ volatile(
            "1:\n\t%0 = %2 >> 18\n\t%0 = h[%7+%0<<1] (s)\n\t"
            "%1 = %3 >>> 5\n\t%0 *= %1\n\t%0 = %0 >>> 15\n\t[%4+0] += %0\n\t"
            "%3 += %8\n\t%2 += %6\n\t%4 += 4\n\tif (--%5 != 0) goto 1b\n\t"
            : "=&r"(sample),"=&r"(gain),"+&r"(phase),"+&r"(amplitude),"+&r"(mix),"+&r"(n)
            : "r"(increment),"r"(sine),"r"(step):"memory");
    }
#else
    if(!step) {
        int32_t gain=amplitude>>5;
        do {*mix+++=((int32_t)sine[phase>>18]*gain)>>15;phase+=increment;}while(--n);
    } else {
        do {*mix+++=((int32_t)sine[phase>>18]*(amplitude>>5))>>15;phase+=increment;amplitude+=step;}while(--n);
    }
#endif
}

#ifdef __PI32V2__
#undef FM1_SINE_STEADY
#undef FM1_SINE_RAMP
#endif
