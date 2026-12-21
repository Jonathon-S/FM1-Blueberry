#include "voice_policy.h"
/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Core types: eight tracks, each with its own engine, parameters and voice slots.
 * Every track uses the shared twenty-identity pool (voice_shared.c). */
#include <stdint.h>
/* Code off the audio path (boot, foreground painting): placed after hot code so it can't shift it in flash. */
#define MINI_LATE_CODE __attribute__((section(".master_ui"), noinline))
/* Rarely taken audio-path code: out of line, so the lines that run every block stay few in the 32 KiB flash cache. */
#define MINI_RARE __attribute__((noinline, cold))
/* Hot audio code kept in RAM (the second core's RAM code window): it never occupies the flash cache both cores share.
 * Flash and RAM are out of direct call range: call across the boundary through MINI_FAR. */
#define MINI_RAM_CODE __attribute__((noinline))   /* listed in app.ld .c1_text */
/* The POLY TEST / DIAGNOSTICS settings page and its counters: archived, 1 builds them in (docs/diagnostics-archive.md). */
#ifndef FM1_DIAGNOSTICS
#define FM1_DIAGNOSTICS 0
#endif
#define MINI_FAR(f) ((__typeof__(&(f)) volatile){f})
#define NVOICE 8                 /* voice slots per track */
#define NPOLY 8
#define WT_BASE_WAVES 75u
#define WT_ENDPOINT_BITS 7u
#define WT_ENDPOINT_MASK 127u
#define SYNTH_VOICE_BUDGET 24u
#define DRUM_VOICE_BUDGET 1u
#define NPART 8
#define NTRK 8
#define MINI_RESERVED_COUNT_ID 254u /* Retired manual-count ID; never reused by recorded parameters. */
enum { V_POLY, V_MONO, V_LEGATO, V_UNISON };   /* P_VOICE */
#define VOICE_DETUNE 40          /* UNISON detune spread */
#define NSTEP 16
#define HALF_FRAMES 256          /* I2S half buffer: 5.8 ms at 44.1 kHz */
#ifndef FELUCCA_SLICE
#define FELUCCA_SLICE 0          /* the SLICE engine (eng_slice.c): kept in the tree, not built by default */
#endif
/* Historical SLOOP module IDs below are inactive in Additive; IDs 9/10 now name PERC/METAL.
 * SLOOP 2.4: FM6 (eng_fm6.c) is engine 9 in every build; SLICE, when built, comes last (10). Projects and user
 * presets store the engine index as a byte, and no shipped SLOOP was built with SLICE, so its number is stored
 * nowhere: FM6 may take 9 and SLICE moves up (engines.c ENGINES[], params.c N_ENGNAME follow this order) */
#define ENGI_BASS 0u
#define ENGI_DRUM 4u
#define N_BASE_ENGINES 9
#define ENGI_PERC 9u
#define ENGI_METAL 10u
#define NENGINES 11
#define ENGI_BELL 7u
#define ENGI_GRAIN 8u            /* GRAIN, PHYS, NOISE (SLOOP 2.5, appended after FM6: the stores keep the numbers) */
#define ENGI_PHYS 10u
#define ENGI_NOISE 11u
#define ENGI_SLICE 12u           /* with FELUCCA_SLICE: after NOISE */
#define ENGI_FM6 9u              /* the FM6 engine's index (eng_fm6.c, the stores: append-only) */
#define ENGI_SAMPLE 4u
#define UP_SLOTS 32u             /* user presets (upreset.c) */
#define NELEM(a) (sizeof(a) / sizeof((a)[0]))

