/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* Generic polyphony timing observer. Reserved fields retain the fixed layout;
 * no instrument-specific gain or clipping counters are exposed. */
static volatile struct {
    uint32_t clips[8][3];
    uint32_t halves, misses, max_us, dma_late, cpu1_base, limit_blocks, limit_peak, draw_ms;
    uint8_t active, notice;
} grand_diag __attribute__((section(".pool")));
_Static_assert(sizeof grand_diag==132u && __builtin_offsetof(__typeof__(grand_diag),active)==128u,"fixed diagnostic observer layout");
/* Keep rare counter work out of the sample loop and its live register set. */
static int32_t __attribute__((noinline,cold)) grand_diag_clipped(int32_t y,int32_t bound,uint32_t stage,uint32_t recipe,uint32_t slot)
{
    (void)stage;(void)recipe;(void)slot;
    return y<0?-bound:bound;
}
static inline __attribute__((always_inline)) int32_t grand_diag_clip(int32_t y,int32_t bound,uint32_t stage,uint32_t recipe,uint32_t slot)
{
    if(y>=-bound && y<=bound)return y;
    return grand_diag_clipped(y,bound,stage,recipe,slot);
}
static void grand_diag_irq(uint32_t us,uint32_t deadline_us)
{
    if(!grand_diag.active)return;
    if(grand_diag.halves!=UINT32_MAX)grand_diag.halves++;
    if(us>deadline_us && grand_diag.misses!=UINT32_MAX)grand_diag.misses++;
    if(us>grand_diag.max_us)grand_diag.max_us=us;
}
