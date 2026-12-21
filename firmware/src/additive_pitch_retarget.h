/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#define A_PITCH_RETARGET_API_VERSION 2u

enum a_pitch_stage_v1 {
    A_PITCH_ABSENT_V1, A_PITCH_SETTLE_V1, A_PITCH_HOLD_V1,
    A_PITCH_RELEASE_V1, A_PITCH_DONE_V1
};
typedef struct {
    int16_t current;
    uint16_t remaining,duration;
    uint8_t stage;
} a_pitch_snapshot_v1_t;
/* Caller-owned storage; only this DSP module interprets or copies its words. */
typedef struct {uint32_t opaque[16];} a_pitch_prepared_v1_t;
_Static_assert(sizeof(a_pitch_prepared_v1_t)==64,"bounded opaque pitch transaction");

enum a_pitch_result_v1 {
    A_PITCH_INVALID_V1=-2, A_PITCH_UNSUPPORTED_V1=-1,
    A_PITCH_NOOP_V1=0, A_PITCH_READY_V1=1,
    A_PITCH_DIRECT_EXIT_V1=2, A_PITCH_TRANSITION_V1=3,
    A_PITCH_TRANSITION_RESET_RESAMPLER_V2=4, A_PITCH_DIRECT_EXIT_KEEP_RESAMPLER_V2=5
};

/* Invalid input leaves every output unchanged. An absent valid partial returns
 * zero with an ABSENT snapshot; a configured partial returns one. */
static int a_pitch_get_v1(const a_voice_t *,const a_expression_t *,uint32_t count,
                          uint32_t partial,a_pitch_snapshot_v1_t *);
/* Reset accepts authored or typed DERIVED_VALUES, but never a transition-only plan. */
static int a_pitch_reset_v1(const a_expression_t *,uint32_t count,a_pitch_prepared_v1_t *);

/* old_to_new has old_count entries, each a unique new slot or UINT8_MAX.
 * Old published descriptors remain alive; new_parts are the resolved new rows.
 * new_plan is authored, or a typed unity carrier plan for an ordinary exit.
 * effective may alias new_plan; pitch may alias its UNPUBLISHED pitch array.
 * No output aliases the old voice/plan, nodes/edges, or another output.
 * Validation/UNSUPPORTED happens before ANY output or live-state write.
 * NOOP leaves all outputs untouched; COMMIT(NOOP) ignores opaque storage. */
static int a_pitch_prepare_v1(const a_voice_t *,const a_expression_t *old_plan,
    uint32_t old_count,const a_expression_t *new_plan,const a_recipe_t *new_recipe,
    const a_proc_t *new_parts,const uint8_t *old_to_new,int gate,
    a_expression_t *effective,a_partial_pitch_t *pitch,uint32_t capacity,
    a_pitch_prepared_v1_t *);

/* PREPARE success, unchanged owning slot, and a quiescent main event boundary
 * are preconditions. Status4 resets history on entry into legacy rendering;
 * status5 keeps live legacy history on an immediate authored-absent exit.
 * The caller commits note/glide/cache state before workers. */
static void a_pitch_commit_v1(a_voice_t *,const a_pitch_prepared_v1_t *,int result);

/* Main/control-boundary cleanup only. A graph finish resets the owning resampler
 * with the existing32-frame handoff; LEGACY_PITCH finish preserves history/live.
 * The mapper then publishes authored-absent. A genuinely dead engine remains dead. Both return exactly1
 * for completion, zero while pending, or a negative validation error. */
static int a_pitch_transition_done_v1(const a_voice_t *,const a_expression_t *,uint32_t count);
static int a_pitch_finish_v1(a_voice_t *,const a_expression_t *,uint32_t count);
