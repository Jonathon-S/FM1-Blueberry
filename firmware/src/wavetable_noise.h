/* SPDX-License-Identifier: GPL-3.0-only */
/* An independent noise contour/colour before the existing common voice VCA.
 * Q0 filter states and Q15 convex poles keep every sample product in int32. */
#define WT_NOISE_CONTOUR_REVISION 1
typedef struct {uint32_t age;int16_t high,low;uint16_t envelope,pad;} wt_noise_state_t;
_Static_assert(sizeof(wt_noise_state_t)==12,"bounded noise state");
static wt_noise_state_t wt_noise_states[A_VOICE_STORAGE_COUNT] __attribute__((section(".pool")));
static wt_noise_state_t wt_noise_recovery[NVOICE] __attribute__((section(".pool")));
typedef struct {int32_t gain,step;uint16_t hp,lp;} wt_noise_block_t;
static wt_noise_state_t *wt_noise_state_at(uint32_t track,uint32_t slot)
{
    uint32_t id=a_voice_storage_index(track,slot);
    return id<A_VOICE_STORAGE_COUNT?&wt_noise_states[id]:0;
}
static void wt_noise_reset(uint32_t track,uint32_t slot)
{
    wt_noise_state_t *s=wt_noise_state_at(track,slot);if(!s)return;
    memset(s,0,sizeof *s);s->envelope=32767;
}
static void wt_noise_swap(uint32_t track,uint32_t a,uint32_t b)
{
    wt_noise_state_t *x=wt_noise_state_at(track,a),*y=wt_noise_state_at(track,b);
    if(x && y){wt_noise_state_t old=*x;*x=*y;*y=old;}
}
static uint32_t wt_noise_power(uint32_t pole,uint32_t blocks)
{
    uint32_t value=32768;
    while(blocks){if(blocks&1u)value=(value*pole)>>15;pole=(pole*pole)>>15;blocks>>=1;}
    return value;
}
static wt_noise_block_t wt_noise_begin(wt_noise_state_t *s,const a_recipe_t *r,
    uint32_t age,uint32_t n,uint32_t level,int gate)
{
    if(!level || !n)return (wt_noise_block_t){0};
    uint32_t pole=gate?r->noise_decay:r->noise_release;
    if(!pole)pole=gate?32600u:32400u;
    if(pole>32768u)pole=32768u;
    int32_t floor=gate?r->noise_sustain:0,env=s->envelope;
    if(floor>32767)floor=32767;
    /* No work while level is zero. Catch up once on re-enable, without a
     * delayed fresh attack or a per-sample exponential. */
    uint32_t gap=age-s->age;
    if(gap)env=floor+(((env-floor)*(int32_t)wt_noise_power(pole,(gap>>5)+(!!(gap&31u))))>>15);
    int32_t target=floor+(((env-floor)*(int32_t)pole)>>15);
    if(target<8 && !floor)target=0;
    s->envelope=(uint16_t)target;s->age=age+n;
    int32_t first=(env*(int32_t)level)>>15,last=(target*(int32_t)level)>>15;
    wt_noise_block_t b={first*32,n==32u?last-first:(last-first)*32/(int32_t)n,r->noise_band.hp,r->noise_band.lp};
    return b;
}
static inline int32_t wt_noise_tick(wt_noise_state_t *s,wt_noise_block_t *b,uint32_t *random)
{
    uint32_t x=*random;x^=x<<13;x^=x>>17;x^=x<<5;*random=x;
    int32_t y=(int32_t)(x>>16)-32768;
    if(b->hp){int32_t h=s->high;h+=((y-h)*(int32_t)b->hp)>>15;s->high=(int16_t)h;y=(y-h)>>1;}
    if(b->lp){int32_t l=s->low;l+=((y-l)*(int32_t)b->lp)>>15;s->low=(int16_t)l;y=l;}
    b->gain+=b->step;
    return (y*(b->gain>>5))>>15;
}
