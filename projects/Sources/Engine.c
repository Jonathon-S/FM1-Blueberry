// SPDX-License-Identifier: GPL-3.0-only
// Each process opens one immutable flash copy. No device or storage writer.
#include <string.h>
// minimal_test supplies the firmware versions of these macros.
#undef memset
#undef memcpy
static unsigned export_track, export_dry;
static enum { NO_BUS, REVERB_ONLY, DELAY_ONLY, CHORUS_ONLY } export_bus;
// Zero means the complete arrangement. Otherwise use the front-panel position (1..11).
static unsigned export_section;
#define FELUCCA_PROJECTS 1
#define main firmware_test_main
#include "minimal_test.c"
#undef main
static uint8_t nor[1<<20];
static uint8_t flash_ok=1;
static void fm1_wdt_feed(void){}
static void audio_hold(void){}
static void audio_resume(void){}
static int st_read(uint32_t off,void *dst,uint32_t n){
    if(off>sizeof nor || n>sizeof nor-off)return -1;
    memcpy(dst,nor+off,n);return 0;
}
static int st_erase(uint32_t off){return -1;}
static int st_prog(uint32_t off,const void *data,uint32_t n){return -1;}
#include "storage.c"
#include "minimal_store.c"
#include "minimal_autosave.c"
#include "minimal_projects.c"
_Static_assert(MINI_STORE_VERSION==FORMAT,"mismatched decoder");

