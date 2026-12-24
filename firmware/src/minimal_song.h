/* SPDX-License-Identifier: GPL-3.0-only */
#define MINI_SECTIONS 11u
#define MINI_BARS 16u
#define MINI_EVENTS 8000u   /* notes and locks in a song (10000 until 6 December 2026: the flash went to presets) */
#define MINI_NONE 0xFFFFu
#define MINI_MAGIC 0x31565457u
_Static_assert(NTRK <= 8u, "section mute mask holds every track");
/* Zero velocity is free; bit 7 tags a parameter lock. Other events are notes. */
typedef struct {
    uint8_t section : 4, track : 4;
    uint8_t step, note, vel, gate;
    uint8_t next[2]; /* Byte access keeps links safe at the seven-byte stride. */
} mini_event_t;
_Static_assert(MINI_SECTIONS <= 16u && NTRK <= 16u, "event position fits its nibbles");
_Static_assert(sizeof(mini_event_t) == 7u && __builtin_offsetof(mini_event_t, next) == 5u,
               "event data uses five bytes plus a two-byte link");
static uint16_t mini_event_next(const mini_event_t *e)
{
    return (uint16_t)(e->next[0] | ((uint16_t)e->next[1] << 8));
}
static void mini_event_link(mini_event_t *e, uint16_t next)
{
    e->next[0] = (uint8_t)next;
    e->next[1] = (uint8_t)(next >> 8);
}
#define MINI_LOCAL_PARAMS (P_COUNT + MOD_COUNT)
#define MINI_LOCK_PARAMS (MINI_LOCAL_PARAMS + G_COUNT)
_Static_assert(MINI_LOCK_PARAMS <= MINI_RESERVED_COUNT_ID, "parameter ids fit in an event");
static int mini_is_lock(const mini_event_t *e) { return (e->vel & 128u) != 0; }
static int16_t mini_lock_value(const mini_event_t *e)
{
    uint32_t bits = ((uint32_t)(e->vel & 127u) << 8) | e->gate;
    return (int16_t)((int32_t)(bits ^ 0x4000u) - 0x4000);
}
/* Sound controls fit in signed bytes except for the unsigned selector P_E7.
 * The five mixer fields are zero in snapshots so mixer changes never retrigger. */
