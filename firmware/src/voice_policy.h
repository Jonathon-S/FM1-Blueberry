/* SPDX-License-Identifier: GPL-3.0-only */
/* Shared twenty-identity pool. Dedicated DRUM caps at one, KEYS at six;
 * other engines retain eight, and Mono/Legato retain one. */
#define FM1_POLY_ROLE_CAP 8u
#define FM1_KEYS_ROLE_CAP 6u
#define FM1_DRUM_ROLE_CAP 1u
#ifndef FM1_TRACK_LIMIT_POLICY
#define FM1_TRACK_LIMIT_POLICY 1
#endif
#ifndef FM1_POLY_TRACK_MASK
#define FM1_POLY_TRACK_MASK 0xffu
#endif
#ifndef FM1_CPU_ADMISSION_POLICY
#define FM1_CPU_ADMISSION_POLICY 0
#endif
#ifndef FM1_BUDGET_SHED_POLICY
#define FM1_BUDGET_SHED_POLICY 0
#endif
_Static_assert(FM1_POLY_TRACK_MASK==0xffu,"shared pool is available to all eight tracks");
