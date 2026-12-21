/* SPDX-License-Identifier: GPL-3.0-only */
/* Canonical parameters keep evolving; only a worker's bounded render borrows the overlay. */
#define CONTROL_ALL_SLOTS 48u
#define CONTROL_ALL_RAMP 24u /* 17.4 ms at 32 frames / 44.1 kHz. */
static struct {
    uint16_t code;
    int16_t target, q[NTRK], step[NTRK], to[NTRK], base[NTRK]; /* Q8, including signed sound controls. */
    uint8_t mask, held, left[NTRK], ramping, outgoing;
    const char *label;
} control_all[CONTROL_ALL_SLOTS] __attribute__((section(".pool")));
_Static_assert(__builtin_offsetof(__typeof__(control_all[0]),left)==70,"preserve existing ramp-array offset");
_Static_assert(__builtin_offsetof(__typeof__(control_all[0]),label)==80,"ramp mask reuses entry padding");
_Static_assert(__builtin_offsetof(__typeof__(control_all[0]),outgoing)==79,"outgoing mask reuses remaining padding");
_Static_assert(NTRK==8,"full-track Control All fast paths require eight tracks");
static uint8_t control_all_count, control_all_held;
static uint8_t control_all_prob; /* Held track PROB overlay + 1 (0: none); ms.track_probability is never written. */
/* A track not on CRUSH starts (and ends) the borrowed CRUSH dry, as an ordinary BIT turn does. */
static int16_t control_all_underlying(uint32_t i,uint32_t track)
{
    uint32_t code=control_all[i].code;
    if(code==P_IMIX && trk[track].p[P_ITYPE]!=IT_CRUSH)return 0;
    return code>=MINI_LOCAL_PARAMS?song.g[code-MINI_LOCAL_PARAMS]:mini_local_value(track,code);
}
static uint8_t control_all_track_mask;
static uint32_t control_all_stamp[NTRK][2];
static int32_t control_pitch_q[NTRK]; /* 1/4096 semitone; never changes note identities. */
static int16_t control_pitch_target[NTRK];
static int32_t control_pitch_step[NTRK];
static uint8_t control_pitch_left[NTRK];
static int16_t *control_all_value(uint32_t track, uint32_t code)
{
    if (code >= MINI_LOCAL_PARAMS) return &song.g[code - MINI_LOCAL_PARAMS];
    return code >= P_COUNT ? &trk[track].mod[code-P_COUNT] : &trk[track].p[code];
}
/* Switches and lists (waves, delay TIME, ARP RATE / DIR, RPT RATE) have no meaningful values in
 * between: held, they change at once; released, they hold until the other knobs' return ends. */
static MINI_RARE int control_all_step(uint32_t code)   /* out of line: only ramps ask, never a settled block */
{
    return code==P_AON || code==P_ITYPE || code==P_AMODE || code==P_WAVE_A || code==P_WAVE_B ||
           code==P_ARATE || code==P_AORDER || code==MINI_LOCAL_PARAMS+G_DTIME ||
           code==MINI_LOCAL_PARAMS+G_ROLL || code==MINI_LOCAL_PARAMS+G_CLOCK;
}
/* List-valued knobs Control All takes (other F_ENUM knobs are not turned). */
static int control_all_list(uint32_t code)
{
    return code==P_WAVE_A || code==P_WAVE_B || code==P_AMODE || code==P_ARATE || code==P_AORDER ||
           code==MINI_LOCAL_PARAMS+G_ROLL;
}
/* Codes whose meaning is their label: one entry per (code, label). */
static int control_all_labelled(uint32_t code)
{return (code>=P_E0 && code<P_COUNT) || dd_control_index(code)<3u || code==P_ANALOG;}
/* Out of line: control_all_refresh is size-pinned in hot_layout.ld. */
static __attribute__((noinline)) void control_all_ramp(uint32_t i,uint32_t t,int16_t target)
{
    control_all[i].to[t]=target;
    uint32_t step=control_all_step(control_all[i].code);
    if(step && control_all[i].held) {
        control_all[i].q[t]=(int16_t)(target*256);control_all[i].step[t]=0;control_all[i].left[t]=0;
        control_all[i].ramping&=(uint8_t)~(1u<<t);return;
    }
    control_all[i].step[t]=step?0:(int16_t)((target*256-control_all[i].q[t])/(int32_t)CONTROL_ALL_RAMP);
    control_all[i].left[t]=CONTROL_ALL_RAMP;
    control_all[i].ramping|=(uint8_t)(1u<<t);
}
static int control_all_applies(uint32_t code,const char *label,uint32_t engine,uint32_t selector);
/* AMP knobs that switch AENV on: synth ATK..REL; drum ATK, and DEC where the envelope (not the
 * dedicated source) decays. */
