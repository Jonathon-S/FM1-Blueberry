/* SPDX-License-Identifier: GPL-3.0-only */
/* Settings IDs are UI-only; song fields keep their existing payload positions. */
#ifndef FM1_DIAGNOSTICS
#define FM1_DIAGNOSTICS 0   /* (core.h) */
#endif
enum { MSET_KNOB_SENS, MSET_PUNCH_VELOCITY, MSET_RANDOMISE,
       MSET_PLAY_MODE, MSET_SWITCH, MSET_MUTES, MSET_SENDS, MSET_BRIGHTNESS,
       MSET_REC_BRIGHTNESS, MSET_GLOW, MSET_SCHEME, MSET_START_PRESET,
       MSET_START_TRACK, MSET_START_CATEGORY, MSET_SHUF_SCOPE, MSET_RECORD_ARP,
       MSET_COMP_KNOB, MSET_COMP_RATIO, MSET_COMP_ATTACK, MSET_PRESET_ORDER, MSET_DELAY_GLIDE, MSET_VEL_CURVE, MSET_SHOW_LOCKS, MSET_PROB_SCOPE,
       MSET_BRK_SEQ, MSET_PLAY_COLOUR, MSET_FX_NOTES, MSET_USB_SYNC, MSET_VEL_SCOPE, MSET_REC_LOCKS };
/* Full names for the reader; the value column shows mini_setting_display_text aliases. */
static const char *const MINI_CHANGE_MODES[]={"INSTANT","END OF BAR","END OF SECTION"};
static const char *const MINI_SHUFFLE_SCOPES[]={"GLOBAL","TRACK"};
static const char *const MINI_STARTUP_MODES[]={"OFF","ON"};
static const char *const MINI_FX_SEND_MODES[]={"PRE FADER","POST FADER"};
static const char *const MINI_START_CATEGORIES[]={"RANDOM","BASS","PADS","LEAD","KEYS","KICK","ATMO","CHIP","BELL","BASIC","PERC","SNARE","KIT","HAT","CLAP"};
static const char *const MINI_RANDOM_MODES[]={"PARAMETERS","EVERYTHING"};
static const char *const MINI_SETTING_NUMBERS[]={"1","2","3","4","5","6","7","8","ALL"};   /* ALL: STARTUP TRACK only */
static const char *const MINI_BUTTON_BRIGHTNESS[]={"0 OFF","1","2","3","4","5","6","7","8","9","10 HIGH"};
static const uint16_t MINI_BUTTON_NS[]={0,100,200,350,500,700,1000,1250,2000,4000,8000};
/* Idle note-key floor while the touch probe runs (ns a frame; a lit LED ~95 us). Matched by estimate to the
 * PA10 probe's own glow on keys 34..40: one ~95 us tick every 4th frame through the pin pull-up at roughly
 * 1/20..1/50 of the drive current, about 0.5..1.2 us of full-current light a frame. Tune after a device look. */
