/* SPDX-License-Identifier: GPL-3.0-only */
/* Page buttons cycle their group; SELECT scrolls Settings, selects individual tracks on SEL and elsewhere. */
enum { MP_HOME, MP_AMP, MP_FX, MP_REVERB, MP_DELAY, MP_CHORUS, MP_MODULATION, MP_FILTER_MOD,
       MP_SOUND1, MP_GLOBAL, MP_SEQ, MP_SEL, MP_SAVE, MP_SETTINGS, MP_SCOPES, MP_ARP, MP_CRUSH, MP_VOICE, MP_WAVES, MP_FILTER_ENV=19, MP_GLOBAL2, MP_MASTER, MP_HOME2, MP_GLOBAL3, MP_COUNT };
static const struct { const char *name, *number; } MINI_PAGES[MP_COUNT] = {
    {"HM1", "1/2"}, {"AMPENV", "1/2"},
    {"SENDS", "1/5"}, {"REVERB", "2/5"}, {"DELAY", "3/5"}, {"CHORUS", "4/5"},
    {"LFO", "1/2"}, {"FLT", "2/2"}, {"SND", "1/2"},
    {"GLOBAL", "1/3"}, {"SEQ", "1/1"}, {"MUTE", "1/2"}, {"PROJECT", "1/1"}, {"SETUP", "1/1"},
    {"SCOPES", "1/1"}, {"ARP", "1/1"}, {"BIT", "5/5"}, {"VOICE", "2/2"},
    {"ED1","1/2"}, [MP_FILTER_ENV] = {"FLTENV", "2/2"}, {"GLOBAL", "2/3"}, {"COMP", "2/2"}, {"HM2", "2/2"}, {"GLOBAL", "3/3"}
};
/* SEL2 COMP shows the master scope and the IN/GR bar. */
static int mini_master_page(uint32_t page) { return page == MP_MASTER; }
static const char *const MINI_COMP_RATIO_NAMES[9] = {"1:1","1.5:1","2:1","3:1","4:1","6:1","8:1","12:1","20:1"};
/* MAKEUP 0..12 dB, then SAT 1..100 % at +12 dB (mini_master_sat_percent). */
static const char *const MINI_MAKEUP_NAMES[25] = {"0dB","+1dB","+2dB","+3dB","+4dB","+5dB","+6dB","+7dB","+8dB","+9dB",
    "+10dB","+11dB","+12dB","1%","10%","19%","28%","37%","46%","55%","64%","73%","82%","91%","100%"};
/* Native-pixel anchors: tracks30, controls60; compact scope60..101; bottom grid stays fixed. */
#define MINI_TRACK_W 30u
#define MINI_CONTROL_W 60u
#define MINI_HEADER_Y 36u
#define MINI_FONT_M_INK_BOTTOM 18u
#define MINI_TITLE_Y 8u
#define MINI_TITLE_INK_BOTTOM (MINI_TITLE_Y + MINI_FONT_M_INK_BOTTOM)
#define MINI_TITLE_META_Y (MINI_TITLE_INK_BOTTOM - 15u)
#define MINI_SECTION_Y 172u
#define MINI_BAR_Y 208u
#define MINI_BAR_PITCH 12u
#define MINI_STEP_Y 232u
#define MINI_KNOB_TOP 104u
#define MINI_KNOB_VALUE_Y 10u
#define MINI_KNOB_LABEL_Y 44u
/* FONT_M capitals end on ink row18; tile padding does not define alignment. */
#define MINI_KNOB_LABEL_INK_BOTTOM MINI_FONT_M_INK_BOTTOM
#define MINI_METER_TOP 40u
static uint32_t mini_font_ink_bottom(const felucca_font_t *font)
{
    return font == &FONT_M ? MINI_FONT_M_INK_BOTTOM : font == &FONT_C ? 15u : 11u;
}
static int mini_track_scope_page(uint32_t page)
{
    switch (page) {
    case MP_HOME: case MP_HOME2: case MP_AMP: case MP_FILTER_ENV:
    case MP_FX: case MP_REVERB: case MP_DELAY: case MP_CHORUS: case MP_CRUSH:
    case MP_MODULATION: case MP_FILTER_MOD: case MP_SOUND1: case MP_VOICE: case MP_WAVES:
    case MP_GLOBAL: case MP_GLOBAL2: case MP_GLOBAL3: case MP_ARP: return 1;
    default: return 0;
    }
}
#include "minimal_controls.c"
static int32_t mini_wrap(int32_t v, int32_t n) { v %= n; return v < 0 ? v + n : v; }

static struct { uint8_t page, home, force; uint32_t msg_until; char msg[28]; } ui;
/* EDIT is ED1 (waves) + VOICE with wave endpoints, SND + VOICE without (DRUM, ATMO). */
static int mini_edit_single(void){return dd_edit_pages(dd_selected(TSEL->eng_req,(uint32_t)TSEL->p[P_E7]))==1u;}   /* HAT: one EDIT page */
static const char *mini_page_number(void) { return ui.page==MP_SOUND1 && mini_edit_single() ? "1/1" : MINI_PAGES[ui.page].number; }
static uint32_t mini_edit_page(uint32_t page)
{
    if(page==MP_VOICE && mini_edit_single())return MP_SOUND1;
    int waves=wt_param_enabled(TSEL->eng_req,(uint32_t)TSEL->p[P_E7],P_WAVE_A);
    return page==MP_WAVES && !waves?MP_SOUND1:page==MP_SOUND1 && waves?MP_WAVES:page;
}

static uint32_t mini_buttons_prev, mini_draw_revision, mini_draw_tick = 0xFFFFFFFFu;
static uint32_t mini_draw_ms;
static uint8_t mini_position_invalid = 1, mini_track_invalid = 1;
static uint8_t mini_draw_page = MP_COUNT;
static uint8_t mini_settings_frame_invalid = 1;
static uint8_t mini_fx_page = MP_FX, mini_lfo_page = MP_MODULATION;
static int mini_is_fx_page(uint32_t page) { return (page >= MP_FX && page <= MP_CHORUS) || page == MP_CRUSH; }
static uint32_t mini_fx_next(uint32_t page)
{
    return page == MP_CRUSH ? MP_FX : page == MP_CHORUS ? MP_CRUSH : page + 1u;
}
static uint8_t mini_save_failed, mini_metro_edit, mini_quantise_edit;
static uint8_t mini_history_gesture, mini_home_cycle;
static uint8_t mini_setting, mini_seq_was_edit, mini_meter_bank, mini_startup_track;
/* Held SEQ: past MINI_SEQ_HOLD_MS (or once it acted) the section overlay covers every page. */
#define MINI_SEQ_HOLD_MS 350u
static uint32_t mini_seq_since;
static uint8_t mini_seq_armed, mini_seq_hold_drawn;
static int8_t mini_knob_remainder[4];
static uint32_t mini_metro_since, mini_quantise_since;
#include "minimal_settings_controls.h"
static int mini_grand_exit_ready(void);
static uint32_t mini_setting_step(int32_t delta)
{
    if(!mini_grand_exit_ready())return mini_setting;
    uint32_t page=mini_setting;
    int32_t direction=delta<0?-1:1;
    for(uint32_t n=0;n<(uint32_t)(delta<0?-delta:delta);n++)
        do { page=(uint32_t)mini_wrap((int32_t)page+direction,NELEM(MINI_SETTING_PAGES)); }
        while(!mini_setting_visible(page));
    return page;
}
static const uint8_t TRK_DEF[NPART][2] = {{3,0},{0,0},{1,0},{4,0},{2,0},{3,0},{5,0},{4,0}};
static uint32_t trk_def_engine(uint32_t i) { return TRK_DEF[i % NPART][0]; }
static void ui_say(const char *a, const char *b)
{
    str_cpy(ui.msg, a, sizeof ui.msg);
    str_cpy(ui.msg + str_len(ui.msg), b, sizeof ui.msg - str_len(ui.msg));
    ui.msg_until = fm1_ms + 2000u;
    ui.force = 1;
}
static void ui_message(const char *s) { ui_say(s, ""); }
#if FM1_DIAGNOSTICS
#include "minimal_grand_diagnostic_ui.c"
#else   /* archived: no page, nothing counts (grand_diag.active stays 0) */
static int mini_grand_exit_ready(void) {return 1;}
static void mini_grand_sync(void) {}
static void mini_grand_knob(uint32_t knob,int32_t delta) {(void)knob;(void)delta;}
static void mini_grand_draw(const char *number,int frame) {(void)number;(void)frame;}
#endif
static void mini_page(uint32_t page)
{
    if(page>=MP_COUNT || !MINI_PAGES[page].name)page=MP_HOME;
    page=mini_edit_page(page);
    if(page!=MP_SETTINGS && !mini_grand_exit_ready())return;
    memset(mini_knob_remainder, 0, sizeof mini_knob_remainder);
    if (page != MP_SEQ || ui.page != MP_SEQ) { mini_action = MA_TOGGLE; mini_edit_reset(); mini_move_reset(); }
    if (page == MP_SEQ && ui.page != MP_SEQ) mini_edit_section = mini_section;
    mini_seq_edit = page == MP_SEQ;
    if (page == MP_SEL && ui.page != MP_SEL) mini_meter_bank = song.sel < 4u ? 0u : 4u;
    mini_mute_edit = page == MP_SEL;
    if(page!=ui.page){mini_master_input_peak=0;mini_master_gr=0;}
    mini_master_scope_open = page == MP_MASTER;
    if (page == MP_GLOBAL || page == MP_GLOBAL2 || page == MP_SETTINGS) mini_metro_edit = mini_quantise_edit = 0;
    ui.page = (uint8_t)page;
    mini_grand_sync();
    ui.home = page == MP_HOME || page == MP_HOME2;
    if(page==MP_SAVE)control_all_release();
    ui.force = 1;
}
static void go_home(void) { mini_page(MP_HOME); }
#include "minimal_projects.h"
#include "minimal_projects_ui.c"
static void layers_init(void) {} /* Retains the hardware calibration entry point. */
/* Factory presets author vibrato as a linear depth; the knob is cubic (minimal_mod.c).
 * Return the position whose cubic depth is nearest, so preset vibrato is unchanged. */
