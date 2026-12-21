/* SPDX-License-Identifier: GPL-3.0-only */

/* Declared per-instrument ceiling with full attacks and effects, independently
 * of transient free voices. Composition reservations remain a separate limit. */
static uint32_t voice_recipe_cost(uint32_t engine,uint32_t selector)
{
    uint32_t per=0;
    for(uint32_t n=0;n<(engine==ENGI_DRUM?8u:1u);n++) {
        static const uint8_t notes[]={36,38,42,46,37,43,49,70};
        const a_recipe_t *r=&A_RECIPES[a_recipe_index_for(engine,selector,notes[n])];
        uint32_t cost=budget_voice(r)+budget_attack(r);if(cost>per)per=cost;
    }
    return per;
}
static uint32_t voice_max_for(uint32_t engine,uint32_t selector)
{
    return dd_selected(engine,selector)?1u:voice_engine_cap(engine);
}
static uint32_t voice_instrument_max(const track_t *t)
{
    return voice_max_for(t->eng_req%NENGINES,(uint32_t)t->p[P_E7]);
}
static uint8_t voice_limit_applied[NPART];
static void voice_limit_swap(void *a,void *b,uint32_t bytes)
{
    fm1_copy_word_t *x=a,*y=b;
    for(uint32_t i=0;i<bytes/4u;i++){uint32_t v=x[i];x[i]=y[i];y[i]=v;}
}
#include "voice_limit_plan.c"
