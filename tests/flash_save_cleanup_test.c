/* SPDX-License-Identifier: GPL-3.0-only */
/* Boot cleanup: foreign or old-format data in this firmware's save areas is erased;
 * this firmware's own songs, named projects and user presets stay. The retired touch-calibration
 * pair is gone: its sectors are named-song blocks now. 0xFB000 is not a save area: cleanup never touches it. */
#define FELUCCA_PROJECTS 1
#define main minimal_controls_main
#include "minimal_test.c"
#undef main
static uint8_t nor[1u<<20],before[1u<<20];
static unsigned flash_reads;
static int read_failure;
static uint32_t fail_off, fail_size, fail_skip, fail_hits;
static uint8_t flash_ok=1;
static int unsliced, audio_held, check_write_pause;
#define MINI_STORE_UNSLICED_ERASE unsliced
static void fm1_wdt_feed(void) {}
static void audio_hold(void) { assert(!audio_held);audio_held=1; }
static void audio_resume(void) { assert(audio_held);audio_held=0; }
static int st_read(uint32_t off,void *dst,uint32_t n)
{
    flash_reads++;
    assert(off<=sizeof nor&&n<=sizeof nor-off);
    if(read_failure)return -1;
    if(fail_size && off==fail_off && n==fail_size) {
        if (fail_skip) fail_skip--;
        else { fail_size=0; fail_hits++; return -1; }
    }
    memcpy(dst,nor+off,n);return 0;
}
/* Only this firmware's save areas may ever be erased: never the bootloader, the program,
 * 0xFB000, the bootloader's key sector 0xFF000, or anything below 0xC2000 (hal/fm1_flash.h). */
static int st_erase(uint32_t off)
{
    assert(!check_write_pause||audio_held);
    assert(!(off&4095u)&&off>=0xC2000u&&off+4096u<=0xFF000u&&off!=0xFB000u);
    memset(nor+off,255,4096);return 0;
}
static int st_prog(uint32_t off,const void *data,uint32_t n)
{
    assert(!check_write_pause||audio_held);
    assert(n<=256&&off+n<=sizeof nor);
    for(uint32_t i=0;i<n;i++)nor[off+i]&=((const uint8_t *)data)[i];
    return 0;
}
#include "../firmware/src/storage.c"
#include "../firmware/src/minimal_store.c"
#include "../firmware/src/minimal_autosave.c"
#include "../firmware/src/minimal_projects.c"
#include "../firmware/src/minimal_store_cleanup.c"
static void fresh(void)
{
    memset(nor,255,sizeof nor);read_failure=fail_size=fail_hits=fail_skip=0;
    unsliced=audio_held=check_write_pause=0;fm1_in.notes=0;
    memset(&ms,0,sizeof ms);mini_project_id=0;mini_manual_dirty=1;mini_bank=-1;mini_generation=0;
    mini_store_read_uncertain=0;
    project_copy=-1;project_generation=0;
    panel_init();settings_init();mini_init();mini_capture();
}
static int blank(uint32_t off,uint32_t bytes){for(uint32_t i=0;i<bytes;i++)if(nor[off+i]!=255u)return 0;return 1;}
static void scribble(uint32_t off,uint32_t bytes,uint8_t v){for(uint32_t i=0;i<bytes;i+=97u)nor[off+i]=v;}
/* Only this firmware's data: nothing is erased and every byte stays. */
static void keeps_own_data(void)
{
    fresh();
    mini_record(0,60,100);mini_changed();assert(!mini_store_save());
    assert(!project_write(0));
    assert(!mini_user_save(0,"KEEP ME",0));
    memcpy(before,nor,sizeof nor);
    assert(mini_store_cleanup()==0);
    assert(!memcmp(before,nor,sizeof nor));
    project_copy=-1;assert(!mini_store_load());
    puts("PASS: cleanup keeps this firmware's song, named project and user preset byte for byte");
}
/* Another firmware's leftovers everywhere: all foreign data in the save areas goes; the retired
 * touch-calibration pair keeps whatever it holds. */
