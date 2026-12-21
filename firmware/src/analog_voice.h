/* SPDX-License-Identifier: GPL-3.0-only */
/* Balanced component cards at full ANALOG: +/-13.5 cents, +/-4.5 cutoff steps,
 * +/-18% amplitude speed and +/-15% filter-envelope speed (each column sums to zero). */
static const int16_t ANALOG_PROFILES[8][4] = {
    {-552, 864, -738,  369}, { 369,-1152, 369, -615},
    {-183, 576,  615,  246}, { 492,-288, -246,  492},
    { 552,-864,  738, -369}, {-369,1152, -369,  615},
    { 183,-576, -615, -246}, {-492, 288,  246, -492}
};
/* Linear in the amount, so the whole travel is audible (it was quadratic: 6% of the card at 32). 127 is the
 * full card. Runs only when a voice's amount changes, so the divide is rare. */
static int32_t analog_scale(int32_t card,uint32_t amount)
{
    return card*(int32_t)amount/127;
}
/* Preserve signed division's truncation toward zero without a recurring divide. */
static int32_t analog_div256(int32_t n)
{
    uint32_t magnitude=n<0?0u-(uint32_t)n:(uint32_t)n;
    int32_t q=(int32_t)(magnitude>>8);
    return n<0?-q:q;
}
static void analog_voice_refresh(voice_t *v,uint32_t amount)
{
    if(v->analog_amount==amount)return;
    if(!amount) {
        v->analog_pitch=v->analog_cutoff=0;v->analog_amp=v->analog_filter=4096;
    } else {
        const int16_t *p=ANALOG_PROFILES[v->analog_profile&7u];
        if(amount==127u) {
            v->analog_pitch=p[0];v->analog_cutoff=p[1];
            v->analog_amp=(uint16_t)(4096+p[2]);v->analog_filter=(uint16_t)(4096+p[3]);
        } else {
            v->analog_pitch=(int16_t)analog_scale(p[0],amount);
            v->analog_cutoff=(int16_t)analog_scale(p[1],amount);
            v->analog_amp=(uint16_t)(4096+analog_scale(p[2],amount));
            v->analog_filter=(uint16_t)(4096+analog_scale(p[3],amount));
        }
    }
    v->analog_amount=(uint8_t)amount;
}
static uint32_t analog_env_step(uint32_t coefficient,uint32_t speed)
{
    if(!coefficient || speed==4096u || !speed)return coefficient;
    /* Split before multiplying: bounded even for the fastest Q24 attack. */
    int32_t delta=(int32_t)speed-4096;
    int32_t change=analog_div256((int32_t)(coefficient>>4)*delta);
    int32_t result=(int32_t)coefficient+change;
    return result>0?(uint32_t)result:1u;
}
