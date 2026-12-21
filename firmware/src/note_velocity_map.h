/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* Extends ac_select with canonical ordinary-partial parameters, not a model. */
typedef struct {uint32_t attack,decay,release;uint16_t sustain;} ac_map_env_t;
typedef struct {
    uint32_t ratio,phase;
    uint16_t envelope,level0,level1;int16_t detune;
    uint16_t depth;uint8_t mode,slot;
} ac_map_partial_t;
typedef struct {uint16_t base;int16_t ratio,level0,level1;} ac_map_delta_t;
typedef struct {uint16_t partial,reference;} ac_map_override_t;
typedef struct {
    uint32_t first;
    uint16_t overrides,recipe,expression;int16_t fine_cents;
    uint32_t gain;
} ac_map_anchor_t;
typedef struct {
    ac_preset_t axes; /* Only notes/velocities and their lengths are used. */
    const uint16_t *grid,*base,*dense,*family_ids,*family_anchors;
    const ac_map_anchor_t *anchors;
    const ac_map_override_t *overrides;
    const ac_map_partial_t *partials;
    const ac_map_delta_t *deltas;
    const ac_map_env_t *envelopes;
    const a_recipe_t *recipes;
    const a_expression_t *expressions;
    uint32_t grid_count,override_count,dense_count;
    uint16_t anchor_count,partial_count,delta_count,envelope_count,recipe_count,expression_count,transient_count,family_count;
} ac_note_velocity_map_t;
_Static_assert(sizeof(void *)!=4 || sizeof(ac_note_velocity_map_t)==136,"target map descriptor layout");
/* Family topology is flash-owned; only coefficients and effective pitch history
 * differ between live selected models. */
typedef struct {const a_expression_t *expression;uint8_t identity[16];} nv_topology_t;
_Static_assert(sizeof(void *)!=4 || sizeof(nv_topology_t)==20,"target immutable family topology");
/* Immutable configuration only: owned by caller, never changes during render.
 * Existing a_voice_t and its checkpointed DSP state are untouched. */
typedef struct {
    a_recipe_t recipe;
    a_proc_t partials[A_MAX_PARTIALS];
    a_expression_t expression;
    a_pm_node_t nodes[A_MAX_PARTIALS];
    a_pm_edge_t edges[A_EXPRESSION_EDGES];
    a_partial_pitch_t pitch[A_MAX_PARTIALS];
    uint32_t gain;int16_t fine_cents;
    uint8_t categorical_boundary;
} ac_mapped_config_t;
_Static_assert(sizeof(void *)!=4 || sizeof(ac_mapped_config_t)==868,"target resolved scratch layout");
_Static_assert(sizeof(ac_map_partial_t)==20 && sizeof(ac_map_delta_t)==8,"map partial flash layout");
_Static_assert(sizeof(ac_map_env_t)==16 && sizeof(ac_map_anchor_t)==16,"map descriptor flash layout");