static int mini_amp_enables(uint32_t engine,uint32_t selector,uint32_t code)
{
    if(code<P_ATK || code>P_REL)return 0;
    return !a_is_percussion(engine) || code==P_ATK || (code==P_DEC && !dd_selected(engine,selector));
}
/* AMP and CRUSH knobs sound on every track: while one is held, its tracks also borrow
 * AENV on / the CRUSH insert. */
static int control_all_enabled_by(uint32_t first,uint32_t last,uint32_t engine,uint32_t selector)
{
    for(uint32_t i=0;i<control_all_count;i++) {
        uint32_t code=control_all[i].code;
        if(control_all[i].held && code>=first && code<=last && (first!=P_ATK || mini_amp_enables(engine,selector,code)) &&
            control_all_applies(code,control_all[i].label,engine,selector))return 1;
    }
    return 0;
}
static int control_all_applies(uint32_t code,const char *label,uint32_t engine,uint32_t selector)
{
    if(wt_param_hidden(engine,selector,code))return 0;
    if(code>=P_COUNT)return code<MINI_LOCAL_PARAMS;
    if(!wt_param_enabled(engine,selector,code))return 0;
    if(code==P_AON)return control_all_enabled_by(P_ATK,P_REL,engine,selector);
    if(code==P_ITYPE)return control_all_enabled_by(P_IA,P_IMIX,engine,selector);
    const param_desc_t *d=&TP[code];
    if(code==P_ANALOG) {
        const param_desc_t *source=dd_source_desc(engine,selector,code);
        if(source)d=source;
        if(!str_eq(label,d->label))return 0;
    }
    if(dd_control_index(code)<3u) {
        const param_desc_t *source=dd_source_desc(engine,selector,code);
        if(source)d=source;
        else if(code!=P_GLIDE || dd_selected(engine,selector))return 0; /* Melodic GLIDE keeps its track descriptor. */
        if(!str_eq(label,d->label))return 0;
    }
    if(code>=P_E0 && code<=P_E7) {
        if(code==P_E1 && a_brk_index(engine,selector))return 0;   /* BREAKS HIT is a per-key swap, not a parameter */
        const engine_t *e=ENGINES[engine];
        d=additive_desc_for(engine,selector,code-P_E0);
        if(!d)d=&e->edit[code-P_E0];
        if(!d->label || !str_eq(label,d->label))return 0;
    }
    if(!d->label || (d->fmt==F_ENUM && !control_all_list(code)) || d->max<=d->min)return 0;
    if((code==P_SUS || code==P_REL) && a_is_percussion(engine))return 0; /* drums: attack-decay */
    return 1;
}
static int control_all_applicable(uint32_t track,uint32_t code,const char *label)
{
    return control_all_applies(code,label,trk[track].eng_req,(uint32_t)mini_local_value(track,P_E7));
}
static int control_all_bound_applicable(uint32_t i,uint32_t track)
{return control_all_applicable(track,control_all[i].code,control_all[i].label);}
static int16_t control_all_outgoing_base(uint32_t track,uint32_t code)
{
    const track_t *t=&trk[track];
    if(code>=P_COUNT)return t->mod[code-P_COUNT];
    if(code>=P_E0 && code<=P_E7)return t->pe_old[code-P_E0];
    return t->pold?t->p_old[code]:t->p[code];
}
/* A track leaving a held entry while its sound stays (ENV SYNC, AENV or insert switched) glides
 * home on a released copy of the entry; a released entry keeps gliding. */
