/* SPDX-License-Identifier: GPL-3.0-only */
/* Approved ATMO kernels; phase/motion reuse the existing per-voice words. */
#pragma once
#include <stdint.h>

/* phase/motion are two existing, possibly nonadjacent voice words. */
typedef struct { uint32_t phase, motion; } atmo_texture_state_t;
_Static_assert(sizeof(atmo_texture_state_t)==8,"reuse the two existing words");
static inline int32_t atmo_bound(int32_t x)
{return x < -32768 ? -32768 : x > 32767 ? 32767 : x;}
static inline int32_t atmo_abs(int32_t x) {return x<0?-x:x;}
static inline int32_t atmo_median(int32_t a,int32_t b,int32_t c)
{return a>b?(b>c?b:a>c?c:a):(a>c?a:b>c?c:b);}
static inline uint32_t atmo_pack(int32_t lo,int32_t hi)
{return (uint32_t)(uint16_t)lo|((uint32_t)(uint16_t)hi<<16);}
/* shift is1..15 in these kernels. Unsigned magnitude keeps C division's
 * truncation toward zero without a variable division or signed-left shift. */
static inline int32_t atmo_shift(int32_t x,uint32_t shift)
{uint32_t m=x<0?0u-(uint32_t)x:(uint32_t)x;int32_t q=(int32_t)(m>>shift);return x<0?-q:q;}
static inline int32_t atmo_q15(int32_t a,int32_t b) {return atmo_shift(a*b,15);}
static inline uint32_t atmo_random_step(uint32_t x)
{x^=x<<13;x^=x>>17;x^=x<<5;return x;}
#ifndef ATMO_TEXTURE_CHECKPOINT
#define ATMO_TEXTURE_CHECKPOINT(i) ((void)(i))
#endif

/* Returns1 for a handled new mode,0 without writes for mode0/invalid input.
 * Caller retains the original mode0 renderer. noise_q15 is0..32768; output
 * uses the canonical arithmetic-right-shift Q15 rounding convention. */