#define MINI_KEY_FLOOR_NS 500u
static const struct {const char *name;uint8_t *value;uint8_t first,count;const char *const *choices;} MINI_SETTINGS[]={
    {"KNOB SENSITIVITY",&ms.knob_sensitivity,1,5,MINI_SETTING_NUMBERS},
    {"PUNCH FX PRESSURE",&ms.punch_velocity,1,2,MINI_STARTUP_MODES},
    {"HOLD EDIT RANDOMISES",&ms.edit_random_mode,0,2,MINI_RANDOM_MODES},
    {"PLAY MODE",&ms.play_mode,0,2,(const char *const[]){"SONG","PERFORM"}},
    {"SECTION CHANGE",&ms.section_change,MINI_CHANGE_INSTANT,3,MINI_CHANGE_MODES},
    {"MUTE",&ms.mute_scope,0,2,(const char *const[]){"GLOBAL","SECTION"}},
    {"FX SEND",&ms.fx_send_post,0,2,MINI_FX_SEND_MODES},
    {"BUTTON BRIGHTNESS",&ms.button_brightness,1,11,MINI_BUTTON_BRIGHTNESS},
    {"REC BRIGHTNESS",&ms.rec_brightness,1,11,MINI_BUTTON_BRIGHTNESS},
    {"TEMPO GLOW",&ms.play_glow,1,2,MINI_STARTUP_MODES},
    {"COLOUR SCHEME",&ms.colour_scheme,1,35,0},
    /* STARTUP: power-on sounds of an empty song (minimal_init.c). PRESET counts per ALGORITHM: mini_setting_count. */
    {"PRESET",&ms.startup_preset[0],0,1,0},
    {"TRACK",&mini_startup_track,0,NTRK+1,MINI_SETTING_NUMBERS},
    {"ALGORITHM",&ms.startup_category[0],0,MINI_CATEGORIES+1,MINI_START_CATEGORIES},
    {"SHUFFLE",&ms.shuffle_scope,0,2,MINI_SHUFFLE_SCOPES},
    /* ON records the arpeggiator notes; OFF records held notes for editable replay. */
    {"RECORD ARP",&ms.record_arp,0,2,(const char *const[]){"OFF","ON"}},   /* shown reversed: stored 0 = ON */
    /* COMP KNOB chooses RATIO or ATTACK for SEL2 COMP K2; the other one is edited here. */
    {"COMP KNOB",&ms.comp_knob,0,2,(const char *const[]){"RATIO","ATTACK"}},
    {"COMP RATIO",&ms.master_ratio,0,9,MINI_COMP_RATIO_NAMES},
    {"COMP ATTACK",0,1,100,0},   /* uint16 ms.master_attack: see mini_setting_value */
    {"PRESET ORDER",&ms.preset_order,0,2,(const char *const[]){"FIXED","RANDOM"}},
    /* FADE crossfades to the new delay TIME; PITCH glides the tap like a tape delay. */
    {"DELAY TIME CHANGE",&ms.delay_glide,0,2,(const char *const[]){"FADE","PITCH"}},
    /* Panel-key force before GLOBAL2 VEL; stored 0xC0 LIGHT / 0 NORMAL / 0xC2 HEAVY (mini_setting_value). */
    {"VEL CURVE",0,0,3,(const char *const[]){"LIGHT","NORMAL","HEAVY"}},
    /* OFF: knobs keep the track's base values while step locks play. */
    {"KNOBS SHOW P-LOCKS",&ms.locks_hidden,0,2,(const char *const[]){"OFF","ON"}},   /* shown reversed: stored 0 = ON */
    /* GLOBAL: GLOBAL2 PROB is one chance for every track; TRACK (default): each track's own, kept while GLOBAL is on. */
    {"PROB",&ms.prob_scope,0,2,MINI_SHUFFLE_SCOPES},   /* shown reversed: stored 0 = TRACK */
    /* SEQUENCER 2. KIT SEQ (OFF / LANES / SHARED), off by default, is read by breaks_keyseq.c (ms.beta_brk_seq). */
    {"KIT SEQ",&ms.beta_brk_seq,0,3,(const char *const[]){"OFF","LANES","SHARED"}},
    /* PLAY has a red and a green LED (hal/fm1_input.h); BOTH lights the two together. Every PLAY state follows. */
    {"PLAY COLOUR",&ms.play_colour,0,3,(const char *const[]){"RED","GREEN","BOTH"}},
    /* ON: the punch FX overlay shows each effect's white-key letter beside its name (minimal_punch_ui.c). */
    {"PUNCH FX NOTE NAMES",&ms.fx_note_names,0,2,MINI_STARTUP_MODES},
    /* PLAYBACK: two FM-1s on a USB-C cable share tempo, PLAY and STOP (usb_sync.c). RAM only: boots OFF. */
    {"USB SYNC",&usync_mode,0,3,(const char *const[]){"OFF","SEND","FOLLOW"}},
    /* GLOBAL (default): GLOBAL2 VEL is one value for every track; TRACK: each track's own (ms.track_vel), first taken
     * from the global value, which is kept. */
    {"VEL",&ms.vel_scope,0,2,MINI_SHUFFLE_SCOPES},
    /* OFF: knob turns (and MIDI CC, ARP, REPEAT rate) while recording change the sound but write no step locks;
     * notes still record and existing locks still play. */
    {"RECORD P-LOCKS",&ms.rec_locks_off,0,2,(const char *const[]){"OFF","ON"}}   /* shown reversed: stored 0 = ON */
};
static const struct {const char *name;uint8_t setting[4];} MINI_SETTING_PAGES[]={
    {"CONTROLS",{MSET_KNOB_SENS,MSET_VEL_CURVE,MSET_PUNCH_VELOCITY,MSET_RANDOMISE}},
    {"PLAYBACK",{MSET_PLAY_MODE,MSET_SWITCH,MSET_MUTES,MSET_USB_SYNC}},   /* SONG hides SECTION CHANGE: MUTE and USB SYNC move up (mini_setting_at) */
    {"SEQUENCER 1",{MSET_RECORD_ARP,MSET_SHUF_SCOPE,MSET_PROB_SCOPE,MSET_VEL_SCOPE}},   /* the three scopes together */
    {"SEQUENCER 2",{MSET_BRK_SEQ,MSET_REC_LOCKS,255,255}},
    {"SOUND",{MSET_SENDS,MSET_DELAY_GLIDE,MSET_COMP_KNOB,MSET_COMP_RATIO}},   /* row 4 shows RATIO or ATTACK: mini_setting_at */
    {"STARTUP",{MSET_START_TRACK,MSET_START_CATEGORY,MSET_START_PRESET,MSET_PRESET_ORDER}},
    {"DISPLAY 1",{MSET_BRIGHTNESS,MSET_REC_BRIGHTNESS,MSET_GLOW,MSET_SCHEME}},
    {"DISPLAY 2",{MSET_PLAY_COLOUR,MSET_FX_NOTES,MSET_SHOW_LOCKS,255}}
#if FM1_DIAGNOSTICS   /* archived (docs/diagnostics-archive.md): the POLY TEST page, last when built in */
    ,{"DIAGNOSTICS",{255,255,255,255}}
#endif
};
#define MINI_GRAND_DIAGNOSTIC_PAGE 8u   /* one past the last page unless FM1_DIAGNOSTICS builds it */
#define MINI_GRAND_PAGE(page) (FM1_DIAGNOSTICS && (page)==MINI_GRAND_DIAGNOSTIC_PAGE)
/* The setting a page row edits (255: hidden). The SOUND page's fourth row is whichever COMP control
 * is not on the SEL2 COMP page. SECTION CHANGE times PERFORM jumps only, so SONG mode hides it. STARTUP PRESET and
 * PRESET ORDER mean nothing while the shown ALGORITHM is RANDOM: hidden then (MIXED, on TRACK ALL, shows them). */