/* ------------------------------------------------------- parameters --- */
enum {
    F_INT, F_PCT, F_BIPCT, F_TIME, F_LFOHZ, F_CUTOFF, F_DB, F_SEMI, F_ENUM, F_BPM, F_NOTE, F_DTIME, F_DSHORT, F_DHAT, F_DWIDTH,
    F_ONOFF, F_OCT, F_STEPS,
    F_SWING,                    /* 0..100: MPC swing, 50 % (straight) .. 75 % */
    F_FILT,                     /* -64..63: the DJ filter, LP <- OFF -> HP */
    F_DELAY,                    /* free milliseconds or stored tempo division */
    F_DRIFT,                    /* raw64..127, unipolar0..100%;64 remains stored bypass. */
    F_SIDECHAIN,                /* KICK-only negative depth; positive legacy ANALOG stays distinct. */
    F_RPTHZ,                    /* GLOBAL2 RATE in FREE: 1..100 = 1..20 Hz (MINI_REPEAT_HZ100) */
    F_FOLLOW,                   /* -127..0 shown 0..100 %: DUCK follow of the kick SIDE, stored follow - 127 */
    F_CBITS, F_CRATE,           /* CRUSH BITS (whole bits shown) and RATE (Hz): params.c INS_STEP, INS_INC */
    F_DATK, F_GLIDE,            /* drum ATK (TIME index x 57 / 127) and GLIDE (TIME index 32 + x 72 / 127; 0 none) */
    F_REV                       /* KIT REV: the share of hits played reversed, 0 (forward) .. 127; the knob is drawn mirrored */
};
/* One channel of the Laleuca-style drive (lal_drive.h): track DRIVE and global SAT. */
typedef struct {
    int32_t dc_x, dc_y, low, lowmid, high;
    uint8_t amount;                 /* applied 0..127; ramps toward the request */
} lal_drive_t;

typedef struct {
    const char *label;
    uint8_t fmt;
    int16_t min, max, def;
    const char *const *names;   /* F_ENUM */
    const char *unit;           /* F_INT / F_ENUM optional unit */
} param_desc_t;

enum {                          /* per-track parameters */
    P_LEVEL,
    P_ATK, P_DEC, P_SUS, P_REL,
    P_ED_FLT, P_ED_PIT, P_ED_FX,               /* P_ED_FX: the sound's level trim (1/2 dB), set by the presets so
                                                * every factory sound comes out as loud as the others (fx.c) */
    P_LRATE, P_LWAVE,
    P_LD_PIT, P_LD_FLT, P_LD_SHP, P_LD_AMP,
    P_AMODE, P_ARATE, P_AOCT, P_AGATE, P_AORDER,
    P_TRANS,
    P_DIST, P_CHOR, P_DLY, P_REV,
    P_VOICE, P_GLIDE, P_PAN, P_MUTE,
    P_PRIO, P_ALLOC,                           /* P_PRIO: once note priority, now the track's DUCK (kick SIDE follow) */
    P_TFLT,                                    /* the track's filter, < 0 low-pass, > 0 high-pass (fx.c) */
    P_ITYPE, P_IA, P_IB, P_IC, P_IMIX,         /* the track's INSERT after DIST: TYPE, its three values, dry / wet (fx.c) */
    P_LTRIG,                                   /* LFO: TRIG (NOTE / FREE) (voice.c) */
    P_FATK, P_FDEC, P_FCUT, P_AON,              /* ENV 2/2: the filter envelope ATK, DEC and the sound's own CUT */
    P_MOVE_RATE, P_MOVE_DEPTH,                 /* Independent WAVE movement. */
    P_E0, P_E1, P_E2, P_E3, P_E4, P_E5, P_E6, P_E7,
    P_WAVE_A, P_WAVE_B,              /* 0 curated preset; 1..64 wave families. */
    P_ANALOG,                         /* Fixed round-robin component tolerances. */
    P_COUNT
};



/* Stored insert type IDs are shared by control eligibility and the effect renderer. */
enum { IT_OFF, IT_SOFT, IT_HARD, IT_FOLD, IT_FUZZ, IT_CRUSH, IT_PHASER, IT_FLANGER, IT_CHORUS, IT_N };

enum { MOD_TREM_RATE, MOD_TREM_DEPTH, MOD_VIB_RATE, MOD_VIB_DEPTH,
       MOD_FILTER_RATE, MOD_FILTER_DEPTH, MOD_COUNT };