static MINI_LATE_CODE void control_all_leave(uint32_t i,uint32_t t)
{
    uint32_t bit=1u<<t;
    if(!control_all[i].held && (control_all[i].ramping&bit))return;
    if(control_all[i].held && (control_all[i].mask&~control_all[i].outgoing&bit) && control_all_count<CONTROL_ALL_SLOTS) {
        uint32_t r=control_all_count++;
        control_all[r]=control_all[i];
        control_all[r].held=0;control_all[r].mask=(uint8_t)bit;control_all[r].outgoing=control_all[r].ramping=0;
        control_all_ramp(r,t,control_all_underlying(r,t));
    }
    control_all[i].mask&=(uint8_t)~bit;
}
/* Seven-bit selectors; incoming/outgoing contexts and fade flags stay separate. */
_Static_assert(IT_N<=16 && NENGINES<=16 && A_PRESET_COUNT_1<=128 && A_PRESET_COUNT_2<=128 && A_RECIPE_COUNT_9<=128 && A_RECIPE_COUNT_10<=128,"Control All descriptor stamp domains");
static uint32_t control_all_context(uint32_t engine,uint32_t selector,const int16_t *p)
{
    return engine | selector<<4 | (uint32_t)!!p[P_AON]<<11 | (uint32_t)p[P_ITYPE]<<12;
}
/* UI can load a preset and turn a knob before events_block starts its fade. */
static uint32_t control_all_fading(const track_t *t)
{
    if(t->xf_on)return !!t->xf;
    if(t->pold || t->eng_req!=t->engine)
        for(uint32_t v=0;v<NVOICE;v++)if(t->v[v].active)return 1;
    return 0;
}
/* Incoming bindings and outgoing fade bindings are separate. The fade bit
 * invalidates the stamp at both boundaries; its saved selector stays fixed. */
