/* SPDX-License-Identifier: GPL-3.0-only */
/* The original nine and two appended categories share one renderer and asset bank. */
/* Categories (browse lists): ids 0..8 are the melodic engines' own; drums are sorted by sound (6 Dec 2026): 4 KICK
 * (the DRUM engine, whose SNARE/CLAP/HAT models are placed in their own categories), 9 PERC (PERC with the METAL
 * engine's presets placed in it), 10 SNARE (the METAL engine's id, whose own list is now empty), 11 KIT (the BREAKS
 * kits), 12 HAT, 13 CLAP. Songs store engine and preset, never the category. */
#define MINI_CAT_KICK ENGI_DRUM
#define MINI_CAT_PERC ENGI_PERC
#define MINI_CAT_SNARE ENGI_METAL
#define MINI_CAT_BREAKS NENGINES   /* KIT */
#define MINI_CAT_HAT (NENGINES+1u)
#define MINI_CAT_CLAP (NENGINES+2u)
#define MINI_CATEGORIES (NENGINES+3u)
/* Browse order (ALGORITHM knob, STARTUP ALGORITHM): alphabetical. */
static const uint8_t MINI_CATEGORY_ORDER[MINI_CATEGORIES]={   /* ATMO BASIC BASS BELL CHIP CLAP HAT KEYS KICK KIT LEAD PADS PERC SNARE */
    5,8,0,7,6,MINI_CAT_CLAP,MINI_CAT_HAT,3,MINI_CAT_KICK,MINI_CAT_BREAKS,2,1,MINI_CAT_PERC,MINI_CAT_SNARE};
static uint32_t mini_category_rank(uint32_t category)
{for(uint32_t i=0;i<MINI_CATEGORIES;i++)if(MINI_CATEGORY_ORDER[i]==category)return i;return 0;}
_Static_assert(BRK_FIRST_SELECTOR==A_RECIPE_COUNT_9,"BREAKS selectors follow the PERC bank");
_Static_assert(A_PRESET_COUNT_10==5u && A_PRESET_COUNT_4==4u,"METAL and DRUM presets placed below");
static const char *const MINI_ENGINE_LABELS[MINI_CATEGORIES] = {"BASS","PADS","LEAD","KEYS","KICK","ATMO","CHIP","BELL","BASIC","PERC","SNARE","KIT","HAT","CLAP"};
static const uint8_t MINI_HOME[4] = {P_E0,P_E1,P_DIST,P_LEVEL};
/* SND (engines without wave endpoints): MOVE RATE/DEPTH. RES (P_E3) and NOISE (P_E6) have no knob. */
static const uint8_t MINI_SOUND[4] = {P_MOVE_RATE,P_MOVE_DEPTH,255,255};
#include "minimal_user_presets.h"
#include "wavetable_display.h"
/* Categories are browse lists, decoupled from engines. A category lists its own engine's presets, then any engine's
 * sound placed in it here; a placed sound browses only under its category and always plays on its own engine, so
 * choosing it switches the track's engine. Entries are refs: engine << 8 | that engine's preset. */
typedef struct {uint8_t category,engine,preset;} mini_placed_t;
static const mini_placed_t MINI_PLACED[]={   /* the BELL engine's glass voices (wavetable_glass.h): pads, then basses */
    {1,WT_GLASS_ENGINE,A_PRESET_COUNT_7+0u},{1,WT_GLASS_ENGINE,A_PRESET_COUNT_7+1u},
    {0,WT_GLASS_ENGINE,A_PRESET_COUNT_7+2u},{0,WT_GLASS_ENGINE,A_PRESET_COUNT_7+3u},{0,WT_GLASS_ENGINE,A_PRESET_COUNT_7+4u},
    {0,WT_GLASS_ENGINE,A_PRESET_COUNT_7+5u},
#include "minimal_glass_placed.h"   /* the adopted glass voices (tools/gen_glass_bank.py) */
    /* The DRUM engine's models by sound (KICK stays in its own list), the METAL presets in PERC. */
    {MINI_CAT_SNARE,ENGI_DRUM,1},{MINI_CAT_CLAP,ENGI_DRUM,2},{MINI_CAT_HAT,ENGI_DRUM,3},
    {MINI_CAT_PERC,ENGI_METAL,0},{MINI_CAT_PERC,ENGI_METAL,1},{MINI_CAT_PERC,ENGI_METAL,2},{MINI_CAT_PERC,ENGI_METAL,3},{MINI_CAT_PERC,ENGI_METAL,4},
#define MINI_BREAKS(k,name) {MINI_CAT_BREAKS,BRK_ENGINE,A_PRESET_COUNT_9+(k)},   /* the BREAKS kits (breaks.h) */
    BRK_KITS_X(MINI_BREAKS)};