enum {                          /* global parameters */
    G_BPM, G_SWING, G_CLOCK,
    G_DTIME, G_DFDBK, G_DCOLOR, G_DMIX,
    G_RSIZE, G_RDAMP, G_CRATE, G_CDEPTH,
    G_DRLVL,                    /* metronome level (G_CLOCK is metronome on / off) */
    G_FILT,                     /* REVERB TONE (fx.c reverb_tone) */
    G_ROLL,                     /* GLOBAL2 REPEAT: held-key note repeat rate, 0 OFF (minimal_seq.c mini_repeat); saved in
                                 * mini_store_t repeat_rate, lockable */
    G_RVOL,                     /* Reverb return only (saved in mini_store_t reverb_volume): keep it last. */
    G_COUNT
};

/* ----------------------------------------------------------- voices --- */
typedef struct {
    uint8_t note, vel, gate, active;
    int32_t filter_env, filter_lp;
    uint8_t filter_stage;
    uint8_t stage;               /* env: 0 off, 1 attack, 2 decay/sustain, 3 release, 4 fading out (given up) */
    uint8_t kill;                /* stage 4: blocks of the fade left */
    uint8_t pitch_frac;          /* the glide between 1/16 semitones: pitch_cur + pitch_frac / 256 */
    int16_t penv;                /* the pitch envelope (ENV > PIT): Q15, a fast fall from the note's start */
    uint16_t spare;              /* padding */
    int32_t env;                 /* Q24 */
    int32_t env_out;             /* last control-rate amplitude, Q15 */
    int32_t pitch16, pitch_cur;  /* 1/16 semitone, with glide */
    int32_t gstep;               /* glide: 1/4096 semitone per control tick, 0 = RATE (GLIDE: the time an octave takes) */
    int32_t fine;                /* unison detune: phase increment * (1 + fine / 4096) */
    uint32_t peak;              /* previous rendered block peak, after voice gain */
    uint32_t age;
    int16_t analog_pitch, analog_cutoff; /* 1/4096 semitone and Q8 cutoff offsets. */
    uint16_t analog_amp, analog_filter; /* Q12 envelope speed factors. */
    uint8_t analog_profile, analog_amount;
} voice_t;
_Static_assert(sizeof(voice_t)==64 && __builtin_offsetof(voice_t,env)==20 &&
               __builtin_offsetof(voice_t,env_out)==24,"AHR hold reuses voice padding without changing observer layout");

typedef struct {                 /* per-voice control-rate modulation, computed in voice.c */
    uint32_t inc;                /* phase increment of the base pitch */
    int32_t pitch16;
    int32_t amp0, amp1;          /* Q15 ramp over the block */
    int32_t cutoff;              /* 0..127 << 8 */
    int32_t filter_env;          /* Independent per-note filter/drive envelope, Q15. */
    int32_t shape;               /* 0..127 << 8 */
    int32_t envq15;              /* env value (for engines that use it as a mod source) */
    int32_t fine;                /* the residual below 1/16 semitone in inc: unison detune, TUNE, the glide's
                                  * fraction (1/4096); FM6 reads it (the others take inc) */
    uint32_t worker;             /* Owning render worker; private derived coefficient caches. */
} vmod_t;