static void erases_foreign_data(void)
{
    fresh();
    scribble(0xFB000u,ST_SECTOR,0x11);
    scribble(MINI_BANK0,MINI_BANK_BYTES,0x22);scribble(MINI_BANK1,MINI_BANK_BYTES,0x23);
    for(uint32_t i=0;i<PROJECT_SECTORS;i++)scribble(project_sector(i),ST_SECTOR,0x33);
    scribble(MINI_USER_BASE,MINI_USER_BANKS*2u*ST_SECTOR,0x44);
    nor[0x1000]=0x55;nor[0x93000]=0x55;nor[0xB0000]=0x55;nor[0xC1FFF]=0x55;nor[0xFF000]=0x55;
    uint8_t cal[ST_SECTOR];memcpy(cal,nor+0xFB000u,sizeof cal);
    assert(mini_store_available(0)==0);                  /* the bug: saving was blocked */
    assert(mini_store_cleanup()>0);
    assert(blank(MINI_BANK0,MINI_BANK_BYTES)&&blank(MINI_BANK1,MINI_BANK_BYTES));
    for(uint32_t i=0;i<PROJECT_SECTORS;i++)assert(blank(project_sector(i),ST_SECTOR));
    assert(blank(MINI_USER_BASE,MINI_USER_BANKS*2u*ST_SECTOR));
    assert(!memcmp(cal,nor+0xFB000u,sizeof cal));
    assert(nor[0x1000]==0x55&&nor[0x93000]==0x55&&nor[0xB0000]==0x55&&nor[0xC1FFF]==0x55&&nor[0xFF000]==0x55);
    /* Saving works afterwards, and a second cleanup finds nothing to do. */
    mini_record(0,62,90);mini_changed();assert(!mini_store_save());
    assert(!project_write(0));assert(!mini_user_save(1,"NEW",0));
    assert(mini_store_cleanup()==0);
    puts("PASS: cleanup erases foreign song banks, projects, presets; saving works; other flash (retired calibration pair included) untouched");
}
/* This firmware's own data in an older save format cannot be loaded and is erased. */
static void erases_old_format(void)
{
    fresh();
    mini_record(0,60,100);mini_changed();assert(!mini_store_save());
    uint32_t off=mini_bank_offset((uint32_t)mini_bank);
    mini_header_t h;memcpy(&h,nor+off,sizeof h);assert(h.version==MINI_STORE_VERSION);
    h.version=MINI_STORE_VERSION-1u;h.hcrc=st_crc32(&h,sizeof h-4u);memcpy(nor+off,&h,sizeof h);
    assert(mini_store_cleanup()>0&&blank(off,MINI_BANK_BYTES));
    puts("PASS: cleanup erases this firmware's older-format song banks");
}
/* A read error leaves everything untouched. */
static void read_error_touches_nothing(void)
{
    fresh();scribble(MINI_BANK0,MINI_BANK_BYTES,0x22);memcpy(before,nor,sizeof nor);
    read_failure=1;assert(mini_store_cleanup()==0);read_failure=0;
    assert(!memcmp(before,nor,sizeof nor));
    puts("PASS: a read error leaves every area untouched");
}
static void fail_once(uint32_t off, uint32_t size, uint32_t skip)
{
    fail_off=off;fail_size=size;fail_skip=skip;fail_hits=0;
}

static void transient_cleanup_reads_preserve_records(void)
{
    fresh();
    mini_record(0,60,100);mini_capture();assert(!mini_store_save());
    uint32_t bank=mini_bank_offset((uint32_t)mini_bank);
    assert(!project_write(0));
    assert(!mini_user_save(0,"KEEP ME",0));
    /* Valid preset in copy A and an incompatible authenticated record in B. */
    mini_header_t h;
    memcpy(&h,nor+mini_user_sector(0,0),sizeof h);
    h.version=0;h.hcrc=st_crc32(&h,sizeof h-4u);
    memcpy(nor+mini_user_sector(0,1),&h,sizeof h);
    memcpy(before,nor,sizeof nor);

    const uint32_t reads[][2] = {
        {bank+MINI_OWNER_OFF,16},
        {bank,sizeof h},
        {bank+MINI_PAYLOAD,256},
        {project_sector((uint32_t)project_copy),sizeof h},
    };
    for (unsigned i=0;i<sizeof reads/sizeof *reads;i++) {
        fail_once(reads[i][0],reads[i][1],0);
        assert(mini_store_cleanup()==0 && fail_hits==1);
        assert(!memcmp(before,nor,sizeof nor));
    }

    for (uint32_t good=0;good<2;good++) {
        int current;mini_header_t saved;
        fail_once(mini_user_sector(0,good),sizeof h,0);
        assert(mini_store_cleanup()==0 && fail_hits==1);
        assert(!memcmp(before,nor,sizeof nor));
        assert(mini_store_cleanup()==0 && !memcmp(before,nor,sizeof nor));
        assert(mini_user_open(0,&current,&saved)==1 && (uint32_t)current==good);
        assert(mini_user_refresh()==-2 && !strcmp(mini_user_labels[0].name,"KEEP ME"));
        assert(mini_user_save(0,"STAY",1)==-2 && !memcmp(before,nor,sizeof nor));
        if (!good) {
            uint8_t sector[ST_SECTOR];
            uint32_t a=mini_user_sector(0,0), b=mini_user_sector(0,1);
            memcpy(sector,nor+a,sizeof sector);memcpy(nor+a,nor+b,sizeof sector);memcpy(nor+b,sector,sizeof sector);
            memcpy(before,nor,sizeof nor);
        }
    }
    assert(!mini_user_save(MINI_USER_BANK_SLOTS,"INDEPENDENT",0));
    assert(TSEL->user==MINI_USER_BANK_SLOTS+1u);
    assert(!strcmp(mini_user_labels[MINI_USER_BANK_SLOTS].name,"INDEPENDENT"));
    assert(!memcmp(before+mini_user_pair(0),nor+mini_user_pair(0),2*ST_SECTOR));
}

