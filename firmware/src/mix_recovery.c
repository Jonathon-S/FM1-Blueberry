/* SPDX-License-Identifier: GPL-3.0-only */
/* One worker-owned track transaction. Publish only after the backup is complete;
 * publish completion before reusing it. CPU0 reads only after join or hardware hold. */
#include "fm1_checkpoint_copy.h"

/* Small fixed fields avoid a long-range call; large traffic uses the aligned copy leaf. */
static inline __attribute__((always_inline)) void mix_recovery_small(void *dst, const void *src, uint32_t bytes)
{
    fm1_copy_word_t *restrict d = dst;
    /* Keep individual word loads: the target compiler otherwise combines a
     * pair into a grouped pre-decrement load absent from both emulators. */
    const volatile fm1_copy_word_t *restrict s = src;
    if (bytes >= 4u) d[0] = s[0];
    if (bytes >= 8u) d[1] = s[1];
    if (bytes >= 12u) d[2] = s[2];
    if (bytes >= 16u) d[3] = s[3];
    if (bytes >= 20u) d[4] = s[4];
    if (bytes >= 24u) d[5] = s[5];
    if (bytes >= 28u) d[6] = s[6];
    if (bytes >= 32u) d[7] = s[7];
    if (bytes >= 36u) d[8] = s[8];
    if (bytes >= 40u) d[9] = s[9];
    if (bytes >= 44u) d[10] = s[10];
    if (bytes >= 48u) d[11] = s[11];
    if (bytes >= 52u) d[12] = s[12];
    if (bytes >= 56u) d[13] = s[13];
    if (bytes >= 60u) d[14] = s[14];
    if (bytes >= 64u) d[15] = s[15];
}
#define RECOVERY_BYTES(dst, src, bytes) do { \
    if (__builtin_constant_p(bytes) && (bytes) <= 64u) mix_recovery_small((dst), (src), (bytes)); \
    else { \
        fm1_checkpoint_copy((dst), (src), (bytes)); \
    } \
} while (0)
#define RECOVERY_COPY(dst, src) do { \
    _Static_assert(sizeof(dst) == sizeof(src) && sizeof(dst) % 4u == 0, "checkpoint copy size"); \
    RECOVERY_BYTES(&(dst), &(src), sizeof(dst)); \
} while (0)
typedef a_voice_t mix_voice_checkpoint_t;
static mix_voice_checkpoint_t mix_recovery_voices[NVOICE] __attribute__((section(".recovery")));
static struct {
    volatile uint32_t owner, done;
    uint32_t quiet, active, drift;
    track_t track;
    ins_t insert;
    djf_t filter;
    mixacc_t accum;
    uint32_t rendered, transients, evaluated, head;
    __typeof__(mini_scope_filter[0]) scope_filter;
    uint8_t scope_count;
    int16_t scope_samples[2];
} mix_recovery;

/* Only these fields change inside mix_part; parameters have the I05 swap journal. */
static void mix_recovery_track(track_t *restrict dst, const track_t *restrict src)
{
#define FIELD(name) dst->name = src->name
    FIELD(lfo_ph); FIELD(lfo_val); FIELD(lfo_fade); FIELD(lfo_rnd);
    for (uint32_t i = 0; i < MOD_COUNT / 2u; i++) dst->mod_ph[i] = src->mod_ph[i];
    FIELD(att); FIELD(bend_s); FIELD(xf);
    FIELD(lvl); FIELD(gpl); FIELD(gpr); FIELD(mix_on); FIELD(peak);
    FIELD(dist);
    FIELD(tail); FIELD(ins_run); FIELD(ins_res); FIELD(ins_xt);
#undef FIELD
}

/* Derived coefficients need no rollback: restoring their validity/control keys
 * makes a retry overwrite them before use. Compact rounded increments do need it. */
static inline __attribute__((always_inline)) void mix_recovery_voice(mix_voice_checkpoint_t *backup, a_voice_t *live, uint32_t restore)
{
    if(restore)RECOVERY_BYTES(live,backup,sizeof *live);
    else RECOVERY_BYTES(backup,live,sizeof *live);
}

/* Separate save/restore entry points fold direction branches without inlining
 * every checkpoint into the worker's per-voice loop. */
static __attribute__((noinline)) void mix_recovery_voice_save(mix_voice_checkpoint_t *backup, a_voice_t *live)
{
    mix_recovery_voice(backup, live, 0);
}
static __attribute__((noinline)) void mix_recovery_voice_restore(mix_voice_checkpoint_t *backup, a_voice_t *live)
{
    mix_recovery_voice(backup, live, 1);
}

/* The insert is CRUSH or at rest: its whole state is a few words. */
static void mix_recovery_insert(ins_t *restrict dst, const ins_t *restrict src)
{
    RECOVERY_BYTES(dst, src, sizeof *src);
}