typedef struct {
    const char *name;
    int8_t e[8];                 /* P_E0..P_E7 (signed: an interval below the note; every value fits) */
    uint8_t env[4];              /* ATK DEC SUS REL */
    int8_t fenv;                 /* ENV -> FILTER amount (-64..63) */
    uint8_t mono;                /* 1 = MONO (bass / lead), 0 = POLY */
    /* the rest of the patch; each value is stored + 1, 0 = the default */
    uint8_t fx[4];               /* DIST, CHORUS, DELAY, REVERB sends */
    uint8_t arp[4];              /* MODE, RATE, OCT, GATE */
    uint8_t pat;                 /* sequence pattern (PATTERNS[pat - 1]), loaded only into an empty sequencer */
    int8_t x[20];                 /* more of the patch: up to 10 (track parameter id + 1, value) pairs, 0 = none
                                  * (glide, pitch / LFO modulation, voice mode...: preset_extras) */
} preset_t;
#define FX(d, c, dl, r) .fx = {(d) + 1, (c) + 1, (dl) + 1, (r) + 1}
#define ARP(m, rt, o, g) .arp = {(m) + 1, (rt) + 1, (o) + 1, (g) + 1}
#define PAT(n) .pat = (n)
#define XP(...) .x = {__VA_ARGS__}  /* XP(P_GLIDE + 1, 30, P_ED_PIT + 1, 8): parameter id + 1, value */

struct track;
typedef struct {
    const char *name;            /* "VA" */
    const char *page_title[2];
    param_desc_t edit[8];        /* P_E0..P_E7 */
    const preset_t *presets;
    uint8_t npresets;
    int8_t fil_page;             /* EDIT page that holds the filter, -1 = none */
    void (*note_on)(struct track *t, voice_t *v);
    void (*render)(struct track *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m);
    uint16_t color;              /* accent colour of the engine (RGB565) */
    uint8_t macro[4];            /* HOME: the four parameters on KNOB 1..4 */
    uint8_t poly;                /* voice cap for POLY and UNISON, 0 = NVOICE */
    /* optional (0 = none): the voice amplitude instead of the ADSR curve, once per control tick;
     * gets the ADSR value (Q15, env_tick already ran: it still gates the voice), returns Q15 */
    int32_t (*amp)(struct track *t, voice_t *v, int32_t adsr);
    /* optional: a mode-dependent descriptor of EDIT k (the same range and default as edit[k],
     * another label / value names), 0 = edit[k] */
    const param_desc_t *(*desc)(const struct track *t, uint32_t k);
    /* optional: once per block and part, before its voices (also with no voice sounding) */
    void (*block)(struct track *t);
    /* 1 = the engine's own envelopes are the voice's amplitude (FM6): voice.c renders it at 1.0 (no ADSR, no
     * velocity; LFO -> AMP and the fades still apply; ENV is 0) and the voice ends when done() says so (once
     * per control tick, before the render), not at the end of the ADSR's release */
    uint8_t ownenv;
    int (*done)(struct track *t, voice_t *v);
} engine_t;

/* ------------------------------------------------------------ track --- */
enum { ST_NOTE, ST_TIE, ST_REST };
#define SF_ACCENT 1u
#define SF_SLIDE 2u
/* SLOOP 2.7: bits 3..6 of a NOTE step's flags: note k goes on from the step before (not triggered, not released),
 * so notes held in the pattern carry on under a note recorded over them (seq.c rec_note, seq_step_cont). An older
 * SLOOP ignores them (the notes play again there). Bit 2 stays free (the user presets' patterns use 4 for a tie). */
#define SF_CONT0 8u
#define SF_CONT(k) (SF_CONT0 << (k))
#define SF_CONT_ALL (15u * SF_CONT0)
/* the dynamics of a note or a drum hit (2 bits each in the steps): played without velocity
 * (OCT- / OCT+ held on the drum track, the step page) or from a MIDI velocity */
