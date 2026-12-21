/* SPDX-License-Identifier: GPL-3.0-only */
/* KIT SEQ (Settings BETA, ms.beta_brk_seq: 0 OFF, 1 LANES, 2 SHARED): on a KIT track the keyboard is a drum step grid. It
 * is only a key layout over the normal sequencer: it writes ordinary note events (current section, the shown bar, 16th
 * steps), so sections, CLEAR, copy, p-locks (HIT too), PROB and song mode all apply.
 * - The 11 black keys play the kit's 11 hits (note 60 + key: pitch class = key); each flashes when its hit plays.
 * - The 16 white keys are the shown bar's steps (a live-recorded hit on its nearest step). Velocity: white key pressure.
 * - LANES: a black key picks its lane; the white keys show that hit's steps. Black held + white, or white held + black:
 *   adds. A white alone: clears that lane's step when lit, else adds.
 * - SHARED: the white keys show every step with any hit. Black held: they show that hit only, and a white toggles it.
 *   White held + black: adds those hits. A lit white alone: clears every hit on that step.
 * - The shown bar follows the playing bar; OCT-/OCT+ page through the section's bars until play starts or stops. */
static uint16_t brk_seq_white, brk_seq_black, brk_seq_pending;   /* held white steps, held black keys, white keys awaiting velocity */
static uint8_t brk_seq_wvel[16];
static uint8_t brk_seq_paged, brk_seq_paged_bar, brk_seq_paged_track, brk_seq_paged_run;
static int brk_seq_on(void){return (ms.beta_brk_seq==1u || ms.beta_brk_seq==2u) && brk_track_kit(TSEL);}
static int brk_seq_shared(void){return ms.beta_brk_seq==2u;}
#define BRK_SEQ_ANY 255u
static int brk_black_index(uint32_t k)
{int n=0;for(uint32_t i=0;i<27u;i++)if(mini_white(i)<0){if(i==k)return n;n++;}return -1;}
static uint32_t brk_seq_bar(void)
{
    if(brk_seq_paged && brk_seq_paged_track==song.sel && brk_seq_paged_run==song.playing && brk_seq_paged_bar<ms.bars[mini_section])
        return brk_seq_paged_bar;
    brk_seq_paged=0;return mini_bar;
}
static void brk_seq_page(int up)
{
    uint32_t n=ms.bars[mini_section]?ms.bars[mini_section]:1u,b=brk_seq_bar();
    brk_seq_paged_bar=(uint8_t)((b+(up?1u:n-1u))%n);brk_seq_paged=1;brk_seq_paged_track=song.sel;brk_seq_paged_run=song.playing;
}
static uint32_t brk_seq_key(void){return brk_hand_key(song.sel,brk_track_kit(TSEL)-1u);}
/* The step (0..15) a note event shows on in its bar: a late live hit on the next step, within the bar. */
static uint32_t brk_seq_step_of(uint32_t id)
{
    uint32_t s=ms.event[id].step&15u;
    return (mini_timing[id]&0x100u) && (mini_timing[id]&255u)>=128u && s<15u?s+1u:s;
}
static int brk_seq_match(uint32_t id,uint32_t key)
{
    const mini_event_t *e=&ms.event[id];
    return !mini_is_lock(e) && e->vel && e->track==song.sel && brk_key_of(brk_track_kit(TSEL)-1u,e->note)==key;
}
/* Lit steps of a hit (BRK_SEQ_ANY: any hit) in the shown bar. */
static uint16_t brk_seq_lit_of(uint32_t key)
{
    uint32_t bar=brk_seq_bar();uint16_t lit=0;
    for(uint16_t i=mini_head[mini_section][bar];i!=MINI_NONE;i=mini_event_next(&ms.event[i]))
        if(key==BRK_SEQ_ANY?brk_seq_match(i,brk_key_of(0,ms.event[i].note)):brk_seq_match(i,key))lit|=(uint16_t)(1u<<brk_seq_step_of(i));
    return lit;
}
/* The hit the white keys show: LANES the picked lane; SHARED a held black key, else every hit. */
static uint32_t brk_seq_shown(void)
{
    if(!brk_seq_shared())return brk_seq_key();
    for(uint32_t b=0;b<BRK_KEYS;b++)if(brk_seq_black&(1u<<b))return b;
    return BRK_SEQ_ANY;
}
static uint16_t brk_seq_lit(void){return brk_seq_lit_of(brk_seq_shown());}
static void brk_seq_place(uint32_t key,uint32_t step,uint32_t vel)
{
    uint32_t bar=brk_seq_bar();
    for(uint16_t i=mini_head[mini_section][bar];i!=MINI_NONE;i=mini_event_next(&ms.event[i]))
        if(brk_seq_match(i,key) && brk_seq_step_of(i)==step){mini_history_event(i,song.sel);ms.event[i].vel=(uint8_t)clamp((int32_t)vel,1,127);mini_changed();return;}
    mini_record_at(song.sel,60u+key,vel,((uint32_t)mini_section<<8)|(bar*16u+step),100u);   /* strength 100: on the step */
}
static void brk_seq_clear(uint32_t key,uint32_t step)
{
    uint32_t bar=brk_seq_bar();uint16_t prev=MINI_NONE,i=mini_head[mini_section][bar];
    while(i!=MINI_NONE) {
        uint16_t next=mini_event_next(&ms.event[i]);
        if(brk_seq_match(i,key) && brk_seq_step_of(i)==step) {
            mini_history_event(i,song.sel);
            if(prev==MINI_NONE)mini_head[mini_section][bar]=next;else mini_event_link(&ms.event[prev],next);
            ms.event[i].vel=0;mini_timing[i]=0;mini_used--;if(mini_free>i)mini_free=i;
            mini_step_invalidate();mini_step_mask_maybe_stale=1;mini_changed();
        } else prev=i;
        i=next;
    }
}
static void brk_seq_white_press(uint32_t w,uint32_t vel)
{
    brk_seq_wvel[w]=(uint8_t)vel;
    if(brk_seq_shared()) {
        if(brk_seq_black){for(uint32_t b=0;b<BRK_KEYS;b++)if(brk_seq_black&(1u<<b)){if(brk_seq_lit_of(b)&(1u<<w))brk_seq_clear(b,w);else brk_seq_place(b,w,vel);}}
        else if(brk_seq_lit_of(BRK_SEQ_ANY)&(1u<<w))for(uint32_t b=0;b<BRK_KEYS;b++)brk_seq_clear(b,w);
        return;
    }
    if(brk_seq_black){for(uint32_t b=0;b<BRK_KEYS;b++)if(brk_seq_black&(1u<<b))brk_seq_place(b,w,vel);return;}
    uint32_t key=brk_seq_key();
    if(brk_seq_lit()&(1u<<w))brk_seq_clear(key,w);else brk_seq_place(key,w,vel);
}
/* mini_key_down: 1 handled (no note), else 0 with *note the black key's hit note (-1: not a grid key). */
static int brk_seq_down(uint32_t k,int32_t *note)
{
    int w=mini_white(k),b=brk_black_index(k);
    if(w>=0) {
        brk_seq_white|=(uint16_t)(1u<<w);
        if(mini_vel_on()){brk_seq_pending|=(uint16_t)(1u<<w);key_pending|=1u<<k;key_pending_since[k]=fm1_ms;}
        else brk_seq_white_press((uint32_t)w,100u);
        return 1;
    }
    if(b<0 || b>=(int)BRK_KEYS)return 1;
    brk_seq_black|=(uint16_t)(1u<<b);
    if(brk_seq_white) {   /* white held: place, no note */
        brk_hand_note[song.sel]=(uint8_t)(60+b);
        for(uint32_t s=0;s<16u;s++)if(brk_seq_white&(1u<<s))brk_seq_place((uint32_t)b,s,brk_seq_wvel[s]?brk_seq_wvel[s]:100u);
        return 1;
    }
    *note=60+b;return 0;
}
/* mini_key_sound: a white key's velocity has arrived. */
static int brk_seq_sound(uint32_t k,uint32_t velocity)
{
    int w=mini_white(k);
    if(w<0 || !(brk_seq_pending&(1u<<w)))return 0;
    brk_seq_pending&=(uint16_t)~(1u<<w);mini_key_mask_clear(&key_pending,1u<<k);
    if(brk_seq_on())brk_seq_white_press((uint32_t)w,velocity);
    return 1;
}
static void brk_seq_up(uint32_t k)
{
    int w=mini_white(k),b=brk_black_index(k);
    if(w>=0)brk_seq_white&=(uint16_t)~(1u<<w);
    else if(b>=0 && b<16)brk_seq_black&=(uint16_t)~(1u<<b);
}
/* ui_leds: white = the shown steps and the playhead; black = the picked lane (LANES) or a held key, inverted for a moment
 * when its hit plays (playback, live or recording: brk_flash). */
static int brk_seq_led(uint32_t i)
{
    int w=mini_white(i),b=brk_black_index(i);
    if(w>=0) {
        int on=(brk_seq_lit()>>w)&1u;
        if(!song.playing || brk_seq_bar()!=mini_bar || (uint32_t)w!=mini_step)return on;
        return on?mini_phase()<192u:1;   /* playhead: an empty step lights; a lit step stays lit, off only in its last quarter */
    }
    if(b<0 || b>=(int)BRK_KEYS)return 0;
    int on=(!brk_seq_shared() && (uint32_t)b==brk_seq_key()) || (fm1_in.notes>>i)&1u;
    uint32_t f=brk_flash[song.sel][b];
    return f && fm1_ms+1u-f<BRK_FLASH_MS?!on:on;
}
