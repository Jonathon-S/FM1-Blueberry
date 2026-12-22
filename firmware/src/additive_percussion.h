/* SPDX-License-Identifier: GPL-3.0-only */
static int a_is_percussion(uint32_t engine)
{return engine==ENGI_DRUM || engine==ENGI_PERC || engine==ENGI_METAL;}
static uint32_t a_source_category(uint32_t engine){return engine;}
/* Glass voices (wavetable_glass.h) are BELL-engine presets and selectors after its generated bank. */
#define WT_GLASS_ENGINE ENGI_BELL
#define WT_GLASS_SHIPPED 6u   /* the hand-made glass voices; then the adopted audition set (wavetable_glass_bank.h) */
#define WT_GLASS_COUNT (WT_GLASS_SHIPPED+96u)
/* BREAKS kits (breaks.h) are PERC-engine presets and selectors after its generated bank. */
#define BRK_ENGINE ENGI_PERC
#define BRK_KIT_COUNT 59u   /* breaks_data.h BRK_KITS_IN_DATA */
#define BRK_SINGLE_COUNT 54u   /* breaks_data.h BRK_SINGLES_IN_DATA: the clean stored hits offered as single-hit presets, after the kits */
#define A_EXTRA_COUNT(e) ((e)==WT_GLASS_ENGINE?WT_GLASS_COUNT:(e)==BRK_ENGINE?BRK_KIT_COUNT+BRK_SINGLE_COUNT:0u)
static uint32_t a_extra_count(uint32_t engine){return A_EXTRA_COUNT(engine);}
static uint32_t a_preset_count(uint32_t engine)
{engine%=NENGINES;return A_PRESET_COUNTS[engine]+a_extra_count(engine);}
static uint32_t a_selector_count(uint32_t engine)
{engine%=NENGINES;return A_RECIPE_COUNTS[engine]+a_extra_count(engine);}
/* 1 + the BREAKS kit a selector plays, 0 for anything else. */
static uint32_t a_brk_index(uint32_t engine,uint32_t selector)
{engine%=NENGINES;return engine==BRK_ENGINE && selector>=A_RECIPE_COUNTS[engine] && selector<A_RECIPE_COUNTS[engine]+BRK_KIT_COUNT?selector-A_RECIPE_COUNTS[engine]+1u:0u;}
/* 1 + the stored hit a single-hit selector plays (after the kits), 0 for anything else; a_brk_any: a kit or a single hit. */
static uint32_t a_brk_single(uint32_t engine,uint32_t selector)
{engine%=NENGINES;uint32_t f=A_RECIPE_COUNTS[BRK_ENGINE]+BRK_KIT_COUNT;return engine==BRK_ENGINE && selector>=f && selector<a_selector_count(engine)?selector-f+1u:0u;}
static uint32_t a_brk_any(uint32_t engine,uint32_t selector){return a_brk_index(engine,selector) || a_brk_single(engine,selector);}
/* 1 + the glass voice a selector plays, 0 for a wavetable recipe. */
static uint32_t a_glass_index(uint32_t engine,uint32_t selector)
{engine%=NENGINES;return engine==WT_GLASS_ENGINE && selector>=A_RECIPE_COUNTS[engine] && selector<a_selector_count(engine)?selector-A_RECIPE_COUNTS[engine]+1u:0u;}
/* A glass selector reads the engine's first recipe wherever a recipe table is indexed (budget, limits); its sound,
 * envelope and gain come from its own table. */
static uint32_t a_recipe_index_for(uint32_t engine,uint32_t preset,uint32_t note)
{(void)note;engine%=NENGINES;return A_RECIPE_MAP[engine][a_glass_index(engine,preset)?0u:preset%A_RECIPE_COUNTS[engine]];}
static uint32_t a_recipe_index(const track_t *t,uint32_t engine,uint32_t note)
{return a_recipe_index_for(engine,(uint32_t)t->p[P_E7],note);}