enum { LV_NORM, LV_GHOST, LV_SOFT, LV_HARD };
typedef struct {                 /* a step of a synth part (10 bytes): up to 4 notes (POLY), time, accent, slide */
    uint8_t note[4];
    uint8_t n;                   /* notes in use, 0 = empty */
    uint8_t time;                /* ST_NOTE / ST_TIE / ST_REST */
    uint8_t flags;               /* SF_ACCENT | SF_SLIDE */
    uint8_t vel;
    uint8_t lvl;                 /* 2 bits per note (note k: bits 2k..2k+1): LV_* */
    uint8_t rat;                 /* 2 bits per note: the hits it plays in its step - 1 (ratchet x1..x4) */
} step_t;
_Static_assert(sizeof(step_t)==10,"step layout");
/* SLOOP 2.4: per-step nudge (micro timing) and parameter locks (seq.c seq_tick / lock_step) */
#define MICRO_MIN (-32)          /* a step's nudge in 1/64 of its length: half a step early .. */
#define MICRO_MAX 31             /* .. just under half a step late (0 = on the grid) */
#define NLOCK 24                 /* parameter locks per track (several may share a step: other params) */
typedef struct {                 /* a lock: on step `step` the track's p[param] is `val` (4 bytes) */
    uint8_t step;                /* 0xFF = a free slot */
    uint8_t param;               /* P_* (a lockable one: p_lockable) */
    int16_t val;
} plock_t;
#define LOCK_FREE 0xFFu
/* a step's condition (SLOOP 2.4 fill, GLO + key 9 / 10): plays always, only during a fill, never during one */
enum { FC_NORM, FC_FILL, FC_NOFILL };     /* (3: as FC_NORM) */