static int16_t mini_vib_position(int32_t linear)
{
    int32_t target=linear*127*127,p=0;
    while(p<127 && (p+1)*(p+1)*(p+1)<=target)p++;
    if(p<127 && (p+1)*(p+1)*(p+1)-target<target-p*p*p)p++;
    return (int16_t)p;
}
static void track_defaults_steps(track_t *t)
{
    memset(t->step, 0, sizeof t->step);
}
static void track_defaults(track_t *t)
{
    uint32_t i;
    memset(t, 0, sizeof *t);
    for (i = 0; i < P_COUNT; i++) t->p[i] = TP[i].def;
    track_defaults_steps(t);
}
static uint32_t mini_factory_voice(uint32_t engine,uint32_t preset)
{
    return engine==ENGI_BASS?V_MONO:mini_preset_def(engine,preset)->mono?V_LEGATO:V_POLY;
}
/* The ENV DEC / REL position whose per-tick coefficient (Q16) is nearest k. */
static uint32_t mini_env_step(uint32_t k)
{
    uint32_t best=0,error=~0u;
    for(uint32_t i=0;i<128u;i++){uint32_t d=ENV_EXP[i]>k?ENV_EXP[i]-k:k-ENV_EXP[i];if(d<error){error=d;best=i;}}
    return best;
}
static void apply_preset_to(track_t *t, uint32_t pi)
{
    const engine_t *e = ENGINES[t->eng_req];
    uint32_t total=a_preset_count(t->eng_req);pi%=total;   /* the generated bank, then any glass voices */
    const wt_glass_t *glass=t->eng_req==WT_GLASS_ENGINE && pi>=e->npresets?&WT_GLASS[pi-e->npresets]:0;
    uint32_t request=0,selector=mini_preset_selector(t->eng_req,pi);
    uint32_t max=voice_max_for(t->eng_req,selector);if(request>max)request=max;
    if(!mini_voice_accept((uint32_t)(t-trk),t->eng_req,selector,request,mini_factory_voice(t->eng_req,pi),0))return;
    voice_requests[t-trk]=(int16_t)request;
    t->user=0;
    mini_locks_release_track((uint32_t)(t - trk));
    int16_t level = t->p[P_LEVEL], pan = t->p[P_PAN], mute = t->p[P_MUTE], tone = t->p[P_TFLT], duck = t->p[P_PRIO];
    uint32_t i;
    sound_change(t);
    memset(ms.brk_hit[t-trk],0,sizeof ms.brk_hit[0]);   /* BREAKS: a new sound drops the HIT swaps */

    panic_req |= (uint8_t)(1u << (t - trk));
    for (i = 0; i < P_E0; i++) t->p[i] = TP[i].def;
    t->p[P_ANALOG]=0;
    t->p[P_LEVEL] = level; t->p[P_PAN] = pan; t->p[P_MUTE] = mute;
    t->p[P_TFLT] = tone; t->p[P_PRIO] = duck;
    for (i = 0; i < 8u; i++) t->p[P_E0 + i] = e->edit[i].def;
    if (e->npresets) {
        const preset_t *p = mini_preset_def(t->eng_req,pi);
        t->preset = (uint8_t)pi;
        for(i=0;i<MOD_COUNT;i++) t->mod[i]=glass?glass->mod[i]:A_PRESET_MOD[a_source_category(t->eng_req)][a_source_preset(t->eng_req,pi)][i];
        t->mod[MOD_VIB_DEPTH]=mini_vib_position(t->mod[MOD_VIB_DEPTH]);
        for (i=0;i<8u;i++) t->p[P_E0+i]=p->e[i];
        if(glass){t->p[P_E7]=(int16_t)selector;t->p[P_E2]=t->p[P_E4]=t->p[P_E6]=64;}   /* RATI SWEL BEAT as authored */
        for (i=0;i<4u;i++) t->p[P_ATK+i]=p->env[i];
        t->p[P_ED_FX]=glass?0:preset_trim(t->eng_req,pi);
        t->p[P_GLIDE]=glass?0:A_PRESET_GLIDE[a_source_category(t->eng_req)][a_source_preset(t->eng_req,pi)];
        t->p[P_DIST]=p->fx[0] ? p->fx[0]-1 : 0;
        for(i=0;i<3;i++)t->p[P_CHOR+i]=p->fx[i+1] ? p->fx[i+1]-1 : 0;
        t->p[P_AON]=!a_is_percussion(t->eng_req);
        t->p[P_VOICE]=(int16_t)mini_factory_voice(t->eng_req,pi);
        preset_extras(t->p,p);
        for(i=0;i<4;i++)t->p[P_AMODE+i]=p->arp[i]?p->arp[i]-1:TP[P_AMODE+i].def;
    }
    if(pi<NELEM(WT_CATALOGUE_RANGES[0]))wt_catalogue_apply(t,t->eng_req,pi);   /* the catalogue covers the generated banks; extra presets have none */
    if(t->eng_req==ENGI_PERC || t->eng_req==ENGI_METAL) {
        /* DEC starts at the recipe's own decay: the same curve once AENV takes over. */
        t->p[P_DEC]=(int16_t)mini_env_step(65536u-2u*wt_patch_for(t->eng_req,(uint32_t)t->p[P_E7])->decay);
    } else if(!a_is_percussion(t->eng_req)) {
        /* Every melodic preset loads with AENV off (the first of each bank stored a flat ADSR with AENV on, so KEYS
         * PLUCK held instead of plucking): the sound plays the recipe's own envelope. Show it on ATK/DEC/SUS/REL, so the first
         * turn of one of them (which switches AENV on) continues from the same envelope. A one-shot rings
         * out past the key: its release is its decay. */
        const wt_patch_t *w=wt_patch_for(t->eng_req,(uint32_t)t->p[P_E7]);
        t->p[P_AON]=0;
        uint32_t attack=w->attack>32767u?32767u:w->attack,best=0,error=~0u;
        for(i=0;i<128u;i++){uint32_t k=ENV_LIN[i]>>9,d=k>attack?k-attack:attack-k;if(d<error){error=d;best=i;}}
        t->p[P_ATK]=(int16_t)best;
        t->p[P_DEC]=(int16_t)mini_env_step(65536u-2u*w->decay);
        t->p[P_SUS]=(int16_t)clamp((w->sustain+128)>>8,0,127);
        t->p[P_REL]=(int16_t)mini_env_step(65536u-2u*(w->oneshot?w->decay:w->release));
    }
    /* GLIDE: the knob covers 10 ms .. 1.8 s (voice.c glide_index); authored values are TIME indices. */
    if(!dd_selected(t->eng_req,(uint32_t)t->p[P_E7]) && t->p[P_GLIDE])t->p[P_GLIDE]=(int16_t)clamp(((t->p[P_GLIDE]-32)*127+36)/72,1,127);
    if(t->eng_req==ENGI_BASS)t->p[P_VOICE]=V_MONO;
    if(t->eng_req!=ENGI_DRUM)t->p[P_E5]=(int16_t)(64+WT_DRIFT_FORMER[wt_drift_value(t->p[P_E5])-64]);   /* the authored depth on the current DRIFT scale */
    if(t->eng_req==5u)t->p[P_E5]=64;   /* ATMO: KEY 0, every factory bed as authored */
    t->p[P_E1]=brk_track_kit(t)?0:64;t->p[P_MOVE_RATE]=64;   /* BREAKS: no HIT lock */
    t->p[P_MOVE_DEPTH]=0;t->p[P_WAVE_A]=t->p[P_WAVE_B]=0;
    if(dd_selected(t->eng_req,(uint32_t)t->p[P_E7]))t->p[P_E2]=0;   /* DRIFT off */
    if(dd_selected(t->eng_req,(uint32_t)t->p[P_E7])) {
        for(i=0;i<7;i++){uint32_t kind=dd_selected(t->eng_req,(uint32_t)t->p[P_E7]);t->p[dd_parameter_code(kind,i)]=DD_CONTROLS[kind-1u][i].def;}
        if(dd_selected(t->eng_req,(uint32_t)t->p[P_E7])==DD_HAT)t->p[P_E0]=DD_HAT_TONE; /* HOME TONE right of centre: a gentle high-pass */
    }
    /* CUT is absolute: the preset's own filter is CUT (an authored CUT moves from there). */
    {int32_t rest=wt_rest_cut(t->eng_req,(uint32_t)t->p[P_E7]);if(rest>127)rest=127;t->p[P_FCUT]=(int16_t)clamp(t->p[P_FCUT]+rest-127,0,127);}
    if(voice_requests[t-trk]>(int16_t)voice_instrument_max(t))voice_requests[t-trk]=(int16_t)voice_instrument_max(t);
    ui.force = 1;
}
static uint32_t mini_preset_index(const track_t *t){return t->preset;}
static uint32_t mini_track_ref(const track_t *t){return MINI_REF(t->eng_req,t->preset);}
/* A preset from a category's list (a ref): the track takes that preset's engine first. force: as a category change,
 * which always re-admits and releases the track, even on the same engine. */
static void mini_apply_ref(track_t *t,uint32_t ref,int force)
{
    uint32_t e=MINI_REF_ENGINE(ref),pi=MINI_REF_PRESET(ref);
    if(force || e!=t->eng_req) {
        uint32_t selector=mini_preset_selector(e,pi),request=0;
        uint32_t max=voice_max_for(e,selector);if(request>max)request=max;
        if(!mini_voice_accept((uint32_t)(t-trk),e,selector,request,mini_factory_voice(e,pi),0))return;
        mini_locks_release_track((uint32_t)(t - trk));
        sound_change(t);
        t->eng_req = (uint8_t)e;
    }
    apply_preset_to(t, pi);
}
static void apply_preset_selected(track_t *t,uint32_t ref){mini_apply_ref(t,ref,0);}
/* A category's first preset (in the current PRESET ORDER): the ALGORITHM knob, STARTUP and RANDOM. */
static void mini_set_category(track_t *t, uint32_t category){mini_apply_ref(t,mini_preset_at(category%MINI_CATEGORIES,0),1);}
/* An engine's first preset: its category's first when that plays on this engine, else its own first. */
static void set_engine_of(track_t *t, uint32_t e)
{
    e%=NENGINES;uint32_t ref=mini_preset_at(e,0);
    mini_apply_ref(t,MINI_REF_ENGINE(ref)==e?ref:MINI_REF(e,0u),1);
}
static const char *mini_preset_name(const track_t *t)
{
    int slot=mini_user_track_slot(t);if(slot>=0)return mini_user_labels[slot].name;
    return mini_preset_def(t->eng_req,mini_preset_index(t))->name;
}
/* A negative id encodes a global parameter; 255 is an unused knob. */
static int32_t mini_param_id(uint32_t slot)
{
    static const uint8_t AMP[4] = {P_ATK,P_DEC,P_SUS,P_REL};
    static const uint8_t VOICE[4] = {P_VOICE,P_GLIDE,255,255};
    static const uint8_t SENDS[4] = {P_REV,P_DLY,P_CHOR,P_IMIX};   /* BIT = CRUSH MIX; DRIVE lives on HOME K3 only */
    static const int16_t REV[4] = {-G_RSIZE-1,-G_RDAMP-1,-G_FILT-1,-G_RVOL-1};
    static const int16_t DLY[4] = {-G_DTIME-1,-G_DFDBK-1,-G_DCOLOR-1,-G_DMIX-1};
    static const int16_t CHO[4] = {-G_CRATE-1,-G_CDEPTH-1,255,P_CHOR};   /* K4 MIX: the track's chorus send (FX page CHOR), as CRUSH K4 */
    switch (ui.page) {
    case MP_HOME: return MINI_HOME[slot];
    case MP_HOME2: return slot==0u?P_TRANS:slot==1u?P_PAN:slot==2u?(dd_selected(TSEL->eng_req,(uint32_t)TSEL->p[P_E7])?P_E2:P_E5):slot==3u && wt_param_enabled(TSEL->eng_req,(uint32_t)TSEL->p[P_E7],P_ANALOG) && !wt_param_hidden(TSEL->eng_req,(uint32_t)TSEL->p[P_E7],P_ANALOG)?P_ANALOG:255;
    case MP_ARP: return slot < 3u ? P_ARATE + slot : P_AORDER;
    case MP_CRUSH: return slot < 3u ? P_IA + slot : P_IMIX;
    case MP_AMP: {
        /* Fixed slots ATK/DEC/SUS/REL; drums are attack-decay one-shots (K3/K4 blank). */
        return slot<2u || !a_is_percussion(TSEL->eng_req)?AMP[slot]:255;
    }
    case MP_FX: return SENDS[slot];
    case MP_REVERB: return REV[slot];
    case MP_DELAY: return DLY[slot];
    case MP_CHORUS: return CHO[slot];
    case MP_MODULATION: return P_COUNT + slot;
    case MP_FILTER_MOD: return slot < 2u ? P_COUNT + MOD_FILTER_RATE + slot : slot == 3u ? P_PRIO : 255;   /* K4 DUCK, K3 empty */
    case MP_SOUND1: {
        uint32_t e=TSEL->eng_req,sel=(uint32_t)TSEL->p[P_E7];
        if(dd_selected(e,sel))return dd_edit_code(dd_selected(e,sel),slot);
        /* The sound's own EDIT 1 controls where MOVE has nothing to move (6 Dec 2026): KIT and single hits REV;
         * glass RATI SWEL BEAT FADE; ATMO textures RATE DENS. Empty slots stay empty. */
        if(a_brk_any(e,sel))return slot==0u?P_E2:255;
        if(a_glass_index(e,sel))return (const uint8_t[]){P_E2,P_E4,P_E6,P_MOVE_RATE}[slot];
        if(wt_atmo_texture(e,sel))return (const uint8_t[]){P_MOVE_RATE,P_E4,255,255}[slot];
        return MINI_SOUND[slot];
    }
    case MP_WAVES: return (const uint8_t[]){P_WAVE_A,P_WAVE_B,P_MOVE_DEPTH,P_MOVE_RATE}[slot];
    case MP_VOICE: return dd_selected(TSEL->eng_req,(uint32_t)TSEL->p[P_E7])?dd_edit_code(dd_selected(TSEL->eng_req,(uint32_t)TSEL->p[P_E7]),4u+slot):VOICE[slot];
    case MP_FILTER_ENV: return slot < 2u ? P_FATK + slot : slot == 2u ? P_ED_FLT : P_FCUT;   /* ATK DEC AMT CUT, drums too */
    case MP_GLOBAL: return slot == 0 ? -G_BPM-1 : slot == 1u ? -G_SWING-1 : slot == 3u ? -G_DRLVL-1 : 255;
    case MP_GLOBAL2: return slot == 3u ? -G_ROLL-1 : 255;   /* K1 PROB, K2 VEL and K3 RPT are not parameter codes */
    default: return 255;
    }
}
/* Settings KNOBS SHOW P-LOCKS OFF: while playing, a knob under a step lock keeps showing (and turns from) the
 * track's base value; a knob being recorded (live turn) still shows what it writes. Audio is untouched. */
