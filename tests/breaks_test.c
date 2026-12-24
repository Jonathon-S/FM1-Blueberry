/* SPDX-License-Identifier: GPL-3.0-only */
/* BREAKS: a category of drum-break kits on the PERC engine (breaks.h). Browse, keys, velocity, chokes, HIT swaps,
 * song save/reload, ALGORITHM / STARTUP / RANDOM, and the stream decoder against the hit-pool renderer's arithmetic. */
#define main minimal_controls_main
#include "minimal_test.c"
#undef main
static const char *const KITS[BRK_KIT_COUNT]={"808","909","MULDJORD","SLATE","RUSTY","SWIRLY","UNRULY","CLUB","DRS","CINDER","CEDAR","BONE","WHARF","SPRING","FELT","CARBON","FINCH","BRICK","COAST","CROWN","METRO","LINEN","DUSK","CHALK","GRAVEL","STITCH","HONEY","ORBIT","DOCK","MIST","ZINC","BLOOM","RUST","PULSE","AMBER","STONE","TIDE","STATIC","GLASS","VELVET","CANYON","MOSS","PEARL","SAND","FLEET","DUST","BRASS","RAIN","SILK","JET","MINT","EMBER","GRIT","CLOUD","NOIR","BIRCH","TIN","VINYL","FROST"};
static double energy(uint32_t blocks)
{double e=0;for(uint32_t b=0;b<blocks;b++){block();for(uint32_t j=0;j<CTL*2;j++){assert(audio[j]>-32767 && audio[j]<32767);e+=(double)audio[j]*audio[j];}}return e;}
static uint32_t live_voices(const track_t *t)
{uint32_t n=0;for(uint32_t i=0;i<NVOICE;i++){const a_voice_t *s=a_voice_at(t-trk,i);n+=s!=&a_voice_empty && s->live && (s->pad[0]&BRK_ON);}return n;}
static void moved_glass(void)
{
    static const char *const names[]={"BEATDRON","METALAIR","DEEPTIDE","SWARM","SHIMRAIN",
        "GRAINFLT","DARKBED","AETHER","STARDUST","PINGFOG"};
    for(unsigned n=0;n<NELEM(names);n++){
        unsigned found=0;
        for(unsigned c=0;c<MINI_CATEGORIES;c++)for(unsigned i=0,count=mini_preset_count(c);i<count;i++){
            uint32_t ref=mini_preset_fixed_at(c,i);
            if(str_eq(mini_ref_name(ref),names[n])){
                assert(c==(n==9u?ENGI_BELL:1u) && MINI_REF_ENGINE(ref)==WT_GLASS_ENGINE);
                found++;
            }
        }
        assert(found==1u);
    }
}
static void lists(void)
{
    assert(mini_preset_count(MINI_CAT_BREAKS)==BRK_KIT_COUNT && mini_preset_count(ENGI_PERC)>=A_PRESET_COUNT_9);
    assert(a_preset_count(ENGI_PERC)==A_PRESET_COUNT_9+BRK_KIT_COUNT+BRK_SINGLE_COUNT && ENGINES[ENGI_PERC]->edit[7].max==(int)(A_RECIPE_COUNT_9+BRK_KIT_COUNT+BRK_SINGLE_COUNT-1u));
    assert(a_brk_single(ENGI_PERC,BRK_SINGLE_FIRST)==1u && !a_brk_index(ENGI_PERC,BRK_SINGLE_FIRST) && a_brk_any(ENGI_PERC,BRK_SINGLE_FIRST) && !a_brk_single(ENGI_PERC,BRK_SINGLE_FIRST-1u));
    for(uint32_t h=0;h<BRK_SINGLE_COUNT;h++){const preset_t *p=mini_preset_def(ENGI_PERC,A_PRESET_COUNT_9+BRK_KIT_COUNT+h);assert(BRK_SINGLE_HIT[h]<BRK_POOL);
        assert(p==&BRK_SINGLE_PRESETS[h] && p->e[7]==(int)(BRK_SINGLE_FIRST+h) && strlen(p->name)<=8u && brk_single_role(h)<=4u);}
    assert(!a_glass_index(ENGI_PERC,A_RECIPE_COUNT_9) && a_brk_index(ENGI_PERC,A_RECIPE_COUNT_9)==1u && !a_brk_index(ENGI_BELL,A_RECIPE_COUNT_9));
    for(uint32_t k=0;k<BRK_KIT_COUNT;k++){uint32_t ref=mini_preset_fixed_at(MINI_CAT_BREAKS,k);
        assert(MINI_REF_ENGINE(ref)==ENGI_PERC && MINI_REF_PRESET(ref)==A_PRESET_COUNT_9+k && str_eq(mini_ref_name(ref),KITS[k]));
        assert(strlen(KITS[k])<=8u && mini_category_of(ENGI_PERC,A_PRESET_COUNT_9+k)==MINI_CAT_BREAKS);}
    for(uint32_t order=0;order<2u;order++){ms.preset_order=(uint8_t)order;mini_preset_key=0x13572468u;
        for(uint32_t i=0;i<BRK_KIT_COUNT;i++)assert(mini_preset_position(MINI_CAT_BREAKS,mini_preset_at(MINI_CAT_BREAKS,i))==i);}
    ms.preset_order=0;
    /* The pool: kits' hits only, every kit key in range, the data where the table says. */
    uint32_t bytes=0,checkpoints=0;
    for(uint32_t h=0;h<BRK_POOL;h++) {
        const brk_hit_t *hit=&BRK_HITS[h];
        if(h==BRK_808_SWELL){
            assert(!memcmp(hit,&BRK_HITS[8],sizeof(*hit)) && !BRK_HIT_TUNE[h]);
            continue;
        }
        if(BRK_HIT_TUNE[h]){
            /* Tuned hats share the complete stream and all reverse checkpoints. */
            assert(hit->slot==7u && h>51u);
            const brk_hit_t *base=hit->off==BRK_HITS[29].off?&BRK_HITS[29]:hit->off==BRK_HITS[40].off?&BRK_HITS[40]:&BRK_HITS[51];
            assert(hit->off==base->off && hit->samples==base->samples && hit->chk==base->chk && hit->idx0==base->idx0);
            continue;
        }
        assert(hit->off==bytes && hit->samples>200u && hit->idx0<=88u && hit->chk==checkpoints);
        if(hit->slot==7 && h>=22u)assert(hit->samples>=14200u);
        if(hit->slot==8)assert(hit->samples>=14068);
        if(hit->slot==9)assert(hit->samples>=(h==20u?9393:13144));
        bytes+=(hit->samples+1u)/2u;
        unsigned spacing=(hit->slot==8u || hit->slot==9u)?128u:BRK_CHK_SPACING;
        checkpoints+=(hit->samples+spacing-1u)/spacing;
    }
    assert(checkpoints==sizeof BRK_CHK_IDX && checkpoints==sizeof BRK_CHK_PRED/sizeof(int16_t));
    assert(bytes==sizeof BRK_ADPCM);
    for(uint32_t k=0;k<BRK_KIT_COUNT;k++)for(uint32_t j=0;j<BRK_KEYS;j++)assert(BRK_KIT_HIT[k][j]<BRK_POOL && BRK_KIT_GAIN[k][j]);
}
/* brk_stream equals the hit-pool renderer (break-hits-20261205/scripts/adpcm.c ad_play) on a whole hit. */
static void decoder(void)
{
    for(uint32_t h=0;h<BRK_POOL;h++) {
        const brk_hit_t *x=&BRK_HITS[h];const uint8_t *pk=BRK_ADPCM+x->off;
        int32_t pred=0,idx=x->idx0,prev=0,cur,frac=0;uint32_t pos=1,done=0;
        #define STEP(code) do{int32_t st=BRK_STEPS[idx],d=st>>3;if((code)&4)d+=st;if((code)&2)d+=st>>1;if((code)&1)d+=st>>2;\
            pred=clamp(pred+(((code)&8)?-d:d),-32768,32767);idx=clamp(idx+BRK_INDEX[(code)&7],0,88);}while(0)
        STEP(pk[0]&15);cur=pred;
        brk_play_t b;brk_start(&b,h);int32_t y[CTL];
        for(uint32_t i=0;i<(uint32_t)x->samples*2u+64u;i+=CTL) {
            brk_stream(&b,32768u,y,CTL);
            for(uint32_t j=0;j<CTL;j++) {
                int32_t ref=0;
                if(!done){frac+=32768;while(frac>=65536){frac-=65536;prev=cur;if(pos>=x->samples){done=1;cur=0;frac=0;break;}
                    uint32_t c=(pk[pos>>1]>>((pos&1)*4))&15;STEP(c);cur=pred;pos++;}
                    ref=prev+(((cur-prev)*(frac>>1))>>15);}
                assert(y[j]==ref);
            }
        }
        #undef STEP
    }
}
/* REV: each block decoded from the checkpoint below it equals the whole hit decoded forwards, read backwards. */
static void reverse(void)
{
    static int32_t truth[50000];
    brk_reverse_t cache={0};
    for(uint32_t h=0;h<BRK_POOL;h++) {
        const brk_hit_t *x=&BRK_HITS[h];const uint8_t *pk=BRK_ADPCM+x->off;brk_play_t d={0};d.idx=x->idx0;
        unsigned spacing=(x->slot==8u || x->slot==9u)?128u:BRK_CHK_SPACING;
        for(uint32_t k=0;k<x->samples;k++){
            if(k%spacing==0){
                unsigned cp=x->chk+k/spacing;
                assert(BRK_CHK_PRED[cp]==d.pred && BRK_CHK_IDX[cp]==d.idx);
            }
            truth[k]=brk_adpcm(&d,(pk[k>>1]>>((k&1)*4))&15);
        }
        brk_play_t b={0};b.hit=(uint8_t)h;b.pos=(x->samples-1u)<<16;int32_t y[CTL];uint32_t i=0,more=1;
        while(more){more=brk_stream_rev(&b,65536u,y,CTL,&cache);for(uint32_t j=0;j<CTL && i+2u<=x->samples-1u;j++,i++)if(more || j<CTL)assert(y[j]==truth[x->samples-2u-i]);}
        assert(i+2u>=x->samples-1u);
        /* Change speed at block boundaries and reuse the slot on every hit. */
        b.pos=(x->samples-1u)<<16;
        uint32_t r=b.pos;
        for(unsigned block=0;r;block++){
            static const uint32_t steps[]={32768,79001,260000,9911};
            uint32_t step=steps[block%4];
            more=brk_stream_rev(&b,step,y,CTL,&cache);
            for(unsigned j=0;j<CTL;j++){
                if(r<step){assert(!y[j]);continue;}
                r-=step;
                uint32_t k=r>>16;
                assert(y[j]==truth[k]+(((truth[k+1]-truth[k])*(int32_t)((r&65535u)>>1))>>15));
            }
            assert(b.pos==r && more==(r>=step));
            if(!more)break;
        }
    }
}
static void play(void)
{
    song.sel=4;go_home();mini_set_category(TSEL,MINI_CAT_BREAKS);
    assert(TSEL->eng_req==ENGI_PERC && TSEL->preset==A_PRESET_COUNT_9 && mini_track_category(TSEL)==MINI_CAT_BREAKS);
    assert(str_eq(mini_preset_name(TSEL),"808") && brk_track_kit(TSEL)==1u);
    turn(EN_PRESET,1);assert(str_eq(mini_preset_name(TSEL),"909"));
    turn(EN_PRESET,-2);assert(str_eq(mini_preset_name(TSEL),"FROST") && TSEL->eng_req==ENGI_PERC);
    /* Knobs: HOME TONE and HIT; no WAVE endpoints, MOVE, GLIDE or DRIFT. */
    assert(str_eq(additive_desc_for(ENGI_PERC,(uint32_t)TSEL->p[P_E7],0)->label,"TONE") && TSEL->p[P_E0]==64);   /* the DJ filter, neutral */
    assert(!wt_param_enabled(ENGI_PERC,(uint32_t)TSEL->p[P_E7],P_WAVE_A) && wt_track_param_hidden(TSEL,P_MOVE_RATE) && wt_track_param_hidden(TSEL,P_E5));
    int16_t *v=0;const param_desc_t *d=mini_param(1,&v);assert(d && str_eq(d->label,"HIT") && v);
    TSEL->p[P_LEVEL]=100;render(64);
    /* Every key of every kit sounds; velocity sets the level. */
    for(uint32_t k=0;k<BRK_KIT_COUNT;k++) {
        apply_preset_selected(TSEL,mini_preset_fixed_at(MINI_CAT_BREAKS,k));render(16);
        for(uint32_t key=0;key<BRK_KEYS;key++) {
            trk_note_on(TSEL,(uint8_t)(48+key),127);
            unsigned matched=0;
            for(unsigned i=0;i<NVOICE;i++){
                const a_voice_t *a=a_voice_at(song.sel,i);
                if(a->live && !a->age && (a->pad[0]&BRK_ON)){
                    assert(a->previous_mip==BRK_KIT_HIT[k][key]);
                    assert(a->velocity==(128+BRK_KIT_TUNE[k][key])*16+BRK_HIT_TUNE[a->previous_mip]);
                    assert(!!(a->pad[0]&BRK_REV)==(k==0u && key==8u));
                    matched++;
                }
            }
            assert(matched==1);
            /* Measure the whole 808 swell. Its peak is at the end of the recording. */
            unsigned window=(!k && key==8u)?(2u*BRK_HITS[8].samples+CTL-1u)/CTL:120u;
            double loud=energy(window);trk_note_off(TSEL,(uint8_t)(48+key));render(400);
            trk_note_on(TSEL,(uint8_t)(48+key),40);double soft=energy(window);trk_note_off(TSEL,(uint8_t)(48+key));render(400);
            if(!(loud>soft*0.99))printf("kit %u key %u loud %.3g soft %.3g\n",k,key,loud,soft);
            assert(loud>0 && soft>0 && loud>soft*0.99);   /* the output (the master limits the loudest at LEVEL 127) */
            uint32_t h=BRK_KIT_HIT[k][key];assert(brk_level(k,key,h,40)*100<brk_level(k,key,h,127)*70);   /* the curve: -3.7 dB at 40 */
        }
    }
    /* Chokes by key (SLATE): 1-2 kicks choke each other, 6-8 hats choke each other, the others only themselves. */
    apply_preset_selected(TSEL,mini_preset_fixed_at(MINI_CAT_BREAKS,3));render(16);
    trk_note_on(TSEL,48,127);block();assert(live_voices(TSEL)==1u);
    trk_note_on(TSEL,49,127);render(2);assert(live_voices(TSEL)==1u);              /* kick B chokes kick A */
    trk_note_on(TSEL,50,127);block();trk_note_on(TSEL,52,127);render(2);assert(live_voices(TSEL)==3u);   /* snare and ghost both ring */
    trk_all_off(TSEL);render(2000);assert(!live_voices(TSEL));
    trk_note_on(TSEL,55,127);block();trk_note_on(TSEL,53,127);render(2);assert(live_voices(TSEL)==1u);   /* closed chokes open */
    trk_note_on(TSEL,54,127);render(2);assert(live_voices(TSEL)==1u);              /* pedal chokes closed */
    trk_note_on(TSEL,57,127);block();trk_note_on(TSEL,48,127);render(2);assert(live_voices(TSEL)==3u);   /* crash: only itself */
    trk_note_on(TSEL,57,127);render(2);assert(live_voices(TSEL)==3u);
    trk_all_off(TSEL);render(4000);
    /* HIT: the key last played by hand takes another pool hit; it is the song's, the other keys keep theirs. */
    apply_preset_selected(TSEL,mini_preset_fixed_at(MINI_CAT_BREAKS,0));render(16);
    brk_hand_note[song.sel]=50;   /* key 2: SNARE */
    assert(brk_hit_value(song.sel,0,0)==(int16_t)(1u+BRK_KIT_HIT[0][2]));
    ui.page=MP_HOME;turn(EN_K2,5);
    uint32_t swapped=brk_hit_of(song.sel,0,2);
    assert(swapped==brk_browse(0,2,3,5)-1u && ms.brk_hit[song.sel][2]==swapped+1u && brk_hit_of(song.sel,0,0)==BRK_KIT_HIT[0][0]);
    assert(mini_param(1,&v) && *v==(int16_t)(swapped+1u));
    trk_note_on(TSEL,50,100);block();
    uint32_t found=0;for(uint32_t i=0;i<NVOICE;i++){const a_voice_t *s=a_voice_at(TSEL-trk,i);if(s->live && (s->pad[0]&BRK_ON))found|=s->previous_mip==swapped;}
    assert(found);trk_all_off(TSEL);render(2000);
    for(uint32_t i=0;i<64u && ms.brk_hit[song.sel][2];i++)turn(EN_K2,-1);
    assert(!ms.brk_hit[song.sel][2] && brk_hit_of(song.sel,0,2)==BRK_KIT_HIT[0][2]);   /* back on its own hit: no swap stored */
    turn(EN_K2,3);assert(ms.brk_hit[song.sel][2]);
    /* Test a HIT beyond the old 7-bit range through actual save and reload. */
    brk_hand_note[4]=50; brk_hit_set(4,0,BRK_POOL);
    assert(ms.brk_hit[4][2]==BRK_POOL);
    /* Save and reload keep kit and swap; a new preset drops the swaps. */
    mini_capture();mini_stop();mini_init_mode(0);
    assert(trk[4].eng_req==ENGI_PERC && trk[4].preset==A_PRESET_COUNT_9 && trk[4].p[P_E7]==(int)A_RECIPE_COUNT_9 && ms.brk_hit[4][2]==BRK_POOL);
    assert(mini_category_of(trk[4].eng_req,trk[4].preset)==MINI_CAT_BREAKS);
    song.sel=4;apply_preset_selected(TSEL,mini_preset_fixed_at(MINI_CAT_BREAKS,1));assert(!ms.brk_hit[4][2]);
}
static void browse_hits(void)
{
    assert(brk_family(0)==brk_family(1) && brk_family(2)==brk_family(26));
    assert(brk_family(4)==brk_family(15) && brk_family(2)!=brk_family(4));
    for(unsigned kit=0;kit<BRK_KIT_COUNT;kit++)for(unsigned key=0;key<BRK_KEYS;key++){
        uint32_t home=BRK_KIT_HIT[kit][key],family=brk_family(home);
        uint8_t seen[BRK_POOL]={0};int16_t value=(int16_t)(home+1u);
        do{
            assert(value>=1 && value<=BRK_POOL && !seen[value-1]);
            seen[value-1]=1;
            int16_t next=brk_browse(kit,key,value,1);
            assert(brk_browse(kit,key,next,-1)==value);
            assert(brk_browse(kit,key,value,2)==brk_browse(kit,key,next,1));
            value=next;
        }while(value!=home+1u);
        for(unsigned h=0;h<BRK_POOL;h++)assert(seen[h]==(brk_family(h)==family));
    }
    assert(brk_browse(0,0,1,1)==2 && brk_browse(0,0,2,1)==12);
    assert(brk_browse(0,2,3,1)==14 && brk_browse(0,2,3,-1)==135);
    assert(brk_browse(0,2,1,1)==3 && brk_browse(0,2,1,-1)==135);
}
/* HIT as a step lock: recording writes P_E1 = 1 + key * 128 + hit; that key plays it on that step, the others their own. */
static void hit_locks(void)
{
    mini_stop();memset(ms.event,0,sizeof ms.event);mini_reindex();
    song.sel=5;go_home();mini_set_category(TSEL,MINI_CAT_BREAKS);render(16);   /* 808 */
    assert(brk_track_kit(TSEL)==1u && !TSEL->p[P_E1]);
    for(unsigned key=0;key<BRK_KEYS;key++)for(unsigned h=0;h<BRK_POOL;h++) {
        int16_t code=brk_lock(key,h);
        assert(code>0 && code<=BRK_LOCK_MAX);
        if(h<128u)assert(code==1+key*128u+h);
        assert(brk_hit_at(5,0,key,code)==h);
        unsigned other=(key+1u)%BRK_KEYS;
        assert(brk_hit_at(5,0,other,code)==BRK_KIT_HIT[0][other]);
        brk_hand_note[5]=(uint8_t)(48u+key); brk_hit_set(5,0,(int16_t)(h+1u));
        assert(brk_hit_of(5,0,key)==h);
        brk_hit_set(5,0,(int16_t)(1u+BRK_KIT_HIT[0][key]));
    }
    brk_hand_note[5]=50;   /* key 2 */
    mini_bar=mini_step=0;song.playing=song.rec=1;mini_record(5,50,100);
    int16_t *v=0;mini_param(1,&v);int16_t before=*v;
    turn(EN_K2,2);
    uint16_t e=mini_lock_find(5,P_E1);assert(e!=MINI_NONE);
    int32_t lock=mini_lock_value(&ms.event[e]),hit=(int32_t)((lock-1)&127);
    assert(((lock-1)>>7)==2 && hit==brk_browse(0,2,before,2)-1 && !ms.brk_hit[5][2]);   /* a lock, not a swap */
    mini_param(1,&v);assert(*v==hit+1);
    assert(brk_hit_at(5,0,2,lock)==(uint32_t)hit && brk_hit_at(5,0,0,lock)==BRK_KIT_HIT[0][0] && brk_hit_at(5,0,2,0)==BRK_KIT_HIT[0][2]);
    /* The recording cursor must still be over the note when we overwrite the lock. */
    int16_t high=brk_lock(2,BRK_POOL-1u);
    mini_param_change(5,P_E1,high,-1);
    e=mini_lock_find(5,P_E1);assert(e!=MINI_NONE && mini_lock_value(&ms.event[e])==high);
    assert(brk_hit_at(5,0,2,mini_lock_value(&ms.event[e]))==BRK_POOL-1u);
    /* Playback of the step: the lock is on P_E1 at note on. */
    TSEL->p[P_E1]=(int16_t)lock;trk_note_on(TSEL,50,100);trk_note_on(TSEL,48,100);block();
    uint32_t got=0;for(uint32_t i=0;i<NVOICE;i++){const a_voice_t *a=a_voice_at(TSEL-trk,i);if(a->live && (a->pad[0]&BRK_ON))
        got|=((a->pad[0]&15u)==2u && a->previous_mip==(uint32_t)hit)<<0|((a->pad[0]&15u)==0u && a->previous_mip==BRK_KIT_HIT[0][0])<<1;}
    assert(got==3u);trk_all_off(TSEL);render(2000);
    mini_stop();assert(!TSEL->p[P_E1]);   /* the base: no lock */
    /* Not recording: a turn is the key's swap again. */
    song.rec=0;turn(EN_K2,1);assert(ms.brk_hit[5][2]);
}
/* KIT SEQ (BETA): black keys = the 11 hits, white keys = the shown bar's steps, normal note events underneath. */
static uint32_t black_key(uint32_t n){for(uint32_t i=0,c=0;i<27u;i++)if(mini_white(i)<0 && c++==n)return i;return 99;}
static uint32_t white_key(uint32_t w){for(uint32_t i=0;i<27u;i++)if(mini_white(i)==(int)w)return i;return 99;}
static uint32_t events_at(uint32_t track,uint32_t note,uint32_t pos)
{uint32_t n=0;for(uint32_t i=0;i<MINI_EVENTS;i++){const mini_event_t *e=&ms.event[i];n+=e->vel && !mini_is_lock(e) && e->track==track && e->note==note && e->step==pos && e->section==mini_section;}return n;}
static void key_seq(void)
{
    mini_stop();memset(ms.event,0,sizeof ms.event);mini_reindex();
    song.sel=6;go_home();mini_set_category(TSEL,MINI_CAT_BREAKS);render(16);
    ms.velocity_sensitivity=0;ms.beta_brk_seq=0;mini_section=0;mini_bar=0;ms.bars[0]=2;
    assert(!brk_seq_on());ms.beta_brk_seq=1;assert(brk_seq_on());
    /* A black key plays its hit (note 60 + key) and selects it. */
    key(black_key(2),1);block();assert(brk_hand_note[6]==62 && brk_seq_key()==2u);
    uint32_t sounding=0;for(uint32_t i=0;i<NVOICE;i++){const a_voice_t *a=a_voice_at(6,i);sounding|=a->live && (a->pad[0]&BRK_ON) && (a->pad[0]&15u)==2u;}
    assert(sounding);
    /* Black held + white: placed. */
    key(white_key(3),1);key(white_key(3),0);key(black_key(2),0);
    assert(events_at(6,62,3)==1u && (brk_seq_lit()&(1u<<3)));
    /* A lit white alone clears it; an unlit one places the selected hit. */
    key(white_key(3),1);key(white_key(3),0);assert(!events_at(6,62,3) && !(brk_seq_lit()&(1u<<3)));
    key(white_key(5),1);key(white_key(5),0);assert(events_at(6,62,5)==1u);
    /* White held + black: that hit on the step, no note; the lights follow the new selection. */
    key(white_key(7),1);key(black_key(0),1);key(black_key(0),0);key(white_key(7),0);
    assert(events_at(6,60,7)==1u && brk_seq_key()==0u && (brk_seq_lit()&(1u<<7)) && !(brk_seq_lit()&(1u<<5)));
    /* OCT+ pages to bar 2 of the section; steps land there. */
    tap(B_OCTUP);assert(brk_seq_bar()==1u && !mini_octave[6]);
    key(white_key(0),1);key(white_key(0),0);assert(events_at(6,60,16)==1u);
    tap(B_OCTUP);assert(!brk_seq_bar());
    /* SHARED: every hit's steps; a held black key shows and toggles its own; a lit white alone clears the whole step. */
    ms.beta_brk_seq=2;assert(brk_seq_on() && brk_seq_shared());
    assert(brk_seq_lit()==((1u<<5)|(1u<<7)));   /* key 2 on 5, key 0 on 7 */
    key(black_key(4),1);assert(brk_seq_lit()==0u);key(white_key(5),1);key(white_key(5),0);assert(events_at(6,64,5)==1u);
    key(white_key(5),1);key(white_key(5),0);assert(!events_at(6,64,5));key(white_key(5),1);key(white_key(5),0);key(black_key(4),0);
    assert(brk_seq_lit()==((1u<<5)|(1u<<7)) && events_at(6,64,5)==1u && events_at(6,62,5)==1u);
    key(white_key(9),1);key(white_key(9),0);assert(!events_at(6,60,9));   /* unlit alone: nothing */
    key(white_key(5),1);key(white_key(5),0);assert(!events_at(6,64,5) && !events_at(6,62,5) && brk_seq_lit()==(1u<<7));
    key(white_key(11),1);key(black_key(1),1);key(black_key(3),1);key(black_key(3),0);key(black_key(1),0);key(white_key(11),0);
    assert(events_at(6,61,11)==1u && events_at(6,63,11)==1u);
    /* Each black key flashes when its hit plays (here: live). */
    render(200);uint32_t bk=black_key(6);int before=brk_seq_led(bk);trk_note_on(TSEL,66,100);block();
    assert(brk_seq_led(bk)!=before);for(uint32_t i=0;i<80u;i++)block();fm1_ms+=100;assert(brk_seq_led(bk)==before);
    trk_all_off(TSEL);
    /* The events play back as ordinary notes; setting OFF: normal keys again. */
    ms.beta_brk_seq=0;key(white_key(0),1);key(white_key(0),0);assert(events_at(6,60,0)==0u);
    render(2000);
}
/* Single hits: chromatic from C4, VOICE MONO chokes the last, POLY rings over; REV plays a kit hit backwards. */
static void singles(void)
{
    song.sel=7;go_home();apply_preset_selected(TSEL,MINI_REF(ENGI_PERC,A_PRESET_COUNT_9+BRK_KIT_COUNT+2u));render(16);
    assert(TSEL->eng_req==ENGI_PERC && a_brk_single(ENGI_PERC,(uint32_t)TSEL->p[P_E7])==3u && TSEL->p[P_VOICE]==V_POLY);
    trk_note_on(TSEL,60,110);trk_note_on(TSEL,67,110);render(2);
    uint32_t n=0,seen=0;for(uint32_t i=0;i<NVOICE;i++){const a_voice_t *a=a_voice_at(7,i);if(a->live && (a->pad[0]&BRK_ON)){n++;seen|=(a->velocity==128u*16u)|(a->velocity==135u*16u)<<1;assert(a->previous_mip==BRK_SINGLE_HIT[2]);}}
    assert(n==2u && seen==3u);trk_all_off(TSEL);render(3000);
    TSEL->p[P_VOICE]=V_MONO;trk_note_on(TSEL,60,110);render(2);trk_note_on(TSEL,62,110);render(2);
    n=0;for(uint32_t i=0;i<NVOICE;i++){const a_voice_t *a=a_voice_at(7,i);n+=a->live && (a->pad[0]&BRK_ON);}
    assert(n==1u);trk_all_off(TSEL);render(3000);
    apply_preset_selected(TSEL,mini_preset_fixed_at(MINI_CAT_BREAKS,0));render(16);assert(!TSEL->p[P_E2]);
    /* Full REV turns the 808 swell back into the original cymbal.
     * A swapped hit on that key follows the regular direction. */
    assert(brk_browse(0,8,136,1)==9 && brk_browse(0,8,9,-1)==136);
    assert(brk_level(0,8,BRK_808_SWELL,127)==brk_level(0,8,8,127));
    for(unsigned swap=0;swap<3;swap++){
        ms.brk_hit[7][8]=swap==1?9u:swap==2?10u:0u;
        TSEL->p[P_E2]=swap?0:127;
        trk_note_on(TSEL,56,120);block();
        unsigned seen_forward=0;
        for(unsigned i=0;i<NVOICE;i++){
            const a_voice_t *a=a_voice_at(7,i);
            if(a->live && (a->pad[0]&BRK_ON)){
                assert(!(a->pad[0]&BRK_REV) && a->previous_mip==(swap?7u+swap:BRK_808_SWELL));
                seen_forward++;
            }
        }
        assert(seen_forward==1u);trk_all_off(TSEL);render(3000);
    }
    ms.brk_hit[7][8]=0;
    /* REV: the knob's share of hits reversed (0 never, 127 always, 64 about half), drawn on each note on. */
    {uint32_t revs=0;for(uint32_t n=0;n<200u;n++){TSEL->p[P_E2]=64;trk_note_on(TSEL,50,120);block();
        for(uint32_t i=0;i<NVOICE;i++){const a_voice_t *a=a_voice_at(7,i);if(a->live && a->age<=CTL && (a->pad[0]&BRK_ON))revs+=(a->pad[0]&BRK_REV)!=0;}trk_note_off(TSEL,50);}
     assert(revs>60u && revs<140u);trk_all_off(TSEL);render(3000);
     TSEL->p[P_E2]=0;trk_note_on(TSEL,50,120);block();for(uint32_t i=0;i<NVOICE;i++){const a_voice_t *a=a_voice_at(7,i);assert(!(a->live && (a->pad[0]&BRK_REV)));}
     trk_all_off(TSEL);render(3000);
     char f[12];const char *u;param_format(additive_desc_for(ENGI_PERC,(uint32_t)TSEL->p[P_E7],2u),0,f,&u);assert(str_eq(f,"FWD"));
     param_format(additive_desc_for(ENGI_PERC,(uint32_t)TSEL->p[P_E7],2u),127,f,&u);assert(str_eq(f,"REV"));}
    TSEL->p[P_E2]=127;trk_note_on(TSEL,50,120);block();
    uint32_t rev=0;for(uint32_t i=0;i<NVOICE;i++){const a_voice_t *a=a_voice_at(7,i);rev|=a->live && (a->pad[0]&BRK_REV);}
    assert(rev);double e=energy(200);assert(e>0);trk_all_off(TSEL);render(3000);TSEL->p[P_E2]=0;
}
/* FLTENV CUT, AMT and the filter LFO move the kit's low-pass (never above its 10 kHz anti-image cut). */
static double brk_hf(track_t *t){double e=0;int32_t z=0;trk_note_on(t,50,120);for(int b=0;b<40;b++){block();for(int j=0;j<CTL*2;j+=2){int32_t d=audio[j]-z;z=audio[j];e+=(double)d*d;}}trk_note_off(t,50);render(800);return e;}
static void kit_filter(void)
{
    song.sel=2;go_home();apply_preset_selected(TSEL,MINI_REF(ENGI_PERC,A_PRESET_COUNT_9+4u));render(16);
    assert(TSEL->p[P_FCUT]==127 && !TSEL->p[P_ED_FLT]);
    double open=brk_hf(TSEL);TSEL->p[P_FCUT]=30;double closed=brk_hf(TSEL);
    TSEL->p[P_ED_FLT]=50;TSEL->p[P_FATK]=0;TSEL->p[P_FDEC]=45;double pluck=brk_hf(TSEL);
    assert(closed<open*0.01 && pluck>closed*10.0 && pluck<open);
    TSEL->p[P_FCUT]=127;TSEL->p[P_ED_FLT]=0;{double again=brk_hf(TSEL);assert(again>open*0.99 && again<open*1.01);}   /* fully open again (renders: bit-identical) */
}
/* KIT REV (EDIT 1 K1): clockwise turns toward forward. */
static void kick_notes(void)
{
    song.sel=2;apply_preset_selected(TSEL,MINI_REF(ENGI_PERC,A_PRESET_COUNT_9+0u));render(8);   /* 808 */
    assert(brk_kick_note(TSEL,48) && brk_kick_note(TSEL,49) && !brk_kick_note(TSEL,50) && !brk_kick_note(TSEL,53));
    ms.brk_hit[2][2]=(uint8_t)(1u+BRK_KIT_HIT[0][0]);assert(brk_kick_note(TSEL,50));ms.brk_hit[2][2]=0;   /* a kick swapped onto the snare key */
    for(uint32_t s=0;s<BRK_SINGLE_COUNT;s++){apply_preset_selected(TSEL,MINI_REF(ENGI_PERC,A_PRESET_COUNT_9+BRK_KIT_COUNT+s));
        assert(brk_kick_note(TSEL,60)==(brk_single_role(s)==0u));}
}
static void rev_direction(void)
{
    song.sel=2;go_home();apply_preset_selected(TSEL,MINI_REF(ENGI_PERC,A_PRESET_COUNT_9+2u));render(8);mini_page(MP_SOUND1);
    int16_t *v=0;const param_desc_t *d=mini_param(0,&v);assert(d && d->fmt==F_REV && !TSEL->p[P_E2]);
    turn(EN_K1,-10);assert(TSEL->p[P_E2]>0);int16_t r=TSEL->p[P_E2];turn(EN_K1,3);assert(TSEL->p[P_E2]<r);
    turn(EN_K1,100);assert(!TSEL->p[P_E2]);go_home();
}
static void categories(void)
{
    /* (the category list and its order belong to the category tests) */
    song.sel=1;go_home();mini_set_category(TSEL,MINI_CAT_BREAKS);
    /* RANDOM (ALL) reaches BREAKS and leaves it. */
    uint32_t hit=0;
    for(uint32_t i=0;i<200u;i++){ms.edit_random_mode=1;mini_randomise();hit|=mini_track_category(TSEL)==MINI_CAT_BREAKS;assert(TSEL->eng_req<NENGINES);}
    ms.edit_random_mode=0;assert(hit);
    /* STARTUP ALGORITHM BREAKS, a fixed kit. */
    assert(MINI_START_CATEGORIES[MINI_CAT_BREAKS+1u]);
    ms.startup_category[2]=MINI_CAT_BREAKS+1u;ms.startup_preset[2]=3;
    memset(ms.event,0,sizeof ms.event);mini_power_on();
    assert(trk[2].eng_req==ENGI_PERC && str_eq(mini_preset_name(&trk[2]),"MULDJORD"));
}
/* Run every waveform through the actual voice, including both pitch limits.
 * Every hit must consume exactly one pass without crossfading or rewinding. */
