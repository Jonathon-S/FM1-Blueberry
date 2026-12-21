/* SPDX-License-Identifier: GPL-3.0-only */
/* Wavetable categories and four dedicated drum machines share the application. */
#include "dsp.c"
#include "analog_voice.h"
static uint32_t dd_selected(uint32_t engine,uint32_t selector);
#include "minimal_mod.c"
#include "eng_additive.c"
#include "percussion_presets.h"
_Static_assert(A_RECIPE_COUNT_9<=128 && A_RECIPE_COUNT_10<=128,"selector lock history covers128 selectors");
static uint32_t a_source_preset(uint32_t engine,uint32_t preset)
{
    return preset%A_PRESET_COUNTS[engine];
}
/* An ATMO texture (a procedural grain voice, wavetable_texture.h), not a plain noise bed. */
static int wt_atmo_texture(uint32_t engine,uint32_t selector)
{return engine==5u && (uint32_t)(WT_PATCHES[a_recipe_index_for(engine,selector,60u)].texture_mode-1u)<30u;}
static const param_desc_t *additive_desc_for(uint32_t engine,uint32_t selector,uint32_t k)
{
    uint32_t dedicated=dd_selected(engine,selector);
    if(dedicated && k<7u) {
        static const param_desc_t wave={"WAVE",F_PCT,0,127,64,0,0},drift={"DRIFT",F_PCT,0,127,0,0,0};   /* drums: 0 none .. 127 about +-50 cents */
        return k==1u?&wave:k==2u?&drift:k==0u?&A_MACRO_DESC[engine][0]:&DD_CONTROLS[dedicated-1u][k];
    }
    if(a_brk_index(engine,selector)) {   /* BREAKS (breaks.h): K2 HIT (a per-key swap, minimal_ui.c), the kit */
        static const param_desc_t hit={"HIT",F_INT,0,BRK_LOCK_MAX,0,0,0},   /* P_E1: a step lock 1 + key * 64 + hit, 0 none */
            kit={"KIT",F_INT,BRK_FIRST_SELECTOR,BRK_FIRST_SELECTOR+BRK_KIT_COUNT-1u,BRK_FIRST_SELECTOR,0,0};
        if(k==1u)return &hit;if(k==7u)return &kit;
    }
    if(a_brk_any(engine,selector) && k==2u) {   /* EDIT 1 K1 REV, read at note on (breaks.h) */
        static const param_desc_t rev={"REV",F_REV,0,127,0,0,0};   /* the reverse share: drawn mirrored, fully right = forward */
        return &rev;
    }
    if(a_glass_index(engine,selector) && (k==2u || k==4u || k==6u)) {   /* EDIT 1: RATI, SWEL, BEAT (wavetable_glass.h) */
        static const param_desc_t glass[3]={{"RATIO",F_PCT,0,127,64,0,0},{"SWELL",F_PCT,0,127,64,0,0},{"BEAT",F_PCT,0,127,64,0,0}};
        return &glass[k==2u?0:k==4u?1:2];
    }
    if(engine==5u && k==4u) {   /* ATMO texture EDIT 1: DENS (P_E4) */
        static const param_desc_t dens={"DENSITY",F_PCT,0,127,64,0,0};
        return &dens;
    }
    static const param_desc_t perc={"SOUND",F_INT,0,A_RECIPE_COUNT_9+BRK_KIT_COUNT+BRK_SINGLE_COUNT-1,0,0,0}   /* kits and single hits too */,metal={"SOUND",F_INT,0,A_PRESET_COUNT_10-1,0,0,0};
    static const param_desc_t wave={"WAVE",F_PCT,0,127,64,0,0},key={"KEY",F_DRIFT,64,127,64,0,0},   /* ATMO: P_E5 tunes the bed to the note */
        drift={"DRIFT",F_DRIFT,64,127,64,0,0},res={"RES",F_PCT,0,127,64,0,0},
        noise={"NOISE",F_PCT,0,127,0,0,0};
    if(k==1u)return &wave;if(k==5u)return engine==5u?&key:&drift;if(k==3u)return &res;if(k==6u)return &noise;
    if(k==7u && engine>=N_BASE_ENGINES)return engine==ENGI_PERC?&perc:&metal;
    static const param_desc_t bell={"VOICE",F_PCT,0,A_RECIPE_COUNT_7+WT_GLASS_COUNT-1u,0,0,0};   /* its glass selectors too */
    if(k==7u && engine==WT_GLASS_ENGINE)return &bell;
    return &A_MACRO_DESC[a_source_category(engine)][k%8u];
}
static const param_desc_t *additive_desc(const track_t *t,uint32_t k)
{
    return additive_desc_for(t->eng_req,(uint32_t)t->p[P_E7],k);
}
/* SIDECHAIN (HOME 2 K4, P_ANALOG below 0): every sound in the KICK category and the BREAKS kits, whose kick keys duck
 * (brk_kick_note). Others keep ANALOG there. */