static int16_t mini_knob_base(int32_t id,int16_t value)
{
    uint32_t code=mini_lock_code(id),index;
    if(!ms.locks_hidden || !song.playing || id==255 || code>=MINI_LOCK_PARAMS)return value;
    index=mini_lock_index(song.sel,code);
    return mini_lock_state(index)==1u?mini_lock_base[index]:value;
}
static const param_desc_t *mini_param(uint32_t slot, int16_t **value)
{
    static const param_desc_t pitch = {.label="PITCH", .fmt=F_SEMI, .min=-12, .max=12, .def=0},
                              pitch_wide = {.label="PITCH", .fmt=F_SEMI, .min=-24, .max=24, .def=0};   /* SNARE / HAT: TUNE's range */
    if(ui.page==MP_HOME2 && slot==0u){
        mini_param_at(song.sel,P_TRANS,value);if(wt_track_param_hidden(TSEL,P_TRANS))*value=0;
        return wt_param_hidden(TSEL->eng_req,(uint32_t)TSEL->p[P_E7],P_GLIDE) && dd_selected(TSEL->eng_req,(uint32_t)TSEL->p[P_E7])?&pitch_wide:&pitch;
    }
    static const param_desc_t quantise = {.label="QUANT", .fmt=F_PCT, .min=0, .max=100, .def=100};
    static const char *const voice_names[]={"POLY","MONO","LEGATO","UNISON"};
    static const param_desc_t voice_mode = {.label="VOICE", .fmt=F_ENUM, .min=V_POLY, .max=V_LEGATO, .def=V_POLY, .names=voice_names};
    if (ui.page == MP_VOICE && slot == 0u && !dd_selected(TSEL->eng_req,(uint32_t)TSEL->p[P_E7])) { *value = &TSEL->p[P_VOICE]; return &voice_mode; }
    static const param_desc_t chance={.label="PROB",.fmt=F_PCT,.min=0,.max=100,.def=100};
    static int16_t option_value,master_value[4];
    static const char *const count_names[]={"OFF","ON"};
    static const param_desc_t count={.label="COUNT IN",.fmt=F_ENUM,.min=0,.max=1,.names=count_names};
    if(ui.page==MP_GLOBAL3) { option_value=ms.count_in; *value=slot?0:&option_value; return slot?0:&count; }
    if(ui.page==MP_GLOBAL2 && slot==0u){option_value=(int16_t)mini_probability(song.sel);*value=&option_value;return &chance;}
    /* BREAKS HOME K2 HIT: the hit of the key last played by hand (breaks.h), not a track parameter. */
    if(ui.page==MP_HOME && slot==1u && brk_track_kit(TSEL)) {
        uint32_t kit=brk_track_kit(TSEL)-1u;option_value=brk_hit_value(song.sel,kit,mini_knob_base(P_E1,TSEL->p[P_E1]));*value=&option_value;
        return &BRK_HIT_DESC;
    }
    /* VEL: velocity response depth, 0 shown while OFF (mini_vel_turn). */
    static const param_desc_t vel={.label="VEL",.fmt=F_PCT,.min=0,.max=100,.def=MINI_VEL_DEFAULT};
    static int16_t vel_value;
    if(ui.page==MP_GLOBAL2 && slot==1u){vel_value=(int16_t)mini_vel_depth();*value=&vel_value;return &vel;}
    /* RPT OFF/DIV/FREE; RATE (G_ROLL) is the DIV rate list or the 1..20 Hz sweep (a plain dial), blank while OFF. */
    static const param_desc_t repeat[3]={{.label="RPT",.fmt=F_ENUM,.min=0,.max=2,.def=0,.names=N_RPT},
        {.label="RATE",.fmt=F_ENUM,.min=1,.max=6,.def=MINI_RPT_DIV_DEFAULT,.names=N_ROLL},{.label="RATE",.fmt=F_RPTHZ,.min=1,.max=100,.def=MINI_RPT_FREE_DEFAULT}};
    static int16_t repeat_value;
    if(ui.page==MP_GLOBAL2 && slot==2u){repeat_value=(int16_t)mini_repeat_mode();*value=&repeat_value;return &repeat[0];}
    if(ui.page==MP_GLOBAL2 && slot==3u){
        if(mini_repeat_mode()==MINI_RPT_OFF){*value=0;return 0;}
        *value=&song.g[G_ROLL];return &repeat[mini_repeat_mode()];
    }
    /* COMP: THR(ESH) / RATIO-or-ATTACK (Settings COMP KNOB) / RELEASE / MAKEUP. */
    static const param_desc_t comp_desc[6] = {
        {.label="THR", .unit="dB", .fmt=F_INT, .min=-36, .max=0, .def=-12},
        {.label="RATIO", .fmt=F_ENUM, .min=0, .max=8, .names=MINI_COMP_RATIO_NAMES},
        {.label="REL", .unit="ms", .fmt=F_INT, .min=30, .max=1000, .def=100},
        {.label="GAIN", .fmt=F_ENUM, .min=0, .max=24, .names=MINI_MAKEUP_NAMES},
        {.label="ATK", .unit="ms", .fmt=F_INT, .min=1, .max=100, .def=10},
        {.label="SAT", .fmt=F_ENUM, .min=0, .max=24, .names=MINI_MAKEUP_NAMES}   /* GAIN past +12 dB */
    };
    if (ui.page == MP_MASTER) {
        *value = slot < 4u ? &master_value[slot] : 0;
        if (slot >= 4u) return 0;
        master_value[slot] = slot==0u?-(int16_t)ms.master_threshold:slot==1u?(ms.comp_knob?(int16_t)ms.master_attack:ms.master_ratio):
                             slot==2u?(int16_t)ms.master_release:ms.master_makeup;
        return &comp_desc[slot==1u && ms.comp_knob ? 4u : slot==3u && ms.master_makeup > 12u ? 5u : slot];
    }
    if (ui.page == MP_CRUSH && slot < 3u) { mini_param_at(song.sel,P_IA+slot,value);return ins_desc(IT_CRUSH,slot); }
    if (ui.page == MP_GLOBAL && slot == 2u) { *value = mini_quantise_value(song.sel); return &quantise; }
    if (ui.page == MP_GLOBAL && slot == 1u) {
        *value = mini_shuffle_value(song.sel);
        return &GP[G_SWING];
    }
    if(mini_param_id(slot)!=255 && wt_track_param_hidden(TSEL,mini_lock_code(mini_param_id(slot)))){*value=0;return 0;}
    const param_desc_t *d=mini_param_at(song.sel,mini_lock_code(mini_param_id(slot)),value);
    /* Drum ATK spans 0..60 ms (voice.c env_coef) and GLIDE 10 ms..1.9 s (voice.c glide_set): show those times. */
    static const param_desc_t drum_atk={.label="ATK",.fmt=F_DATK,.min=0,.max=127,.def=0},glide={.label="GLD",.fmt=F_GLIDE,.min=0,.max=127,.def=0};
    if(d==&TP[P_ATK] && TSEL->eng_req==ENGI_DRUM)return &drum_atk;
    if(d==&TP[P_GLIDE])return &glide;
    return d;
}
static const char *mini_param_label(uint32_t slot, const param_desc_t *d)
{
    static const char *const MOD_LABELS[4] = {"TRAT", "TDEP", "VRAT", "VDEP"};
    static const char *const SEND_LABELS[4] = {"REV", "DLY", "CHOR", "BIT"};
    static const char *const CHORUS_LABELS[2] = {"RATE", "DPTH"};
    static const char *const FILTER_LABELS[2] = {"FRAT", "FDEP"};
    static const struct { const char *name, *label; } aliases[] = {
        {"SHAPE","SHAP"},{"VOICE","VOIC"},{"PITCH","PTCH"},{"BLEND","BLND"},{"WIDTH","WDTH"},{"PWM DEPTH","PWM"},{"PWM RATE","RATE"},{"BRIGHT","BRIT"},{"WEIGHT","WGHT"},{"MOTION","MOVE"},{"ATTACK","ATK"},{"HAMMER","HAMR"},{"NOISE","NOIS"},{"HARMONIC","HARM"},{"BALANCE","BAL"},{"DRIFT","DRFT"},{"CLICK","CLIK"},
        {"PUNCH","PNCH"},{"SWEEP","SWP"},{"BODY DECAY","BDEC"},{"SWEEP TIME","TIME"},{"NOISE MIX","NOIS"},{"NOISE TONE","TONE"},{"SNAPPY DECAY","NDEC"},{"WIRE","WIRE"},{"GAP","GAP"},{"RATIO","RATI"},{"SWELL","SWEL"},{"BEAT","BEAT"},{"FADE","FADE"},{"VARIATION","VARI"},{"DENSITY","DENS"},{"REV","REV"},{"CLOSED DECAY","CDEC"},{"OPEN DECAY","ODEC"},{"TAIL DECAY","TAIL"},{"SPACING","SPAC"},{"BURSTS","HITS"},{"DIFFUSE","DIFF"},{"COLOUR","COLR"},
        {"MOVE RATE","RATE"},{"MOVE DEPTH","DPTH"},{"SPREAD","SPRD"},{"DEPTH", "DPTH"}, {"DRIVE", "DRIV"}, {"QUANT", "QNT"}, {"METRO", "MET"},
        {"ANALOG","ANLG"},{"CHARACTER","CHAR"},{"DECAY","DEC"},{"LEVEL","LVL"},{"ROUND","RND"},{"TRANSIENT","TRAN"}
    };
    if(ui.page==MP_WAVES)return (const char *const[]){"WAV1","WAV2","DPTH","SPD"}[slot]; /* the reader says the full words */
    if(d->fmt==F_SIDECHAIN)return "SIDE";
    if (ui.page == MP_FX) return SEND_LABELS[slot];
    if (ui.page == MP_VOICE && !dd_selected(TSEL->eng_req,(uint32_t)TSEL->p[P_E7])) {
        static const char *const labels[4]={"VOIC","GLID","",""};
        return labels[slot];
    }
    if (ui.page == MP_CHORUS && slot < 2u) return CHORUS_LABELS[slot];
    if (ui.page == MP_CHORUS && slot == 3u) return "MIX";
    if (ui.page == MP_MODULATION) return MOD_LABELS[slot];
    if (ui.page == MP_FILTER_MOD && slot < 2u) return FILTER_LABELS[slot];
    if (ui.page == MP_GLOBAL && slot == 1u) return "SHUF";
    if (ui.page == MP_GLOBAL3) return "COUNT";
    if (ui.page==MP_HOME2 && slot==0u) return "PTCH";
    if (mini_param_id(slot) == P_LEVEL) return "VOL";
    if (mini_param_id(slot) == P_DIST) return "DRIV";
    for (uint32_t i = 0; i < NELEM(aliases); i++)
        if (str_eq(d->label, aliases[i].name)) return aliases[i].label;
    return d->label;
}
#include "minimal_palette_sync.c"
#include "minimal_history.c"
#include "minimal_text.c"
/* KIT REV's label: an arrow < - > whose left head fades in with the reverse share and right head with the forward share
 * (each full from 50 %), blended into the background; the shaft always shows. */