static void load_fault_inhibits_later_erases(void)
{
    for (unsigned older=0;older<2;older++) {
        fresh();
        mini_record(0,60,100);mini_capture();assert(!mini_store_save());
        if (older) {
            mini_record(0,64,100);mini_capture();assert(!mini_store_save());
        }
        uint32_t newest=mini_bank_offset((uint32_t)mini_bank);
        memcpy(before,nor,sizeof nor);
        const uint32_t reads[][3] = {
            {newest,sizeof(mini_header_t),0},
            {newest+MINI_PAYLOAD,256,0},
            {newest+MINI_PAYLOAD,MINI_STORE_PREFIX,0},  /* Decode read after the successful CRC pass. */
        };
        for (unsigned i=0;i<sizeof reads/sizeof *reads;i++) {
            fail_once(reads[i][0],reads[i][1],reads[i][2]);
            assert(mini_store_load()==(older?0:-1));
            assert(fail_hits==1 && mini_store_read_uncertain);
            mini_dirty=0;song.playing=0;transport_req=0;fm1_ms+=2000;
            autosave_tick();
            assert(mini_store_prepare(1)<0 && mini_store_save()==-2);
            assert(!memcmp(before,nor,sizeof nor));
            assert(!mini_store_load() && !mini_store_read_uncertain);
        }
    }
}

static void malformed_record_allows_replacement(void)
{
    fresh();
    mini_record(0,60,100);mini_capture();assert(!mini_store_save());
    const int older=mini_bank;
    mini_record(0,64,100);mini_capture();assert(!mini_store_save());
    uint32_t newest=mini_bank_offset((uint32_t)mini_bank);
    mini_header_t h;
    memcpy(&h,nor+newest,sizeof h);
    uint8_t *payload=nor+newest+MINI_PAYLOAD;
    payload[0]^=1u; /* Wrong payload magic with valid CRCs. */
    h.crc=st_crc32(payload,h.size);h.hcrc=st_crc32(&h,sizeof h-4u);
    memcpy(nor+newest,&h,sizeof h);
    assert(!mini_store_load() && mini_bank==older && !mini_store_read_uncertain);
    assert(!mini_store_save() && mini_bank!=older);
}

static void uncertain_directory_blankness_refuses_cleanup(void)
{
    fresh();
    scribble(project_sector(0),ST_SECTOR,0x81);
    scribble(project_sector(2),ST_SECTOR,0x82);
    memcpy(before,nor,sizeof nor);
    fail_once(project_sector(0),256,0);
    assert(mini_store_cleanup()==0 && fail_hits==1);
    assert(!memcmp(before,nor,sizeof nor));
    assert(mini_store_cleanup()==2);
}

static void ucun_defers_background_writes_until_quiet(void)
{
    fresh();
    mini_record(0,60,100);mini_capture();assert(!mini_store_save());
    mini_record(0,64,100);mini_capture();assert(!mini_store_save());
    memcpy(before,nor,sizeof nor);
    unsliced=check_write_pause=1;
    song.playing=1;mini_dirty=0;fm1_ms+=3000;autosave_tick();
    song.playing=0;fm1_in.notes=1;fm1_ms+=3000;autosave_tick();
    fm1_in.notes=0;audio_last_signal_ms=fm1_ms;fm1_ms+=1000;autosave_tick();
    assert(!memcmp(before,nor,sizeof nor));
    fm1_ms+=1200;autosave_tick();
    assert(memcmp(before,nor,sizeof nor) && !audio_held);
    for(uint32_t i=0;mini_spare_blank!=1 && i<=MINI_BANK_BYTES/ST_SECTOR;i++) autosave_tick();
    assert(mini_spare_blank==1);

    /* Even a prepared bank must stay unchanged while UCUN audio is live. */
    memcpy(before,nor,sizeof nor);
    mini_record(0,67,100);mini_changed();
    mini_save_stop_pending=1;fm1_in.notes=1;fm1_ms+=3000;autosave_tick();
    fm1_in.notes=0;audio_last_signal_ms=fm1_ms;fm1_ms+=1000;autosave_tick();
    assert(!memcmp(before,nor,sizeof nor) && mini_dirty);
    fm1_ms+=1200;autosave_tick();
    assert(!mini_dirty && !audio_held && memcmp(before,nor,sizeof nor));
}