typedef struct track {
    int16_t p[P_COUNT];
    uint8_t engine, preset;      /* engine: what the audio ISR renders */
    uint8_t eng_req;             /* engine the UI asked for (the ISR switches at a block start) */
    uint8_t user;                /* user preset slot + 1 the sound came from (UI), 0 = none */
    voice_t v[NVOICE];
    /* LFO */
    uint32_t lfo_ph;
    int32_t lfo_val;             /* Q15 */
    int32_t lfo_fade;            /* Q15 ramp after note-on */
    uint32_t lfo_rnd;
    int16_t mod[MOD_COUNT];
    uint32_t mod_ph[MOD_COUNT / 2u];
    /* keyboard / arp input: held notes in press order */
    uint8_t held[16];
    uint8_t nheld;
    uint8_t arp_phys;            /* keys physically held for the arp */
    uint8_t latched;             /* HOLD: keep notes after release */
    /* arp runtime (clock units: samples x BPM, fx.c BEAT_U) */
    uint32_t arp_pos;            /* stopped: units into the current arp step */
    uint32_t arp_abs;            /* playing: the arp step of the transport grid last played */
    uint32_t arp_idx;
    uint8_t arp_note;            /* sounding arp pitch + 1 (1..128), 0 = none */
    uint8_t arp_new;             /* 1: new chord, 2: awaiting its first pulse */
    uint8_t arp_ch[3];           /* (2.7) MODE CHORD: the other notes sounding with arp_note, 0 = none */
    uint8_t arp_walk;            /* (2.7) MODE WALK: the place in the note list it stands on */
    uint8_t arp_odd;             /* (2.7) stopped: the next arp step is an odd one (its SWG: late) */
    uint32_t arp_off;            /* units to its note-off */
    /* Legacy synth step storage also holds bounded live input metadata. */
    union {
        step_t step[NSTEP];
        /* Minimal uses ms.event for patterns; reuse the legacy buffer for live input. */
        struct { uint8_t velocity[16], midi_held[2][16], midi_sustain[2][16]; } input;
    };
    int8_t micro[NSTEP];         /* each step's nudge, MICRO_MIN..MICRO_MAX (1/64 of a step; - early, + late) */
    plock_t lock[NLOCK];         /* parameter locks, unsorted (step LOCK_FREE = a free slot) */
    uint8_t fill[NSTEP / 4];     /* each step's condition, 2 bits (seq.c step_fill): FC_* */
    /* the locks in force (seq.c lock_step): the params overridden now, what they were, what the lock set */
    uint8_t lk_n;
    uint8_t lk_param[NLOCK];
    int16_t lk_base[NLOCK];
    int16_t lk_set[NLOCK];
    uint32_t seq_abs;            /* the step of the transport grid last played (seq.c trk_grid), SEQ_NONE */
    int16_t bend, bend_s;        /* 2.6: MIDI pitch bend -8192..8191 (seq.c), and as it glides (voice.c, a block at a time) */
    uint16_t seq_idx;            /* its index in the pattern */
    uint8_t seq_den;             /* the DIV it was played on (a DIV change waits for the next step) */
    uint8_t arp_den;             /* the same for the arp's RATE */
    uint8_t seq_notes[4];        /* sounding seq notes */
    uint8_t seq_n;
    uint8_t seq_hold;            /* last step slides: keep the notes until the next step */
    uint8_t seq_skip;            /* the step playing failed its fill condition: nothing of it sounds */
    uint8_t slide_glide;         /* next legato note glides (slide) */
    uint32_t seq_off;            /* units to the note-off of the step's notes */
    uint8_t seq_active;          /* any step programmed */
    uint8_t rat_done[4];         /* ratchet hits played in this step: per note (synth) */
    uint32_t rat_lanes;          /* .. per lane (drums): 2 bits each */
    uint32_t rskip_abs;          /* live recording put notes into the step about to play: */
    uint8_t rskip_n, rskip[4];   /* do not trigger them again there (they sound already) */
    uint16_t rskip_lanes;        /* (the drum track: lanes) */
    /* live recording of held notes (seq.c rec_hold): the steps they are held into become TIEs */
    uint8_t rh_n, rh_note[4];    /* recorded notes still held, 0 = none */
    uint8_t rh_start;            /* the step they were recorded into */
    uint8_t rh_ties;             /* TIE steps written after it */
    uint8_t rh_last;             /* the last of them; rh_bak: what it held (an early release puts it back) */
    uint32_t rh_last_abs;        /* (its step of the transport grid) */
    step_t rh_bak;
    uint32_t pass;               /* loops played since PLAY (a recording pass: one undo) */
    /* mono */
    uint8_t mono_stack[8];
    uint8_t nmono;
    uint8_t mono_note;           /* note the MONO / LEGATO / UNISON voice(s) play, 0 = none */
    uint8_t rr;                  /* POLY ROTATE: next voice to try */
    uint8_t analog_next;         /* Next immutable virtual voice card, independent of DSP slots. */
    /* mix runtime */
    int32_t lvl;                 /* the LEVEL gain (Q12) of the last block: a change glides (fx.c mix_glide) */
    int32_t gpl, gpr;            /* (2.7) the PAN gains (Q12) of the last block: a change glides too */
    uint8_t mix_on;              /* (2.7) lvl / gpl / gpr hold a block's values (0: the first block starts at its own) */
    uint8_t vel_tone;            /* GLOBAL2 VEL: the latest note-on's tone pull below HOME TONE, DJ steps (mod_filter) */
    int32_t peak;
    lal_drive_t dist;            /* DRIVE state (lal_drive.h, fx.c track_dist) */
    int32_t att;                 /* mute / solo fade: attenuation, Q15 (0 = heard; fx.c mix_part, drums_mix) */
    uint8_t tail;                /* blocks to mix after the last voice (the DIST / INSERT tail) */
    uint8_t ins_run;             /* 2.6: the INSERT runs (or fades out) (fx.c track_insert) */
    /* engine switch (voice.c engine_block): the old engine's voices fade out, then it switches */
    uint8_t xf_on, xf;           /* fading; blocks of the fade still to render */
    int16_t pe_old[8];           /* P_E0..P_E7 of the sounding engine: the fade renders with these */
    int16_t p_old[P_COUNT];      /* 2.6: the whole sound before a preset loaded (voice.c sound_change): the fade's */
    uint8_t pold;                /* 1: a preset loaded, the sounding voices fade out with p_old first */
    uint16_t ins_res;            /* 2.6: |the INSERT's last output| (fx.c: its tail runs until it is ~0) */
    uint8_t ins_xt;              /* 2.6: the blocks it ran past its tail for that (at most 255) */
    uint8_t xp_n, xp_note[NVOICE], xp_vel[NVOICE]; /* preserves a complete configured chord through a preset fade */
} track_t;

