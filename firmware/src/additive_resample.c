/* SPDX-License-Identifier: GPL-3.0-only */
/* 31-tap half-band interpolator: <0.01 dB ripple through 8.35 kHz,
 * >59 dB image rejection above 13.7 kHz. Full-rate lanes share its delay. */
static const int16_t A_HALF_BAND[]={-28,138,-382,843,-1655,3116,-6270,20622};
#define A_LOW_EDGE 779132389u  /* 8 kHz at 44.1 kHz, in phase increments */
#define A_HIGH_EDGE 813219432u /* 8.35 kHz: use the filter's measured flat passband */
static uint32_t a_bank_weight(uint32_t increment)
{
    return increment<=A_LOW_EDGE?15u:increment>=A_HIGH_EDGE?0u:(A_HIGH_EDGE-increment)*15u/(A_HIGH_EDGE-A_LOW_EDGE);
}
typedef struct {int32_t low[15],dry[15];} a_resample_t;
_Static_assert(sizeof(a_resample_t)==120,"no resampler/keyboard RAM growth");
static a_resample_t a_resamplers[NPART][NVOICE];
#ifdef __PI32V2__
extern void fm1_additive_fir(const int32_t *low,int32_t *mix);
#endif
static uint32_t __attribute__((noinline)) a_resample(a_resample_t *state,int32_t *mix,const int32_t *bank)
{
    int32_t low[31],dry[15];
    for(uint32_t i=0;i<15;i++)low[i]=state->low[i];
    for(uint32_t i=0;i<16;i++)low[15+i]=bank[i];
    for(uint32_t i=0;i<15;i++)dry[i]=mix[i+17u];
    for(uint32_t i=CTL;i-->15u;)mix[i]=mix[i-15u];
    for(uint32_t i=0;i<15;i++)mix[i]=state->dry[i];
#ifdef __PI32V2__
    fm1_additive_fir(low,mix);
#else
    for(uint32_t k=0;k<16;k++) {
        int64_t value=0;
        for(uint32_t j=0;j<8;j++)value+=(int64_t)(low[k+15u-j]+low[k+j])*A_HALF_BAND[j];
        mix[2u*k]+=(int32_t)(value>>15);mix[2u*k+1u]+=low[k+8u];
    }
#endif
    uint32_t pending=0;
    for(uint32_t i=0;i<15;i++){state->low[i]=bank[i+1u];state->dry[i]=dry[i];pending|=(uint32_t)state->low[i]|(uint32_t)state->dry[i];}
    return pending;
}
