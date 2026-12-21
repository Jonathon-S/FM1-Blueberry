/* SPDX-License-Identifier: GPL-3.0-only */
/* Per-source, non-resonant HP -> LP. Coefficients are Q15; zero bypasses a stage. */
typedef struct {uint16_t hp,lp;} a_band_t;
typedef struct {int32_t hp,lp;} a_band_state_t;
static inline __attribute__((always_inline)) int32_t a_band_tick(a_band_state_t *s,const a_band_t *c,int32_t in)
{
    /* Eight fractional state bits preserve quiet tails and avoid DC dead bands.
     * Wide products also cover the combined level of all three VA oscillators. */
    int32_t x=in*256;
    if(c->hp){s->hp+=(int32_t)(((int64_t)(x-s->hp)*c->hp)>>15);x-=s->hp;}
    if(c->lp){s->lp+=(int32_t)(((int64_t)(x-s->lp)*c->lp)>>15);x=s->lp;}
    return x>>8;
}