typedef struct {
    uint8_t engine,preset,user;
    int8_t p[P_COUNT],mod[MOD_COUNT];
    uint8_t hit[12];
} mini_patch_t;
/* Settings SECTION CHANGE (stored 1..3): when a requested jump lands. */
enum { MINI_CHANGE_INSTANT = 1, MINI_CHANGE_BAR, MINI_CHANGE_SECTION };
typedef struct {
    uint32_t magic;
    uint8_t bars[MINI_SECTIONS], enabled[MINI_SECTIONS];
    int8_t octave[NTRK];
    uint8_t engine[NTRK], preset[NTRK];
    int16_t param[NTRK][P_COUNT], global[G_RVOL];
    uint8_t selected, section;
    uint8_t panel_btn[14], panel_enc[7];
    int8_t panel_dir[7];
    _Alignas(uint16_t) mini_event_t event[MINI_EVENTS]; /* Preserve the save metadata prefix. */
    int16_t quantise; /* Enable bit and remembered strength; see minimal_timing.c. */
    int16_t mod[NTRK][MOD_COUNT];
    uint16_t bar_off[MINI_SECTIONS];
    uint8_t seq_mode; /* Bars: 0 set count, 1 toggle. */
    uint8_t seq_section_mode; /* 0 default, 1 set count, 2 toggle. */
    union { uint8_t spare_quantise_scope; uint8_t prob_scope; }; /* Settings PROB: 0 TRACK (default: track_probability[]), 1 GLOBAL (prob_global_miss for every track); the former free quantise-scope byte. */
    uint8_t colour_scheme; /* 1..35; former zeroed padding, zero selects the original palette. */
    int16_t track_quantise[NTRK];
    uint32_t startup_seed;
    union { uint8_t spare_startup; uint8_t beta_brk_seq; }; /* Settings BETA KIT SEQ: 0 OFF (default), 1 LANES, 2 SHARED; the former free RANDOM STARTUP byte. */
    uint8_t drum_track; /* 0–7; NTRK leaves drums unrestricted. */
    uint8_t seq_hold_bars;
    uint8_t knob_sensitivity; /* 1..5; zero defaults to1 (unity). */
    uint8_t shuffle_scope;
    uint8_t punch_velocity; /* 1 OFF, 2 ON. */
    int16_t track_shuffle[NTRK];
    uint8_t section_mute[MINI_SECTIONS]; /* One bit per track. */
    uint8_t velocity_sensitivity; /* GLOBAL2 VEL (former KEY VELOCITY byte): bit 0 on, bits 1..7 depth % (0 = 50 %). */
    uint8_t button_brightness; /* 1..11 displays 0..10; zero defaults to the former 500 ns backlight. */
    uint8_t fx_send_post; /* 0 pre-fader (default), 1 post-fader; former zeroed tail padding. */
    uint8_t section_order[MINI_SECTIONS]; /* Playback/display positions contain stable section IDs. */
    uint8_t colour_custom; /* One override bit per live LCD role. */
    union { uint8_t flash_colour_retired; uint8_t locks_hidden; }; /* Settings KNOBS SHOW P-LOCKS: 0 ON (knobs follow step locks, default), 1 OFF; former retired FLASH COLOUR byte. */
    uint8_t delay_glide; /* Settings DELAY TIME CHANGE: 0 FADE (default), 1 PITCH (tape-style glide); former custom-colour HSV byte. */
    union { uint8_t flash_current_retired; uint8_t vel_curve; }; /* Settings VEL CURVE: 0xC0 LIGHT, 0xC2 HEAVY, anything else NORMAL (normalised to 0); former retired CURRENT FLASH byte. */
    uint8_t startup_preset[NTRK]; /* STARTUP PRESET per track: 0 RANDOM, else fixed bank position + 1 in its ALGORITHM (former custom-colour bytes). */
    union { uint8_t colour_hsv_retired[18-NTRK]; /* Retired custom-colour HSV bytes, layout only; the first two are settings: */
            struct { uint8_t play_colour;      /* Settings DISPLAY 2 PLAY COLOUR: 0 RED, 1 GREEN (default: set in a new song, minimal_init.c), 2 BOTH LEDs (hal/fm1_input.h fm1_led_colour). */
                     uint8_t fx_note_names;    /* Settings DISPLAY 2 PUNCH FX NOTE NAMES: 0 OFF (default), 1 ON. */
                     uint8_t track_vel[NTRK]; }; };  /* Settings VEL TRACK: each track's GLOBAL2 VEL, 1 + the velocity_sensitivity form; 0 not set yet (the global value). */
    union { uint8_t quantise_length; uint8_t repeat_mode; }; /* GLOBAL2 RPT mode + DIV RATE (params.c mini_repeat_mode); former retired length-quantise byte (saved as 0: OFF). */
    uint8_t record_arp; /* RECORD ARP: 0 ON (prints ARP notes, default), 1 OFF (editable held notes). */
    _Alignas(uint32_t) union { uint8_t master_saturation; uint8_t count_in; }; /* GLO3 COUNT IN; retired TONE SAT byte. */
    union { uint8_t master_compression; uint8_t repeat_rate; }; /* GLOBAL2 FREE RATE 1..100 (0: 6 Hz); former retired COMP amount byte, which older saves hold as 0. */
    uint8_t rec_brightness; /* Format-17 tail padding: 1..11 displays 0..10; zero inherits idle brightness. */
    uint8_t play_glow; /* Format-17 tail padding: 0 defaults ON, 1 OFF (flash), 2 ON. */
    uint8_t startup_category[NTRK]; /* STARTUP ALGORITHM per track: 0 RANDOM; otherwise category ID + 1. */
    uint8_t edit_random_mode; /* HOLD EDIT RANDOMISES: 0 PARAMS (the knobs), 1 ALL (category, preset and knobs). */
    uint8_t tone_mode; /* Reserved stored byte; normalised to1. HOME always uses the DJ track filter. */
    uint8_t section_change; /* SECTION CHANGE: MINI_CHANGE_INSTANT / _BAR / _SECTION (default). */
    _Alignas(uint32_t) uint8_t master_threshold; /* COMP THRESH: dB below full scale, 0..36 (former voice-count bytes). */
    uint8_t master_ratio;        /* COMP RATIO index: 1,1.5,2,3,4,6,8,12,20 :1; 0 (1:1) with no makeup bypasses. */
    uint8_t master_makeup;       /* COMP MAKEUP 0..12 dB after the GR meter; 13..24 add SAT 1..100 % at +12 dB. */
    uint8_t comp_knob;           /* Settings COMP KNOB: 0 RATIO on the COMP page (ATTACK in Settings), 1 ATTACK. */
    union { int8_t eq_low; uint8_t vel_scope; };   /* Settings VEL: 0 GLOBAL (default: velocity_sensitivity for every track), 1 TRACK (track_vel[]); former retired TONE EQ byte. */
    union { int8_t eq_mid; uint8_t rec_locks_off; };   /* Settings RECORD P-LOCKS: 0 ON (default), 1 OFF: no step lock is written (minimal_locks.c); former retired TONE EQ byte. */
    int8_t eq_high; /* Reserved (retired TONE EQ), saved as 0 and ignored on load. */
    uint8_t preset_order; /* Former tone_spare: PRESET ORDER 0 FIXED, 1 SHUFFLE (new order each boot). */
    int16_t reverb_volume; /* Format 25: global reverb return, 0..127 = 0..100%. */
    uint8_t track_probability[NTRK]; /* Format 26: sequenced attacks only, 0..100%. */
    uint8_t mute_scope, global_mute;
    uint8_t play_mode; /* PLAY MODE 0 SONG, 1 PERFORM. */
    union { uint8_t spare_jump; uint8_t prob_global_miss; }; /* 100 - the GLOBAL PROB % (0 = 100 %, so the former free HOLD SEQ JUMP byte needs no default). */
    uint16_t master_attack, master_release; /* Milliseconds; payload format30. */
    uint8_t brk_hit[NTRK][12]; /* Format 35: BREAKS HIT swaps per track and key, 0 the kit's own, else 1 + pool hit (breaks.h). */
    /* Zero until first enabled. Selection is independent of shuffled browse order. */
    uint8_t instrument_scope, instrument_map;
    mini_patch_t instrument[MINI_SECTIONS][NTRK];
    uint16_t section_events[MINI_SECTIONS];
} mini_store_t;
/* Monotonic project/undo selector cache. Updates piggyback on existing event work;
 * configuration checks never scan the 10,000-event pool under IRQ-off. */