static void mini_rev_label(int32_t shown)
{
    const felucca_font_t *font=mini_text_font("<->",60u);
    int32_t r=clamp(shown,0,127),wl=text_w(font,"<"),wm=text_w(font,"-"),wr=text_w(font,">"),x=(60-wl-wm-wr)/2;
    int32_t y=MINI_KNOB_LABEL_Y+MINI_KNOB_LABEL_INK_BOTTOM-mini_font_ink_bottom(font);
    uint32_t al=(uint32_t)clamp(r*32/127,0,16),ar=(uint32_t)clamp((127-r)*32/127,0,16);
    if(al)cv_text(x,y,font,"<",rgb565_blend(C_GRAY,C_BLACK,al,16));
    cv_text(x+wl,y,font,"-",C_GRAY);
    if(ar)cv_text(x+wl+wm,y,font,">",rgb565_blend(C_GRAY,C_BLACK,ar,16));
}
#include "minimal_arrange_ui.c"
static void mini_tracks(void);
static void mini_position(uint32_t section, uint32_t bar, uint32_t step);
static void mini_header_home(void);
#include "minimal_clear.c"
#include "minimal_settings_input.c"
#include "minimal_randomise.c"
static int32_t mini_knob_scale(uint32_t slot, int32_t delta)
{
    static const uint8_t gain[] = {8,12,16,24,32};
    /* Unity minimum through4x; eighth-step remainder retains the1.5x setting. */
    uint32_t speed=ms.knob_sensitivity;
    if(speed<1u || speed>NELEM(gain))speed=1u;
    delta = delta * gain[speed - 1u] + mini_knob_remainder[slot];
    mini_knob_remainder[slot] = (int8_t)(delta % 8);
    return delta / 8;
}
#include "minimal_metronome.c"
#include "minimal_quantise_ui.c"
/* Transport/octave buttons shared by the main panel loop and the punch-in FX overlay. */
static void mini_rec_toggle(void)
{
    fm1_irq_off();
    mini_history_end();
    if (mini_count_in) { mini_count_rec = !mini_count_rec; mini_changed(); fm1_irq_on(); ui.force = 1; return; }
    song.rec = !song.rec;
    if (!song.rec) { mini_locks_end_touch(); mini_finish_recordings(); }
    if (song.rec && !song.playing) transport_req = 1;
    mini_changed();
    fm1_irq_on();
    ui.force = 1;
}
/* SELECT's track step (also the CLEAR menu's single-track target). */
static void mini_select_track(uint32_t next)
{
    memset(mini_knob_remainder, 0, sizeof mini_knob_remainder);
    fm1_irq_off();
    if (song.rec && song.playing) mini_history_end();
    song.sel = (uint8_t)next;
    if(ui.page==MP_SEL)mini_meter_bank=next<4u?0u:4u;
    mini_quantise_edit = 0;
    song.octave = mini_octave[song.sel];
    mini_changed();
    fm1_irq_on();
    ui.force = 1;
}
static void mini_play_release(void)
{
    if (!(mini_gesture & 1u)) transport_req = song.playing ? 2 : 1;
    mini_gesture &= (uint8_t)~1u;
    ui.force = 1;
}
static void mini_octave_step(int up)
{
    int8_t next = (int8_t)clamp(mini_octave[song.sel] + (up ? 1 : -1), -3, 3);
    fm1_irq_off();
    mini_octave[song.sel] = next;
    song.octave = mini_octave[song.sel];
    mini_changed();
    fm1_irq_on();
}
#include "minimal_punch_ui.c"
#include "minimal_scope_ui.c"
#include "minimal_master_meter.c"
#include "minimal_sel_input.c"
static int32_t mini_knob_delta(uint32_t slot, const param_desc_t *d, int32_t id, int32_t delta)
{
    if(d==&DD_CONTROLS[DD_CLAP-1u][3])return delta; /* One detent per discrete burst, at every sensitivity. */
    if (d->fmt == F_ENUM || d->fmt == F_DELAY) return delta;
    int32_t range = d->max - d->min;
    int32_t gain = id == -G_BPM-1 ? 1 : (range + 47) / 48;
    return mini_knob_scale(slot, delta * (gain > 0 ? gain : 1));
}
static int16_t mini_knob_next(uint32_t slot,const param_desc_t *d,int32_t id,int32_t current,int32_t delta)
{
    if(d->fmt==F_SIDECHAIN)delta=-delta;
    int32_t next=clamp(current+mini_knob_delta(slot,d,id,delta),d->min,d->max);
    if(d->fmt==F_SIDECHAIN && ((next==d->min && delta<0) || (next==d->max && delta>0)))mini_knob_remainder[slot]=0;
    /* A normal turn must land on DJ bypass even at faster sensitivity. */
    int32_t centre=id==P_E1 && d->min==5 && d->max==95?50:64;
    if(ui.page==MP_HOME && (id==P_E0 || id==P_E1) && ((current<centre && next>centre) || (current>centre && next<centre))) {
        next=centre;mini_knob_remainder[slot]=0;
    }
    /* REVERB TONE also lands on its bypassed centre when a turn crosses it. */
    if(d->fmt==F_FILT && ((current<0 && next>0) || (current>0 && next<0))) { next=0;mini_knob_remainder[slot]=0; }
    return (int16_t)next;
}
#include "minimal_control_all_ui.c"
/* SEL2 COMP knobs write the song-wide master controls (IRQ off at the caller). */
static void mini_master_knob(uint32_t k, int32_t delta)
{
    int16_t *value; const param_desc_t *d = mini_param(k, &value);
    if (!d || !value) return;
    int32_t current = *value, next;
    if (d->fmt == F_INT && d->max >= 100)          /* ATK 1 ms, REL 10 ms per detent */
        next = clamp(current + mini_knob_scale(k, delta * (d->max == 1000 ? 10 : 1)), d->min, d->max);
    else next = mini_knob_next(k, d, P_COUNT, current, delta);
    if (next == current) return;
    if (k == 0u) ms.master_threshold = (uint8_t)-next;
    else if (k == 1u && ms.comp_knob) ms.master_attack = (uint16_t)next;
    else if (k == 1u) ms.master_ratio = (uint8_t)next;
    else if (k == 2u) ms.master_release = (uint16_t)next;
    else ms.master_makeup = (uint8_t)next;
    mini_changed();
}
static void ui_input(void)
{
    uint32_t now, edge_pressed, edge_released, pressed, released, b, k;
    int32_t delta;
    edge_pressed = fm1_input_snapshot(&now, &edge_released);
    pressed = edge_pressed | (now & ~mini_buttons_prev);
    released = edge_released | (mini_buttons_prev & ~now);
    mini_buttons_prev = now;
    if(pressed & (1u<<panel.btn[B_HOME]))
        mini_home_cycle=ui.page==MP_HOME && !mini_clear_active && !mini_rec_pending && !mini_fx_open && !mini_fx_pending;
    mini_grand_sync();
    mini_control_all_input(now,&pressed,&released);
    if (pressed & (1u << panel.btn[B_GLO])) mini_history_gesture = 0;
    fm1_input_note_edges();
    enc_hold = 0;
    if(ui.page==MP_SAVE) {
        uint32_t own=(1u<<panel.btn[B_SAVE])|(1u<<panel.btn[B_OCTDN])|(1u<<panel.btn[B_OCTUP]);
        if(pressed&~own)go_home();
        else {mini_project_input(pressed);return;}
    }
    if(mini_random_pending && (pressed & ~(1u<<panel.btn[B_EDIT])))mini_random_cancel();
    if (mini_punch_input(pressed, released)) { mini_clear_release_mask &= now; return; }
    int clear_input = mini_clear_input(now, pressed, released);
    released &= ~mini_clear_release_mask;
    mini_clear_release_mask &= now;
    if (clear_input) return;
    if (mini_rec_pending) mini_seq_armed = 0;   /* REC + SEQ is the clear-section hold, not the overlay */
    mini_random_input(now,pressed,released);
    delta = panel_enc(EN_SELECT);
    if(delta)mini_random_cancel();
    if (delta && ui.page == MP_SETTINGS) {
        mini_setting = (uint8_t)mini_setting_step(delta);mini_metro_edit=0;
        mini_grand_sync();
        ui.force = 1;
    } else if (delta) mini_select_track((uint32_t)mini_wrap((int32_t)song.sel + delta, NTRK));
    delta = panel_enc(EN_ALGO);
    if(delta)mini_random_cancel();
    if (delta) {
        memset(mini_knob_remainder, 0, sizeof mini_knob_remainder);
        /* Types step alphabetically; USER (last) is present while any saved sound exists and opens on the first. */
        /* Categories step alphabetically (MINI_CATEGORY_ORDER); USER (last) is there while any saved sound exists. */
        uint32_t type=mini_track_type(TSEL),pos=type==MINI_USER_TYPE?MINI_CATEGORIES:mini_category_rank(type);
        uint32_t at=(uint32_t)mini_wrap((int32_t)pos+delta,(int32_t)(MINI_CATEGORIES+(mini_user_count()?1u:0u)));
        uint32_t next=at==MINI_CATEGORIES?MINI_USER_TYPE:MINI_CATEGORY_ORDER[at];
        if(next==MINI_USER_TYPE) {
            int rc=mini_user_recall(TSEL,(uint32_t)mini_user_slot(0));
            if(rc)ui_message(rc==-7?"VOICE CAPACITY FULL":"PRESET RECALL FAILED");
        } else {
            fm1_irq_off();mini_set_category(TSEL,next);mini_changed();fm1_irq_on();
        }
    }
    delta = panel_enc(EN_PRESET);
    if(delta)mini_random_cancel();
    if (delta) {
        memset(mini_knob_remainder, 0, sizeof mini_knob_remainder);
        int slot=mini_user_track_slot(TSEL);
        if(slot>=0) {                                   /* USER: every saved sound, in slot order */
            uint32_t p=0;
            for(uint32_t i=0;i<(uint32_t)slot;i++)p+=mini_user_labels[i].name[0]!=0;
            uint32_t next=(uint32_t)mini_wrap((int32_t)p+delta,(int32_t)mini_user_count());
            int rc=mini_user_recall(TSEL,(uint32_t)mini_user_slot(next));
            if(rc)ui_message(rc==-7?"VOICE CAPACITY FULL":"PRESET RECALL FAILED");
        } else {
            uint32_t category=mini_track_category(TSEL);
            uint32_t next=(uint32_t)mini_wrap((int32_t)mini_preset_position(category,mini_track_ref(TSEL))+delta,(int32_t)mini_preset_count(category));
            fm1_irq_off();apply_preset_selected(TSEL,mini_preset_at(category,next));mini_changed();fm1_irq_on();
        }
    }
    for (b = 0; b < NB; b++) {
        if (pressed & (1u << panel.btn[b])) {
            ui_input_ms = fm1_ms;
            if (mini_button(B_GLO) && (b == B_OCTDN || b == B_OCTUP)) {
                mini_history_gesture = 1;
                /* Ignore an ambiguous two-octave chord, including the service gesture. */
                if (!(mini_button(B_OCTDN) && mini_button(B_OCTUP))) mini_history_move(b == B_OCTUP);
                continue;
            }
            if (b == B_ENV) mini_page(ui.page == MP_AMP ? MP_FILTER_ENV : MP_AMP);
            else if (b == B_EDIT) { /* Tap/hold is resolved by mini_random_input. */ }
            else if (b == B_LFO) {
                mini_lfo_page = ui.page == MP_MODULATION ? MP_FILTER_MOD : ui.page == MP_FILTER_MOD ? MP_MODULATION : mini_lfo_page;
                mini_page(mini_lfo_page);
            } else if (b == B_GLO) { /* Resolved by mini_settings_input after chords. */ }
            else if (b == B_SEQ) {
                /* Tap/hold is resolved on release: a hold is the section overlay, never SEQ EDIT. */
                mini_seq_was_edit = mini_seq_edit;
                mini_gesture &= (uint8_t)~2u;
                mini_seq_since = fm1_ms;mini_seq_armed = 1;
            }
            else if (b == B_PLAY) { /* Tap is resolved on release, after any key gesture. */ }
            else if (b == B_SCL) { /* Resolved by mini_sel_input after chords. */ }
            else if (b == B_SAVE) {mini_page(MP_SAVE);mini_project_enter(PJ_MENU);}
            else if (ui.page == MP_SEQ && mini_action == MA_COPY && b == B_OCTDN) {
                fm1_irq_off();
                mini_edit_reset();
                fm1_irq_on();
                ui.force = 1;
            } else if (ui.page == MP_SEQ && mini_action == MA_TOGGLE && (b == B_OCTUP || b == B_OCTDN)) {
                fm1_irq_off();
                if (b == B_OCTUP) mini_edit_double(); else mini_edit_half();
                fm1_irq_on();
                ui.force = 1;
            } else if ((b == B_OCTDN || b == B_OCTUP) && brk_seq_on() && !(ui.page == MP_SEQ && mini_action == MA_MOVE)) {
                brk_seq_page(b == B_OCTUP);   /* KIT SEQ: page the section's bars */
            } else if ((b == B_OCTDN || b == B_OCTUP) && !(ui.page == MP_SEQ && mini_action == MA_MOVE)) {
                mini_octave_step(b == B_OCTUP);
            }
        }
        if (released & (1u << panel.btn[b])) {
            if (b == B_REC) {
                mini_rec_toggle();
            } else if (b == B_ARP) {
                fm1_irq_off();
                /* Under Control All the toggle is borrowed on every track and reverts on release. */
                if(control_all_held)control_all_set(P_AMODE,!control_all_local(song.sel,P_AMODE),&TP[P_AMODE]);
                else mini_param_change(song.sel, P_AMODE, TSEL->p[P_AMODE] ? 0 : 1, -1);
                fm1_irq_on();
                mini_page(MP_ARP);
            } else if (b == B_HOME) {
                mini_page(mini_home_cycle ? MP_HOME2 : MP_HOME);mini_home_cycle=0;
            } else if (b == B_PLAY) {
                mini_play_release();
            } else if (b == B_SEQ) {
                /* A slow LCD transfer may hide the final held poll: time the tap here too. */
                if (mini_seq_armed && !(mini_gesture & 2u) && fm1_ms - mini_seq_since < MINI_SEQ_HOLD_MS)
                    mini_page(mini_seq_was_edit ? MP_HOME : MP_SEQ);
                mini_gesture &= (uint8_t)~2u;
                mini_seq_armed = 0;
            }
        }
    }
    /* The scan IRQ may already see a new press; hold timers must use the edge snapshot. */
    uint32_t gesture_buttons = now | pressed | released;
    if (!mini_history_gesture && (gesture_buttons & (1u << panel.btn[B_GLO]))) mini_settings_input(now, pressed, released);
    if (gesture_buttons & (1u << panel.btn[B_SCL])) mini_sel_input(now, pressed, released);
    for (k = 0; k < 4u; k++) {
        delta = panel_enc(EN_K1 + k);
        if(!delta)continue;
        int16_t *v;
        const param_desc_t *d = mini_param(k, &v);
        if(control_all_held) {
            if(delta)mini_random_cancel();
            if(ui.page==MP_GLOBAL2 && k<3u) {   /* PROB, VEL and RPT are not parameter codes: one borrowed value each. */
                fm1_irq_off();
                if(k==0u && d && v)control_all_prob=(uint8_t)(1+mini_knob_next(k,d,255,control_all_prob?control_all_prob-1:*v,delta));
                else if(k==1u)control_all_vel=(uint8_t)(1u+mini_vel_next(control_all_vel?(uint8_t)(control_all_vel-1u):mini_vel_stored(song.sel),delta));
                else if(k==2u && d && v) {   /* RPT also borrows its mode's remembered RATE, as an ordinary turn sets it */
                    static const uint8_t packed[3]={0u,2u,3u};
                    uint32_t mode=(uint32_t)clamp(mini_knob_next(k,d,255,*v,delta),MINI_RPT_OFF,MINI_RPT_FREE);
                    control_all_rpt=(uint8_t)(1u+packed[mode]);
                    control_all_set(MINI_LOCAL_PARAMS+G_ROLL,(int16_t)mini_repeat_mode_rate(mode),&GP[G_ROLL]);
                }
                fm1_irq_on();ui.force=1;
                continue;
            }
            if(ui.page==MP_GLOBAL && k>=2u) {   /* QNT and MET: their ordinary gestures on borrowed values */
                fm1_irq_off();
                if(k==2u)control_all_qnt=(int16_t)(1+mini_quantise_next(mini_quantise_now(),delta));
                else {
                    int16_t on=control_all_shown(0,MINI_LOCAL_PARAMS+G_CLOCK,song.g[G_CLOCK]);
                    int16_t level=control_all_shown(0,MINI_LOCAL_PARAMS+G_DRLVL,song.g[G_DRLVL]);
                    mini_metronome_next(k,delta,&on,&level);
                    control_all_set(MINI_LOCAL_PARAMS+G_CLOCK,on,&GP[G_CLOCK]);
                    control_all_set(MINI_LOCAL_PARAMS+G_DRLVL,level,&GP[G_DRLVL]);
                }
                fm1_irq_on();ui.force=1;
                continue;
            }
            int32_t id=ui.page==MP_SEL ? P_LEVEL : mini_param_id(k);
            uint32_t code=mini_lock_code(id),track=ui.page==MP_SEL ? mini_meter_bank+k : song.sel;
            if(ui.page==MP_SEL)d=mini_param_at(track,code,&v);
            if(delta && d && v && control_all_sound(code) && (d->fmt!=F_ENUM || control_all_list(code))) {
                fm1_irq_off();
                d=ui.page==MP_SEL?mini_param_at(track,code,&v):mini_param(k,&v);
                if(!d || !v || !d->label || (d->fmt==F_ENUM && !control_all_list(code))) {fm1_irq_on();continue;}
                int16_t current=control_all_shown(code>=MINI_LOCAL_PARAMS?0:track,code,id==P_IMIX && mini_local_value(track,P_ITYPE)!=IT_CRUSH?0:*v);
                int16_t next=d->fmt==F_DELAY?dly_turn((uint32_t)current,delta):
                    id==P_ARATE?arp_rate_turn((uint32_t)current,mini_knob_delta(k,d,P_ARATE,delta)):mini_knob_next(k,d,id,current,delta);
                control_all_turn(track,code,next,d);
                fm1_irq_on();
            }
            continue;
        }
        if (mini_master_page(ui.page)) {
            if (delta && k < 4u) {
                fm1_irq_off();
                mini_master_knob(k,delta);
                fm1_irq_on();
            }
            continue;
        }
        if(ui.page==MP_GLOBAL && k==3u){
            if(delta){fm1_irq_off();mini_metronome_turn(k,delta);fm1_irq_on();}continue;
        }
        if (delta && ui.page == MP_SEL) {
            uint32_t track = mini_meter_bank + k;
            fm1_irq_off();
            int32_t next = clamp(trk[track].p[P_LEVEL] + mini_knob_scale(k, delta * 3), 0, 127);
            mini_lock_set(track, P_LEVEL, next, 0);
            mini_changed();
            ui.force = 1;
            fm1_irq_on();
            continue;
        }
        if (delta && ui.page == MP_SCOPES) {
            if (k == 0u) mini_scope_horizontal = (uint8_t)clamp(mini_scope_horizontal + delta, 0, 5);
            if (k == 1u) mini_scope_vertical = (uint8_t)clamp(mini_scope_vertical + delta, 0, 3);
            ui.force = 1;
            continue;
        }
        if(delta)mini_random_cancel();
        if (delta && ui.page == MP_SETTINGS) {
            if(MINI_GRAND_PAGE(mini_setting)) {mini_grand_knob(k,delta);ui.force=1;continue;}
            if (k < 4u) {
                uint8_t index = (uint8_t)mini_setting_at(mini_setting,k);
                if (index >= NELEM(MINI_SETTINGS)) continue;
                /* TRACK only chooses what the next two rows show; their text changes with it. */
                if(index==MSET_START_TRACK){mini_startup_track=(uint8_t)clamp(mini_startup_track+delta,0,NTRK);mini_settings_frame_invalid=1;ui.force=1;continue;}
                if(index==MSET_USB_SYNC){usync_set((uint32_t)clamp(usync_mode+delta,0,2));ui.force=1;continue;}   /* not saved */
                if(index==MSET_START_CATEGORY || index==MSET_START_PRESET) {
                    fm1_irq_off();
                    if(mini_startup_turn(index,delta)){mini_changed();ui.force=1;if(index==MSET_START_CATEGORY)mini_settings_frame_invalid=1;}   /* RANDOM hides PRESET and PRESET ORDER */
                    memset(mini_knob_remainder,0,sizeof mini_knob_remainder);mini_edit_reset();
                    fm1_irq_on();continue;
                }
                fm1_irq_off();
                uint8_t *setting = MINI_SETTINGS[index].value;
                uint8_t next = (uint8_t)clamp(mini_setting_value(index) + delta, MINI_SETTINGS[index].first, MINI_SETTINGS[index].first + MINI_SETTINGS[index].count - 1);
                if (next != mini_setting_value(index)) {
                    if (index==MSET_COMP_ATTACK) { ms.master_attack = next; mini_changed(); }
                    else if (index==MSET_VEL_CURVE) { ms.vel_curve = (uint8_t)(next==0u?MINI_VEL_CURVE_LIGHT:next==2u?MINI_VEL_CURVE_HEAVY:0u); mini_changed(); }
                    else if (setting) {
                        if (setting == &ms.colour_scheme) ms.colour_custom = 0;
                        if(setting==&ms.comp_knob || setting==&ms.play_mode)mini_settings_frame_invalid=1;
                        if (setting == &ms.section_change || setting==&ms.play_mode) mini_cancel_section_request();
                        *setting = mini_setting_reversed(index) ? (uint8_t)(1u-next) : next;
                        if(setting==&ms.preset_order && next)mini_preset_key=rng(); /* a fresh order now; reboots draw another */
                        if(setting==&ms.vel_scope && next)for(uint32_t t=0;t<NTRK;t++)if(!ms.track_vel[t])ms.track_vel[t]=(uint8_t)(ms.velocity_sensitivity+1u);   /* first TRACK: from the global value */
                        if(setting==&ms.mute_scope)mini_apply_mutes();
                        mini_touch_settings();
                        mini_changed();
                    }
                    ui.force = 1;
                }
                memset(mini_knob_remainder, 0, sizeof mini_knob_remainder);
                mini_edit_reset();
                fm1_irq_on();
            }
            continue;
        }
        if (delta && ui.page == MP_SEQ && k == 0u) {
            fm1_irq_off();
            mini_edit_action(delta);
            if (mini_action == MA_CLEAR) mini_clear_open(1);
            ui.msg_until = 0;
            fm1_irq_on();
            ui.force = 1;
            if (mini_clear_active) return;
        }
        if (delta && ui.page == MP_SEQ && k == 1u) {
            fm1_irq_off();
            uint32_t section = ms.section_order[mini_wrap((int32_t)mini_order_position(mini_edit_section) + delta, MINI_SECTIONS)];
            if (mini_action == MA_MOVE) mini_move_select(section);
            else mini_edit_section = (uint8_t)section;
            mini_edit_reset();
            ui.msg_until = 0;
            fm1_irq_on();
            ui.force = 1;
        }
        if (delta && ui.page == MP_SEQ && mini_action != MA_MOVE && k == 2u) {
            fm1_irq_off();
            mini_set_section_bars(mini_edit_section, (uint32_t)clamp(ms.bars[mini_edit_section] + delta, 1, MINI_BARS));
            mini_edit_reset();
            fm1_irq_on();
            ui.force = 1;
        }
        if (delta && ui.page == MP_SEQ && mini_action == MA_MOVE && k == 2u) {
            fm1_irq_off();
            mini_move_capture();
            mini_move_lifted = 1;
            mini_order_move(mini_edit_section, delta);
            mini_edit_reset();
            ui.msg_until = 0;
            fm1_irq_on();
            ui.force = 1;
        }
        if (delta && ui.page == MP_GLOBAL && k == 2u) {
            fm1_irq_off();mini_quantise_turn(delta);fm1_irq_on();continue;
        }
        if (delta && ui.page == MP_GLOBAL2 && k == 1u) {
            fm1_irq_off();mini_vel_turn(delta);fm1_irq_on();continue;
        }
        if (!delta || !d || !v || !d->label || d->max <= d->min) continue;
        fm1_irq_off();
        d=mini_param(k,&v); /* Capture the current role after excluding the audio event writer. */
        if(!d || !v || !d->label || d->max<=d->min) {fm1_irq_on();continue;}
        int16_t current = mini_param_id(k) == P_IMIX && mini_local_value(song.sel,P_ITYPE) != IT_CRUSH ? 0 : mini_knob_base(mini_param_id(k),*v);
        int16_t next = d->fmt == F_DELAY ? dly_turn((uint32_t)current, delta) :
            mini_param_id(k) == P_ARATE ? arp_rate_turn((uint32_t)current, mini_knob_delta(k,d,P_ARATE,delta)) :
            d->fmt == F_REV ? mini_knob_next(k,d,mini_param_id(k),current,-delta) :   /* KIT REV stores the reverse share: clockwise = forward */
            mini_knob_next(k,d,mini_param_id(k),current,delta);
        if ((next == d->min && delta < 0) || (next == d->max && delta > 0)) mini_knob_remainder[k] = 0;
        if(ui.page==MP_HOME && k==1u && brk_track_kit(TSEL)) {   /* BREAKS HIT: recording, a step lock; else the key's swap */
            uint32_t kit=brk_track_kit(TSEL)-1u;next=mini_knob_next(k,d,P_E1,*v,delta);
            if(next!=*v && song.rec && song.playing)mini_param_change(song.sel,P_E1,brk_lock(brk_hand_key(song.sel,kit),(uint32_t)next-1u),-1);
            else if(next!=*v){brk_hit_set(song.sel,kit,next);mini_changed();}
            fm1_irq_on();
            continue;
        }
        if (ui.page == MP_GLOBAL3) { if(next!=ms.count_in){ms.count_in=(uint8_t)next;mini_changed();} fm1_irq_on(); continue; }
        if ((ui.page == MP_GLOBAL && k > 0u) || ui.page == MP_GLOBAL2) {
            if (ui.page == MP_GLOBAL2 && k == 2u) mini_repeat_mode_set(next);
            else if (ui.page == MP_GLOBAL2 && k == 3u) mini_repeat_set(next);
            else if (next != *v) {
                if(ui.page==MP_GLOBAL2)mini_probability_set(song.sel,(uint32_t)next);else *v=next;
                mini_changed();
            }
            fm1_irq_on();
            continue;
        }
        if (ui.page == MP_CRUSH || mini_param_id(k) == P_IMIX) {
            if (mini_param_id(k) == P_IMIX && !next && mini_local_value(song.sel,P_ITYPE) != IT_CRUSH) { fm1_irq_on(); continue; }
            mini_param_change(song.sel, P_ITYPE, IT_CRUSH, -1);
        }
        int32_t id = mini_param_id(k);
        if (id == P_VOICE && next != *v) panic_req |= (uint8_t)(1u << song.sel);
        int32_t enable = id >= 0 && mini_amp_enables(TSEL->eng_req,(uint32_t)TSEL->p[P_E7],(uint32_t)id) ? P_AON : -1;
        mini_param_change(song.sel, mini_param_id(k), next,
                          enable);
        fm1_irq_on();
    }
    fm1_irq_off();control_all_refresh();fm1_irq_on();
    if (mini_full) { mini_full = 0; ui_message("SONG MEMORY FULL"); }
    if(mini_voice_full){mini_voice_full=0;ui_message("VOICE POOL FULL");}
}
#include "minimal_knob_ui.c"
/* Step row: 16 boxes, or with QUANTISE off one continuous line of the same 4 px height
 * (played part and a white playhead) at 256 positions per bar. mini_step_row_shown tracks whether the
 * current page drew the row, so the between-step refresh only paints where it belongs. */
