/* SPDX-License-Identifier: GPL-3.0-only */
static inline __attribute__((always_inline)) int32_t a_noise_next(a_voice_t *s,int32_t color)
{
    int32_t nz=(int32_t)(a_random(s)>>16)-32768;s->noise_lp+=(nz-s->noise_lp)>>3;
    return color>0?nz-s->noise_lp:color<0?s->noise_lp:nz;
}
/* Both filter stages enabled: avoid testing fixed coefficients per sample. */
static void __attribute__((section(".ram_text"),noinline,minsize)) a_mix_noise(
    a_voice_t *restrict s,const a_band_t *restrict band,int32_t *restrict mix,int32_t gain,int32_t color)
{
    uint32_t random=s->random;int32_t nl=s->noise_lp,hp=s->noise_band.hp,lp=s->noise_band.lp;
    for(uint32_t i=0;i<CTL;i++) {
        random^=random<<13;random^=random>>17;random^=random<<5;
        int32_t nz=(int32_t)(random>>16)-32768;nl+=(nz-nl)>>3;
        int32_t x=(color>0?nz-nl:color<0?nl:nz)*256;
        hp+=(int32_t)(((int64_t)(x-hp)*band->hp)>>15);x-=hp;
        lp+=(int32_t)(((int64_t)(x-lp)*band->lp)>>15);
        mix[i]+=(int32_t)(((int64_t)(lp>>8)*gain)>>15);
    }
    s->random=random;s->noise_lp=nl;s->noise_band.hp=hp;s->noise_band.lp=lp;
}
/* Bypassed/single-stage sources keep the same general filter semantics. */
static void __attribute__((noinline)) a_mix_noise_general(
    a_voice_t *restrict s,const a_band_t *restrict band,int32_t *restrict mix,int32_t gain,int32_t color)
{
    if(!band->hp && !band->lp && color<=0) {
        uint32_t random=s->random;int32_t lp=s->noise_lp;
        for(uint32_t i=0;i<CTL;i++) {
            random^=random<<13;random^=random>>17;random^=random<<5;
            int32_t nz=(int32_t)(random>>16)-32768;lp+=(nz-lp)>>3;
            /* White/pink values fit16bits; gain is nonnegative and <=65535. */
            mix[i]+=((color<0?lp:nz)*gain)>>15;
        }
        s->random=random;s->noise_lp=lp;return;
    }
    for(uint32_t i=0;i<CTL;i++) {
        int32_t colored=a_band_tick(&s->noise_band,band,a_noise_next(s,color));
        mix[i]+=(int32_t)(((int64_t)colored*gain)>>15);
    }
}