static uint64_t mini_voice_history[NPART][2] __attribute__((section(".pool")));
static void mini_voice_remember(const mini_event_t *e)
{
    if(e->track<NTRK && mini_is_lock(e) && e->note==P_E7) {
        int32_t raw=mini_lock_value(e);
        uint32_t value=raw<0?0u:raw>127?127u:(uint32_t)raw;
        mini_voice_history[e->track][value>>6]|=1ull<<(value&63u);
    }
}

static mini_store_t ms __attribute__((section(".pool")));
static int16_t mini_local_value(uint32_t track,uint32_t code)
{return code<P_COUNT?trk[track].p[code]:trk[track].mod[code-P_COUNT];}
static int mini_punch_sensitive(void) { return ms.punch_velocity == 2u; }
/* GLOBAL2 VEL, packed like QNT: bit 0 on, bits 1..7 depth 1..100 % with 0 meaning the default 50 %,
 * so a saved KEY VELOCITY ON (1) opens at the default and OFF (0) stays off. */
#define MINI_VEL_DEFAULT 50u
#ifndef MINI_VEL_NEW_PROJECT   /* host fixtures of unrelated features may start with VEL OFF */
#define MINI_VEL_NEW_PROJECT mini_vel_setting(1, MINI_VEL_DEFAULT)
#endif
/* Control All overlays for GLOBAL QNT / GLOBAL2 VEL and RPT: setting + 1 (0: none); ms is never written. */
static uint8_t control_all_vel, control_all_rpt;
static int16_t control_all_qnt;
/* The stored VEL of a track: its own with Settings VEL TRACK (once set), else the song's one value. */
static uint8_t mini_vel_stored(uint32_t track) { return ms.vel_scope && track < NTRK && ms.track_vel[track] ? (uint8_t)(ms.track_vel[track] - 1u) : ms.velocity_sensitivity; }
static int mini_vel_on(void) { return mini_vel_stored(song.sel) & 1u; }   /* the selected track: the keys played by hand */
static int mini_vel_any(void) { if (ms.vel_scope) for (uint32_t t = 0; t < NTRK; t++) if (mini_vel_stored(t) & 1u) return 1; return ms.velocity_sensitivity & 1u; }
static uint32_t mini_vel_level(uint8_t value) { return value >> 1 ? (uint32_t)value >> 1 : MINI_VEL_DEFAULT; }
static uint8_t mini_vel_setting(int on, uint32_t level)
{ return (uint8_t)(((level == MINI_VEL_DEFAULT ? 0u : level) << 1) | !!on); }
static inline __attribute__((always_inline)) uint32_t mini_vel_depth_of(uint32_t track) { uint8_t s = control_all_vel ? (uint8_t)(control_all_vel - 1u) : mini_vel_stored(track); return s & 1u ? mini_vel_level(s) : 0u; }
static inline __attribute__((always_inline)) uint32_t mini_vel_depth(void) { return mini_vel_depth_of(song.sel); }
/* VEL response, once per note-on: returns the level velocity and sets the track's tone pull.
 * OFF: fixed full level (127), no pull. Depth d %: level 127 - (127 - sqrt(127 v)) d / 100, so at 100 % the
 * level swing in dB is half the plain vel/127 one; tone pull (127 - v) d 20 / 12600 DJ steps below HOME TONE
 * (20 steps, about two octaves: a quarter of the open cutoff, for the softest note at 100 %). Hard notes
 * (127) sound at full level and exactly HOME TONE. The pull is per track: the latest note sets it. */