static int atmo_texture_block(uint32_t *phase,uint32_t *motion,uint32_t *random_state,
                              uint32_t mode,uint32_t rate,uint32_t noise_q15,
                              int32_t *out,uint32_t n)
{
    if(!phase || !motion || !random_state || !out || !n || n>32u || !mode || mode>30u)return 0;
    if(noise_q15>32768u)noise_q15=32768u;
    if(!noise_q15){for(uint32_t i=0;i<n;i++){out[i]=0;ATMO_TEXTURE_CHECKPOINT(i);}return 1;}
    if(rate>127u)rate=127u;
    int32_t a=(int16_t)*phase,b=(int16_t)*motion,c=(int16_t)(*motion>>16);
    uint32_t count=*phase>>16,k=rate>>4,span=1u<<(k+2u);
    uint32_t rng=*random_state;if(!rng)rng=1u;
#define ATMO_LOOP(...) do { \
    for(uint32_t i=0;i<n;i++){ \
        uint32_t random=rng=atmo_random_step(rng); \
        int32_t x=(int32_t)(random>>16)-32768,z=(int32_t)(random&65535u)-32768,y=x; \
        (void)z; __VA_ARGS__ \
        out[i]=(atmo_bound(y)*(int32_t)noise_q15)>>15; \
        ATMO_TEXTURE_CHECKPOINT(i); \
    } \
} while(0)
    switch(mode) {
    case 1: { /* Irregular coarse grains over a constant fine floor. */
        ATMO_LOOP(
            if(!count){a=x;count=span+((random>>8)&(span-1u));}count--;
            y=atmo_shift(a*3+x,2);
        );break;
    }
    case 2: { /* Revision2: Noise-driven inertial bridges with soft boundary reflections. */
        ATMO_LOOP(
            b+=atmo_shift(atmo_shift(z,2)-b,4);a+=atmo_shift(b,3);if(a>24000){a=48000-a;b=-b;}if(a< -24000){a=-48000-a;b=-b;}a=atmo_bound(a);c+=atmo_shift(a-c,8);y=atmo_shift((a-c)*7+x,3);
        );break;
    }
    case 3: { /* Revision3: Reflected stochastic contact pressure controls squared noise variance. */
        if(b< -30000 || b>30000)b=0;if(a<0 || a>28000)a=0;
        ATMO_LOOP(
            b+=atmo_shift(z,4);if(b>30000)b=60000-b;if(b< -30000)b=-60000-b;{int32_t pressure=atmo_q15(b,b);a+=atmo_shift(pressure-a,4);y=atmo_q15(x,4096+a);}
        );break;
    }
    case 4: { /* Dense multiplicative velvet: independent random halves intersect. */
        ATMO_LOOP(
            a+=atmo_shift(z-a,5);y=atmo_shift(atmo_q15(x,z)*5+x*2+a,3);
        );break;
    }
    case 5: { /* Revision3: Random-duration curved grains return softly to a continuous fine floor. */
        if(c<7 || c>10 || count>(1u<<(uint32_t)c))count=0;
        ATMO_LOOP(
            if(!count){a=x;c=7+(int32_t)((random>>3)&3u);count=1u<<(uint32_t)c;}{int32_t t=(int32_t)((count<<15)>>(uint32_t)c);int32_t bow=32768-atmo_abs(t*2-32768);int32_t grain=atmo_q15(a,atmo_q15(bow,bow));b+=atmo_shift(grain-b,8);y=atmo_shift((grain-b)*7+x,3);}count--;
        );break;
    }
    case 6: { /* Brown diffusion with a fine, always-present dust floor. */
        uint32_t step=3u+k/2u;
        ATMO_LOOP(
            a=atmo_bound(a-atmo_shift(a,8)+atmo_shift(x,step));y=(a*5+x)/6;
        );break;
    }
    case 7: { /* Soft random telegraph cells, no periodic carrier or silence. */
        ATMO_LOOP(
            if(!count){b=(x>0?15000:-15000);count=span+((random>>9)&(span-1u));}count--;
            a+=atmo_shift(b-a,3);y=atmo_shift(a+x,1);
        );break;
    }
    case 8: { /* Revision2: Ordinal ternary fibres: thresholded rolling ranks retain local occupancy. */
        ATMO_LOOP(
            {int32_t m=atmo_median(x,a,b);b=a;a=x;y=atmo_shift((m>8192?22000:m< -8192?-22000:0)*7+x,3);}
        );break;
    }
    case 9: { /* Interlocking max/min grains, producing a dry granular weave. */
        ATMO_LOOP(
            if(!count){c=(c?0:1);count=span+((random>>7)&(span-1u));}count--;
            y=c?(x>a?x:a):(x<a?x:a);b+=atmo_shift(y-b,5);a=x;y=atmo_shift(y-b+x,1);
        );break;
    }
    case 10: { /* Revision2: Overlapping micrograin variance decays, always above a continuous fine floor. */
        if(a<0 || a>30000)a=0;
        ATMO_LOOP(
            if((random&63u)==0)a=30000;else a-=atmo_shift(a,5);y=atmo_q15(x,4096+a);
        );break;
    }
    case 11: { /* Revision2: Strong aperiodic two-density clusters with rounded transitions and a floor. */
        if(a<0 || a>30000)a=6000;if(b<2048 || b>30000)b=6000;
        ATMO_LOOP(
            if(!count){b=(random&1u)?30000:2048;count=64u+((random>>5)&1023u);}count--;a+=atmo_shift(b-a,4);y=atmo_q15(x,2048+a);
        );break;
    }
    case 12: { /* Revision2: Random-length sign-balanced bipolar grains without a repeating carrier. */
        if(c<8 || c>135 || count>(uint32_t)c)count=0;
        ATMO_LOOP(
            if(!count){a=x;b=a;c=8+(int32_t)((random>>7)&127u);count=(uint32_t)c;}if(count==(uint32_t)c/2u)b=atmo_bound(-a);count--;y=atmo_shift(b*7+x,3);
        );break;
    }
    case 13: { /* Softly reflected random walk, more mobile than Brown diffusion. */
        uint32_t step=4u+k/2u;
        ATMO_LOOP(
            a+=atmo_shift(z,step);if(a>20000)a=40000-a;if(a< -20000)a=-40000-a;
            a=atmo_bound(a);b+=atmo_shift(a-b,3);y=(a*2+b*2+x)/5;
        );break;
    }
    case 14: { /* Revision2: Random-deadband hysteretic fibres retain binary state until an opposite crossing. */
        if(a!=24000 && a!=-24000)a=24000;if(c<8192 || c>24575)c=16384;
        ATMO_LOOP(
            if((a>0 && x< -c)||(a<0 && x>c)){a=-a;c=8192+(int32_t)(random&16383u);}b+=atmo_shift(a-b,6);y=atmo_shift((a-b)*7+x,3);
        );break;
    }
    case 15: { /* Revision2: Integrated random force renews four sticky levels at irregular first passages. */
        ATMO_LOOP(
            c+=atmo_shift(z,4);if(atmo_abs(c)>8192){a=x>16384?24576:x>0?8192:x> -16384?-8192:-24576;c=0;}b+=atmo_shift(a-b,1);y=atmo_shift(b*7+x,3);
        );break;
    }
    case 16: { /* Revision3: Noise-density threshold runs preserve sparse and dense materials above a fine floor. */
        if(a<0 || a>32600)a=16000;if(c<0 || c>32600)c=16000;
        ATMO_LOOP(
            if(!count){c=12000+(int32_t)((random>>5)&16383u);if(random&1u)c=30000+(int32_t)((random>>8)&2047u);count=1024u+((random>>6)&2047u);}count--;a+=atmo_shift(c-a,7);{int32_t grain=atmo_abs(x)>a?x:x/12;b+=atmo_shift(grain-b,3);y=atmo_shift(grain*3+b,2);}
        );break;
    }
    case 17: { /* Revision2: Aperiodic material runs alternate fast and slow streams, retaining a fine floor. */
        ATMO_LOOP(
            a+=atmo_shift(x-a,2);b+=atmo_shift(z-b,7);if(!count){c=(int32_t)(random&1u);count=16u+((random>>6)&1023u);}count--;y=atmo_shift(c?a*3:b*12,1)+atmo_shift(x,3);
        );break;
    }
    case 18: { /* Quiet crosshatched grit: nested signed products. */
        ATMO_LOOP(
            {int32_t p=atmo_q15(x,z);a+=atmo_shift(p-a,3);y=atmo_shift(p*2-atmo_q15(a,x)+x,2);}
        );break;
    }
    case 19: { /* Revision2: Long irregular pressure plateaus settle between markedly different noise densities. */
        if(a<2048 || a>30000)a=12000;if(b<2048 || b>30000)b=12000;
        ATMO_LOOP(
            if(!count){b=2048+(int32_t)((random>>3)&16383u);if(random&1u)b+=11000;count=4096u+((random>>4)&16383u);}count--;a+=atmo_shift(b-a,10);y=atmo_q15(x,a)+atmo_shift(x,4);
        );break;
    }
    case 20: { /* Revision2: Extremum renewals drive a signed record-hold surface with gradual erasure. */
        if(a<0)a=0;if(c!=1 && c!=-1)c=1;
        ATMO_LOOP(
            {int32_t v=atmo_abs(x);a-=atmo_shift(a,6);if(v>a){a=v>32767?32767:v;c=(random&1u)?1:-1;}b+=atmo_shift(a*c-b,2);y=atmo_shift(b*3+x,2);}
        );break;
    }
    case 21: { /* Irregularly averaged grains, overlapping a constant fresh floor. */
        if(c<2 || c>9 || count>(1u<<(uint32_t)c))count=0;
        ATMO_LOOP(
            if(!count){a=b;b=0;c=(int32_t)(2u+k);count=1u<<c;}b=atmo_bound(b+atmo_shift(x,(uint32_t)c));count--;
            y=atmo_shift(a*3+x,2);
        );break;
    }
    case 22: { /* Alternating coarse/fine cells chosen by the grain's energy. */
        ATMO_LOOP(
            if(!count){a=x;count=(atmo_abs(z)>16000?span:4u)+((random>>8)&7u);}count--;
            b+=atmo_shift(a-b,2);y=(a+b+x)/3;
        );break;
    }
    case 23: { /* Revision3: Three-state material transitions modulate a persistent signed product cascade. */
        if(b!=4000 && b!=12000 && b!=30000)b=4000;if(a<0 || a>30000)a=4000;
        ATMO_LOOP(
            if(!count){b=b>16000?4000:b<6000?12000:((random&3u)?4000:30000);count=256u+((random>>5)&2047u);}count--;a+=atmo_shift(b-a,6);{int32_t p=atmo_q15(x,z);c+=atmo_shift(p-c,2);y=atmo_q15((p*3+c+x)/5,4096+a);}
        );break;
    }
    case 24: { /* Independent random attacks and recoveries create faint flutter. */
        ATMO_LOOP(
            if(!count){b=12000+(int32_t)((random>>16)&8191u);count=span*2u+((random>>5)&(span-1u));}count--;
            a+=atmo_shift(b-a,5);y=atmo_q15(x,18000+atmo_shift(a,1));
        );break;
    }
    case 25: { /* Revision3: Reflected first-passage pressure changes continuous noise density without polarity jumps. */
        if(c!=1 && c!=-1)c=1;if(a< -4096 || a>4096)a=0;if(b<3000 || b>30000)b=12000;
        ATMO_LOOP(
            a+=atmo_shift(z,7);if(a>4096)a=8192-a;if(a< -4096)a=-8192-a;if((c>0 && a< -2048)||(c<0 && a>2048))c=-c;b+=atmo_shift((c>0?30000:3000)-b,7);y=atmo_q15(x,b);
        );break;
    }
    case 26: { /* Soft fibrous rubbing: slope-limited, irregularly renewed grains. */
        int32_t limit=64+(int32_t)rate*8;
        ATMO_LOOP(
            if(!count){b=x;count=span+((random>>6)&(span-1u));}count--;
            {int32_t d=b-a;if(d>limit)d=limit;if(d< -limit)d=-limit;a+=d;y=atmo_shift(a*7+x,3);}
        );break;
    }
    case 27: { /* Random grains with a second, faster settling memory. */
        ATMO_LOOP(
            if(!count){b=x;count=span+((random>>10)&(span-1u));}count--;
            a+=atmo_shift(b-a,4);c+=atmo_shift(a-c,2);y=atmo_shift(a*2-c+x,1);
        );break;
    }
    case 28: { /* Revision2: Distance-squared friction follows random targets quickly far away and sticks nearby. */
        ATMO_LOOP(
            if(!count){b=x;count=4u+((random>>7)&63u);}count--;{int32_t d=b-a;a+=atmo_shift(atmo_q15(atmo_shift(d,1),atmo_shift(atmo_abs(d),1)),2);c+=atmo_shift(a-c,7);y=atmo_shift((a-c)*3+x,2);}
        );break;
    }
    case 29: { /* Clipped innovation carries residual memory as dry digital dust. */
        int32_t limit=4000+(int32_t)k*1200;
        ATMO_LOOP(
            {int32_t d=x-a;if(d>limit)d=limit;if(d< -limit)d=-limit;a+=d;c+=atmo_shift(x-a-c,4);y=atmo_shift(d*2+c+x,2);c=atmo_bound(c);}
        );break;
    }
    case 30: { /* Revision2: Noise-forced double-well friction crosses soft nonlinear bounds continuously. */
        ATMO_LOOP(
            {int32_t cube=atmo_q15(atmo_q15(a,a),a);a=atmo_bound(a+atmo_shift(a,3)-atmo_shift(cube,2)+atmo_shift(z,2));b+=atmo_shift(a-b,6);y=atmo_shift((a-b)*3+x,2);}
        );break;
    }
    }
#undef ATMO_LOOP
    *phase=atmo_pack(a,(int32_t)count);*motion=atmo_pack(b,c);*random_state=rng;
    return 1;
}