static uint32_t mini_category_of(uint32_t engine,uint32_t preset);
static int wt_sidechain_sound(uint32_t engine,uint32_t selector)
{
    uint32_t single=a_brk_single(engine,selector),glass=a_glass_index(engine,selector);
    if(single)return brk_single_role(single-1u)==0u;
    if(glass)return mini_category_of(engine,A_PRESET_COUNT_7+glass-1u)==ENGI_DRUM;   /* MINI_CAT_KICK */
    return dd_selected(engine,selector)==DD_KICK || a_brk_index(engine,selector);
}
static const param_desc_t *dd_source_desc(uint32_t engine,uint32_t selector,uint32_t code)
{
    /* EDIT 1 controls on the otherwise hidden MOVE RATE code: glass FADE, ATMO texture RATE. */
    static const param_desc_t fade={"FADE",F_PCT,0,127,64,0,0},rate={"RATE",F_PCT,0,127,64,0,0};
    if(code==P_MOVE_RATE && a_glass_index(engine,selector))return &fade;
    if(code==P_MOVE_RATE && wt_atmo_texture(engine,selector))return &rate;
    uint32_t kind=dd_selected(engine,selector),k=dd_control_index(code);
    static const param_desc_t sidechain={"SIDECHAIN",F_SIDECHAIN,-127,0,0,0,0};
    if(code==P_ANALOG && wt_sidechain_sound(engine,selector))return &sidechain;
    return kind && k<3u && k!=1u?&DD_CONTROLS[kind-1u][k]:0; /* DEC (index1) is the track's P_DEC */
}
/* Hidden former BODY/MOTION and consolidated source slots cannot be locked,
 * randomized or applied by Control All. Persisted array indices remain bounded. */
/* Knobs that do nothing useful, so they have no knob, no Control All entry and no randomise (kept out of
 * wt_param_enabled: that one sits in the per-step lock path). ATMO beds and textures read pitch only through KEY
 * (HOME2 K3, P_E5, wavetable_key.h): PITCH, vibrato and GLIDE get their knobs once KEY is above 0
 * (wt_track_param_hidden); ANALOG stays hidden; and MOVE (a per-hit wobble of WAVE) is too faint on ATMO and on SNARE/CLAP/HAT.
 * SNARE and HAT TUNE (P_GLIDE) only repeated HOME2 PITCH, which spans +-24 semitones on those two instead. */