static MINI_RARE uint32_t mini_vel_note(track_t *t, uint32_t vel)   /* out of line: keeps the pinned note callers their size */
{
    uint32_t d = mini_vel_depth_of((uint32_t)(t - trk)), s = 0;
    if (!vel) return 0;
    if (!d) { t->vel_tone = 0; return 127u; }
    if (vel > 127u) vel = 127u;
    while ((s + 1u) * (s + 1u) <= 127u * vel) s++;
    t->vel_tone = (uint8_t)((127u - vel) * d * 20u / 12600u);
    return 127u - (127u - s) * d / 100u;
}
static void mini_touch_settings(void)
{
    mini_touch_enabled = mini_vel_any() || mini_punch_sensitive();
}
static uint16_t mini_head[MINI_SECTIONS][MINI_BARS];
static volatile uint8_t mini_section, mini_bar, mini_step;
static volatile int8_t mini_section_req = -1;
static uint8_t mini_section_wait_end; /* SEL queues finish the section; SEQ retains its bar boundary. */
static uint8_t mini_bar_req; /* PERFORM queued bar + 1; 0: the queued section's first enabled bar. */
static uint8_t mini_direct_pending; /* First scheduled step remains in the selected section. */
static void mini_cancel_section_request(void)
{
    mini_section_req = -1;
    mini_section_wait_end = mini_direct_pending = mini_bar_req = 0;
}
static volatile uint8_t mini_loop, mini_lo, mini_hi; /* 0 song, 2 bars */
static volatile uint8_t mini_gesture;              /* bit 0 PLAY, bit 1 SEQ */
static uint8_t mini_seq_edit, mini_edit_section, mini_mute_edit;
static uint8_t mini_clear_active, mini_rec_pending;
static uint8_t mini_rec_locks __attribute__((section(".lowram"))); /* 1 track / 3 all lock hold; even states consume releases; also gates audio-side keys. */
static volatile uint8_t mini_fx_open;
static volatile uint8_t mini_dirty, mini_full;
static volatile uint8_t mini_manual_dirty;
static uint32_t mini_project_id;
static volatile uint8_t mini_save_stop_pending;
static volatile uint32_t mini_revision;
static uint32_t mini_used, mini_extent; /* Highest occupied slot + 1; bounds live undo work. */
static uint16_t mini_free; /* First possible free slot; MINI_EVENTS means full. */
static int8_t mini_octave[NTRK];
static uint32_t mini_tick;
#include "minimal_timing.c"
static int mini_bar_enabled(uint32_t section, uint32_t bar)
{
    return bar < ms.bars[section] && !(ms.bar_off[section] & (1u << bar));
}
static uint32_t mini_first_bar(uint32_t section)
{
    for (uint32_t bar = 0; bar < MINI_BARS; bar++) if (mini_bar_enabled(section, bar)) return bar;
    return 0;
}
static void mini_history_event(uint32_t id, uint32_t track);
static void mini_history_reset(void);
static void mini_history_halve(uint32_t section);
static void mini_history_end(void);
static void mini_changed(void) { mini_dirty = mini_manual_dirty = 1; mini_revision++; }
#include "minimal_section_order.c"
/* Built with the index so bar entry never adds a dense audio-block scan.
 * Removals may safely leave a true bit until the next reindex. */
