/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#define A_MAP_POOL_CAPACITY 18u
#include "map_pool.h"
#define A_MAP_HAS_GRAPH (NV_HAS_EXPRESSION || A_EXPRESSION_COUNT)
#include "map_pitch_codec.h"
#include "map_codec.h"
#ifndef A_MAP_POOL_ATTRIBUTE
#define A_MAP_POOL_ATTRIBUTE __attribute__((section(".pool"),aligned(16)))
#endif
static nv_pool_t a_map_configs A_MAP_POOL_ATTRIBUTE;
static a_map_pool_t a_map_slots __attribute__((section(".lowram")));
static struct {
    uint32_t published[2];
    uint8_t bindings[A_MAP_POOL_CAPACITY],validated;int8_t error;uint16_t transitions;
    uint8_t worker_tracks;
} a_map_storage;
#define A_MAP_TOTAL_STORAGE_BYTES (sizeof(a_map_configs)+sizeof(a_map_storage)+sizeof(a_map_slots))
#define A_MAP_STORAGE_TARGET_BYTES 7568u
_Static_assert(sizeof(void *)!=4 || A_MAP_TOTAL_STORAGE_BYTES==A_MAP_STORAGE_TARGET_BYTES,"one cache, both views and all ownership metadata");
_Static_assert(sizeof(a_map_pool_t)==88,"18 dynamic cache handles");
static void a_map_storage_init(void)
{
    memset(&a_map_slots,0,sizeof a_map_slots);memset(&a_map_storage,0,sizeof a_map_storage);
}
static int a_map_cache_published(unsigned h)
{return h && h<=A_MAP_POOL_CAPACITY && ((a_map_storage.published[(h-1u)/32u]>>((h-1u)%32u))&1u);}
static void a_map_cache_visibility(unsigned h,int visible)
{
    unsigned row=h-1u;uint32_t bit=1u<<(row%32u);
    int before=(a_map_storage.published[row/32u]&bit)!=0;
    if(before!=!!visible && (a_map_configs.graph[row].flags&A_EXPRESSION_TO_ORDINARY))
        a_map_storage.transitions=(uint16_t)(a_map_storage.transitions+(visible?1:-1));
    if(visible)a_map_storage.published[row/32u]|=bit;
    else a_map_storage.published[row/32u]&=~bit;
}
/* C0 publishes before dispatch; each track's view remains exclusive until join
 * or hardware hold. Fallback regenerates the held worker's view before use. */
static void a_map_render_workers(uint32_t mask)
{a_map_storage.worker_tracks=(uint8_t)mask;}