#define MINI_REF(e,p) ((uint32_t)(e)<<8|(uint32_t)(p))
#define MINI_REF_ENGINE(r) (((r)>>8)%NENGINES)
#define MINI_REF_PRESET(r) ((r)&255u)
/* A preset of an engine: its generated bank, then its glass voices or BREAKS kits. */
static const preset_t *mini_preset_def(uint32_t engine,uint32_t preset)
{
    const engine_t *e=ENGINES[engine%NENGINES];
    if(preset<e->npresets)return &e->presets[preset];
    if(engine%NENGINES==BRK_ENGINE && preset<a_preset_count(engine))return &BRK_PRESETS[preset-e->npresets];
    return engine%NENGINES==WT_GLASS_ENGINE && preset<a_preset_count(engine)?&WT_GLASS[preset-e->npresets].preset:&e->presets[preset%e->npresets];
}
/* The selector a preset plays: a glass voice's is its position after the BELL recipes (the audition data leaves e[7] 0). */
static uint32_t mini_preset_selector(uint32_t engine,uint32_t preset)
{
    engine%=NENGINES;uint32_t own=ENGINES[engine]->npresets;
    return engine==WT_GLASS_ENGINE && preset>=own && preset<a_preset_count(engine)?A_RECIPE_COUNT_7+preset-own:(uint32_t)mini_preset_def(engine,preset)->e[7];
}
/* A kit hit as its own sound (breaks.h single hits): its category by role. MINI_CATEGORIES for anything else. */
static uint32_t mini_single_category(uint32_t engine,uint32_t preset)
{
    static const uint8_t role[5]={MINI_CAT_KICK,MINI_CAT_SNARE,MINI_CAT_HAT,MINI_CAT_CLAP,MINI_CAT_PERC};
    uint32_t first=A_PRESET_COUNT_9+BRK_KIT_COUNT;
    return engine==BRK_ENGINE && preset>=first && preset<a_preset_count(BRK_ENGINE)?role[brk_single_role(preset-first)%5u]:MINI_CATEGORIES;
}
/* Presets kept for old songs but listed in no category (8 Dec 2026: BASIC holds only the plain waves). A song or STARTUP
 * that names one plays SINE instead (minimal_init.c). */
static int mini_preset_retired(uint32_t engine,uint32_t preset){return engine==8u && preset<2u;}   /* BASIC PURE, SUB ZERO */
#define MINI_BASIC_SINE 2u
static uint32_t mini_category_of(uint32_t engine,uint32_t preset)
{
    for(uint32_t i=0;i<NELEM(MINI_PLACED);i++)if(MINI_PLACED[i].engine==engine && MINI_PLACED[i].preset==preset)return MINI_PLACED[i].category;
    uint32_t single=mini_single_category(engine,preset);
    return single<MINI_CATEGORIES?single:engine;
}
/* Single hits placed outside their engine's category (PERC's own list already holds the PERC-role ones). */
#define MINI_SINGLES_FOR(category,h,BODY) \
    if((category)!=BRK_ENGINE)for(uint32_t h=A_PRESET_COUNT_9+BRK_KIT_COUNT;h<a_preset_count(BRK_ENGINE);h++) \
        if(mini_single_category(BRK_ENGINE,h)==(category)){BODY}