/* With no voices/tail/insert/drop, render changes only modulation, mute, bend and xf. */
static void mix_recovery_quiet(track_t *dst, const track_t *src)
{
    dst->lfo_ph = src->lfo_ph; dst->lfo_val = src->lfo_val;
    dst->lfo_fade = src->lfo_fade; dst->lfo_rnd = src->lfo_rnd;
    for (uint32_t i = 0; i < MOD_COUNT / 2u; i++) dst->mod_ph[i] = src->mod_ph[i];
    dst->att = src->att; dst->bend_s = src->bend_s; dst->xf = src->xf;
}
static void mix_recovery_begin(uint32_t k)
{
    uint32_t active = 0,drift=0;
    /* Outgoing sound/ALL parameters are borrowed after this checkpoint. */
    uint32_t drift_borrowed=(trk[k].xf_on && trk[k].xf) || (control_all_track_mask&(1u<<k));
    voice_drop_save(k);
    for (uint32_t v = 0; v < NVOICE; v++) {
        if (trk[k].v[v].active) {
            active |= 1u << v;
            RECOVERY_COPY(mix_recovery.track.v[v], trk[k].v[v]);
            mix_recovery_voice_save(&mix_recovery_voices[v], a_voice_at(k,v));
            RECOVERY_COPY(wt_noise_recovery[v],*wt_noise_state_at(k,v));
            {uint32_t id=a_voice_storage_index(k,v);if(id<A_VOICE_STORAGE_COUNT)RECOVERY_COPY(atmo_key_recovery[v],atmo_key_states[id]);}
            wt_drift_state_t *drift_state=wt_drift_at(k,v);
            if(drift_state && (drift_borrowed || wt_drift_needed(k,v))) {RECOVERY_COPY(wt_drift_recovery[v],*drift_state);drift|=1u<<v;}
            if(up_drum_model(a_voice_at(k,v)->recipe)) {
                up_drum_state_t *s=up_drum_state(k,v);if(s)RECOVERY_COPY(up_drum_recovery[v],*s);
            }
        }
        CPU1_CHECKPOINT(21, v);
    }

    mix_recovery.active = active;
    mix_recovery.drift=drift;
    /* A pending stolen-voice fade also runs the track insert/filter, even at zero. */
    mix_recovery.quiet = !(active || trk[k].tail || trk[k].ins_run || voice_drop_left[k]);
    if (mix_recovery.quiet) mix_recovery_quiet(&mix_recovery.track, &trk[k]);
    else mix_recovery_track(&mix_recovery.track, &trk[k]);
    CPU1_CHECKPOINT(20, k);
    if (!mix_recovery.quiet) {
        mix_recovery_insert(&mix_recovery.insert, &ins[k]);
        RECOVERY_COPY(mix_recovery.filter, tflt[k]);
        RECOVERY_COPY(mix_recovery.accum, acc[1]);
    }
    mix_recovery.rendered = a_rendered_partials[k];
    mix_recovery.transients = a_rendered_transients[k];
    mix_recovery.evaluated = a_evaluated_partials[k];
    mix_recovery.head = mini_scope_head[k];
    mix_recovery.scope_filter = mini_scope_filter[k];
    mix_recovery.scope_count = mini_scope_count[k];
    _Static_assert(CTL == 32 && MINI_SCOPE_STRIDE == 16, "one block writes at most two scope samples");
    for (uint32_t i = 0; i < 2; i++)
        mix_recovery.scope_samples[i] = mini_scope_samples[k][(mix_recovery.head + i) & (MINI_SCOPE_SAMPLES - 1u)];
    CPU1_CHECKPOINT(22, k);
    cpu1_sync();
    mix_recovery.owner = k + 1u;
    cpu1_sync();
    CPU1_CHECKPOINT(30, k);
}

static void mix_recovery_commit(uint32_t k)
{
    cpu1_sync();
    mix_recovery.done |= 1u << k;
    cpu1_sync();
    CPU1_CHECKPOINT(32, k);
    mix_recovery.owner = 0;
    cpu1_sync();
    CPU1_CHECKPOINT(33, k);
}

static void mix_recovery_restore(void)
{
    cpu1_sync();
    uint32_t owner = mix_recovery.owner;
    if (owner && !(mix_recovery.done & (1u << (owner - 1u)))) {
        uint32_t k = owner - 1u;voice_drop_restore(k);
        if (mix_recovery.quiet) mix_recovery_quiet(&trk[k], &mix_recovery.track);
        else mix_recovery_track(&trk[k], &mix_recovery.track);
        for (uint32_t v = 0; v < NVOICE; v++) if (mix_recovery.active & (1u << v)) {
            RECOVERY_COPY(trk[k].v[v], mix_recovery.track.v[v]);
            mix_recovery_voice_restore(&mix_recovery_voices[v], a_voice_at(k,v));
            RECOVERY_COPY(*wt_noise_state_at(k,v),wt_noise_recovery[v]);
            {uint32_t id=a_voice_storage_index(k,v);if(id<A_VOICE_STORAGE_COUNT)RECOVERY_COPY(atmo_key_states[id],atmo_key_recovery[v]);}
            if(mix_recovery.drift&(1u<<v))RECOVERY_COPY(*wt_drift_at(k,v),wt_drift_recovery[v]);
            if(up_drum_model(a_voice_at(k,v)->recipe)) {
                up_drum_state_t *s=up_drum_state(k,v);if(s)RECOVERY_COPY(*s,up_drum_recovery[v]);
            }
        }

        if (!mix_recovery.quiet) {
            mix_recovery_insert(&ins[k], &mix_recovery.insert);
            RECOVERY_COPY(tflt[k], mix_recovery.filter);
            RECOVERY_COPY(acc[1], mix_recovery.accum);
        }
        a_rendered_partials[k] = mix_recovery.rendered;
        a_rendered_transients[k] = mix_recovery.transients;
        a_evaluated_partials[k] = mix_recovery.evaluated;
        mini_scope_head[k] = mix_recovery.head;
        mini_scope_filter[k] = mix_recovery.scope_filter;
        mini_scope_count[k] = mix_recovery.scope_count;
        for (uint32_t i = 0; i < 2; i++)
            mini_scope_samples[k][(mix_recovery.head + i) & (MINI_SCOPE_SAMPLES - 1u)] = mix_recovery.scope_samples[i];
    }
    mix_recovery.owner = 0;
    cpu1_sync();
}

#undef RECOVERY_COPY
#undef RECOVERY_BYTES