static int wt_param_hidden(uint32_t engine,uint32_t selector,uint32_t code)
{
    uint32_t kind=dd_selected(engine,selector);
    if(a_brk_any(engine,selector))   /* BREAKS kits and single hits: samples; PITCH (P_TRANS) transposes */
        return code==P_MOVE_RATE || code==P_MOVE_DEPTH || code==P_GLIDE || (code==P_ANALOG && !wt_sidechain_sound(engine,selector)) || code==P_E5 || code==P_COUNT+MOD_VIB_RATE || code==P_COUNT+MOD_VIB_DEPTH;
    if(a_glass_index(engine,selector))return code==P_MOVE_DEPTH;   /* MOVE wobbles a wavetable; a glass voice has none (RATE is its FADE) */
    if(kind>DD_KICK)return code==P_MOVE_RATE || code==P_MOVE_DEPTH || (kind!=DD_CLAP && code==P_GLIDE);
    return engine==5u && (code==P_TRANS || code==P_ANALOG || code==P_GLIDE || code==P_MOVE_DEPTH ||
                          code==P_COUNT+MOD_VIB_RATE || code==P_COUNT+MOD_VIB_DEPTH ||
                          ((code==P_MOVE_RATE || code==P_E4) && !wt_atmo_texture(engine,selector)));   /* a bed has no texture */
}
/* The track's own answer: with ATMO KEY above 0 the note's pitch is heard, so its pitch controls have knobs. */
static int wt_track_param_hidden(const track_t *t,uint32_t code)
{
    if(t->eng_req==5u && t->p[P_E5]>64 && (code==P_TRANS || code==P_GLIDE || code==P_COUNT+MOD_VIB_RATE || code==P_COUNT+MOD_VIB_DEPTH))return 0;
    return wt_param_hidden(t->eng_req,(uint32_t)t->p[P_E7],code);
}
static int wt_param_enabled(uint32_t engine,uint32_t selector,uint32_t code)
{
    uint32_t kind=dd_selected(engine,selector);
    if(a_brk_any(engine,selector))return code<=P_E2 || (code>P_E6 && code!=P_WAVE_A && code!=P_WAVE_B && (code!=P_ANALOG || wt_sidechain_sound(engine,selector)));   /* BREAKS: TONE (DJ), HIT, REV (P_E2), KIT; SIDECHAIN on kits and kick hits */
    if(code==P_ANALOG)return 1; /* KICK: SIDECHAIN; everything else ANALOG. */
    if(code==P_WAVE_A || code==P_WAVE_B)return wt_endpoints_available(engine) && !a_glass_index(engine,selector);
    if(!kind)return code==P_E3?0:code==P_E2?a_glass_index(engine,selector)!=0:code==P_E4?a_glass_index(engine,selector) || wt_atmo_texture(engine,selector):1; /* RES (P_E3) keeps its preset value, without a knob */
    return !(kind==DD_CLAP && code==P_E4) && !(kind==DD_HAT && code==P_ALLOC);   /* SNARE WIRE (P_E4) has a knob; CLAP WIDTH and HAT OPEN DECAY are not read by the model */
}
#define UE(n,k,c,p) {n,{"SOUND","DETAIL"}, \
 {{"TONE",F_PCT,0,127,64,0,0},{"BODY",F_PCT,0,127,64,0,0}, \
  {"MOTION",F_PCT,0,127,64,0,0},{"SHAPE",F_PCT,0,127,64,0,0}, \
  {"MIX",F_PCT,0,127,64,0,0},{"TUNE",F_PCT,0,127,64,0,0}, \
  {"NOISE",F_PCT,0,127,0,0,0},{"VOICE",F_INT,0,A_RECIPE_COUNT_##k-1+A_EXTRA_COUNT(k),0,0,0}}, \
 A_PRESETS_##k,A_PRESET_COUNT_##k,-1,additive_note_on,additive_render,c,{P_E0,P_E1,P_E2,P_E3},p,0,additive_desc,0,1,additive_done}
static const engine_t A_ENGINES[NENGINES] __attribute__((section(".c1_text.tables")))={   /* in RAM: read for every voice and block */
 UE("BASS",0,0xDCA7,8),UE("PADS",1,0xA59F,8),UE("LEAD",2,0xFC89,8),UE("KEYS",3,0xFEF0,8),
 UE("DRUM",4,0xF92C,DRUM_VOICE_BUDGET),UE("ATMO",5,0x7E77,8),UE("CHIP",6,0x7F9F,8),UE("BELL",7,0xFEF0,8),UE("BASIC",8,0xBDF7,8),UE("PERC",9,0xF92C,4),UE("METAL",10,0xF92C,4)
};
#undef UE
static const engine_t *const ENGINES[NENGINES]={&A_ENGINES[0],&A_ENGINES[1],&A_ENGINES[2],&A_ENGINES[3],&A_ENGINES[4],&A_ENGINES[5],&A_ENGINES[6],&A_ENGINES[7],&A_ENGINES[8],&A_ENGINES[9],&A_ENGINES[10]};
static int16_t preset_trim(uint32_t e,uint32_t pi){return A_PRESET_TRIM[a_source_category(e)][a_source_preset(e,pi)];}
/* The inherited host harness polls this at block boundaries. No DX bank is present. */
static void fm6_poll(void) {}

#include "wavetable_catalogue.h"
