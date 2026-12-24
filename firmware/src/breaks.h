/* SPDX-License-Identifier: GPL-3.0-only */
/* BREAKS: drum-break kits, one kit per track (category MINI_CAT_BREAKS, MINI_PLACED in minimal_controls.c). They are
 * PERC-engine presets and selectors after its generated bank (BRK_ENGINE, additive_percussion.h).
 * Every kit has 11 keys, one role each (the KIT SEQ black keys): 1 Kick A, 2 Kick B, 3 Snare, 4 Snare 2/rim,
 * 5 Ghost/clap, 6 Closed hat, 7 Pedal/short hat, 8 Open hat, 9 Ride, 10 Crash, 11 Tom/perc. A note plays key note % 12
 * (B wraps to Kick A); velocity sets its level. Keys 1-2 choke each other and 6-8 choke each other; any other key chokes
 * only itself (a 32-sample fade), with VOICE POLY; with VOICE MONO a new hit chokes every other hit on the track.
 * The choke follows the key, whatever hit HIT puts on it.
 * Single hits (a_brk_single): selected hits also have their own presets (KICK / SNARE / HAT / CLAP / PERC categories,
 * BRK_SINGLE_ROLE), played chromatically from note 60 at its own pitch; POLY rings over, MONO chokes the last one.
 * REV (P_E2, read at note on, lockable): the hit plays backwards. ADPCM only decodes forwards, so each block decodes
 * the few samples it needs from the nearest decoder checkpoint below them (BRK_CHK_*, every 512 samples, 128 for rides and crashes).
 * HOME K2 HIT swaps the hit of the key last played by hand for another hit in its family (ms.brk_hit, saved with the song).
 * Hits: 4-bit IMA ADPCM at 22.05 kHz read straight from flash (breaks_data.h, see SAMPLES-NOTICE.md), linear
 * interpolation, then a 2-pole low-pass: 10 kHz against the interpolation images, lower as FLTENV CUT / AMT / the filter LFO
 * close it. HOME TONE is the track's DJ filter.
 * Voice state reuses a_voice_t fields: motion = next code, phase = Q16 fraction, morph = predictor, random = previous
 * sample (low 16), mip = ADPCM step index, previous_mip = hit, pad[0] = BRK_ON | key,
 * home_colour = level (Q15, up to x2), last_gain = the previous block's gain, stage 4 = choked (fades out over the next block). */