static void control_all_refresh(void)
{
    if(!control_all_count)return;
    for(uint32_t t=0;t<NTRK;t++) {
        uint32_t fade=control_all_fading(&trk[t]),bit=1u<<t;
        const int16_t *old=trk[t].pold?trk[t].p_old:trk[t].p;
        uint32_t old_selector=(uint32_t)trk[t].pe_old[7];
        uint32_t stamp=control_all_context(trk[t].eng_req,(uint32_t)trk[t].p[P_E7],trk[t].p) |
            fade<<16 | (uint32_t)!!trk[t].pold<<17;
        uint32_t outgoing=fade?control_all_context(trk[t].engine,old_selector,old):0u;
        if(stamp==control_all_stamp[t][0] && outgoing==control_all_stamp[t][1])continue;
        uint32_t same=!((stamp^control_all_stamp[t][0])&(0x7FFu|3u<<16)); /* engine, selector, fade */
        control_all_stamp[t][0]=stamp;control_all_stamp[t][1]=outgoing;
        for(uint32_t i=0;i<control_all_count;i++)if(control_all[i].code<MINI_LOCAL_PARAMS) {
            uint32_t code=control_all[i].code,previous=control_all[i].mask|control_all[i].outgoing;
            int outgoing=fade && code!=P_TRANS && (trk[t].pold || (code>=P_E0 && code<P_E7)) &&
                control_all_applies(code,control_all[i].label,trk[t].engine,old_selector);
            if(outgoing && (control_all[i].held || (previous&bit))) {
                if(!(previous&bit)) {
                    control_all[i].q[t]=(int16_t)(control_all_outgoing_base(t,code)*256);
                    control_all_ramp(i,t,control_all[i].target);
                }
                control_all[i].outgoing|=(uint8_t)bit;
            } else control_all[i].outgoing&=(uint8_t)~bit;
            int applicable=control_all_bound_applicable(i,t);
            if(applicable && !(control_all[i].mask & bit) && (control_all[i].held || (previous&bit))) {
                if(!((previous|control_all[i].outgoing)&bit)) {
                    control_all[i].q[t]=(int16_t)(code==P_TRANS ? control_pitch_q[t]/16 : control_all_underlying(i,t)*256);
                    control_all_ramp(i,t,control_all[i].target);
                }
                control_all[i].mask|=(uint8_t)bit;
            } else if(!applicable) {
                if(same)control_all_leave(i,t);
                else control_all[i].mask&=(uint8_t)~bit;
            }
        }
    }
}
static MINI_LATE_CODE void control_all_release(void)
{
    control_all_held = 0;control_all_prob = 0;control_all_vel = control_all_rpt = 0;control_all_qnt = 0;
    for (uint32_t i=0;i<control_all_count;i++) {
        control_all[i].held=0;
        uint32_t global=control_all[i].code>=MINI_LOCAL_PARAMS;
        for (uint32_t t=0;t<(global?1u:NTRK);t++)if((control_all[i].mask|control_all[i].outgoing) & (1u<<t))
            control_all_ramp(i,t,(control_all[i].outgoing&(1u<<t))?control_all_outgoing_base(t,control_all[i].code):control_all_underlying(i,t));
    }
}
static void control_all_reset(void)
{
    control_global_mask=0;control_all_prob=control_all_vel=control_all_rpt=0;control_all_qnt=0;
    memset(control_all_stamp,255,sizeof control_all_stamp);
    for (uint32_t t=0;t<NTRK;t++) {
        control_pitch_target[t]=trk[t].p[P_TRANS];
        control_pitch_q[t]=trk[t].p[P_TRANS]*4096;
        control_pitch_left[t]=0;
    }
}
static int32_t control_all_find(uint32_t code)
{
    for (uint32_t i=0;i<control_all_count;i++)
        if (control_all[i].code==code) return (int32_t)i;
    return -1;
}
static int16_t control_all_shown(uint32_t track,uint32_t code,int16_t base)
{
    if(control_all_held)for(uint32_t i=0;i<control_all_count;i++)
        if(control_all[i].code==code && control_all[i].held && (control_all[i].mask & (1u<<track)))
            return control_all[i].target;
    return base;
}
/* Sequencer-side readers (ARP) run before the render borrow, so they ask here.
 * Out of line: its callers are size-pinned in hot_layout.ld and only run per note or step. */