static void tails(void)
{
    track_t *t=&trk[0];voice_t v={0};a_voice_t *s=&a_voices[0];
    vmod_t m={.amp1=32767};
    const int pitch[]={0,-36,36,7};
    for(unsigned h=0;h<BRK_POOL;h++) {
        const brk_hit_t *hit=&BRK_HITS[h];
        for(unsigned mode=0;mode<8u;mode++) {
            unsigned rev=mode>=4u;
            t->p[P_TRANS]=pitch[mode%4u];song.g[G_BPM]=mode==1u?300:120;
            brk_play_t b;brk_start(&b,h);
            *s=(a_voice_t){.live=1,.stage=1,.velocity=128*16+BRK_HIT_TUNE[h],.home_colour=32767,.mip=b.idx,
                .pad={BRK_ON|(rev?BRK_REV:0u)},.previous_mip=h,.morph=b.pred,
                .motion=rev?(hit->samples-1u)<<16:b.pos};
            uint32_t step=brk_step(t->p[P_TRANS]*16+BRK_HIT_TUNE[h]);
            uint32_t frames=rev?((hit->samples-1u)<<16)/step:
                (((uint32_t)hit->samples<<16)+step-1u)/step;
            while(s->live) {
                int32_t y[CTL]={0};unsigned old=s->motion;
                brk_render(t,&v,s,y,CTL,&m);
                assert(s->mip<=88u && !s->env && !(s->random>>16));
                assert(s->age<frames+CTL);
                if(rev)assert(s->motion<=old);
                else assert(s->motion>=old && s->motion<=hit->samples+1u);
            }
            assert(s->age>=frames);
        }
    }
    song.g[G_BPM]=120;
}
static void clear_hit_prompt(void)
{
    go_home();apply_preset_selected(TSEL,mini_preset_fixed_at(MINI_CAT_BREAKS,0));render(16);
    uint32_t k=black_key(2);
    key(k,1);button(B_REC,1);
    assert(mini_rec_hit_key==k+1u);
    fm1_ms=mini_rec_since+MINI_REC_PROMPT_MS+100u;
    ui_input();ui.force=1;ui_draw();
    assert(mini_clear_draw_mode==2u);
    /* Compare the actual LCD to two explicitly drawn lines. */
    uint16_t prompt[240*48];
    memcpy(prompt,screen+60*240,sizeof prompt);
    draw_text_box(8,60,224,&FONT_M,"HOLD TO CLEAR",C_WHITE,0);
    draw_text_box(8,60+FONT_M.h,224,&FONT_M,"THIS HIT",C_WHITE,0);
    assert(!memcmp(prompt,screen+60*240,sizeof prompt));
    button(B_REC,0);key(k,0);
}
int main(void)
{
    panel_init();settings_init();mini_init();ms.preset_order=0;
    lists();moved_glass();decoder();reverse();play();browse_hits();hit_locks();key_seq();singles();kit_filter();kick_notes();rev_direction();categories();clear_hit_prompt();tails();
    printf("PASS breaks: %u kits of 11 keys, %u pool hits, %u B ADPCM; keys, velocity, chokes, HIT swaps and step locks, KEY SEQ, single hits, REV, VOICE chokes, save, ALGORITHM, RANDOM, STARTUP\n",(unsigned)BRK_KIT_COUNT,
           (unsigned)BRK_POOL,(unsigned)sizeof BRK_ADPCM);
    return 0;
}
