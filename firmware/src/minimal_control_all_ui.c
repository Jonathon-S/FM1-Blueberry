/* SPDX-License-Identifier: GPL-3.0-only */
static uint32_t mini_oct_pending;
static uint8_t mini_oct_chord;
static int control_all_sound(uint32_t code)
{
    if(code>=P_COUNT && code<MINI_LOCAL_PARAMS)return 1;
    if(code>=MINI_LOCAL_PARAMS) {
        uint32_t g=code-MINI_LOCAL_PARAMS;
        return g==G_DTIME || g==G_DFDBK || g==G_DCOLOR || g==G_DMIX || g==G_RSIZE ||
               g==G_RDAMP || g==G_RVOL || g==G_FILT || g==G_CRATE || g==G_CDEPTH ||
               g==G_BPM || g==G_SWING || g==G_ROLL;
    }
    switch(code) {
    case P_ALLOC:return dd_selected(TSEL->eng_req,(uint32_t)TSEL->p[P_E7])!=0;
    case P_LEVEL:case P_TRANS:case P_PAN:case P_GLIDE:case P_AOCT:case P_AGATE:case P_ATK:case P_DEC:case P_SUS:case P_REL:
    case P_REV:case P_DLY:case P_CHOR:case P_DIST:
    case P_FATK:case P_FDEC:case P_FCUT:case P_ED_FLT:
    case P_IA:case P_IB:case P_IC:case P_IMIX:case P_PRIO:case P_ARATE:case P_AORDER:
    case P_ANALOG:case P_WAVE_A:case P_WAVE_B:case P_MOVE_RATE:case P_MOVE_DEPTH:case P_E0:case P_E1:case P_E2:case P_E3:case P_E4:case P_E5:case P_E6:return 1;
    default:return 0;
    }
}


/* Holds one overlay value on every applicable track (or the one global). */
static MINI_LATE_CODE void control_all_set(uint32_t code,int16_t value,const param_desc_t *source)
{
    int32_t index=-1;
    for(uint32_t i=0;i<control_all_count;i++)if(control_all[i].code==code &&
        (!control_all_labelled(code) || str_eq(control_all[i].label,source->label))) {
        index=(int32_t)i;break;
    }
    int created=index<0;
    if(created) {
        if(control_all_count==CONTROL_ALL_SLOTS)return;
        index=control_all_count++;
        memset(&control_all[index],0,sizeof control_all[index]);
        control_all[index].code=(uint16_t)code;
    }
    control_all[index].label=source->label;
    int32_t low=source->min,high=source->max;
    if(code<MINI_LOCAL_PARAMS)for(uint32_t t=0;t<NTRK;t++)if(control_all_applicable(t,code,source->label)) {
        int16_t *v;const param_desc_t *d=mini_param_at(t,code,&v);
        if(d->min>low)low=d->min;
        if(d->max<high)high=d->max;
    }
    if(low>high)return;
    control_all[index].target=(int16_t)clamp(value,low,high);
    control_all[index].held=1;
    /* A newly created semantic entry also binds to an already running fade; the sound part of
     * each stamp stays, so a track leaving the entry with its sound unchanged still glides. */
    for(uint32_t t=0;t<NTRK;t++)control_all_stamp[t][1]=~control_all_stamp[t][1];
    control_all_refresh();

    uint32_t global=code>=MINI_LOCAL_PARAMS;
    for(uint32_t t=0;t<(global?1u:NTRK);t++) {
        if(!global && !control_all_applicable(t,code,source->label)) {
            control_all_leave((uint32_t)index,t);
            if(control_all[index].outgoing&(1u<<t))control_all_ramp((uint32_t)index,t,control_all[index].target);
            continue;
        }
        if(created || !(control_all[index].mask & (1u<<t))) {
            int16_t current=(int16_t)(code==P_TRANS?control_pitch_q[t]/16:control_all_underlying((uint32_t)index,t)*256);
            for(uint32_t j=0;j<control_all_count;j++)if(j!=(uint32_t)index && control_all[j].code==code && (control_all[j].mask & (1u<<t))) {
                current=control_all[j].q[t];control_all[j].mask&=(uint8_t)~(1u<<t);
            }
            if(!(control_all[index].outgoing&(1u<<t)))control_all[index].q[t]=current;
        }
        control_all[index].mask|=(uint8_t)(1u<<t);
        control_all_ramp((uint32_t)index,t,control_all[index].target);
    }
    ui.force=1;
}
static MINI_LATE_CODE void control_all_turn(uint32_t track,uint32_t code,int16_t value,const param_desc_t *source)
{
    if(!control_all_sound(code) || !source || (source->fmt==F_ENUM && !control_all_list(code)))return;
    if(source->fmt==F_DRIFT)value=(int16_t)wt_drift_value(value);
    control_all_set(code,value,source);
    /* HOME2 DRIFT is drum P_E2 (0..127) or synth P_E5 (64..127): the same knob position on both. */
    if((code==P_E2 || code==P_E5) && str_eq(source->label,"DRIFT")) {
        static const param_desc_t drum={"DRIFT",F_PCT,0,127,0,0,0},synth={"DRIFT",F_DRIFT,64,127,64,0,0};
        if(code==P_E2)control_all_set(P_E5,(int16_t)(64+(value*63+63)/127),&synth);
        else control_all_set(P_E2,(int16_t)(((value-64)*127+31)/63),&drum);
    }
    /* As an ordinary turn does, but borrowed: the knob's switch reverts with it. */
    if(code==P_ATK || code==P_DEC || code==P_SUS || code==P_REL)control_all_set(P_AON,1,&TP[P_AON]);
    if(code>=P_IA && code<=P_IMIX)control_all_set(P_ITYPE,IT_CRUSH,&TP[P_ITYPE]);
    (void)track;
}
static void mini_control_all_input(uint32_t now,uint32_t *pressed,uint32_t *released)
{
    uint32_t oct=(1u<<panel.btn[B_OCTDN])|(1u<<panel.btn[B_OCTUP]);
    int global=(now & (1u<<panel.btn[B_GLO]))!=0;
    int blocked=ui.page==MP_SAVE || mini_clear_active || mini_rec_pending || mini_fx_open;
    if(control_all_held && ((now&oct)!=oct || (*released&oct) || global || blocked)) {
        fm1_irq_off();control_all_release();fm1_irq_on();ui.force=1;
    }
    if(mini_oct_chord) {
        *pressed&=~oct;*released&=~oct;mini_oct_pending=0;
        if(!(now&oct))mini_oct_chord=0;
        return;
    }
    if(((now&oct)==oct || (*pressed&oct)==oct) && !global) {
        mini_oct_chord=1;mini_oct_pending=0;mini_random_cancel();
        if(!blocked && (now&oct)==oct && !(*released&oct)) {fm1_irq_off();control_all_held=1;fm1_irq_on();ui.force=1;}
        *pressed&=~oct;*released&=~oct;
        return;
    }
    if(global) {mini_oct_pending=0;return;}
    uint32_t deferred=*pressed&oct;
    *pressed&=~oct;
    mini_oct_pending|=deferred;
    uint32_t tap=mini_oct_pending & *released;
    mini_oct_pending&=~tap;
    *pressed|=tap;*released&=~tap;
}