static __attribute__((noinline)) int16_t control_all_local(uint32_t track,uint32_t code)
{
    for(uint32_t i=0;i<control_all_count;i++)
        if(control_all[i].code==code && (control_all[i].mask & (1u<<track)))return (int16_t)(control_all[i].q[track]/256);
    return trk[track].p[code];
}
static void control_all_block(void)
{
    uint32_t any=0, pitch_mask=0;
    control_all_refresh();
    control_all_track_mask=0;
    control_global_mask=0;
    for (uint32_t i=0;i<control_all_count;i++) {
        uint32_t global=control_all[i].code>=MINI_LOCAL_PARAMS;
        uint32_t active=control_all[i].mask|control_all[i].outgoing;
        if(control_all[i].held && !(control_all[i].ramping & active)) {
            /* Every applicable q is already exactly target*256. Keep masks and
             * underlying pitch targets current without repeating ramp work. */
            any|=active|256u;
            if(control_all[i].code==P_TRANS) {
                pitch_mask|=control_all[i].mask;
                if(control_all[i].mask==((1u<<NTRK)-1u)) {
                    control_pitch_target[0]=trk[0].p[P_TRANS];control_pitch_target[1]=trk[1].p[P_TRANS];
                    control_pitch_target[2]=trk[2].p[P_TRANS];control_pitch_target[3]=trk[3].p[P_TRANS];
                    control_pitch_target[4]=trk[4].p[P_TRANS];control_pitch_target[5]=trk[5].p[P_TRANS];
                    control_pitch_target[6]=trk[6].p[P_TRANS];control_pitch_target[7]=trk[7].p[P_TRANS];
                } else for(uint32_t t=0;t<NTRK;t++)if(control_all[i].mask & (1u<<t))
                    control_pitch_target[t]=trk[t].p[P_TRANS];
            } else if(global && control_all[i].mask) {
                uint32_t id=control_all[i].code-MINI_LOCAL_PARAMS;
                control_global_mask|=UINT64_C(1)<<id;control_global_value[id]=control_all[i].target;
            } else control_all_track_mask|=active;
            continue;
        }
        for (uint32_t t=0;t<(global?1u:NTRK);t++) if(active & (1u<<t)) {
            int16_t target=control_all[i].held ? control_all[i].target :
                            ((control_all[i].outgoing&(1u<<t))?control_all_outgoing_base(t,control_all[i].code):control_all_underlying(i,t));
            uint32_t left=control_all[i].left[t];
            if(left) {
                /* Only a changing underlying lock needs a new quotient during return. */
                if(target!=control_all[i].to[t]) {
                    control_all[i].to[t]=target;
                    if(!control_all_step(control_all[i].code))
                        control_all[i].step[t]=(int16_t)((target*256-control_all[i].q[t])/(int32_t)left);
                }
                if(left==1u)control_all[i].q[t]=(int16_t)(target*256);
                else control_all[i].q[t]+=control_all[i].step[t];
                control_all[i].left[t]--;
                if(!control_all[i].left[t])control_all[i].ramping&=(uint8_t)~(1u<<t);
            } else control_all[i].q[t]=(int16_t)(target*256);
            if (control_all[i].code==P_TRANS) {
                control_pitch_q[t]=control_all[i].q[t]*16;
                control_pitch_target[t]=trk[t].p[P_TRANS];
                control_pitch_left[t]=0;
                pitch_mask|=1u<<t;
            }
            if(!control_all[i].held && !control_all[i].left[t]) {
                control_all[i].mask&=(uint8_t)~(1u<<t);control_all[i].outgoing&=(uint8_t)~(1u<<t);
            }
        }
        any|=control_all[i].mask|control_all[i].outgoing | (control_all[i].held?256u:0u);
        if(global && control_all[i].mask) {
            uint32_t id=control_all[i].code-MINI_LOCAL_PARAMS;
            control_global_mask|=UINT64_C(1)<<id;
            control_global_value[id]=(int16_t)(control_all[i].q[0]/256);
        } else if(control_all[i].code!=P_TRANS)control_all_track_mask|=control_all[i].mask|control_all[i].outgoing;
    }
    if(!any)control_all_count=0;
    if(pitch_mask!=((1u<<NTRK)-1u))for(uint32_t t=0;t<NTRK;t++)if(!(pitch_mask & (1u<<t))) {
        int16_t target=trk[t].p[P_TRANS];
        if(target!=control_pitch_target[t]) {
            control_pitch_target[t]=target;control_pitch_left[t]=CONTROL_ALL_RAMP;
            control_pitch_step[t]=(target*4096-control_pitch_q[t])/(int32_t)CONTROL_ALL_RAMP;
        }
        if(control_pitch_left[t]) {
            if(control_pitch_left[t]==1u)control_pitch_q[t]=target*4096;
            else control_pitch_q[t]+=control_pitch_step[t];
            control_pitch_left[t]--;
        }
    }
}
/* Audio owns canonical state from events dispatch until both workers join.
 * Borrow once after dispatch; the existing worker journals recover the overlay,
 * then this outer transaction restores canonical values before leaving audio. */
