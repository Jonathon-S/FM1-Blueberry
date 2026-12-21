/* SPDX-License-Identifier: GPL-3.0-only */
/* Edit macros run per control block; the oscillator/sample loops stay unchanged. */
static uint32_t a_edit_shape(uint32_t ratio,int32_t shape)
{
    uint32_t harmonic=(ratio+524288u)>>20;
    return (uint32_t)(32768+(shape-64)*(harmonic&1u?448:-448));
}
static uint32_t a_edit_mix(uint32_t ratio,int32_t mix,int32_t spread)
{
    /* Keep width audible on thin presets while their tonal anchor stays tuned. */
    int32_t width=spread<64?64-spread:spread-64;
    int32_t balance=(mix-64)*384+width*384;
    return (uint32_t)clamp(32768+(ratio>1572864u?balance:-balance),4096,60000);
}
static a_band_t a_edit_band(a_band_t band,int32_t mix,int32_t spread)
{
    /* Low Mix softens even a lone VA oscillator; Spread thins its low end. */
    uint32_t lp=band.lp?band.lp:32768u;
    if(mix<64 && lp>512u)band.lp=(uint16_t)(512u+(lp-512u)*(uint32_t)mix/64u);
    if(spread!=64)band.hp=(uint16_t)(band.hp+(8192-(int32_t)band.hp)*(spread<64?64-spread:spread-64)/64);
    return band;
}
static int32_t a_edit_noise(int32_t level,int32_t knob)
{
    int32_t air=knob>64?knob-64:0;
    return clamp(level*knob/64+air*air*6,0,65535);
}