static uint32_t mini_track_category(const track_t *t){return mini_category_of(t->eng_req,t->preset);}
static const char *mini_ref_name(uint32_t ref){return mini_preset_def(MINI_REF_ENGINE(ref),MINI_REF_PRESET(ref))->name;}
static uint32_t mini_own_fixed_at(uint32_t category,uint32_t position)
{
    if(category!=3u)return position;
    return !position?MINI_KEYS_FIRST_PRESET:position<=MINI_KEYS_FIRST_PRESET?position-1u:position;
}
/* FIXED order: the own presets (KEYS opens on its first pick), then the placed sounds in table order. */
static uint32_t mini_preset_fixed_at(uint32_t category,uint32_t position)
{
    category%=MINI_CATEGORIES;uint32_t own=category<NENGINES?a_preset_count(category):0u;
    for(uint32_t q=0;q<own;q++){uint32_t p=q<A_PRESET_COUNTS[category]?mini_own_fixed_at(category,q):q;
        if(mini_category_of(category,p)==category && !mini_preset_retired(category,p) && !position--)return MINI_REF(category,p);}
    for(uint32_t i=0;i<NELEM(MINI_PLACED);i++)
        if(MINI_PLACED[i].category==category && MINI_PLACED[i].engine!=category && !position--)return MINI_REF(MINI_PLACED[i].engine,MINI_PLACED[i].preset);
    MINI_SINGLES_FOR(category,h,if(!position--)return MINI_REF(BRK_ENGINE,h);)
    return MINI_REF(category%NENGINES,0u);
}
static uint32_t mini_preset_count(uint32_t category)
{
    category%=MINI_CATEGORIES;uint32_t n=0,own=category<NENGINES?a_preset_count(category):0u;
    for(uint32_t p=0;p<own;p++)n+=mini_category_of(category,p)==category && !mini_preset_retired(category,p);
    for(uint32_t i=0;i<NELEM(MINI_PLACED);i++)n+=MINI_PLACED[i].category==category && MINI_PLACED[i].engine!=category;
    MINI_SINGLES_FOR(category,h,n++;)
    return n;
}
static uint32_t mini_preset_fixed_position(uint32_t category,uint32_t ref)
{
    for(uint32_t i=0,n=mini_preset_count(category);i<n;i++)if(mini_preset_fixed_at(category,i)==ref)return i;
    return 0;
}
/* PRESET ORDER SHUFFLE: per-boot key; browsing order only, stored preset IDs stay real. */
static uint32_t mini_preset_key;
/* Keyed bijection of [0,n) without a RAM table: odd-multiply/add/xorshift rounds over the
 * next power of two, cycle-walking back into range (the walk stays on x's own cycle). */
static uint32_t mini_preset_shuffle(uint32_t category,uint32_t n,uint32_t x)
{
    uint32_t bits=0;while((1u<<bits)<n)bits++;
    uint32_t mask=(1u<<bits)-1u,shift=(bits+1u)/2u,key=mini_preset_key^(category*0x9E3779B9u);
    if(!bits)return 0;
    do for(uint32_t r=0;r<3u;r++) {
        uint32_t k=key>>(r*10u);
        x=(x*((k<<1)|1u)+(k>>5))&mask;x^=x>>shift;
    } while(x>=n);
    return x;
}
/* The ref at a browse position of a category, in the current PRESET ORDER. */
static uint32_t mini_preset_at(uint32_t category,uint32_t position)
{
    uint32_t n=mini_preset_count(category);
    return mini_preset_fixed_at(category,ms.preset_order && position<n?mini_preset_shuffle(category,n,position):position);
}
static uint32_t mini_preset_position(uint32_t category,uint32_t ref)
{
    uint32_t fixed=mini_preset_fixed_position(category,ref),n=mini_preset_count(category);
    if(!ms.preset_order)return fixed;
    for(uint32_t i=0;i<n;i++)if(mini_preset_shuffle(category,n,i)==fixed)return i;
    return fixed;
}
static void mini_preset_label(char out[12], const char *name) { str_cpy(out,name,12); }