typedef struct {
    int16_t g[G_COUNT];
    uint8_t playing, seq_mode;
    uint8_t rec;                 /* live recording armed: bit per track */
    uint8_t sel;                 /* selected track 0..NTRK-1: keys, pages, editor */
    int8_t octave;
    volatile uint8_t solo;       /* bit per track soloed (GLO + key), 0 = none: the others are silent */
    uint32_t tick;               /* sub-blocks since play */
    uint32_t cpu_q8;             /* audio ISR load, 1/256 */
    uint32_t master_q12;
    int32_t batt_raw;            /* smoothed ADC ch3 (battery divider), 0 = not read yet */
} song_t;

static track_t trk[NTRK];        /* the instrument: three parts and the drum track */
static song_t song;
/* Control All's held global values (minimal_control_all.c): audio reads these instead of song.g. */
static uint64_t control_global_mask;
static int16_t control_global_value[G_COUNT];
_Static_assert(G_COUNT<=64,"one held bit per global");
static inline __attribute__((always_inline)) int16_t control_global(uint32_t id)
{return control_global_mask & (UINT64_C(1)<<id) ? control_global_value[id] : song.g[id];}

/* The transport clock (seq.c runs it). One unit = one sample at 1 BPM: a beat is BEAT_U units at any
 * tempo, and every division of it (1/4 .. 1/64, the triplets) is a whole number of units. The steps
 * of every track, the arp, the rolls, the click, the SLICER and the song arranger (which counts the
 * same units) all follow it: no rounding, no drift between them, a tempo change moves them together.
 * clk_beat: beats since PLAY, clk_pos: units into that beat, at the start of the block being rendered
 * (events_block advances it by CTL x BPM after the block's events). */
