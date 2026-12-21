/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* Immutable sparse plans are authored/validated before audio; six edges, two
 * inputs per node. Feed-forward PM only: cycles/feedback require new state. */
#define A_EXPRESSION_EDGES 6u
#define A_EXPRESSION_INPUTS 2u
#define A_EXPRESSION_PITCH_LIMIT 6144 /* signed semitones Q8, +/-24 */
typedef struct {uint8_t source;int16_t depth;} a_pm_edge_t;
/* output: 0 silent modulator; 1..254 Q8 gain; 255 exact unity. */
typedef struct {uint8_t partial,output,first,inputs;} a_pm_node_t;
typedef struct {int16_t start,hold;uint16_t settle,release;uint8_t partial;} a_partial_pitch_t;
#define A_EXPRESSION_DERIVED_VALUES 1u
#define A_EXPRESSION_TO_ORDINARY 2u
#define A_EXPRESSION_LEGACY_PITCH 4u
typedef struct {
    const a_pm_node_t *nodes;
    const a_pm_edge_t *edges;
    const a_partial_pitch_t *pitch;
    uint16_t pitch_mask;
    uint8_t count,edge_count,pitch_count,flags;
} a_expression_t;

_Static_assert(sizeof(void *)!=4 || (sizeof(a_expression_t)==20 && __builtin_offsetof(a_expression_t,flags)==17),"internal flags consume target descriptor padding");
