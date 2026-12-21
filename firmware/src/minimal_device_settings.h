/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* Device preference outside song/project/undo payloads; fixed SHARED at boot. */
enum { VOICE_STEAL_TRACK, VOICE_STEAL_SHARED };
static uint8_t voice_steal_policy __attribute__((section(".pool")));
