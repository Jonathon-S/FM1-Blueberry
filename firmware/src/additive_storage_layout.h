/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>
#include "voice_policy.h"
_Static_assert(NPART==8u && NVOICE==8u,"eight bounded logical slots per track");
#define A_SHARED_VOICES 20u
#define A_VOICE_STORAGE_COUNT (FM1_TRACK_LIMIT_POLICY?A_SHARED_VOICES:64u)
/* Zero means unbound. Only C0 event work changes bindings, after worker join. */
static uint8_t a_voice_ids[NPART][NVOICE] __attribute__((section(".pool")));
static inline uint32_t a_voice_slot_valid(uint32_t track,uint32_t slot)
{return track<NPART && slot<NVOICE;}
static inline uint32_t a_voice_storage_index(uint32_t track,uint32_t slot)
{return FM1_TRACK_LIMIT_POLICY?(uint32_t)a_voice_ids[track][slot]-1u:track*NVOICE+slot;}