static void fail(const char *msg){fprintf(stderr,"%s\n",msg);exit(1);}
#ifdef __wasm__
static unsigned char *wave;
static size_t capacity, cursor;
static void write_all(FILE *file,const void *p,size_t bytes){
    if(cursor+bytes>capacity){
        capacity=capacity ? capacity*2 : 65536;
        wave=realloc(wave,capacity);
        if(!wave)fail("Not enough memory for this WAV");
    }
    memcpy(wave+cursor,p,bytes);
    cursor+=bytes;
}
#else
static void write_all(FILE *file,const void *p,size_t bytes){
    if(fwrite(p,1,bytes,file)!=bytes)fail("Could not write export. Check free space.");
}
#endif
static void string_json(const char *s){
    putchar('"');
    while(*s){unsigned char c=*s++;if(c=='"'||c=='\\')putchar('\\');putchar(c<32||c>126?'?':c);}
    putchar('"');
}
static uint8_t payload[MINI_STORE_MAX_BYTES];
static unsigned length;
static int load_project(unsigned slot){
    if(!slot){
        if(mini_store_load())return 0;
        uint32_t off=mini_bank_offset(mini_bank);
        mini_header_t h;memcpy(&h,nor+off,sizeof h);
        length=h.size;
        memcpy(payload,nor+off+MINI_PAYLOAD,length);
    }else{
        if(slot>PROJECT_BLOCKS||project_open())return 0;
        project_entry_t e=project_dir.entry[slot-1];
        if(!e.id||!project_entry_valid(&e)||project_read_entry(&e,0,payload,e.size))return 0;
        length=e.size;
        project_loading=&e;mini_decode_read=project_decode_read;
        int rc=mini_store_decode(0,e.size,e.version);
        mini_decode_read=NULL;project_loading=NULL;
        if(rc)return 0;
    }
    return 1;
}
static unsigned prepare(void){
    // Start at the first enabled section and follow the saved order once.
    ms.count_in=0;ms.play_mode=0;
    // Each invocation owns a fresh copy. Never alter the mix or the saved bytes.
    if(export_track || export_bus){
        ms.global_mute=0;
        memset(ms.section_mute,0,sizeof ms.section_mute);
    }
    mini_init_mode(0);
    if(export_section){
        unsigned selected=ms.section_order[export_section-1];
        for(unsigned i=0;i<MINI_SECTIONS;i++)ms.enabled[i]=i==selected;
    }
    unsigned total=0,first=MINI_SECTIONS;
    for(unsigned i=0;i<MINI_SECTIONS;i++){
        unsigned s=ms.section_order[i];
        if(s>=MINI_SECTIONS)fail("Invalid section order");
        if(!ms.enabled[s])continue;
        if(first==MINI_SECTIONS)first=s;
        for(unsigned b=0;b<ms.bars[s];b++)total+=!!mini_bar_enabled(s,b);
    }
    if(!total||total>MINI_SECTIONS*MINI_BARS)fail("No playable bars");
    mini_jump(first,0);
    song.g[G_CLOCK]=0;
    return total;
}
static void track_names(void){
    for(unsigned k=0;k<NTRK;k++){
        if(k)putchar(',');
        string_json(mini_preset_name(&trk[k]));
    }
    printf("],\"instruments\":[");
    for(unsigned k=0;k<NTRK;k++){
        if(k)putchar(',');
        string_json(MINI_ENGINE_LABELS[mini_track_category(&trk[k])]);
    }
}
static void scan(void){
    project_directory_t directory={0};
    int directory_status=project_open();
    if(!directory_status)directory=project_dir;
    int any=0,bad=0;
    printf("{\"format\":%d,\"projects\":[",FORMAT);
    for(unsigned slot=0;slot<=PROJECT_BLOCKS;slot++){
        const project_entry_t *e=slot?&directory.entry[slot-1]:NULL;
        if(e&&!e->id)continue;
        if(!load_project(slot)){
            if(slot)bad++;
            else for(unsigned bank=0;bank<2;bank++){
                mini_header_t h;
                memcpy(&h,nor+mini_bank_offset(bank),sizeof h);
                if(h.magic==MINI_MAGIC){bad++;break;}
            }
            continue;
        }
        unsigned bars=prepare();
        if(any++)putchar(',');
        printf("{\"slot\":%u,\"id\":%u,\"name\":",slot,e?e->id:mini_project_id);
        string_json(e?e->name:"Working song");
        printf(",\"bytes\":%u,\"crc\":%u,\"bpm\":%d,\"bars\":%u,\"events\":%u,\"tracks\":[",
            length,st_crc32(payload,length),song.g[G_BPM],bars,mini_used);
        track_names();
        printf("],\"sections\":[");
        unsigned events[MINI_SECTIONS]={0},notes[MINI_SECTIONS]={0};
        for(unsigned k=0;k<MINI_EVENTS;k++){
            const mini_event_t *ev=&ms.event[k];
            if(!ev->vel || ev->section>=MINI_SECTIONS)continue;
            events[ev->section]++;
            if(!mini_is_lock(ev) && mini_bar_enabled(ev->section,ev->step/16u))
                notes[ev->section]|=1u<<ev->track;
        }
        for(unsigned i=0;i<MINI_SECTIONS;i++){
            unsigned s=ms.section_order[i];
            if(i)putchar(',');
            mini_jump(s,0);
            printf("{\"section\":\"%c\",\"enabled\":%s,\"events\":%u,\"tracks\":[",
                   'A'+i,ms.enabled[s]?"true":"false",events[s]);
            track_names();
            printf("],\"mutedTracks\":[");
            unsigned mute=ms.mute_scope?ms.section_mute[s]:ms.global_mute,n=0;
            for(unsigned t=0;t<NTRK;t++)if(mute&(1u<<t))printf("%s%u",n++?",":"",t+1);
            printf("],\"tracksWithNotes\":[");
            n=0;
            for(unsigned t=0;t<NTRK;t++)if(notes[s]&(1u<<t))printf("%s%u",n++?",":"",t+1);
            printf("],\"bars\":[");
            int j=0;
            for(unsigned b=0;b<ms.bars[s];b++)if(mini_bar_enabled(s,b))printf("%s%u",j++?",":"",b+1);
            printf("]}");
        }
        printf("]}");
    }
    printf("],\"failed\":%d,\"directoryOK\":%s}\n",bad,directory_status?"false":"true");
}
static void header(FILE *out,uint32_t frames){
    uint32_t words[]={0x46464952,36+frames*4,0x45564157,0x20746d66,16,0x20001,FS,FS*4,0x100004,0x61746164,frames*4};
    write_all(out,words,sizeof words);
}
static void render_audio(FILE *out,unsigned tail){
    unsigned bars=prepare();
    usb_full_now=1; // USB FULL digital recording path, independent of monitor volume.
    mini_start();
    header(out,0);
    uint32_t frames=0,tailFrames=0,peak=0;
    // events_block uses the grid at the start of each CTL block. Stop before
    // it can trigger the first note of a second lap, including tempo locks.
    while(song.playing || tailFrames){
        if(song.playing && mini_grid()>=bars*16u){
            mini_stop();tailFrames=tail*FS;
            if(!tailFrames)break;
        }
        if(frames>FS*2200u)fail("Unexpected transport duration");
        block();
        unsigned n=CTL;
        if(!song.playing){if(n>tailFrames)n=tailFrames;tailFrames-=n;}
        int16_t pcm[2*CTL];
        for(unsigned i=0;i<n*2;i++){
            pcm[i]=(int16_t)clamp(usb_out[i],-32768,32767);
            unsigned a=abs(pcm[i]);if(a>peak)peak=a;
        }
        write_all(out,pcm,4*n);frames+=n;
    }
#ifdef __wasm__
    cursor=0;
#else
    if(fseek(out,0,SEEK_SET))fail("Cannot finalize WAV");
#endif
    header(out,frames);
    printf("%u %u\n",frames,peak);
}
static void output_mode(const char *mode){
    if(!strcmp(mode,"reverb"))export_bus=REVERB_ONLY;
    else if(!strcmp(mode,"delay"))export_bus=DELAY_ONLY;
    else if(!strcmp(mode,"chorus"))export_bus=CHORUS_ONLY;
    else {
        if(!strncmp(mode,"dry-",4)){ export_dry=1;mode+=4; }
        if(strlen(mode)!=1 || *mode<(export_dry?'1':'0') || *mode>'8')fail("Invalid track");
        export_track=(unsigned)(*mode-'0');
    }
}
#ifdef __wasm__
// Each call runs in a fresh, filesystem-free WASM instance. Input is exactly one flash image.
uint8_t *input_buffer(void){return nor;}
uint8_t *process_project(int slot,int mode,int section){
    panel_init();settings_init();mini_user_refresh();
    if(slot==-1){scan();fflush(stdout);return NULL;}
    if(!load_project(slot))fail("Project integrity check failed");
    if(mode==-1)return payload;
    if(mode<0 || mode>19 || section<0 || section>MINI_SECTIONS)fail("Invalid export");
    if(mode>16)export_bus=mode-16;
    else {export_dry=mode>8;export_track=mode-8*export_dry;}
    export_section=section;
    render_audio(NULL,6);
    fflush(stdout);
    return wave;
}
#else
int main(int argc,char **argv){
    if(argc<3)fail("Expected scan, extract or audio and a full flash backup");
    FILE *in=fopen(argv[2],"rb");
    if(!in||fread(nor,1,sizeof nor,in)!=sizeof nor||fgetc(in)!=EOF)fail("Expected a 1 MiB .bin backup");
    fclose(in);
    panel_init();settings_init();mini_user_refresh();
    if(!strcmp(argv[1],"scan")){scan();return 0;}
    if(argc<5||!load_project((unsigned)atoi(argv[3])))fail("Project failed integrity checks");
    int raw=!strcmp(argv[1],"extract");
    if(!raw && (strcmp(argv[1],"audio")||(argc!=7 && argc!=8)|| (unsigned)atoi(argv[6])>30))fail("Invalid audio request");
    if(!raw)output_mode(argv[5]);
    if(!raw && argc==8){
        if(strlen(argv[7])!=1 || argv[7][0]<'A' || argv[7][0]>='A'+MINI_SECTIONS)fail("Invalid section");
        export_section=(unsigned)(argv[7][0]-'A')+1;
    }
    FILE *out=fopen(argv[4],"wbx");
    if(!out)fail("Cannot create file. Pick a writable folder.");
    if(raw)write_all(out,payload,length);
    else render_audio(out,(unsigned)atoi(argv[6]));
    if(fclose(out))fail("Could not finish export");
}
#endif