#ifndef FS
#define FS 44100                 /* (as build/gen/felucca_tables.h: tools/gen_tables.py) */
#endif
#define BEAT_U ((uint32_t)FS * 60u)
static volatile uint32_t clk_beat, clk_pos;
static const uint8_t DIV_DEN[6] = {1, 2, 4, 8, 3, 6};    /* N_DIV 0..5: beats = 1 / DEN */
#define NDIV_SHORT 6u            /* the divisions inside a beat (N_DIV, the arp's RATE) */
#define NDIV_STEP 9u             /* N_SDIV: + 1/2 note, a bar, two bars (whole beats: DIV_BEATS) */
#define NDIV_DLY 9u              /* Stored synced delay IDs, append-only. */
#define DLY_FREE_COUNT 148u      /* 10..1480 ms, within the 65536-sample delay ring. */
#define DLY_TIME_COUNT (NDIV_DLY + DLY_FREE_COUNT)
static const uint8_t DLY_SYNC_ORDER[NDIV_DLY] = {3,5,2,4,7,1,6,0,8};
static uint32_t dly_free_ms(uint32_t d) { return (d - NDIV_DLY + 1u) * 10u; }
static int32_t dly_position(uint32_t d)
{
    if (d >= NDIV_DLY) return (int32_t)(d - NDIV_DLY);
    for (uint32_t i = 0; i < NDIV_DLY; i++)
        if (DLY_SYNC_ORDER[i] == d) return (int32_t)(DLY_FREE_COUNT + i);
    return 0;
}
static int16_t dly_turn(uint32_t d, int32_t delta)
{
    int32_t pos = (dly_position(d) + delta) % (int32_t)DLY_TIME_COUNT;
    if (pos < 0) pos += DLY_TIME_COUNT;
    return (int16_t)(pos < DLY_FREE_COUNT ? NDIV_DLY + pos : DLY_SYNC_ORDER[pos - DLY_FREE_COUNT]);
}
static const uint8_t DIV_BEATS[3] = {2, 4, 8};
/* ARP RATE knob order, longest step first; stored values keep N_DIV order. */
static const uint8_t ARP_RATE_ORDER[NDIV_SHORT] = {0, 1, 4, 2, 5, 3};
/* A stored rate's knob position 0..5 (slowest .. fastest): the dial and the turn share it. */
static int32_t arp_rate_position(uint32_t d)
{
    int32_t pos = 0;
    for (uint32_t i = 0; i < NDIV_SHORT; i++) if (ARP_RATE_ORDER[i] == d % NDIV_SHORT) pos = (int32_t)i;
    return pos;
}
static int16_t arp_rate_turn(uint32_t d, int32_t delta)
{
    int32_t pos = arp_rate_position(d) + delta;
    if (pos < 0) pos = 0;
    if (pos >= (int32_t)NDIV_SHORT) pos = NDIV_SHORT - 1;
    return (int16_t)ARP_RATE_ORDER[pos];
}
/* a step's length in clock units (N_SDIV order; the arp's RATE uses 0..5) */
static uint32_t div_units(uint32_t div)
{
    return div < NDIV_SHORT ? BEAT_U / DIV_DEN[div] : BEAT_U * DIV_BEATS[(div - NDIV_SHORT) % 3u];
}
/* the delay's TIME in clock units (N_DLY order) */
static uint32_t dly_units(uint32_t d)
{
    return d < NDIV_SHORT ? BEAT_U / DIV_DEN[d] : d == NDIV_SHORT ? BEAT_U * 3u / 4u : d == NDIV_SHORT + 1u ? BEAT_U * 3u / 8u
                                                                                         : BEAT_U * 3u / 2u;   /* 1/4D (2.6) */
}
/* length of one step (N_SDIV order) in samples at the song tempo (rounded down) */
static uint32_t div_samples(uint32_t div) { return div_units(div) / (uint32_t)control_global(G_BPM); }
/* length of the delay's TIME (N_DLY order) in samples at the song tempo (rounded down) */
static uint32_t dly_samples(uint32_t d)
{
    return d >= NDIV_DLY ? (d - NDIV_DLY + 1u) * FS / 100u : dly_units(d) / (uint32_t)control_global(G_BPM);
}
/* SLOOP 2.6, after Felucca 1.5.1: REV THROW / ECHO THROW (FX held + OCT- / OCT+, ui_input.c): while held, every
 * track's send to the reverb / the delay goes full, gliding in and out (~12 ms); ECHO THROW also takes the delay's FDBK
 * up to 70 % if it is lower. The song's values never change, nothing is saved or recorded. thr_req: bit 0 the reverb,
 * bit 1 the echo (the UI); thr_rev, thr_dly: the glide now, Q15 (fx.c mix_block, a block at a time) */
static volatile uint8_t thr_req;
static volatile uint8_t thr_ed;          /* (2.7) the editor's LIVE page: its own THROWs (editor_live.c), with thr_req's */
/* (2.7) the editor's LIVE page: the master level from there (0: the MASTER knob; 1..127: its level + 1). The knob takes
 * it back when it is turned (main.c); ed_master_k: the knob's reading when the page set it (0xFFFF: not read yet) */
static volatile uint8_t ed_master;
static volatile uint16_t ed_master_k = 0xFFFFu;
static int32_t thr_rev, thr_dly;
static inline int32_t send_thr(int32_t s, int32_t g) { return g ? s + (((127 * 258 - s) * g) >> 15) : s; }   /* s 0..32766 */
#define TSEL (&trk[song.sel])    /* the selected track */
/* silent: MUTE, or another track is soloed */
static int trk_silent(const track_t *t)
{
    uint32_t i = (uint32_t)(t - trk);
    return t->p[P_MUTE] || (song.solo && !((song.solo >> i) & 1u));
}
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")   /* slot store before the index update */
static volatile uint32_t fm1_ms;  /* milliseconds since boot (TIMER4-based, TIMER5 ISR in main.c) */
/* Two early failed boots -> USB recovery; recovery reset -> mask-ROM UBOOT. */
#include "bootguard.h"
bootguard_t bootguard __attribute__((section(".noinit")));
