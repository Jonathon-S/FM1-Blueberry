/* SPDX-License-Identifier: GPL-3.0-only */
/* Hold state belongs to the UI, outside the nearly full primary RAM bank. */
static uint32_t mini_random_since __attribute__((section(".lowram")));
static uint32_t mini_random_released __attribute__((section(".lowram")));
static uint8_t mini_random_pending __attribute__((section(".lowram")));
static uint8_t mini_random_done __attribute__((section(".lowram")));
static uint8_t mini_random_overlay __attribute__((section(".lowram")));
static uint8_t mini_random_progress __attribute__((section(".lowram")));
static void mini_random_cancel(void)
{
    if(mini_random_overlay) {
        mini_draw_page=MP_COUNT;
        mini_settings_frame_invalid=mini_track_invalid=mini_position_invalid=1;
        ui.force=1;
    }
    mini_random_pending=mini_random_overlay=0;
}
/* Sample actual durations before quantising the exponential (or synced) control. */
static uint32_t mini_random_attack(const track_t *t,uint32_t code)
{
    uint32_t draw=rng()%1024u,lo=1,hi;
    if(a_is_percussion(t->eng_req)) {
        if(draw<922u)hi=6;
        else if(draw<1014u){lo=7;hi=25;}
        else if(draw<1023u){lo=26;hi=120;}
        else {lo=121;hi=10000;}
    } else if(t->eng_req==1u || t->eng_req==5u) {
        if(draw<614u)hi=120;
        else if(draw<973u){lo=121;hi=1200;}
        else if(draw<1023u){lo=1201;hi=3000;}
        else {lo=3001;hi=10000;}
    } else {
        if(draw<870u)hi=30;
        else if(draw<1014u){lo=31;hi=180;}
        else if(draw<1023u){lo=181;hi=600;}
        else {lo=601;hi=10000;}
    }
    uint32_t target=(lo+rng()%(hi-lo+1u))*10u,best=0,error=0xFFFFFFFFu;
    for(uint32_t v=0;v<128u;v++) {
        uint32_t time=TIME_MS_X10[v];
        uint32_t delta=time>target?time-target:target-time;
        if(delta<error){best=v;error=delta;}
    }
    return best;
}
static uint32_t mini_random_tone(const track_t *t)
{
    /* Rare full-range draws; ordinary draws avoid recipe cutoff saturation at middle C. */
    if(!(rng()%128u))return rng()%128u;
    (void)t;int32_t lo=32,hi=96;
    uint32_t width=(uint32_t)(hi-lo+1);
    return (uint32_t)lo+((rng()%width)+(rng()%width))/2u;
}
static int32_t mini_random_value(const track_t *t,uint32_t id,int32_t min,int32_t max)
{
    if(dd_selected(t->eng_req,(uint32_t)t->p[P_E7]) && id>=P_E0 && id<P_E7)return min+(int32_t)(rng()%(uint32_t)(max-min+1));
    if(id==P_ATK || id==P_FATK)return (int32_t)mini_random_attack(t,id);
    if(id==P_E0)return (int32_t)mini_random_tone(t);
    /* Keep a tonal anchor and dry signal while varying the sound and processing. */
    if(a_glass_index(t->eng_req,(uint32_t)t->p[P_E7]) && (id==P_E2 || id==P_E4 || id==P_E6 || id==P_MOVE_RATE)) {   /* RATI SWEL BEAT FADE */
        static const uint8_t lo[4]={40,32,40,40},hi[4]={96,96,100,100};uint32_t k=id==P_E2?0u:id==P_E4?1u:id==P_E6?2u:3u;
        return lo[k]+(int32_t)(rng()%(uint32_t)(hi[k]-lo[k]+1));
    }
    if(wt_atmo_texture(t->eng_req,(uint32_t)t->p[P_E7]) && (id==P_E4 || id==P_MOVE_RATE)) {   /* DENS RATE */
        static const uint8_t lo[2]={40,32},hi[2]={100,96};uint32_t k=id==P_E4?0u:1u;
        return lo[k]+(int32_t)(rng()%(uint32_t)(hi[k]-lo[k]+1));
    }
    if(id==P_E3 || id==P_E4){min=24;max=112;}
    if(id==P_E5){min=64;max=127;}
    if(id==P_DEC || id==P_REL)min=48;
    if(id==P_SUS)min=40;
    if(id==P_ED_FLT){min=-20;max=32;}
    if(id==P_FCUT)min=clamp(39-(t->p[P_ED_FLT]>0?t->p[P_ED_FLT]*2:0),0,127);   /* CUT is absolute: from about 200 Hz, or AMT (drawn first) opening it there */
    if(id==P_IA)min=84;   /* CRUSH: 9 bits and up, 2.2 kHz and up */
    if(id==P_IB)min=36;
    if(id==P_IC)min=40;
    if(id==P_IMIX)max=80;
    if(id==P_AGATE)min=32;
    return min+(int32_t)(rng()%(uint32_t)(max-min+1));
}
static void mini_randomise(void)
{
    static const uint8_t parameters[]={
        P_E0,P_E1,P_E2,P_E3,P_E4,P_E5,P_MOVE_RATE,P_MOVE_DEPTH,P_WAVE_A,P_WAVE_B,P_ANALOG,
        P_ATK,P_DEC,P_SUS,P_REL,P_FATK,P_FDEC,P_ED_FLT,P_FCUT,
        P_REV,P_DLY,P_CHOR,P_DIST,P_GLIDE,P_VOICE,
        P_IA,P_IB,P_IC,P_IMIX,P_AMODE,P_ARATE,P_AOCT,P_AGATE,P_AORDER,P_E6
    };
    track_t *t=TSEL;
    fm1_irq_off();
    mini_history_end();
    uint32_t level_index=mini_lock_index(song.sel,P_LEVEL),level_state=mini_lock_state(level_index);
    int16_t level=t->p[P_LEVEL],level_base=mini_lock_base[level_index];
    uint32_t level_touch=mini_lock_touch_ms[level_index];
    mini_locks_release_track(song.sel);
    /* PARAMS: the knobs of the current sound. ALL: another category, a preset in it, then its knobs. */
    if(ms.edit_random_mode) {
        uint32_t current=mini_track_category(t),category=rng()%(MINI_CATEGORIES-1u);if(category>=current)category++;
        mini_set_category(t,category);
        apply_preset_selected(t,mini_preset_at(category,rng()%mini_preset_count(category)));
    }
    t->p[P_LEVEL]=level;mini_lock_base[level_index]=level_base;
    mini_lock_state_set(level_index,level_state);mini_lock_touch_ms[level_index]=level_touch;
    {
        /* Assign base values directly: randomising must not record or remove events. */
        for(uint32_t i=0;i<NELEM(parameters);i++) {
            uint32_t id=parameters[i];int16_t *value;
            if(dd_selected(t->eng_req,(uint32_t)t->p[P_E7]) && (id==P_GLIDE || id==P_VOICE))continue;
            if(id==P_E6 && !a_glass_index(t->eng_req,(uint32_t)t->p[P_E7]))continue;   /* NOISE has no knob; glass BEAT does */
            if((a_is_percussion(t->eng_req) && id==P_SUS))continue;
            if(wt_track_param_hidden(t,id) || (id==P_E5 && t->eng_req==5u) || (id==P_E1 && brk_track_kit(t)))continue;   /* BREAKS HIT: locks and swaps only */   /* ATMO KEY stays as set: a random pitched bed is a different sound */
            const param_desc_t *d=mini_param_at(song.sel,id,&value);
            if(!d || !value)continue;
            int32_t max=id==P_VOICE?V_LEGATO:id==P_AMODE?1:d->max;
            mini_lock_set(song.sel,id,mini_random_value(t,id,d->min,max),0);
        }
        for(uint32_t i=0;i<MOD_COUNT;i++) {
            uint32_t depth=rng()%128u;
            if(i==MOD_FILTER_DEPTH)depth=depth*48u/127u;
            mini_lock_set(song.sel,P_COUNT+i,(int32_t)depth,0);
        }
        mini_lock_set(song.sel,P_AON,1,0);
        mini_lock_set(song.sel,P_ITYPE,IT_CRUSH,0);
    }
    panic_req|=(uint8_t)(1u<<song.sel);
    mini_changed();
    fm1_irq_on();
    ui.force=1;
}
static void mini_random_input(uint32_t buttons,uint32_t pressed,uint32_t released)
{
    uint32_t mask=1u<<panel.btn[B_EDIT];
    uint32_t modifiers=control_all_held ? (1u<<panel.btn[B_OCTDN])|(1u<<panel.btn[B_OCTUP]) : 0;
    if((pressed&mask) && !(buttons&~(mask|modifiers))) {
        /* Matrix release chatter belongs to the completed gesture. */
        if(mini_random_done && fm1_ms-mini_random_released<50u)return;
        mini_random_pending=1;mini_random_done=0;mini_random_since=fm1_ms;mini_random_progress=255;
    }
    if(mini_random_pending && !mini_random_done && (buttons&mask || released&mask) &&
       fm1_ms-mini_random_since>=MINI_CLEAR_HOLD_MS) {
        mini_randomise();mini_random_done=1;
    }
    if(released&mask) {
        mini_random_released=fm1_ms;
        if(!mini_random_pending)return;
        int tap=!mini_random_done;
        mini_random_cancel();
        /* EDIT cycles two pages: ED1 (waves, or SND without wave endpoints) and VOICE. */
        if(tap)mini_page(ui.page==MP_WAVES || ui.page==MP_SOUND1?MP_VOICE:MP_WAVES);
        else ui_message("SOUND RANDOMISED");
    }
}
static void mini_random_draw(void)
{
    uint32_t elapsed=fm1_ms-mini_random_since;
    uint32_t progress=elapsed>MINI_REC_PROMPT_MS?
        (elapsed-MINI_REC_PROMPT_MS)*64u/(MINI_CLEAR_HOLD_MS-MINI_REC_PROMPT_MS):0;
    if(progress>64u)progress=64;
    int frame=!mini_random_overlay || ui.force;
    if(!mini_random_overlay) {
        if(mini_draw_page==MP_SCOPES || mini_draw_page==MP_SETTINGS) {
            lcd_fill(0,0,240,240,C_BLACK);mini_track_invalid=mini_position_invalid=1;
        } else lcd_fill(0,36,240,136,C_BLACK);
        mini_random_overlay=1;
    }
    mini_tracks();
    if(frame) {
        mini_header_home();
        draw_text_box(8,60,224,&FONT_M,"HOLD TO RANDOMISE",C_WHITE,0);
        draw_text_box(8,82,224,&FONT_C,MINI_RANDOM_MODES[ms.edit_random_mode],C_HI,0);
        mini_random_progress=255;
    }
    if(progress!=mini_random_progress) { mini_hold_circle(progress);mini_random_progress=(uint8_t)progress; }
    mini_clear_position(frame);ui.force=0;
}