/* A shuffle boot queues a save. The second-last black key in KIT SEQ
 * should finish its crash without the one-off flash stall at ~1 second. */
static void first_crash(unsigned kit, int chip)
{
    fm1_ms=audio_last_signal_ms=mini_save_ms=mini_save_revision=0;
    fresh();
    mini_power_on();
    unsliced=check_write_pause=chip;
    mini_save_stop_pending=0;
    mini_spare_blank=-1;
    song.sel=0;go_home();
    ms.beta_brk_seq=1;ms.velocity_sensitivity=0;
    apply_preset_selected(TSEL,MINI_REF(ENGI_PERC,A_PRESET_COUNT_9+kit));render(16);
    assert(mini_dirty && brk_track_kit(TSEL)==kit+1u);
    unsigned k=0,c=0;
    for(;k<27;k++)if(mini_white(k)<0 && c++==9u)break;
    assert(k<27);
    unsigned start=fm1_ms,initial=flash_reads;
    for(unsigned b=0;b<5200;b++){
        fm1_ms=start+b*CTL*1000/FS;
        if(b==96 || b==3200)key(k,1);
        if(b==160 || b==3264)key(k,0);
        mix_block(audio,CTL);
        if(b%21u==0){ui_input();ui_draw();autosave_tick();}
        if(b==126 || b==3234)assert(!audio_quiet() && brk_hand_key(0,kit)==9u);
        /* BIRCH has an 821 ms source. RUST plays the longer 1231 ms crash down six semitones. */
        if((b==800 && kit==55u) || (b==1500 && kit==32u))assert(!audio_quiet());
    }
    assert(flash_reads==initial && !mini_generation && mini_dirty);
    /* A gap before a possible echo is still live, including spare preparation. */
    render(5000);assert(audio_quiet());
    audio_last_signal_ms=fm1_ms;fm1_ms+=1999;autosave_tick();assert(flash_reads==initial);
    fm1_ms++;autosave_tick();fm1_ms+=1001;autosave_tick();
    assert(mini_generation==1 && !mini_dirty && !audio_held);
    if(!chip){
        mini_spare_blank=-1;audio_last_signal_ms=fm1_ms;initial=flash_reads;
        fm1_ms+=500;autosave_tick();assert(initial==flash_reads);
        /* STOP cannot pre-erase or program while a delayed hit is still possible. */
        mini_changed();mini_save_stop_pending=1;ui.force=0;autosave_tick();
        assert(flash_reads==initial && mini_dirty && mini_save_stop_pending);
        fm1_ms+=1499;autosave_tick();assert(flash_reads==initial);
        fm1_ms++;autosave_tick();
        for(unsigned j=0;mini_dirty && j<16;j++)autosave_tick();
        assert(mini_generation==2 && !mini_dirty && !mini_save_stop_pending && !ui.force);
        /* A continuous sound must not starve the Puya STOP save. */
        mini_spare_blank=1;mini_changed();mini_save_stop_pending=1;
        fm1_ms+=9999;audio_last_signal_ms=fm1_ms;autosave_tick();
        assert(mini_generation==2 && mini_dirty);
        fm1_ms++;autosave_tick();assert(mini_generation==3 && !mini_dirty);
        puts("PASS STOP keeps the scope live through tails and saves without a forced redraw");
    }
}

#include "section_instruments_test.h"
int main(void)
{
    section_instrument_test();section_transition_audio();section_parameter_test();
    for(int chip=0;chip<=1;chip++){
        first_crash(55,chip);   /* BIRCH */
        first_crash(32,chip);   /* RUST, still playing after the one-second save deadline */
        first_crash(2,chip);    /* MULDJORD */
    }
    keeps_own_data();
    erases_foreign_data();
    erases_old_format();
    read_error_touches_nothing();
    transient_cleanup_reads_preserve_records();
    load_fault_inhibits_later_erases();
    malformed_record_allows_replacement();
    uncertain_directory_blankness_refuses_cleanup();
    ucun_defers_background_writes_until_quiet();
    puts("PASS: one-shot reads preserve current saves through cleanup and later autosave");
    puts("PASS: UCUN background writes wait for quiet and pause audio before touching NOR");
    return 0;
}