static uint8_t mini_startup_value(uint32_t index);
static uint32_t mini_setting_at(uint32_t page,uint32_t row)
{
    uint32_t index=255u;
    for(uint32_t i=0,shown=0;i<4u;i++) {
        uint32_t candidate=MINI_SETTING_PAGES[page].setting[i];
        if(candidate==MSET_SWITCH && !ms.play_mode)continue;   /* hidden: the rows below move up */
        if((candidate==MSET_START_PRESET || candidate==MSET_PRESET_ORDER) && !mini_startup_value(MSET_START_CATEGORY))continue;
        if(shown++==row){index=candidate;break;}
    }
    return index==MSET_COMP_RATIO && !ms.comp_knob ? MSET_COMP_ATTACK : index;
}
/* STARTUP rows. TRACK NTRK is ALL: ALGORITHM/PRESET then edit every track, showing MIXED (255) while they differ. */
#define MINI_STARTUP_MIXED 255u
static uint8_t mini_startup_value(uint32_t index)
{
    const uint8_t *v=index==MSET_START_CATEGORY?ms.startup_category:ms.startup_preset;
    if(mini_startup_track<NTRK)return v[mini_startup_track];
    for(uint32_t t=1;t<NTRK;t++)if(v[t]!=v[0] || ms.startup_category[t]!=ms.startup_category[0])return MINI_STARTUP_MIXED;
    return v[0];
}
/* Choices a row offers: PRESET is RANDOM plus the presets of its ALGORITHM (RANDOM alone for RANDOM or MIXED). */
static uint32_t mini_setting_count(uint32_t index)
{
    if(index!=MSET_START_PRESET)return MINI_SETTINGS[index].count;
    uint32_t category=mini_startup_value(MSET_START_CATEGORY);
    return category && category!=MINI_STARTUP_MIXED?1u+mini_preset_count(category-1u):1u;
}
/* A STARTUP ALGORITHM or PRESET turn; from MIXED it starts at RANDOM. A new ALGORITHM resets PRESET to RANDOM.
 * Returns whether anything changed. */
