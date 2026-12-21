/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* The paired worker owns these counters/cache, never the track's shared words. */
static struct {
    uint32_t active,slot,worker_mask,counts[3],clips[3];
} a_parallel __attribute__((section(".pool")));
static inline void a_render_count(uint32_t slot,uint32_t kind,uint32_t amount)
{
    if(a_parallel.active && slot==a_parallel.slot)a_parallel.counts[kind]+=amount;
    else {
        uint32_t *counts=kind==0?a_rendered_partials:kind==1?a_rendered_transients:a_evaluated_partials;
        counts[slot/NVOICE]+=amount;
    }
}
static inline uint32_t *a_render_cache(uint32_t slot)
{
    uint32_t worker=(a_parallel.active && slot==a_parallel.slot) || (a_parallel.worker_mask&(1u<<(slot/NVOICE)));
    return ac_speed_cache[worker!=0];
}