static uint16_t mini_step_mask[MINI_SECTIONS][MINI_BARS][2];
static uint8_t mini_step_mask_maybe_stale;
static void mini_step_added(uint32_t lock)
{
    mini_step_mask[mini_section][mini_bar][lock] |= (uint16_t)(1u << mini_step);
}
static int mini_step_present(uint32_t lock)
{
    return (mini_step_mask[mini_section][mini_bar][lock] >> mini_step) & 1u;
}
/* Existing links are grouped by step; within each step retain arrival order. */
#define MINI_STEP_INVALID 4095u
#define MINI_INDEX_UNORDERED 4096u
_Static_assert(MINI_SECTIONS*256u<MINI_STEP_INVALID,"cached positions leave a sentinel and order bit");
/* Full edits canonicalize within-step slot order, including unrelated live insertions. */
static uint16_t mini_step_cursor, mini_step_position = MINI_STEP_INVALID;
static int mini_index_unordered(void) { return (mini_step_position & MINI_INDEX_UNORDERED) != 0; }
static void mini_step_invalidate(void)
{mini_step_position=(uint16_t)((mini_step_position & MINI_INDEX_UNORDERED)|MINI_STEP_INVALID);}
static uint16_t mini_step_first(uint32_t section,uint32_t pos)
{
    uint32_t where=(section<<8)|pos;
    uint16_t id=mini_step_cursor;
    uint32_t previous=mini_step_position & MINI_STEP_INVALID;
    if ((previous>>4)!=(where>>4) || where<previous)
        id=mini_head[section][pos>>4];
    while(id!=MINI_NONE && ms.event[id].step<pos)id=mini_event_next(&ms.event[id]);
    mini_step_position=(uint16_t)((mini_step_position & MINI_INDEX_UNORDERED)|where);mini_step_cursor=id;
    return id;
}
static void mini_step_insert(uint32_t id,uint32_t section,uint32_t pos)
{
    uint16_t previous=MINI_NONE,current=mini_head[section][pos>>4];
    while(current!=MINI_NONE && ms.event[current].step<pos) {
        previous=current;current=mini_event_next(&ms.event[current]);
    }
    if(current!=MINI_NONE && ms.event[current].step==pos && current>id)mini_step_position|=MINI_INDEX_UNORDERED;
    mini_event_link(&ms.event[id],current);
    if(previous==MINI_NONE)mini_head[section][pos>>4]=(uint16_t)id;
    else mini_event_link(&ms.event[previous],(uint16_t)id);
    mini_step_invalidate();
}
static void mini_group_bar(uint32_t section,uint32_t bar)
{
    uint16_t head[16],tail[16];
    for(uint32_t step=0;step<16u;step++)head[step]=MINI_NONE;
    uint16_t id=mini_head[section][bar];
    while(id!=MINI_NONE) {
        uint16_t next=mini_event_next(&ms.event[id]);uint32_t step=ms.event[id].step&15u;
        if(head[step]==MINI_NONE)head[step]=id;
        else mini_event_link(&ms.event[tail[step]],id);
        tail[step]=id;id=next;
    }
    for(uint32_t step=16u;step--;)if(head[step]!=MINI_NONE) {
        mini_event_link(&ms.event[tail[step]],id);id=head[step];
    }
    mini_head[section][bar]=id;
}
static void mini_reindex_limit(uint32_t limit)
{
    uint32_t s, b, i;
    mini_step_position=MINI_STEP_INVALID;
    mini_step_mask_maybe_stale = 0;
    memset(mini_step_mask, 0, sizeof mini_step_mask);
    mini_used = mini_extent = 0;
    mini_free = (uint16_t)limit;
    for (s = 0; s < MINI_SECTIONS; s++)
        for (b = 0; b < MINI_BARS; b++) mini_head[s][b] = MINI_NONE;
    for (i = 0; i < limit; i++) {
        mini_event_t *e = &ms.event[i];
        if (!e->vel) { if (mini_free > i) mini_free = (uint16_t)i; continue; }
        if (e->section >= MINI_SECTIONS || e->track >= NTRK ||
            (mini_is_lock(e) ? e->note >= MINI_LOCK_PARAMS : e->note > 127u || (!e->gate && !(mini_timing[i] >> 8)))) {
            e->vel = 0;
            if (mini_free > i) mini_free = (uint16_t)i;
            continue;
        }
        mini_voice_remember(e);
        b = e->step / 16u;
        mini_step_mask[e->section][b][!!mini_is_lock(e)] |= (uint16_t)(1u << (e->step & 15u));
        mini_event_link(e, mini_head[e->section][b]);
        mini_head[e->section][b] = (uint16_t)i;
        mini_used++;
        mini_extent = i + 1u;
    }
    for(s=0;s<MINI_SECTIONS;s++)for(b=0;b<MINI_BARS;b++)
        if(mini_head[s][b]!=MINI_NONE)mini_group_bar(s,b);
}
static void mini_reindex(void) { mini_reindex_limit(MINI_EVENTS); }
static uint16_t mini_find_free(uint32_t start)
{
    while (start < MINI_EVENTS) {
#ifdef MINI_ALLOC_PROBE
        MINI_ALLOC_PROBE();
#endif
        if (!ms.event[start].vel) break;
        start++;
    }
    return (uint16_t)start;
}
static uint16_t mini_first_free(void)
{
    return mini_free = mini_used == MINI_EVENTS ? MINI_EVENTS : mini_find_free(mini_free);
}
static uint16_t mini_record_at(uint32_t track,uint32_t note,uint32_t vel,uint32_t positions,uint32_t start)
{
    uint32_t i;
    uint32_t strength=start&127u,raw=(start>>8)&255u;
    /* An odd sixteenth plays late by the swing: a note played on its swung position is stored straight, since
     * playback adds the swing again (it was swung twice, and at full QNT pushed to the next step). */
    if((positions&1u) && track<NTRK){uint32_t shift=mini_swing_shift(track);raw=raw>shift?raw-shift:0u;}
    uint32_t phase=mini_quantise_fraction(raw,strength);
    uint32_t where=(phase==256u?positions>>16:positions)&4095u,section=where>>8,pos=where&255u,bar=pos>>4;phase&=255u;
    if(section>=MINI_SECTIONS || track>=NTRK || !vel)return MINI_NONE;
    for (i = mini_step_first(section,pos); i != MINI_NONE && ms.event[i].step == pos; i = mini_event_next(&ms.event[i]))
        if (!mini_is_lock(&ms.event[i]) && ms.event[i].track == track && ms.event[i].step == pos && ms.event[i].note == note &&
            (strength == 100u || (mini_timing[i] & 255u) == phase)) break;
    if (i == MINI_NONE || ms.event[i].step != pos) {
        i = mini_first_free();
        if (i == MINI_EVENTS) { mini_full = 1; return MINI_NONE; }
    }
    mini_record_claim(i);
    mini_history_event(i, track);
    if (!ms.event[i].vel) {
        mini_step_insert(i,section,pos);
        mini_used++;
    }
    if (mini_extent <= i) mini_extent = i + 1u;
    ms.event[i].section = (uint8_t)section;
    ms.event[i].track = (uint8_t)track;
    ms.event[i].step = (uint8_t)pos;
    ms.event[i].note = (uint8_t)note;
    ms.event[i].vel = (uint8_t)vel;
    ms.event[i].gate = 1;
    mini_step_mask[section][bar][0]|=(uint16_t)(1u<<(pos&15u));
    mini_record_skip_mark(i,where);
    mini_timing[i] = strength == 100u ? 0 : (uint16_t)(0x100u | phase);
    if (!song.playing) ms.enabled[section] = 1;
    mini_changed();
    return (uint16_t)i;
}

static uint16_t mini_record(uint32_t track,uint32_t note,uint32_t vel)
{return mini_record_at(track,note,vel,mini_record_positions(),mini_record_start(track));}
