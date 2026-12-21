/* SPDX-License-Identifier: GPL-3.0-only */
/* Existing E0..E6 values are ordinary saved/recorded/Control All parameters.
 * Machine controls latch at the next hit; pitch/AMP/FX remain live. */
/* Fixed-mono drums reuse their otherwise unused voice controls for source1-3,
 * leaving E0-E2 independent for the common HOME performance macros. */
enum {DD_KICK=1,DD_SNARE,DD_CLAP,DD_HAT};
#define DD_HAT_TONE 94 /* HOME TONE default: track high-pass index ~56.5 (30*482/256), -3 dB ~236 Hz */
static const uint8_t DD_CODES[7]={P_GLIDE,P_DEC,P_ALLOC,P_E3,P_E4,P_E5,P_E6};
/* DEC (index1) is the track's own ENV DEC, never a source-control code. */
static uint32_t dd_control_index(uint32_t code)
{for(uint32_t k=0;k<7;k++)if(k!=1u && code==DD_CODES[k])return k;return 7u;}
static const param_desc_t DD_CONTROLS[4][7]={
    {{"TUNE",F_SEMI,-24,24,0,0,0},{"DEC",F_TIME,0,127,86,0,0},
     {"SWEEP",F_PCT,0,127,30,0,0},{"SWEEP TIME",F_DSHORT,0,127,39,0,0},
     {"PUNCH",F_PCT,0,127,50,0,0},{"CLICK",F_PCT,0,127,48,0,0},{"DRIVE",F_PCT,0,127,12,0,0}},
    {{"TUNE",F_SEMI,-24,24,0,0,0},{"DEC",F_TIME,0,127,69,0,0},
     {"NOISE MIX",F_PCT,0,127,78,0,0},{"COLOUR",F_PCT,0,127,33,0,0},
     {"WIRE",F_PCT,0,127,48,0,0},{"SNAP",F_PCT,0,127,50,0,0},{"DRIVE",F_PCT,0,127,8,0,0}},
    {{"COLOUR",F_PCT,0,127,32,0,0},{"DEC",F_TIME,0,127,79,0,0},
     {"GAP",F_INT,2,30,11,0,"ms"},{"HITS",F_INT,2,5,4,0,0},
     {"WIDTH",F_DWIDTH,0,127,28,0,0},{"DIFFUSE",F_PCT,0,127,90,0,0},{"DRIVE",F_PCT,0,127,8,0,0}},
    {{"TUNE",F_SEMI,-24,24,0,0,0},{"DEC",F_TIME,0,127,55,0,0},
     {"OPEN DECAY",F_DTIME,0,127,65,0,0},{"NOISE MIX",F_PCT,0,127,48,0,0},
     {"COLOUR",F_PCT,0,127,64,0,0},{"OPEN",F_PCT,0,127,0,0,0},
     {"DRIVE",F_PCT,0,127,0,0,0}}
};
/* Every machine's decay (index1) is the track's ENV DEC (P_DEC), on the synth DEC time scale.
 * KICK derives its body fall from it (dd_kick_env_fall), the others a T60 in ms (dd_dec_ms). */
static uint32_t dd_parameter_code(uint32_t kind,uint32_t index)
{(void)kind;return DD_CODES[index];}
/* MOVE occupies the first two EDIT slots; remaining source knobs follow (decay lives on ENV). The former
 * source DRIVE (index 6, P_E6) is retired: drums use the track DRIVE on HOME. */
static uint32_t dd_edit_index(uint32_t kind,uint32_t slot)
{static const uint8_t indices[4][6]={{0,2,3,4,5,7},{0,2,3,5,7,7},{0,2,3,5,7,7},{0,3,4,5,7,7}};return slot<6u?indices[kind-1u][slot]:7u;}
/* HAT: MOVE, TUNE and OPEN DECAY have no knob there, so NOISE MIX, COLOUR and OPEN share the first EDIT page
 * (K1..K3) and the hat has no second one (dd_edit_pages). */
/* 6 Dec 2026: one EDIT page each for SNARE (NOIS COLR SNAP WIRE), CLAP (COLR GAP HITS DIFF) and HAT (NOIS COLR OPEN);
 * CLAP WIDTH and HAT OPEN DECAY are not read by the model, so they have no knob. KICK keeps MOVE first, two pages. */
static uint32_t dd_edit_pages(uint32_t kind){return kind>DD_KICK?1u:2u;}   /* 0 (not a drum): ED1 and VOICE */
static uint32_t dd_edit_code(uint32_t kind,uint32_t slot)
{static const uint8_t layout[3][8]={{2,3,5,4,7,7,7,7},{0,2,3,5,7,7,7,7},{3,4,5,7,7,7,7,7}};   /* SNARE, CLAP, HAT: DD_CODES index */
 if(kind>DD_KICK){uint32_t k=slot<8u?layout[kind-2u][slot]:7u;return k<7u?DD_CODES[k]:255u;}
 if(slot<2u)return slot?P_MOVE_DEPTH:P_MOVE_RATE;uint32_t k=dd_edit_index(kind,slot-2u);return k<7u?DD_CODES[k]:255u;}