#include "breaks_data.h"
_Static_assert(BRK_POOL<=255u && BRK_SINGLES_IN_DATA==BRK_SINGLE_COUNT && BRK_KEYS==11u && BRK_KITS_IN_DATA==BRK_KIT_COUNT && FS==44100,"BREAKS tables (one-based HIT swaps fit in a byte)");
/* IMA ADPCM step table and index changes (as additive_bank.h A_STEPS / A_INDEX). */
static const int16_t BRK_STEPS[89]={7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
static const int8_t BRK_INDEX[8]={-1,-1,-1,-1,2,4,6,8};
#define BRK_ON 0x80u
#define BRK_REV 0x40u   /* pad[0]: playing backwards */
#define BRK_SOLO 15u    /* pad[0] key of a single hit */
#define BRK_ONE 0x100u  /* brk_note_on: a single hit, not a kit */
#define BRK_CUT (117*256+128)   /* tsvf cutoff code of the 10 kHz anti-image low-pass */
static uint8_t brk_hand_note[NTRK];   /* per track: the note last played by hand (HIT edits its key) */
#define BRK_FLASH_MS 70u
static uint32_t brk_flash[NTRK][BRK_KEYS];   /* per track and key: 1 + when its hit last started (ms), 0 never: KIT SEQ lights */
static uint32_t brk_key_of(uint32_t kit,uint32_t note){(void)kit;return note%12u%BRK_KEYS;}
/* A key's hit: the song's swap (1 + pool hit) or the kit's own. */
static uint32_t brk_hit_of(uint32_t track,uint32_t kit,uint32_t key)
{uint32_t h=ms.brk_hit[track%NTRK][key%BRK_KEYS];return h && h<=BRK_POOL?h-1u:BRK_KIT_HIT[kit][key%BRK_KEYS];}
/* Choke group of a key: 1 the kicks, 3 the hats; 0 the key itself. */
static uint32_t brk_group(uint32_t key){return key<2u?1u:key>=5u && key<=7u?3u:0u;}
/* A hit's level in a kit (Q14): the key's own, else the first kit and key that hold it (a swap, a single hit keep its balance). */
static uint32_t brk_key_gain(uint32_t kit,uint32_t key,uint32_t hit)
{
    if(kit==0u && key==8u && hit==8u)return BRK_KIT_GAIN[0][8];
    if(kit<BRK_KIT_COUNT && key<BRK_KEYS && BRK_KIT_HIT[kit][key]==hit)return BRK_KIT_GAIN[kit][key];
    for(uint32_t k=0;k<BRK_KIT_COUNT;k++)for(uint32_t j=0;j<BRK_KEYS;j++)if(BRK_KIT_HIT[k][j]==hit)return BRK_KIT_GAIN[k][j];
    return 16384u;
}
/* Level at velocity 1..127: the hit-pool renders' curve (up_drum_render's) x the key's level. */
static int32_t brk_level(uint32_t kit,uint32_t key,uint32_t hit,uint32_t velocity)
{
    uint32_t v=(uint32_t)clamp((int32_t)velocity,1,127),g=32767u-64u*(127u-v)*32767u/(127u*127u);
    uint32_t level=((uint32_t)BRK_HITS[hit].gain*g)>>15;
    return (int32_t)clamp((int32_t)((level*brk_key_gain(kit,key,hit))>>14),0,65535);
}
/* The interpolated ADPCM stream of one hit, before level and filter. */
typedef struct {uint32_t pos,frac;int32_t pred,prev,cur;uint8_t idx,hit;} brk_play_t;
static inline int32_t brk_adpcm(brk_play_t *b,uint32_t code)
{
    int32_t step=BRK_STEPS[b->idx],d=step>>3;
    if(code&4u)d+=step;if(code&2u)d+=step>>1;if(code&1u)d+=step>>2;
    b->pred=clamp(b->pred+((code&8u)?-d:d),-32768,32767);b->idx=(uint8_t)clamp((int32_t)b->idx+BRK_INDEX[code&7u],0,88);return b->pred;
}
static void brk_start(brk_play_t *b,uint32_t hit)
{
    const brk_hit_t *h=&BRK_HITS[hit];
    b->pos=1;b->frac=0;b->pred=0;b->prev=0;b->idx=h->idx0;b->hit=(uint8_t)hit;
    b->cur=brk_adpcm(b,BRK_ADPCM[h->off]&15u);   /* primes the interpolator */
}
/* n samples at step (Q16 source samples per output sample); returns 0 once the hit has ended. */
static __attribute__((noinline)) uint32_t brk_stream(brk_play_t *b,uint32_t step,int32_t *y,uint32_t n)
{
    const brk_hit_t *h=&BRK_HITS[b->hit];const uint8_t *codes=BRK_ADPCM+h->off;uint32_t len=h->samples;
    /* At concert pitch each ADPCM code gives a midpoint and a whole sample.
     * Fall through for transposition, odd spans, residual phase or the final block. */
    if(step==32768u && !b->frac && !(n&1u) && b->pos+n/2u<=len) {
        for(uint32_t i=0;i<n;i+=2u) {
            y[i]=(b->prev+b->cur)>>1;y[i+1]=b->cur;
            uint32_t k=b->pos++;
            b->prev=b->cur;b->cur=brk_adpcm(b,(codes[k>>1]>>((k&1u)*4u))&15u);
        }
        return 1;
    }
    for(uint32_t i=0;i<n;i++) {
        if(b->pos>len){y[i]=0;continue;}
        b->frac+=step;
        while(b->frac>=65536u) {
            b->frac-=65536u;b->prev=b->cur;
            if(b->pos>=len){b->pos=len+1u;b->cur=0;b->frac=0;break;}
            b->cur=brk_adpcm(b,(codes[b->pos>>1]>>((b->pos&1u)*4u))&15u);b->pos++;
        }
        y[i]=b->prev+(((b->cur-b->prev)*(int32_t)(b->frac>>1))>>15);   /* the hit's last sample once more as it ends */
    }
    return b->pos<=len;
}
/* Backwards: b->pos is the read position (Q16 source samples), falling by step per output sample. The block's samples
 * come from the checkpoint at or below the lowest one it needs; returns 0 once it reaches the hit's start. */
#define BRK_REV_WINDOW 136u   /* source samples a block can need: 32 at +36 semitones (step x4) and the interpolation */
/* A reverse voice was decoding up to 511 preceding samples every block.
 * Keep exact decoder states at 32-sample intervals on the first walk. A
 * voice owns its cache on either core. The tag also covers slot reuse. */
typedef struct {
    uint32_t tag,count;
    int16_t pred[BRK_CHK_SPACING/32u];
    uint8_t idx[BRK_CHK_SPACING/32u];
} brk_reverse_t;
static __attribute__((noinline)) uint32_t brk_stream_rev(brk_play_t *b,uint32_t step,int32_t *y,uint32_t n,brk_reverse_t *cache)
{
    const brk_hit_t *h=&BRK_HITS[b->hit];const uint8_t *codes=BRK_ADPCM+h->off;
    uint32_t r=b->pos,need=step*n,lo=r>need?(r-need)>>16:0u,hi=(r>>16)+1u;
    if(hi>=h->samples)hi=h->samples-1u;
    if(hi-lo>=BRK_REV_WINDOW)lo=hi-BRK_REV_WINDOW+1u;
    int16_t w[BRK_REV_WINDOW];brk_play_t d;
    /* Bound the repeated ADPCM work for long rides and crashes. */
    unsigned shift=(h->slot==8u || h->slot==9u)?7u:9u;
    uint32_t cp=lo>>shift,k=cp<<shift;
    uint32_t tag=((uint32_t)b->hit<<16)|cp,slot=(lo-k)>>5;
    if(cache->tag==tag && slot<cache->count){
        d.pred=cache->pred[slot];d.idx=cache->idx[slot];k+=slot<<5;
    } else {
        d.pred=BRK_CHK_PRED[h->chk+cp];d.idx=BRK_CHK_IDX[h->chk+cp];
        cache->tag=tag;cache->count=slot+1u;
        for(uint32_t i=0;;i++){
            cache->pred[i]=(int16_t)d.pred;cache->idx[i]=d.idx;
            if(i==slot)break;
            for(uint32_t end=k+32u;k<end;k++)brk_adpcm(&d,(codes[k>>1]>>((k&1u)*4u))&15u);
        }
    }
    for(;k<=hi;k++){int32_t v=brk_adpcm(&d,(codes[k>>1]>>((k&1u)*4u))&15u);if(k>=lo)w[k-lo]=(int16_t)v;}
    uint32_t more=1;
    for(uint32_t i=0;i<n;i++) {
        if(!more || r<step){y[i]=0;more=0;continue;}
        r-=step;uint32_t at=r>>16;
        if(at<lo){y[i]=0;continue;}
        int32_t a=w[at-lo],c=at+1u<=hi?w[at+1u-lo]:a;
        y[i]=a+(((c-a)*(int32_t)((r&65535u)>>1))>>15);
    }
    b->pos=r;return more && r>=step;
}
/* PITCH (HOME2 K1) and a single hit's key, in sixteenths of a semitone, as a read step; 22.05 kHz at 44.1 kHz is 0.5. */
static uint32_t brk_step(int32_t pitch16)
{
    if(!pitch16)return 32768u;
    return (uint32_t)(((uint64_t)32768u*pitch_inc((uint32_t)(1024+clamp(pitch16,-36*16,36*16))))/pitch_inc(1024u));
}
#ifndef BRK_CORE_ONLY
#define BRK_PRESET(k,name) {name,{64,64,0,0,0,64,0,(int8_t)(BRK_FIRST_SELECTOR+(k))},{0,127,127,64},0,0,FX(0,0,0,0),ARP(0,2,1,70),.x={P_ED_FX+1,BRK_LEVEL_TRIM}}
#define BRK_FIRST_SELECTOR 15   /* A_RECIPE_COUNT_9 (asserted in minimal_controls.c) */
#define BRK_LEVEL_TRIM 4   /* 1/2 dB, after the voice's 6 dB headroom: the kits come out near the factory drums */
#define BRK_PRESET_X(k,name) BRK_PRESET(k,name),
#define BRK_SINGLE_PRESET_X(h,name) BRK_PRESET(BRK_KIT_COUNT+(h),name),
#define BRK_SINGLE_FIRST (BRK_FIRST_SELECTOR+BRK_KIT_COUNT)   /* the first single-hit selector (and preset after the PERC bank) */
/* The kits, then one single-hit preset per stored hit (mini_preset_def: PERC presets after its bank). */
static const preset_t BRK_PRESETS[BRK_KIT_COUNT+BRK_SINGLE_COUNT]={BRK_KITS_X(BRK_PRESET_X) BRK_SINGLE_X(BRK_SINGLE_PRESET_X)};
static const preset_t *const BRK_SINGLE_PRESETS=BRK_PRESETS+BRK_KIT_COUNT;
/* The category of a single-hit preset: 0 KICK, 1 SNARE, 2 HAT, 3 CLAP, 4 PERC. */
static uint32_t brk_single_role(uint32_t s){return s<BRK_SINGLE_COUNT?BRK_SINGLE_ROLE[s]:4u;}   /* s: the single-hit preset */
static uint32_t brk_track_kit(const track_t *t){return a_brk_index(t->eng_req,(uint32_t)t->p[P_E7]);}   /* 1 + kit, 0 none */
/* HIT knob: the hit of the key last played by hand (1..BRK_POOL). A turn stores it as that key's swap (back on its own:
 * none); while recording it writes a step lock instead: P_E1 = 1 + key * 128 + hit for the first 128 hits. Higher hits use a second bank
 * after all 11 original key ranges so existing locks keep their meaning. On that step the
 * locked key plays the locked hit; the step's other keys play their own (resolved at note on, brk_hit_at). */
#define BRK_LOCK_BANK (BRK_KEYS*128u)
#define BRK_LOCK_MAX (BRK_LOCK_BANK*2u)
static const param_desc_t BRK_HIT_DESC={"HIT",F_INT,1,BRK_POOL,1,0,0};
static uint32_t brk_hand_key(uint32_t track,uint32_t kit){return brk_key_of(kit,brk_hand_note[track]);}
static int16_t brk_lock(uint32_t key,uint32_t hit){return (int16_t)(1u+key*128u+(hit&127u)+(hit>=128u?BRK_LOCK_BANK:0u));}
/* A key's hit under the track's P_E1 (a step lock, or 0). */
static uint32_t brk_hit_at(uint32_t track,uint32_t kit,uint32_t key,int32_t lock)
{
    uint32_t l=(uint32_t)lock-1u;
    uint32_t hit=l&127u;
    if(l>=BRK_LOCK_BANK){l-=BRK_LOCK_BANK;hit+=128u;}
    return lock>0 && l>>7==key && hit<BRK_POOL?hit:brk_hit_of(track,kit,key);
}
static int16_t brk_hit_value(uint32_t track,uint32_t kit,int32_t lock){return (int16_t)(1u+brk_hit_at(track,kit,brk_hand_key(track,kit),lock));}
/* Browse both kicks together, snares with ghost strokes, and short hats
 * together. The 808 and 909 put claps on the ghost key. Other roles stand alone. */
static uint32_t brk_family(uint32_t hit)
{
    static const uint8_t family[BRK_KEYS]={0,0,2,3,2,5,5,7,8,9,10};
    return hit==4u || hit==15u ? 4u : family[BRK_HITS[hit].slot];
}
/* One detent per matching hit. Keep the original HIT numbers in the UI,
 * swaps and locks. An old out-of-family assignment rejoins on the next turn. */
static int16_t brk_browse(uint32_t kit,uint32_t key,int16_t value,int32_t delta)
{
    uint32_t family=brk_family(BRK_KIT_HIT[kit][key]);
    uint8_t choices[BRK_POOL];
    int32_t count=0,pos=0;
    for(uint32_t h=0;h<BRK_POOL;h++){
        if(brk_family(h)!=family)continue;
        if(h+1u<(uint32_t)value || (delta>0 && h+1u==(uint32_t)value))pos++;
        choices[count++]=(uint8_t)(h+1u);
    }
    pos=(pos+delta-(delta>0))%count;
    return choices[pos<0?pos+count:pos];
}
static void brk_hit_set(uint32_t track,uint32_t kit,int32_t value)
{
    uint32_t key=brk_hand_key(track,kit),hit=(uint32_t)clamp(value,1,(int32_t)BRK_POOL)-1u;
    ms.brk_hit[track][key]=(uint8_t)(hit==BRK_KIT_HIT[kit][key]?0u:hit+1u);
}
/* 1 when this note on this track plays a kick (the SIDECHAIN duck trigger, kick_sidechain): a single-hit preset whose
 * role is KICK, or a kit key whose current hit (HIT swaps and a HIT lock on P_E1 included) is a kick. */
static int brk_kick_note(const track_t *t,uint32_t note)
{
    uint32_t sel=(uint32_t)t->p[P_E7],kit=a_brk_index(t->eng_req,sel),one=a_brk_single(t->eng_req,sel);
    if(one)return brk_single_role(one-1u)==0u;
    if(!kit)return 0;
    uint32_t key=brk_key_of(kit-1u,note);
    return BRK_HITS[brk_hit_at((uint32_t)(t-trk)%NTRK,kit-1u,key,t->p[P_E1])].slot<2u;
}
/* additive_note_on, after its reset. code: a kit index, or BRK_ONE | a stored hit (a single-hit preset). The key's hit,
 * level and pitch; chokes (VOICE MONO: every other hit on the track; POLY: a kit key's group, or itself). */
static void brk_note_on(track_t *t,voice_t *v,a_voice_t *s,uint32_t code)
{
    uint32_t one=code&BRK_ONE,kit=one?BRK_KIT_COUNT:code,key=one?BRK_SOLO:brk_key_of(kit,v->note);
    uint32_t hit=one?BRK_SINGLE_HIT[(code&255u)%BRK_SINGLE_COUNT]:brk_hit_at((uint32_t)(t-trk),kit,key,t->p[P_E1]),group=one?0u:brk_group(key),mono=t->p[P_VOICE]==V_MONO;
    for(uint32_t i=0;i<NVOICE;i++) {
        a_voice_t *q=a_state(t,&t->v[i]);
        if(q==s || q==&a_voice_empty || !q->live || q->live>=3u || !(q->pad[0]&BRK_ON))continue;
        uint32_t qk=q->pad[0]&15u;
        if(mono || (!one && (group?brk_group(qk)==group:qk==key)))q->stage=4;
    }
    brk_play_t b;brk_start(&b,hit);
    static uint32_t rng=0x9E3779B9u;rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;   /* REV: each hit reversed with the knob's share */
    uint32_t share=(uint32_t)clamp(t->p[P_E2],0,127),rev=share && (rng>>8)%127u<share && BRK_HITS[hit].samples>2u;
    /* HIT 136 shares the forward 808 ride's samples and reverses its default direction. */
    if(hit==BRK_808_SWELL)rev^=1u;
    if(rev)b.pos=(uint32_t)(BRK_HITS[hit].samples-1u)<<16;
    s->motion=b.pos;s->phase=b.frac;s->morph=b.pred;s->random=0;s->mip=b.idx;
    s->previous_mip=(uint8_t)hit;s->pad[0]=(uint8_t)(BRK_ON|(rev?BRK_REV:0u)|key);s->stage=1;
    if(!one)brk_flash[(t-trk)%NTRK][key]=fm1_ms+1u;
    s->home_colour=MINI_FAR(brk_level)(kit,key,hit,v->vel);
    /* Store pitch in sixteenths of a semitone at note-on. HIT swaps and single sounds retain their own
     * root. The default key keeps its tuning throughout the voice. */
    int32_t pitch=one?(int32_t)v->note-60:
        hit==BRK_KIT_HIT[kit][key]?BRK_KIT_TUNE[kit][key]:0;
    s->velocity=(uint16_t)((128+pitch)*16+BRK_HIT_TUNE[hit]);
}
static __attribute__((noinline)) void brk_render(track_t *t,voice_t *v,a_voice_t *s,int32_t *out,uint32_t n,const vmod_t *m)
{
    brk_play_t b={s->motion,s->phase,s->morph,(int16_t)(s->random&0xFFFFu),s->morph,s->mip,s->previous_mip};
    int32_t y[CTL];
    uint32_t step=brk_step((t->p[P_TRANS]-128)*16+(int32_t)s->velocity);
    static brk_reverse_t reverse[A_VOICE_STORAGE_COUNT];
    uint32_t more=s->pad[0]&BRK_REV?brk_stream_rev(&b,step,y,n,&reverse[s-a_voices]):MINI_FAR(brk_stream)(&b,step,y,n);
    s->motion=b.pos;s->phase=b.frac;s->morph=b.pred;s->random=(uint16_t)b.prev;s->mip=b.idx;
    static tsvf_t lp0;if(!lp0.a1)tsvf_coef(&lp0,BRK_CUT,40);   /* the anti-image low-pass, fully open: computed once */
    /* FLTENV CUT, its envelope (AMT) and the filter LFO move the same low-pass, never above BRK_CUT: per block, as the
     * other engines; fully open (CUT 127, no envelope or LFO) it is exactly the fixed filter. */
    tsvf_t lpv;const tsvf_t *lpp=&lp0;
    if(mod_filter_on(t)){int32_t cut=clamp(mod_filter_cut(t,127)+m->cutoff,0,BRK_CUT);if(cut<BRK_CUT){tsvf_coef(&lpv,cut,40);lpp=&lpv;}}
    const tsvf_t lp=*lpp;
    /* level x the voice's amplitude (LFO, tremolo, fades), ramped from the previous block; a choke fades it to 0 */
    int32_t a1=(s->home_colour*clamp(m->amp1,0,32767))>>15,a0=s->age?s->last_gain:a1;   /* the hit starts at full level */
    s->last_gain=a1;
    int32_t g=a0<<10,dg=((a1-a0)<<10)/(int32_t)n,fade=32767,df=s->stage==4u?32767/(int32_t)n:0;
    int32_t last=s->last;uint32_t peak=0;
    for(uint32_t i=0;i<n;i++) {
        g+=dg;fade-=df;
        int32_t x=tsvf_lp(&lp,(y[i]*(g>>10))>>16,&s->ic1,&s->ic2);   /* half scale: a source peak x2 still fits */
        if(df)x=mulq15(x,fade);
        x=clamp(x,-32767,32767);
        if(s->live==2u){int32_t ramp=(x-last)*(int32_t)(i+1u);x=last+ramp/(int32_t)n;}   /* retrigger de-click */
        out[i]+=x;s->last=x;uint32_t a=(uint32_t)(x<0?-x:x);if(a>peak)peak=a;
    }
    v->peak=peak;s->age+=n;if(s->live==2u)s->live=1u;
    if(!more || df)s->live=0;
}
#endif