static int mini_startup_turn(uint32_t index,int32_t delta)
{
    uint32_t value=mini_startup_value(index),from=value==MINI_STARTUP_MIXED?0u:value;
    uint8_t next=(uint8_t)clamp((int32_t)from+delta,0,(int32_t)mini_setting_count(index)-1);
    if(index==MSET_START_CATEGORY) {   /* ALGORITHM steps alphabetically; the stored value stays category + 1 */
        uint32_t rank=from?1u+mini_category_rank(from-1u):0u;
        rank=(uint32_t)clamp((int32_t)rank+delta,0,(int32_t)MINI_CATEGORIES);
        next=(uint8_t)(rank?1u+MINI_CATEGORY_ORDER[rank-1u]:0u);
    }
    if(next==value)return 0;
    for(uint32_t t=0;t<NTRK;t++) {
        if(mini_startup_track<NTRK && t!=mini_startup_track)continue;
        if(index==MSET_START_PRESET)ms.startup_preset[t]=next;
        else if(ms.startup_category[t]!=next){ms.startup_category[t]=next;ms.startup_preset[t]=0;}
    }
    return 1;
}
/* Power-on sounds follow the STARTUP rows only in an empty song: no note events on any track in any
 * section (parameter locks alone do not count). Set by mini_init_mode for its sound loop. */
static uint8_t mini_startup_random;
static int mini_song_empty(void)
{
    for(uint32_t i=0;i<MINI_EVENTS;i++)if(ms.event[i].vel && !mini_is_lock(&ms.event[i]))return 0;
    return 1;
}
/* ON/OFF rows list OFF first; these two store 0 = ON, so their knob position is the reverse. */
static int mini_setting_reversed(uint32_t index){return index==MSET_RECORD_ARP || index==MSET_SHOW_LOCKS || index==MSET_PROB_SCOPE || index==MSET_REC_LOCKS;}
static uint8_t mini_setting_value(uint32_t index)
{
    if(mini_setting_reversed(index))return (uint8_t)(1u-*MINI_SETTINGS[index].value);
    if(index==MSET_COMP_ATTACK)return (uint8_t)clamp(ms.master_attack,1,100);
    if(index==MSET_VEL_CURVE)return ms.vel_curve==MINI_VEL_CURVE_LIGHT?0u:ms.vel_curve==MINI_VEL_CURVE_HEAVY?2u:1u;
    if(index==MSET_START_CATEGORY || index==MSET_START_PRESET)return mini_startup_value(index);
    return *MINI_SETTINGS[index].value;
}
static const char *mini_setting_name(uint32_t index,char label[24])
{
    (void)label;
    return MINI_SETTINGS[index].name;
}
/* One geometry for every preference row; retain the native 10x20 font. */
enum { MINI_SETTING_LEFT=8, MINI_SETTING_RIGHT=232, MINI_SETTING_VALUE_W=80,
       MINI_SETTING_GAP=4, MINI_SETTING_VALUE_X=MINI_SETTING_RIGHT-MINI_SETTING_VALUE_W,
       MINI_SETTING_LABEL_W=MINI_SETTING_VALUE_X-MINI_SETTING_GAP-MINI_SETTING_LEFT };
static const char *mini_setting_text(uint32_t index,char text[32])
{
    uint32_t value=mini_setting_value(index);
    if(index==MSET_SCHEME){fmt_int(text,(int32_t)value);return text;}
    if(index==MSET_COMP_ATTACK){fmt_int(text,(int32_t)value);str_cpy(text+str_len(text)," MS",32-str_len(text));return text;}
    if((index==MSET_START_CATEGORY || index==MSET_START_PRESET) && value==MINI_STARTUP_MIXED)return "MIXED";
    if(index==MSET_START_PRESET) {
        uint32_t category=mini_startup_value(MSET_START_CATEGORY)-1u;
        return value?mini_ref_name(mini_preset_fixed_at(category,value-1u)):"RANDOM";
    }
    return MINI_SETTINGS[index].choices[value-MINI_SETTINGS[index].first];
}
static int mini_setting_visible(uint32_t page){(void)page;return 1;}
/* Display aliases only: reader announcements keep the complete option names. */
static const char *mini_setting_display_text(uint32_t index,char text[32])
{
    static const char *const changes[]={"INSTANT","BAR END","SEC END"};
    static const char *const sends[]={"PRE FDR","POST FDR"};
    static const char *const randomise[]={"PARAMS","ALL"};
    uint32_t choice=mini_setting_value(index)-MINI_SETTINGS[index].first;
    switch(index) {
    case MSET_SWITCH: return changes[choice];
    case MSET_SENDS: return sends[choice];
    case MSET_RANDOMISE: return randomise[choice];
    case MSET_START_PRESET: str_cpy(text,mini_setting_text(index,text),9);return text;   /* the 8-character value column; the reader says it all */
    default: return mini_setting_text(index,text);
    }
}