/* Local p/mod addresses are stable; only their canonical contents are borrowed. */
static uint32_t control_all_offset(uint32_t code)
{
    return code<P_COUNT ? __builtin_offsetof(track_t,p)+code*sizeof trk[0].p[0] :
        __builtin_offsetof(track_t,mod)+(code-P_COUNT)*sizeof trk[0].mod[0];
}
static void control_all_borrow(void)
{
    for(uint32_t i=0;i<control_all_count;i++)if(control_all[i].code<MINI_LOCAL_PARAMS && control_all[i].code!=P_TRANS) {
        uint32_t settled=control_all[i].held && !(control_all[i].ramping & control_all[i].mask);
        int16_t target=control_all[i].target;
        uint32_t offset=control_all_offset(control_all[i].code);
        if(settled && control_all[i].mask==((1u<<NTRK)-1u)) {
            /* Literal track addresses avoid per-track mask/stride work. Each
             * canonical read still immediately precedes its overlay write. */
#define CONTROL_ALL_BORROW_TRACK(at) do { \
    int16_t *v=(int16_t *)((uint8_t *)&trk[(at)]+offset); \
    control_all[i].base[(at)]=*v;*v=target; \
} while(0)
            CONTROL_ALL_BORROW_TRACK(0);CONTROL_ALL_BORROW_TRACK(1);
            CONTROL_ALL_BORROW_TRACK(2);CONTROL_ALL_BORROW_TRACK(3);
            CONTROL_ALL_BORROW_TRACK(4);CONTROL_ALL_BORROW_TRACK(5);
            CONTROL_ALL_BORROW_TRACK(6);CONTROL_ALL_BORROW_TRACK(7);
#undef CONTROL_ALL_BORROW_TRACK
            continue;
        }
        for(uint32_t t=0;t<NTRK;t++)if((control_all[i].mask & (1u<<t))) {
            int16_t *v=(int16_t *)((uint8_t *)&trk+t*sizeof trk[0]+offset);
            control_all[i].base[t]=*v;*v=settled?target:(int16_t)(control_all[i].q[t]/256);
        }
    }
}
static void control_all_restore(void)
{
    for(uint32_t i=0;i<control_all_count;i++)if(control_all[i].code<MINI_LOCAL_PARAMS && control_all[i].code!=P_TRANS) {
        uint32_t offset=control_all_offset(control_all[i].code);
        if(control_all[i].mask==((1u<<NTRK)-1u)) {
#define CONTROL_ALL_RESTORE_TRACK(at) \
    (*(int16_t *)((uint8_t *)&trk[(at)]+offset)=control_all[i].base[(at)])
            CONTROL_ALL_RESTORE_TRACK(0);CONTROL_ALL_RESTORE_TRACK(1);
            CONTROL_ALL_RESTORE_TRACK(2);CONTROL_ALL_RESTORE_TRACK(3);
            CONTROL_ALL_RESTORE_TRACK(4);CONTROL_ALL_RESTORE_TRACK(5);
            CONTROL_ALL_RESTORE_TRACK(6);CONTROL_ALL_RESTORE_TRACK(7);
#undef CONTROL_ALL_RESTORE_TRACK
            continue;
        }
        for(uint32_t t=0;t<NTRK;t++)if((control_all[i].mask & (1u<<t)))
            *(int16_t *)((uint8_t *)&trk+t*sizeof trk[0]+offset)=control_all[i].base[t];
    }
}
static void control_all_patch(track_t *t,uint32_t engine_only)
{
    uint32_t track=(uint32_t)(t-trk),bit=1u<<track;
    for(uint32_t i=0;i<control_all_count;i++) {
        uint32_t code=control_all[i].code;
        if(code<MINI_LOCAL_PARAMS && code!=P_TRANS && (control_all[i].outgoing & bit) &&
            (!engine_only || (code>=P_E0 && code<P_E7))) {
            *control_all_value(track,code)=(int16_t)(control_all[i].q[track]/256);
            CPU1_CHECKPOINT(engine_only?66:67,i);
        }
    }
}