static uint8_t mini_step_row_shown;
#define MINI_STEP_LINE_MS 40u                   /* between-step playhead refresh, at most */
static int32_t mini_step_line_x(uint32_t pos) { int32_t x = 2 + (int32_t)(pos * 236u / 256u); return x > 236 ? 236 : x; }
static void MINI_LATE_CODE mini_step_row(uint32_t step, int force)
{
    static uint32_t previous = 0xFFFFFFFFu, drawn_ms;
    static int32_t head = -1;
    int continuous = !(mini_quantise_now() & 1);
    static uint32_t last_step = 0xFFFFFFFFu, last_phase;
    uint32_t phase = continuous && song.playing ? mini_phase() >> 4 : 0u;
    /* The clock can wrap into the next step before the audio block advances mini_step
     * (longer blocks while notes play widen that window): hold the playhead instead of
     * drawing it a whole step back for one frame. */
    if (continuous && song.playing && step == last_step && phase < last_phase) phase = last_phase;
    last_step = step; last_phase = phase;
    uint32_t pos = step * 16u + phase;
    uint32_t key = (uint32_t)continuous << 16 | (continuous ? pos : step);
    if (!force && key == previous) return;
    int32_t x = continuous ? mini_step_line_x(pos) : -1;
    /* Moving forward within the line: repaint only the pixels the playhead crossed.
     * A full canvas blit many times a step costs audio time on the shared core. */
    if (!force && continuous && head >= 0 && x > head && (uint32_t)(previous >> 16) == 1u) {
        if (fm1_ms - drawn_ms < MINI_STEP_LINE_MS) return;
        lcd_fill((uint32_t)head,MINI_STEP_Y,(uint32_t)(x-head),4,C_HI);
        lcd_fill((uint32_t)x,MINI_STEP_Y,2,4,C_WHITE);
    } else {
        cv_begin(240,4,C_BLACK);
        if (continuous) {
            cv_rect(2,0,236,4,C_LINE);
            if (x > 2) cv_rect(2,0,x-2,4,C_HI);
            cv_rect(x,0,2,4,C_WHITE);
        } else for (uint32_t i = 0; i < 16u; i++)
            cv_rect(2+(int32_t)i*15,0,11,4,i==step?C_WHITE:i<step?C_HI:C_LINE);
        cv_blit(0,MINI_STEP_Y);
    }
    previous = key; head = x; drawn_ms = fm1_ms;
    mini_step_row_shown = 1;
}
static void mini_position(uint32_t section, uint32_t bar, uint32_t step)
{
    if (mini_position_invalid) lcd_fill(0,MINI_SECTION_Y,240,68,C_BLACK);
    uint32_t i;
    int32_t pending = mini_section_req;
    int move = mini_seq_edit && mini_action == MA_MOVE;
    static uint8_t previous_sections[MINI_SECTIONS+7], previous_step = 255;
    static uint32_t previous_bars;
    static uint8_t previous_queued;
    uint8_t state[MINI_SECTIONS+7] = {section, pending+1, ((mini_mute_edit || mini_perform()) && pending>=0)?(fm1_ms/400u)&1u:0,
                                   (mini_seq_edit || mini_mute_edit) && !mini_seq_hold_drawn ? mini_edit_section+1u : 0, move | (mini_perform()<<1), 0, 0};
    for (uint32_t id = 0; id < MINI_SECTIONS; id++) if (ms.enabled[id]) state[5+id/8u] |= (uint8_t)(1u<<(id%8u));
    memcpy(state+7,ms.section_order,MINI_SECTIONS);
    if (mini_position_invalid || (move && mini_move_running) || memcmp(state,previous_sections,sizeof state)) {
    cv_begin(240,28,C_BLACK);
    for (uint32_t pass = 0; pass < 2u; pass++) for (i = 0; i < MINI_SECTIONS; i++) {
        uint32_t id = ms.section_order[i];
        int lifted = move && id == mini_edit_section;
        if (lifted != (int)pass) continue;
        int32_t x = move ? mini_move_position(id,0) : 10 + (int32_t)i * 20;
        int32_t y = move ? mini_move_position(id,1) : 4;
        char letter[2] = {(char)('A' + id),0};
        if (id == section) {
            if (mini_perform()) cv_rect(x+2,y+22,16,2,C_WHITE);
            else cv_rect(x+2,y,16,24,C_WHITE);
        }
        cv_text(x+4,y,&FONT_M,letter,mini_perform()?C_HI:id==section?C_BLACK:lifted?C_WHITE:ms.enabled[id]?C_HI:C_LINE);
        if (state[3] && id == mini_edit_section && !(mini_perform() && id == section)) cv_rect(x+2,y+22,16,2,C_HI);
        if ((int32_t)id == pending && !state[2]) {
            cv_rect(x+2,y,16,1,C_HI); cv_rect(x+2,y+23,16,1,C_HI);
            cv_rect(x+2,y,1,24,C_HI); cv_rect(x+17,y,1,24,C_HI);
        }
    }
    cv_blit(0,MINI_SECTION_Y);
        memcpy(previous_sections,state,sizeof state);
    }
    if (move && fm1_ms - mini_move_since >= MINI_MOVE_MS) mini_move_running = 0;
    uint32_t bar_section = mini_seq_edit && !mini_seq_hold_drawn ? mini_edit_section : section;
    uint32_t mask = 0;
    for (i = 0; i < MINI_BARS; i++) if (mini_bar_enabled(bar_section,i)) mask |= 1u<<i;
    uint32_t bars = mask | ((bar_section == section ? bar : 16u)<<16);
    if (mini_loop == 2u && bar_section == section) bars |= (mini_lo+1u)<<21 | (mini_hi+1u)<<26;
    uint8_t queued = pending >= 0 && (uint32_t)pending == bar_section ? mini_bar_req : 0u; /* queued bar + 1 */
    if (mini_position_invalid || bars != previous_bars || queued != previous_queued) {
    for (uint32_t row = 0; row < 2u; row++) {
        cv_begin(240,8,C_BLACK);
        for (uint32_t col = 0; col < 8u; col++) {
            i = row * 8u + col;
            int current = i == bar && bar_section == section;
            cv_rect(2+(int32_t)col*30,0,26,4,current ? C_WHITE : mini_bar_enabled(bar_section,i)?C_HI:C_LINE);
            if (mini_loop == 2u && bar_section == section && i >= mini_lo && i <= mini_hi)
                cv_rect(2+(int32_t)col*30,6,26,2,C_REC);
            if (i + 1u == queued) cv_rect(2+(int32_t)col*30,6,26,2,C_HI);
        }
        cv_blit(0,MINI_BAR_Y+row*MINI_BAR_PITCH);
    }
        previous_bars = bars; previous_queued = queued;
    }
    mini_step_row(step, mini_position_invalid || step != previous_step);
    previous_step = (uint8_t)step;
    mini_position_invalid = 0;
}
static uint32_t mini_activity_take(void)
{
    uint32_t hits = 0;
    fm1_irq_off();
    for (uint32_t i = 0; i < NTRK; i++)
        if (note_hits[i]) { hits |= 1u << i; note_hits[i] = 0; }
    fm1_irq_on();
    return hits;
}
static void mini_tracks(void)
{
    static uint32_t started[NTRK];
    static uint8_t active, selected = 255;
    static uint16_t previous[NTRK];
    uint16_t colours[NTRK];
    uint32_t hits = mini_activity_take(), now = fm1_ms, i, changed = mini_track_invalid;
    int meters = ui.page == MP_SEL;
    changed |= meters != (mini_draw_page == MP_SEL);
    static uint8_t was_all;
    uint8_t all = mini_clear_active && mini_clear_track >= NTRK;
    changed |= all != was_all;was_all = all;
    /* Take one atomic latch per track so short hits survive between UI frames. */
    for (i = 0; i < NTRK; i++) {
        if (hits & (1u << i)) { started[i] = now; active |= (uint8_t)(1u << i); }
        uint32_t age = now - started[i], left = 0;
        if (age >= 160u) active &= (uint8_t)~(1u << i);
        if (active & (1u << i)) left = 160u - age;
        colours[i] = left ? RGB(204,26,26) /* fixed RED 4 play flash */ : i == song.sel || all ? C_BLACK : C_GRAY;
        if (trk[i].p[P_MUTE]) colours[i] = meters ? rgb565_over(C_LINE,1,3) : C_DIM;

    }
    for (i = 0; i < NTRK; i++) {
        if (!changed && previous[i] == colours[i] && (i == selected) == (i == song.sel)) continue;
        previous[i] = colours[i];
        cv_begin(30,36,C_BLACK);
        char n[2] = {(char)('1' + i),0};
        if (all) cv_rect(i ? 0 : 3,2,i == NTRK - 1u ? (i ? 27 : 24) : (i ? 30 : 27),32,C_WHITE); /* CLEAR ALL: one box over all eight */
        else if (i == song.sel) cv_rect(3,2,24,32,C_WHITE);
        cv_text((30-text_w(&FONT_L,n))/2,2,&FONT_L,n,colours[i]);
        cv_blit(i*30u,0);
    }
    selected = song.sel;
    mini_track_invalid = 0;
}
#include "minimal_meters.c"
#include "minimal_ui_cache.c"
#include "minimal_settings_ui.c"
/* Preview only: sample existing cycles at fixed phase origins in the foreground. */
static int16_t mini_wave_shown(uint32_t code)
{return control_all_held?control_all_shown(song.sel,code,TSEL->p[code]):mini_knob_base((int32_t)code,TSEL->p[code]);}
static uint32_t mini_wave_recipe(void)
{return a_recipe_index_for(TSEL->eng_req,(uint32_t)TSEL->p[P_E7],60);}
static uint32_t mini_wave_choice(uint32_t side,uint32_t recipe)
{
    uint32_t choice=(uint32_t)clamp(mini_wave_shown(P_WAVE_A+side),0,WT_BASE_WAVES);
    const wt_home_table_t *p=&WT_HOME_TABLES[TSEL->eng_req][WT_PATCHES[recipe].wave];
    return choice?choice-1u:side?p->bright:p->soft;
}
static int32_t mini_wave_cycle(uint32_t wave,uint32_t phase)
{wt_reader_t r=wt_reader(wave,0);return wt_read(phase,&r);}
/* Modulation reach around the WAVE position, in the same Q15 units. */
static int32_t mini_wave_reach(uint32_t recipe)
{return clamp(mini_wave_shown(P_MOVE_DEPTH),0,127)*258*(int32_t)WT_HOME_DEPTH_MAX[recipe]/127;}
static int32_t mini_wave_position(uint32_t recipe)
{
    int32_t position=wt_home_colour(mini_wave_shown(P_E1),0)+mulq15(osc_sine(wt_move_phase[song.sel]),mini_wave_reach(recipe));
    position=clamp(position,-98301,98301);
    return position>32767?65534-position:position< -32767?-65534-position:position;
}
/* Previews on the knob row (the compact scope owns rows 60..101); bars between them and the captions. */
#define MINI_WAVE_TOP MINI_KNOB_TOP
#define MINI_WAVE_BAR_Y (MINI_WAVE_TOP+36u)
static void mini_wave_labels(uint32_t x,const char *label)
{
    cv_begin(60,24,C_BLACK);cv_text((60-text_w(&FONT_C,label))/2,1,&FONT_C,label,C_HI);cv_blit(x,MINI_WAVE_BAR_Y+8u);
}
/* DEPTH and SPEED: the same plain amount bar, each above its own caption. */
static void mini_wave_bars(uint32_t refresh)
{
    static int16_t shown[2]={-1,-1};
    for(uint32_t k=0;k<2u;k++) {
        int16_t amount=(int16_t)clamp(mini_wave_shown(k?P_MOVE_RATE:P_MOVE_DEPTH),0,127);
        if(!refresh && shown[k]==amount)continue;
        shown[k]=amount;
        cv_begin(60,8,C_BLACK);cv_rect(12,3,36,3,C_LINE);
        if(amount)cv_rect(12,3,1+amount*35/127,3,C_HI);
        cv_blit(120u+k*60u,MINI_WAVE_BAR_Y);
    }
}
static void mini_endpoint_preview(uint32_t side,uint32_t refresh)
{
    static int16_t shown[2]={-1,-1};uint32_t wave=mini_wave_choice(side,mini_wave_recipe());
    if(!refresh && shown[side]==(int16_t)wave)return;shown[side]=(int16_t)wave;
    cv_begin(60,36,C_BLACK);cv_rect(12,0,36,36,C_LINE);cv_rect(13,1,34,34,C_BLACK);
    int32_t previous=18-(mini_wave_cycle(wave,0)*15)/32768;
    for(uint32_t x=1;x<34;x++){int32_t y=18-(mini_wave_cycle(wave,x*(0xffffffffu/33u))*15)/32768;cv_line(13+x-1,previous,13+x,y,C_HI);cv_line(13+x-1,previous+1,13+x,y+1,C_HI);previous=y;}
    cv_blit(side*60,MINI_WAVE_TOP);mini_wave_labels(side*60,side?"WAV2":"WAV1");
}
static void mini_move_preview(uint32_t refresh)
{
    static int32_t shown_position=0x7fffffff;static uint32_t shown_recipe=0xffffffffu,shown_pair=0xffffffffu;
    uint32_t recipe=mini_wave_recipe(),base=WT_PATCHES[recipe].wave;
    uint32_t a=(uint32_t)clamp(mini_wave_shown(P_WAVE_A),0,WT_BASE_WAVES),b=(uint32_t)clamp(mini_wave_shown(P_WAVE_B),0,WT_BASE_WAVES),pair=a|(b<<WT_ENDPOINT_BITS);
    int32_t position=mini_wave_position(recipe);
    if(!refresh && shown_position==position && shown_recipe==recipe && shown_pair==pair)return;
    shown_position=position;shown_recipe=recipe;shown_pair=pair;
    uint32_t side=position>0,wave=mini_wave_choice(side,recipe),choice=side?b:a,phase;
    int32_t gain;const wt_home_table_t *profile=&WT_HOME_TABLES[TSEL->eng_req][base];
    if(choice){const wt_custom_pair_t *p=&WT_CUSTOM_PAIRS[base][wave];phase=(uint32_t)p->phase<<25;gain=p->gain;}
    else{phase=profile->phase[side];gain=profile->gain[side];}
    cv_begin(120,36,C_BLACK);cv_rect(2,0,116,36,C_LINE);cv_rect(3,1,114,34,C_BLACK);
    int32_t previous=0,amount=position<0?-position:position;
    for(uint32_t x=0;x<114;x++){
        uint32_t origin=x*(0xffffffffu/113u);int32_t value=mini_wave_cycle(base,origin);
        int32_t target=mulq15(mini_wave_cycle(wave,origin+phase),gain);value+=mulq15(target-value,amount);
        int32_t y=18-(clamp(value,-32768,32767)*15)/32768;if(x){cv_line(3+x-1,previous,3+x,y,C_HI);cv_line(3+x-1,previous+1,3+x,y+1,C_HI);}previous=y;
    }
    cv_blit(120,MINI_WAVE_TOP);
    if(refresh){mini_wave_labels(120,"DPTH");mini_wave_labels(180,"SPD");}
}
static int mini_seq_hold_shown(void)
{
    return mini_seq_armed && mini_button(B_SEQ) && ((mini_gesture & 2u) || fm1_ms - mini_seq_since >= MINI_SEQ_HOLD_MS) &&
           !mini_clear_active && !mini_rec_pending && !mini_fx_open && ui.page != MP_SAVE;
}
/* Held-SEQ overlay: section row (enabled bright, off dim, playing boxed, pending jump blinking) and one prompt,
 * laid out as every SEQ subpage is (minimal_arrange_ui.c mini_seq_frame / mini_seq_commands). */
