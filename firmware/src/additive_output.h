/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#define A_OUTPUT_FUNCTION a_output_original
#define A_OUTPUT_ATTRIBUTES inline __attribute__((always_inline))
#define A_OUTPUT_CLIP(y,bound,stage) clamp((y),-(bound),(bound))
#include "additive_output_kernel.h"
#undef A_OUTPUT_FUNCTION
#undef A_OUTPUT_ATTRIBUTES
#undef A_OUTPUT_CLIP
#define A_OUTPUT_FUNCTION a_output_observed
#define A_OUTPUT_ATTRIBUTES __attribute__((noinline))
#define A_OUTPUT_CLIP(y,bound,stage) grand_diag_clip((y),(bound),(stage),s->recipe,s->slot)
#include "additive_output_kernel.h"
#undef A_OUTPUT_FUNCTION
#undef A_OUTPUT_ATTRIBUTES
#undef A_OUTPUT_CLIP
/* One opt-in branch per voice; no counter checks inside the ordinary sample loop. */
static inline __attribute__((always_inline)) void a_output_mix(a_voice_t *s,voice_t *v,const a_recipe_t *r,const tsvf_t *filter,int32_t *mix,int32_t *out,uint32_t n,uint32_t filtered,int32_t gain0,int32_t gain1)
{
    if(grand_diag.active && s->recipe==15u)
        a_output_observed(s,v,r,filter,mix,out,n,filtered,gain0,gain1);
    else a_output_original(s,v,r,filter,mix,out,n,filtered,gain0,gain1);
}
