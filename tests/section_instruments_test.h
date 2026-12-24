/* SPDX-License-Identifier: GPL-3.0-only */
/* Uses the real NOR, audio and panel fixtures of flash_save_cleanup_test. */
static void choose_instrument(uint32_t track,uint32_t engine,uint32_t preset)
{
    mini_apply_ref(&trk[track],MINI_REF(engine,preset),0);
    assert(trk[track].eng_req==engine && trk[track].preset==preset);
}
static void instrument_scope(int enable)
{
    mini_setting=3;mini_page(MP_SETTINGS);
    assert(mini_setting_at(3,2)==MSET_INSTRUMENTS);
    turn(EN_K3,enable?1:-1);
    assert(ms.instrument_scope==enable);
    char label[32];
    assert(str_eq(mini_setting_display_text(MSET_INSTRUMENTS,label),enable?"SECTION":"GLOBAL"));
    ui_draw();check_settings_screen();
    go_home();
}
static void section_instrument_test(void)
{
    fresh();ms.preset_order=0;ms.enabled[1]=1;
    assert(!ms.instrument_scope);
    choose_instrument(0,ENGI_DRUM,0);
    mini_jump(1,0);assert(trk[0].eng_req==ENGI_DRUM);
    mini_jump(0,0);instrument_scope(1);
    mini_jump(1,0);choose_instrument(0,ENGI_BASS,1);
    mini_jump(0,0);choose_instrument(0,ENGI_BASS,1);render(20);
    mini_jump(1,0);assert(!trk[0].pold);
    mini_jump(0,0);assert(trk[0].eng_req==ENGI_BASS);
    choose_instrument(0,ENGI_DRUM,0);mini_jump(1,0);
    choose_instrument(1,ENGI_PERC,A_PRESET_COUNT_9+2);
    trk[0].p[P_LEVEL]=87;trk[0].p[P_PAN]=-13;
    mini_jump(0,0);assert(trk[0].eng_req==ENGI_DRUM);
    mini_jump(1,0);assert(trk[0].eng_req==ENGI_BASS && trk[0].preset==1);
    assert(brk_track_kit(&trk[1])==3 && trk[0].p[P_LEVEL]==87 && trk[0].p[P_PAN]==-13);
    instrument_scope(0);mini_jump(0,0);assert(trk[0].eng_req==ENGI_BASS);
    instrument_scope(1);assert(trk[0].eng_req==ENGI_DRUM);
    ms.play_mode=1;ms.section_change=1;ms.mute_scope=1;ms.section_mute[1]=4;
    mini_capture();assert(!mini_store_save());memset(&ms,0,sizeof ms);
    assert(!mini_store_load());mini_init();render(24);
    assert(ms.instrument_scope && mini_section==0 && trk[0].eng_req==ENGI_DRUM);
    unsigned reads=flash_reads;
    mini_start();render(44);
    uint32_t step=mini_step,clock=mini_tick;
    mini_request_jump(1,MINI_BARS);
    assert(mini_section==1 && mini_step==step && mini_tick==clock && trk[0].eng_req==ENGI_BASS);
    assert(trk[2].p[P_MUTE] && !trk[3].pold && !panic_req);
    assert(brk_track_kit(&trk[1])==3);
    render(12);assert(trk[0].engine==ENGI_BASS);
    ms.section_change=MINI_CHANGE_BAR;
    mini_request_jump(0,MINI_BARS);assert(mini_section==1);
    for(unsigned i=0;i<16 && mini_section;i++)advance_step();
    assert(!mini_section && !mini_step && trk[0].eng_req==ENGI_DRUM && !trk[2].p[P_MUTE]);
    ms.play_mode=0;
    for(unsigned i=0;i<16;i++)advance_step();
    assert(mini_section==1 && trk[0].eng_req==ENGI_BASS);
    assert(reads==flash_reads);
    mini_stop();mini_jump(0,0);
    assert(mini_edit_copy(MINI_BARS+1,MINI_BARS+2));
    mini_jump(2,0);assert(trk[0].eng_req==ENGI_BASS);
    assert(!mini_user_save(0,"BASS",0));
    assert(!mini_user_recall(&trk[0],0));
    mini_jump(0,0);mini_capture();assert(!mini_store_save());
    assert(!mini_store_load());mini_init();reads=flash_reads;
    mini_jump(2,0);assert(trk[0].user==1 && trk[0].eng_req==ENGI_BASS && reads==flash_reads);
    assert(!mini_projects_save_as("SECTIONS"));uint32_t id=mini_project_id;
    assert(!mini_projects_new() && ms.instrument_scope);
    assert(!mini_projects_load(id));mini_jump(0,0);assert(trk[0].eng_req==ENGI_DRUM);
    mini_jump(1,0);assert(trk[0].eng_req==ENGI_BASS);
}
static void section_transition_audio(void)
{
    fresh();ms.enabled[1]=1;ms.play_mode=1;ms.section_change=1;
    choose_instrument(0,8,MINI_BASIC_SINE);render(20);
    instrument_scope(1);mini_jump(1,0);choose_instrument(0,ENGI_DRUM,0);
    mini_jump(0,0);render(20);
    mini_start();block();
    int worst=0;
    for(unsigned phase=0;phase<12;phase++){
        trk_note_on(&trk[0],48,110);render(80+phase*3);
        int peak=0,normal=0,prev=audio[CTL*2-2];
        for(int n=0;n<10;n++){
            block();
            for(int i=0;i<CTL*2;i+=2){
                int a=abs(audio[i]),d=abs(audio[i]-prev);
                if(a>peak)peak=a;if(d>normal)normal=d;prev=audio[i];
            }
        }
        assert(peak>100);
        mini_request_jump(1,MINI_BARS);
        assert(trk[0].pold);
        for(int n=0;n<12;n++){
            block();
            for(int i=0;i<CTL*2;i+=2){
                int d=abs(audio[i]-prev);prev=audio[i];
                if(d>worst)worst=d;
                assert(d<=normal*2+peak/32+4);
            }
        }
        assert(trk[0].engine==ENGI_DRUM && !trk[0].xf_on);
        mini_request_jump(0,MINI_BARS);render(12);
    }
    /* The first attack arriving during a switch must make it through the fade. */
    trk_note_on(&trk[0],48,110);render(32);
    mini_request_jump(1,MINI_BARS);
    trk_note_on(&trk[0],48,110);
    assert(trk[0].xp_n==1);render(14);
    assert(!trk[0].xp_n && trk[0].engine==ENGI_DRUM && trk[0].v[0].active);
    mini_stop();
    printf("PASS section recall, panel, jumps, saves and fade continuity (max delta %d)\n",worst);
}
static void section_parameter_test(void)
{
    fresh();ms.preset_order=0;
    choose_instrument(0,ENGI_BASS,1);
    choose_instrument(1,ENGI_PERC,A_PRESET_COUNT_9);
    render(24);instrument_scope(1);
    for(uint32_t s=0;s<MINI_SECTIONS;s++){
        ms.enabled[s]=1;ms.bars[s]=16;
        mini_jump(s,0);
        for(uint32_t k=0;k<NTRK;k++){
            trk[k].p[P_FCUT]=10+s*NTRK+k;
            trk[k].p[P_ED_FLT]=(int)s-7;
            trk[k].p[P_ATK]=40+s;
            trk[k].p[P_REV]=s;
            trk[k].mod[MOD_VIB_DEPTH]=60-k;
        }
        ms.brk_hit[1][2]=BRK_POOL-s;
    }
    trk[0].p[P_LEVEL]=82;trk[0].p[P_PAN]=-8;
    mini_jump(0,0);assert(trk[0].p[P_FCUT]==10 && ms.brk_hit[1][2]==BRK_POOL);
    for(unsigned i=0;i<MINI_EVENTS;i++){
        ms.event[i]=(mini_event_t){.section=i%MINI_SECTIONS,.track=i%NTRK,.step=i%256,
            .gate=i%255+1,.note=i%128,.vel=i%127+1};
        mini_timing[i]=(uint16_t)(i*177u);
    }
    mini_reindex();mini_capture();
    uint32_t n,size=mini_store_size(&n);
    assert(size && size<=MINI_STORE_MAX_BYTES && n==8000);
    assert(!mini_store_save());memset(&ms,0,sizeof ms);
    assert(!mini_store_load());mini_init();assert(mini_used==MINI_EVENTS);
    unsigned idx[MINI_SECTIONS]={0};
    for(unsigned i=0;i<MINI_EVENTS;i++){
        const mini_event_t *e=&ms.event[i];
        unsigned j=e->section+MINI_SECTIONS*idx[e->section]++;
        assert(j<MINI_EVENTS && e->track==j%NTRK && e->step==j%256 && e->note==j%128);
        assert(e->vel==j%127+1 && e->gate==j%255+1 && mini_timing[i]==(uint16_t)(j*177u));
    }
    for(uint32_t s=0;s<MINI_SECTIONS;s++){
        mini_jump(s,0);
        for(uint32_t k=0;k<NTRK;k++){
            assert(trk[k].p[P_FCUT]==10+s*NTRK+k && trk[k].p[P_ED_FLT]==(int)s-7);
            assert(trk[k].p[P_ATK]==40+s && trk[k].p[P_REV]==s && trk[k].mod[MOD_VIB_DEPTH]==60-k);
        }
        assert(ms.brk_hit[1][2]==BRK_POOL-s && trk[0].p[P_LEVEL]==82 && trk[0].p[P_PAN]==-8);
    }
    /* A temporary lock must never become the inactive section's new default.
     * Mix a lock and a note across empty sections to exercise the packed cursor. */
    memset(ms.event,0,sizeof ms.event);
    ms.event[0]=(mini_event_t){.section=10,.track=7,.step=17,.note=P_FCUT,.vel=128,.gate=111};
    ms.event[1]=(mini_event_t){.section=2,.track=0,.step=31,.note=62,.vel=91,.gate=2};
    mini_timing[0]=MINI_LOCK_ENV;mini_timing[1]=0x3456;
    mini_reindex();mini_lock_set(7,P_FCUT,111,1);
    assert(trk[7].p[P_FCUT]==111);
    mini_capture();assert(!mini_store_save());
    assert(!mini_store_load());mini_init();
    assert(mini_section==10 && trk[7].p[P_FCUT]==97);
    assert(ms.event[0].section==2 && ms.event[0].vel==91 && mini_timing[0]==0x3456);
    assert(ms.event[1].section==10 && mini_lock_value(&ms.event[1])==111 && mini_timing[1]==MINI_LOCK_ENV);
    printf("PASS 88 independent sounds and 8000 lossless events in %u bytes\n",size);
}