static void mini_seq_hold_draw(void)
{
    int frame = !mini_seq_hold_drawn || ui.force;
    if (!mini_seq_hold_drawn) {
        if (mini_draw_page == MP_SCOPES || mini_draw_page == MP_SETTINGS) { lcd_fill(0,0,240,240,C_BLACK); mini_track_invalid = 1; }
        mini_seq_frame_invalid = mini_position_invalid = 1;
        mini_seq_hold_drawn = 1;
    }
    mini_tracks();
    if (frame) {
        /* The SEQ page's own header (SEQ + title, no box) and its command row, just above the sections it names. */
        mini_seq_frame("SECTIONS");
        mini_seq_commands(mini_perform() ? "JUMP TO SECTION" : "ENABLE SECTION","");
    }
    mini_clear_position(frame);
    ui.force = 0;
}
static uint8_t mini_control_all_frame_top(void)
{
    if (!control_all_held || ui.page==MP_SAVE || ui.page==MP_SETTINGS ||
        ui.page==MP_SCOPES || ui.page==MP_SEQ || mini_clear_active || mini_rec_pending ||
        mini_fx_open || mini_random_pending || mini_seq_hold_shown()) return 0;
    return ui.page==MP_SEL ? MINI_METER_TOP-1u : MINI_KNOB_TOP-2u;
}
/* One outline joins all four controls, unlike an individual parameter lock. */
static void mini_control_all_frame(uint32_t top, uint16_t colour)
{
    lcd_fill(0,top,240,1,colour);lcd_fill(0,173,240,1,colour);
    lcd_fill(0,top+1u,1,172u-top,colour);lcd_fill(239,top+1u,1,172u-top,colour);
}
UI_SMALL static void __attribute__((noinline)) mini_draw_content(void)
{
    if (mini_seq_hold_drawn && !mini_seq_hold_shown()) {
        /* Release returns to the page underneath, redrawn whole. */
        mini_seq_hold_drawn = 0;
        mini_draw_page = MP_COUNT;
        mini_settings_frame_invalid = mini_track_invalid = mini_position_invalid = mini_header_invalid = mini_seq_frame_invalid = 1;
        ui.force = 1;
    }
    if(ui.page==MP_SAVE) {
        mini_project_draw(ui.force||mini_draw_page!=MP_SAVE);
        mini_draw_page=MP_SAVE;ui.force=0;return;
    }
    if(mini_draw_page==MP_SAVE) {
        lcd_fill(0,0,240,240,C_BLACK);mini_draw_page=MP_COUNT;
        mini_track_invalid=mini_position_invalid=mini_header_invalid=1;
    }
    if (mini_colour_sync()) {
            lcd_fill(0,0,240,240,C_BLACK);
            mini_draw_page = MP_COUNT;
            mini_track_invalid = mini_position_invalid = 1;
        ui.force = 1;
    }
    if (mini_fx_open) { mini_punch_draw(); return; }
    if(mini_random_pending && (mini_random_overlay || fm1_ms-mini_random_since>=MINI_REC_PROMPT_MS)) { mini_random_draw();return; }
    int meters_changed = mini_meter_update();
    if (ui.page == MP_SCOPES && !mini_clear_active &&
        (!mini_rec_pending || (mini_clear_draw_mode != 2u && fm1_ms - mini_rec_since < MINI_REC_PROMPT_MS))) {
        int refresh = ui.force || mini_draw_page != MP_SCOPES;
        mini_scope_draw(1, refresh);
        mini_draw_page = MP_SCOPES;
        mini_track_invalid = 1;
        ui.force = 0;
        return;
    }
    if (mini_clear_active) { mini_clear_draw(); return; }
    if (mini_rec_pending && (mini_clear_draw_mode == 2u || fm1_ms - mini_rec_since >= MINI_REC_PROMPT_MS)) { mini_rec_draw(); return; }
    if (mini_seq_hold_shown()) { mini_seq_hold_draw(); return; }
    static int16_t dial_value[4],dial_min[4],dial_max[4];
    static const param_desc_t *dial_desc[4];
    static uint32_t selected, engine, preset, transport;
    uint32_t i, revision = mini_revision;
    if (mini_draw_page == MP_SETTINGS && ui.page != MP_SETTINGS) ui.force = 1;
    if (mini_draw_page == MP_SETTINGS || mini_draw_page == MP_SCOPES) mini_track_invalid = 1;
    if (ui.page != MP_SETTINGS) mini_tracks();
    uint32_t stamp = (mini_section << 16) | (mini_bar << 8) | mini_step;
    uint32_t transport_state = song.playing | ((song.rec || mini_count_rec) << 1);
    int moving = ui.page == MP_SEQ && mini_action == MA_MOVE && mini_move_running;
    if (moving && !ui.force && revision == mini_draw_revision && stamp == mini_draw_tick &&
        transport == transport_state && fm1_ms - mini_draw_ms < 30u) return;
    if (!moving && !ui.force && revision == mini_draw_revision && stamp == mini_draw_tick &&
        transport == transport_state && fm1_ms - mini_draw_ms < (ui.page==MP_WAVES?50u:200u) &&
        !(ui.page == MP_SEL && meters_changed)) {
        if (mini_track_scope_page(ui.page) || mini_master_page(ui.page)) mini_scope_draw(mini_master_page(ui.page) ? 2 : 0, 0);
        if(ui.page==MP_MASTER)mini_master_meter_draw(0);
        if (mini_step_row_shown && song.playing && !(mini_quantise_now() & 1)) mini_step_row(mini_step, 0);
        return;
    }
    uint32_t refresh = ui.force || mini_draw_page != ui.page || selected != song.sel ||
                       engine != TSEL->eng_req || preset != TSEL->preset;
    uint32_t position_changed = moving || refresh || stamp != mini_draw_tick || transport != transport_state ||
                                revision != mini_draw_revision || fm1_ms - mini_draw_ms >= 200u;
    transport = transport_state;
    selected = song.sel; engine = TSEL->eng_req; preset = TSEL->preset;
    mini_draw_revision = revision; mini_draw_tick = stamp; mini_draw_ms = fm1_ms;
    ui.force = 0;
    if (mini_draw_page != ui.page) mini_step_row_shown = 0;
    if (mini_draw_page != ui.page) {
        int covered = mini_draw_page == MP_SETTINGS || mini_draw_page == MP_SCOPES || mini_draw_page == MP_COUNT;
        if (ui.page == MP_SETTINGS) {
            lcd_fill(0,0,240,240,C_BLACK);
            mini_settings_frame_invalid = mini_track_invalid = 1;
        }
        else lcd_fill(0,60,240,112,C_BLACK);
        if (mini_draw_page == MP_SETTINGS || mini_draw_page == MP_SCOPES || ui.page == MP_SETTINGS) mini_position_invalid = 1;
        if (covered || ui.page == MP_SEQ || mini_draw_page == MP_SEQ ||
            ui.page == MP_SEL || mini_draw_page == MP_SEL || ui.page == MP_SAVE || mini_draw_page == MP_SAVE) {
            if (ui.page != MP_SETTINGS) lcd_fill(0,36,240,24,C_BLACK);
            mini_header_invalid = 1;
        }
        if (ui.page == MP_SEL) mini_meter_frame_invalid = 1;
        mini_draw_page = ui.page;
        mini_seq_frame_invalid = 1;
    }
    if (ui.page == MP_SETTINGS) {
        if (!refresh && !grand_diag.active) return;
        mini_settings_draw();
        return;
    }
    if ((refresh) && ui.page != MP_SEQ && ui.page != MP_SEL && ui.page != MP_SAVE) {
        if(refresh)lcd_fill(0,160,240,16,C_BLACK);
        mini_header_draw();
    }
    if (mini_track_scope_page(ui.page) || mini_master_page(ui.page)) mini_scope_draw(mini_master_page(ui.page) ? 2 : 0, refresh);
    if(ui.page==MP_MASTER)mini_master_meter_draw(refresh);
    if (ui.page == MP_SEQ) {
        mini_edit_draw(refresh);
    } else if (ui.page == MP_SEL) {
        mini_meter_draw(refresh);
    } else if(ui.page==MP_WAVES) {
        mini_endpoint_preview(0,refresh);mini_endpoint_preview(1,refresh);mini_move_preview(refresh);mini_wave_bars(refresh);
    } else {
        for (i = 0; i < 4u; i++) {
            int16_t *v;
            const param_desc_t *d = mini_param(i, &v);
            int valid = d && v && d->label && d->max > d->min;
            int16_t shown = valid ? (((ui.page == MP_GLOBAL && i==3u && !control_all_shown(0,MINI_LOCAL_PARAMS+G_CLOCK,song.g[G_CLOCK])) || (mini_param_id(i) == P_IMIX && mini_local_value(song.sel,P_ITYPE) != IT_CRUSH)) ? 0 : mini_knob_base(mini_param_id(i),*v)) : 0;
            if(valid && control_all_held) {   /* VEL / RPT / QNT read their overlays already */
                if(ui.page==MP_GLOBAL2 && !i)shown=control_all_prob?control_all_prob-1:shown;
                else if(mini_param_id(i)!=255)shown=control_all_shown(mini_param_id(i)<0?0:song.sel,mini_lock_code(mini_param_id(i)),shown);
            }
            if (valid && ui.page == MP_GLOBAL && i == 2u) shown = (int16_t)mini_quantise_strength(song.sel);
            uint32_t redraw_label = refresh || dial_desc[i] != d ||
                                    (valid && (dial_min[i]!=d->min || dial_max[i]!=d->max)) ||
                                    (valid && d->fmt==F_REV && dial_value[i]!=shown);   /* KIT REV: its arrow label fades with the value */
            /* Keep static labels and other dials off the SPI bus during a turn. */
            if (!redraw_label && (!valid || dial_value[i] == shown)) continue;
            dial_desc[i] = d;
            cv_begin(60,redraw_label ? 68u : 44u,C_BLACK);
            if (valid) {
                dial_value[i] = shown;dial_min[i]=d->min;dial_max[i]=d->max;
                const char *label = mini_param_label(i, d);
                if (redraw_label && d->fmt==F_REV) mini_rev_label(shown);
                else if (redraw_label) {
                    const felucca_font_t *font = mini_text_font(label,60u);
                    cv_text((60-text_w(font,label))/2,MINI_KNOB_LABEL_Y+MINI_KNOB_LABEL_INK_BOTTOM-mini_font_ink_bottom(font),font,label,C_GRAY);
                }
                if (ui.page == MP_ARP && i == 3u) {
                    /* Text values get no box, like DELAY sync and VOICE. */
                    if (shown == MINI_ARP_REPEAT) {
                        cv_text((60-text_w(&FONT_C,"RND"))/2,2,&FONT_C,"RND",C_WHITE);
                        cv_text((60-text_w(&FONT_C,"REPEAT"))/2,22,&FONT_C,"REPEAT",C_WHITE);
                    } else {
                        const char *direction = d->names[shown];
                        cv_text((60-text_w(&FONT_C,direction))/2,MINI_KNOB_VALUE_Y,&FONT_C,direction,C_WHITE);
                    }
                } else if (ui.page == MP_GLOBAL2 && (i == 2u || d->fmt == F_ENUM)) {   /* RPT mode / DIV RATE name, no dial */
                    char value[16];const char *unit;param_format(d,shown,value,&unit);
                    str_cpy(value+str_len(value),unit,(unsigned)sizeof value-str_len(value));
                    cv_text((60-text_w(&FONT_C,value))/2,MINI_KNOB_VALUE_Y,&FONT_C,value,C_WHITE);
                } else if (d->fmt == F_DELAY) {
                    char value[12];const char *unit;param_format(d,shown,value,&unit);
                    cv_text((60-text_w(&FONT_C,value))/2,*unit?1u:MINI_KNOB_VALUE_Y,&FONT_C,value,C_WHITE);
                    if (*unit)cv_text((60-text_w(&FONT_C,unit))/2,21,&FONT_C,unit,C_GRAY);
                } else if(ui.page==MP_VOICE && i==0u && !dd_selected(TSEL->eng_req,(uint32_t)TSEL->p[P_E7])) {
                    const char *name=shown>=V_POLY && shown<=V_UNISON?d->names[shown]:"?";
                    cv_text((60-text_w(&FONT_C,name))/2,MINI_KNOB_VALUE_Y,&FONT_C,name,C_WHITE);   /* as ARP direction; LEGATO and UNISON are 60 px */
                } else {
                    /* ARP RATE stores N_DIV order; its pointer follows the knob order (slowest .. fastest). */
                    if(d->fmt==F_SIDECHAIN)mini_knob(-shown,0,127);
                    else if(mini_param_id(i)==P_ARATE)mini_knob(arp_rate_position((uint32_t)shown),0,NDIV_SHORT-1);
                    else if(d->fmt==F_REV)mini_knob_bipolar(127-shown,0,127);   /* mirrored: fully right = forward */
                    else mini_knob(shown,d->min,d->max);
                    if(ui.page==MP_HOME2 && (shown<d->min || shown>d->max)) {
                        /* Saturated pointer plus actual semitones in the open lower arc. */
                        char value[12];const char *unit;param_format(d,shown,value,&unit);
                        cv_text((60-text_w(&FONT_S,value))/2,31,&FONT_S,value,C_WHITE);
                    }
                }
            }
            cv_blit(i*MINI_CONTROL_W,MINI_KNOB_TOP);
        }

    }
    if (position_changed) mini_position(stamp >> 16,(stamp >> 8) & 255u,stamp & 255u);
    uint8_t frame_top=mini_control_all_frame_top();
    if(frame_top)mini_control_all_frame(frame_top,C_WHITE);
    /* Status is visible on the page explicitly opened for it; no automatic overlays. */
}
static void ui_draw(void)
{
    if(mini_edit_page(ui.page)!=ui.page)mini_page(ui.page);
    static uint8_t all_frame;
    uint8_t frame_top=mini_control_all_frame_top();
    cv_frame_top=frame_top;
    gfx_frame_begin();
    if(all_frame && all_frame!=frame_top) {
        mini_control_all_frame(all_frame,C_BLACK);
        ui.force=1;
    }
    mini_draw_content();
    all_frame=frame_top;
    gfx_frame_end();
    cv_frame_top=0;
}
/* Smoothstep on each half-beat: bright on the beat, 25% at its midpoint. */
static uint16_t mini_play_glow_level(void)
{
    uint32_t phase = clk_pos * 512u / BEAT_U;
    uint32_t x = phase < 256u ? 256u - phase : phase - 256u;
    uint32_t eased = x * x * (768u - 2u * x) / 65536u;
    return (uint16_t)(64u + 192u * eased / 256u);
}
/* PERFORM keys show `section`; the queued section or bar blinks. */
static int mini_perform_led(uint32_t section, int white, int black, int on)
{
    int blink = (fm1_ms/400u)%2u == 0;
    if (mini_section_req < 0) return on;
    if (black >= 0) return black == mini_section_req ? blink : on;
    return (uint32_t)mini_section_req == section && mini_bar_req == (uint32_t)white + 1u ? blink : on;
}
static void ui_leds(void)
{
    uint32_t i, b;
    int overlay = mini_button(B_SEQ) && !mini_clear_active && !mini_rec_pending;
    fm1_led_colour(panel.btn[B_PLAY], ms.play_colour);   /* Settings PLAY COLOUR: which of PLAY's LEDs every state below lights */
    fm1_led_buttons_bg(MINI_BUTTON_NS[ms.button_brightness - 1u]);
    /* Held SEQ, the SEQ page and mute editing use the keys as on/off switches: an off bar, section or track is dark
     * there, with no key floor and no probe glow under it. Everywhere else every key glows alike while sensing runs. */
    int dark = !mini_fx_open && !mini_button(B_FX) && (overlay || mini_mute_edit || mini_seq_edit);
    mini_touch_dark = (uint8_t)dark;
    fm1_led_keys_floor(mini_touch_enabled && !dark ? MINI_KEY_FLOOR_NS : 0u); /* VEL / pressure sensing: every key glows alike */
    fm1_led_button_backlight(panel.btn[B_REC], MINI_BUTTON_NS[ms.rec_brightness - 1u]);
    int glow = song.playing && ms.play_glow == 2u;
    fm1_led_button_level(glow ? panel.btn[B_PLAY] : FM1_NKEY, glow ? mini_play_glow_level() : 0u);
    for (i = 0; i < 27u; i++) {
        int white = mini_white(i), black = mini_black(i), on;
        if (mini_fx_open || mini_button(B_FX)) on = white >= 0 && (punch.req & (1u << white));
        else if (overlay) on = mini_perform_led(mini_section, white, black,
            white >= 0 ? mini_bar_enabled(mini_section, (uint32_t)white) : mini_perform() ? black == mini_section : ms.enabled[black]);
        else if (mini_mute_edit) on = white>=0 ? white<(int)NTRK && !trk[white].p[P_MUTE] :
            black==mini_section_req ? (fm1_ms/400u)%2u==0 : black==mini_section;
        else if (mini_seq_edit) {
            on = white >= 0 ? mini_bar_enabled(mini_edit_section, (uint32_t)white) :
                 mini_action == MA_TOGGLE ? black == mini_edit_section : !song.playing && ms.enabled[black];
            if (mini_perform()) on = mini_perform_led(mini_edit_section, white, black, on);
        }
        else if (brk_seq_on()) on = brk_seq_led(i);   /* KIT SEQ (breaks_keyseq.c) */
        else on = (int)((fm1_in.notes >> i) & 1u);
        if (!mini_fx_open && !mini_button(B_FX) && mini_seq_edit && mini_action == MA_COPY && mini_source >= 0 &&
            (mini_source >= (int)MINI_BARS ? black == mini_source - (int)MINI_BARS : white == mini_source)) on = (fm1_ms - mini_copy_since) % 1200u < 600u;
        fm1_led_key(14u+i,on);
    }
    b = mini_fx_open || mini_button(B_FX) ? B_FX : (ui.page == MP_HOME || ui.page == MP_HOME2) ? B_HOME : ui.page == MP_AMP || ui.page == MP_FILTER_ENV ? B_ENV :
        mini_is_fx_page(ui.page) ? B_FX :
        ui.page == MP_GLOBAL || ui.page == MP_GLOBAL2 || ui.page == MP_GLOBAL3 || ui.page == MP_SETTINGS ? B_GLO : ui.page == MP_SEQ ? B_SEQ :
        ui.page == MP_SOUND1 || ui.page == MP_VOICE || ui.page == MP_WAVES ? B_EDIT :
        ui.page == MP_SEL || mini_master_page(ui.page) || ui.page == MP_SCOPES ? B_SCL : ui.page == MP_ARP ? B_ARP : ui.page == MP_MODULATION || ui.page == MP_FILTER_MOD ? B_LFO : B_SAVE;
    /* Publish each LED once so the scan never sees a cleared, half-built frame. */
    for (i = 0; i < NB; i++)
        panel_led(i, i == B_ARP ? control_all_local(song.sel,P_AMODE) != 0 :
                     i == b || (i == B_PLAY && song.playing && !glow && clk_pos < BEAT_U/4u) ||
                     (i == B_REC && (song.rec || mini_count_rec)) || (i == B_OCTDN && mini_octave[song.sel] < 0) ||
                     (i == B_OCTUP && mini_octave[song.sel] > 0) ||
                     (control_all_held && (i == B_OCTDN || i == B_OCTUP)));
}

#include "minimal_reader.c"
