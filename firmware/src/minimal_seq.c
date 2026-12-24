/* SPDX-License-Identifier: GPL-3.0-only */
/* Sixteenth-note song clock; all tracks share it, including section and bar loops. */
static volatile uint8_t transport_req, panic_req;
static uint8_t key_track[27], key_note[27], key_on[27], key_velocity[27];
static uint32_t mini_repeat_fresh;   /* keys that sounded this block: their press is this slot's hit (mini_repeat) */
static uint16_t key_event[27];
static uint32_t key_record_owner[27] __attribute__((section(".pool")));
/* RECORD ARP ON prints each emitted ARP note through this per-track REC owner. */
static struct {uint32_t start,owner;uint16_t event;} mini_arp_record[NTRK] __attribute__((section(".pool")));
static uint32_t key_pending, key_pending_record, key_pending_since[27];
static void mini_key_mask_clear(uint32_t *mask,uint32_t bit)
{
    uint32_t value=*mask&~bit;
    /* Keep scalar access: the emulator cannot decode memory &= ~register. */
    __asm__ volatile("" ::: "memory");*mask=value;
}
static uint8_t key_touch_serial[27];
static uint32_t key_start[27], key_prev, mini_last_grid = 0xFFFFFFFFu;
static struct {
    uint32_t off[NTRK][NVOICE];
    uint8_t note[NTRK][NVOICE], on[NTRK];
} mini_notes;
/* Latent ARP source keys own no DSP/direct gates. Disabled blocks never scan them. */
#define MINI_ARP_KEYS 16u
#define MINI_ARP_EVENT_BITS 13u
_Static_assert(MINI_EVENTS <= (1u << MINI_ARP_EVENT_BITS),"ARP event order fits packed keys");
static struct {
    uint32_t off[NTRK][MINI_ARP_KEYS],order[NTRK][MINI_ARP_KEYS],stamp[NTRK],due[NTRK];
    uint8_t note[NTRK][MINI_ARP_KEYS],velocity[NTRK][MINI_ARP_KEYS],count[NTRK];
} mini_arp_sequence __attribute__((section(".pool")));
_Static_assert(sizeof(((track_t *)0)->held)==MINI_ARP_KEYS,"live and replay ARP source bounds agree");
_Static_assert(NVOICE == 8u, "gate mask covers every slot");
/* At most three panel keys plus one USB and one TRS owner per pitch. */
static uint8_t arp_was[NTRK], mini_refs[NTRK][64];
/* Applied RECORD ARP mode: 1 prints ARP output and replays events directly (ON);
 * 0 records held notes and feeds replay through the track ARP (OFF). The audio
 * block applies setting changes, so every owner below sees one consistent mode. */
static uint8_t mini_arp_print;
static int mini_arp_prints(void){return !ms.record_arp;}
/* Sequence gates sound directly unless replay feeds the enabled ARP generator. */
static int mini_seq_direct(uint32_t ti){return mini_arp_print || !arp_was[ti];}
static void mini_arp_release(uint32_t ti);
static void mini_arp_sequence_expire(uint32_t ti);
static uint32_t mini_live_count(uint32_t ti, uint32_t note)
{
    return (mini_refs[ti][note >> 1] >> ((note & 1u) * 4u)) & 15u;
}
static void mini_live_set(uint32_t ti, uint32_t note, uint32_t count)
{
    uint32_t shift = (note & 1u) * 4u;
    mini_refs[ti][note >> 1] = (uint8_t)((mini_refs[ti][note >> 1] & ~(15u << shift)) | (count << shift));
}
static int mini_gate_on(uint32_t ti, uint32_t slot) { return (mini_notes.on[ti] >> slot) & 1u; }
static uint32_t mini_play_from, mini_play_due;
#include "minimal_locks.c"
static void mini_instruments_switch(void);
static void mini_instruments_copy(uint32_t src,uint32_t dst,uint8_t muted);
static void mini_apply_mutes(void)
{
    if(ms.instrument_scope)mini_instruments_switch();
    for (uint32_t t = 0; t < NTRK; t++) {
        int mute = !!((ms.mute_scope?ms.section_mute[mini_section]:ms.global_mute) & (1u << t));
        if (mute && !trk[t].p[P_MUTE]) trk_all_off(&trk[t]);
        mini_lock_set(t, P_MUTE, mute, 0);
    }
}
static uint32_t mini_button(uint32_t b) { return (fm1_in.buttons >> panel.btn[b]) & 1u; }
static int mini_white(uint32_t k)
{
    uint32_t l;
    for (l = 0; l < 16u; l++) if (key_of_lane(l) == k) return (int)l;
    return -1;
}
/* Black key n is the section shown in position n (SECTION MOVE order), everywhere. */
static int mini_black(uint32_t k)
{
    uint32_t i, n = 0;
    for (i = 0; i < 27u; i++) if (mini_white(i) < 0) {
        if (i == k) return n < MINI_SECTIONS ? ms.section_order[n] : (int)n;
        n++;
    }
    return -1;
}
static int mini_live_has(uint32_t ti, uint32_t note)
{
    return mini_live_count(ti, note) != 0;
}
static int mini_seq_has(uint32_t ti, uint32_t note)
{
    uint32_t i;
    for (i = 0; i < NVOICE; i++) if (mini_gate_on(ti, i) && mini_notes.note[ti][i] == note) return 1;
    return 0;
}
static void mini_input_on(uint32_t ti, uint32_t note, uint32_t vel)
{
    track_t *t = &trk[ti];
    if(control_all_local((uint32_t)(t-trk),P_AMODE) && !t->nheld && mini_arp_sequence.count[ti])mini_arp_sequence_expire(ti);
    uint32_t i;
    for (i = 0; i < t->nheld && t->held[i] != note; i++);
    if (i == t->nheld && i < 16u) t->held[t->nheld++] = (uint8_t)note;
    if (i < 16u) t->input.velocity[i] = (uint8_t)vel;
    uint32_t refs = mini_live_count(ti, note);
    if (refs < 15u) mini_live_set(ti, note, refs + 1u);
    if (!control_all_local((uint32_t)(t-trk),P_AMODE)) { if(!arp_was[ti])trk_note_on(t,note,mini_vel_note(t,vel)); }
    else if (t->nheld == 1u && (mini_arp_print || (!mini_notes.on[ti] && !mini_arp_sequence.count[ti]))) { t->arp_pos = 0; t->arp_new = 1; }
}
static void mini_input_off(uint32_t ti, uint32_t note)
{
    track_t *t = &trk[ti];
    uint32_t i, n = 0;
    uint32_t refs = mini_live_count(ti, note);
    if (refs) { mini_live_set(ti, note, refs - 1u); if (refs > 1u) return; }
    for (i = 0; i < t->nheld; i++) if (t->held[i] != note) {
        t->input.velocity[n] = t->input.velocity[i];
        t->held[n++] = t->held[i];
    }
    t->nheld = (uint8_t)n;
    if (!mini_seq_has(ti, note) && !arp_was[ti]) trk_note_off(t, note);
}
static int mini_live_sounding(uint32_t ti, uint32_t note)
{
    return arp_was[ti] ? trk[ti].arp_note && trk[ti].arp_note - 1u == note : mini_live_has(ti, note);
}
static void mini_release_track_sequence(uint32_t t)
{
    for (uint32_t i = 0; i < NVOICE; i++) {
        if (mini_seq_direct(t) && mini_gate_on(t, i) && !mini_live_sounding(t, mini_notes.note[t][i]))
            trk_note_off(&trk[t], mini_notes.note[t][i]);
        mini_notes.on[t] &= (uint8_t)~(1u << i);
    }
    mini_arp_sequence.count[t]=0;
    mini_arp_release(t);
}
static void mini_release_sequence(void)
{
    for (uint32_t t = 0; t < NTRK; t++) mini_release_track_sequence(t);
}
static void mini_finish_event_at(uint16_t id,uint32_t start,uint32_t now)
{
    if(id&MINI_RECORD_READONLY)return;
    uint32_t saturated=id&MINI_RECORD_SATURATED;id&=MINI_RECORD_ID;
    if(id<MINI_EVENTS && ms.event[id].vel && !mini_is_lock(&ms.event[id])) {
        int32_t gate=(int32_t)((now-(start>>8))&0xffffffu);
        if(saturated)gate=255*256;
        gate=clamp(gate,1,255*256);
        ms.event[id].gate=(uint8_t)((uint32_t)gate>>8);
        mini_timing[id]=(uint16_t)((mini_timing[id]&255u)|(((uint32_t)gate&255u)<<8));mini_changed();
    }
}
static void mini_finish_event(uint16_t id,uint32_t start)
{mini_finish_event_at(id,start,mini_record_clock());}
static void mini_arp_record_finish(uint32_t track)
{
    if(mini_record_bound(mini_arp_record[track].event,mini_arp_record[track].owner))
        mini_finish_event(mini_arp_record[track].event,mini_arp_record[track].start);
    mini_arp_record[track].event=MINI_NONE;
}
static void mini_key_finish(uint32_t k)
{if(mini_record_bound(key_event[k],key_record_owner[k]))mini_finish_event(key_event[k],key_start[k]);}
#include "minimal_midi.c"
/* A later write owns velocity/gate; earlier live owners still suppress replay. */
static void mini_record_claim(uint32_t id)
{
    for(unsigned t=0;t<NTRK;t++)if(mini_arp_record[t].event!=MINI_NONE && (mini_arp_record[t].event&MINI_RECORD_ID)==id)mini_arp_record[t].event|=MINI_RECORD_READONLY;
    for(unsigned k=0;k<27;k++)if(key_event[k]!=MINI_NONE && (key_event[k]&MINI_RECORD_ID)==id){key_event[k]|=MINI_RECORD_READONLY;mini_key_mask_clear(&key_pending_record,1u<<k);}
    for(unsigned k=0;k<mini_midi_high;k++)if(mini_midi_state.event[k]!=MINI_NONE && (mini_midi_state.event[k]&MINI_RECORD_ID)==id)mini_midi_state.event[k]|=MINI_RECORD_READONLY;
}

/* Preserve the format's255-step maximum even after a packed timestamp wraps.
 * This touches only current live owners, once per recorded grid, never events. */
static void mini_record_saturate(void)
{
    uint32_t now=mini_record_clock();
    for(unsigned k=0;k<27;k++)if(key_event[k]<MINI_EVENTS && ((now-(key_start[k]>>8))&0xffffffu)>=65536u)
        key_event[k]|=MINI_RECORD_SATURATED;
    for(unsigned k=0;k<mini_midi_high;k++)if(mini_midi_state.event[k]<MINI_EVENTS && ((now-(mini_midi_state.start[k]>>8))&0xffffffu)>=65536u)
        mini_midi_state.event[k]|=MINI_RECORD_SATURATED;
    for(unsigned t=0;t<NTRK;t++)if(mini_arp_record[t].event<MINI_EVENTS && ((now-(mini_arp_record[t].start>>8))&0xffffffu)>=65536u)
        mini_arp_record[t].event|=MINI_RECORD_SATURATED;
}
static void mini_finish_track_recordings_before(uint32_t track,int keep_future)
{
    uint32_t k;
    for (k = 0; k < 27u; k++) if (track >= NTRK || key_track[k] == track) {
        if(keep_future && key_event[k]!=MINI_NONE && !(key_event[k]&MINI_RECORD_SATURATED) && mini_record_future(key_start[k]))continue;
        mini_key_finish(k);
        key_event[k] = key_event[k]!=MINI_NONE && (key_on[k] || (key_pending&(1u<<k))) ? (uint16_t)(key_event[k]|MINI_RECORD_READONLY) : MINI_NONE;
    }
    mini_midi_finish_track_before(track,keep_future);
    if(!keep_future)for(k=0;k<NTRK;k++)if(track>=NTRK || k==track)mini_arp_record_finish(k);
}
static void mini_finish_track_recordings(uint32_t track){mini_finish_track_recordings_before(track,0);}
static void mini_finish_pass_recordings(void){mini_finish_track_recordings_before(NTRK,1);}
static void mini_finish_recordings(void) { mini_finish_track_recordings(NTRK); }
static void mini_jump(uint32_t sec, uint32_t bar)
{
    mini_record_skip_reset();
    mini_cancel_section_request();
    mini_locks_restore();
    mini_finish_recordings();
    mini_release_sequence();
    mini_section = (uint8_t)sec;
    mini_apply_mutes();
    mini_bar = (uint8_t)(mini_bar_enabled(sec, bar) ? bar : mini_first_bar(sec));
    mini_step = 0;
    mini_last_grid = 0xFFFFFFFFu;
}
static void mini_switch_keep_position(uint32_t sec)
{
    mini_locks_restore();mini_finish_recordings();mini_release_sequence();
    mini_section=(uint8_t)sec;
    if(!mini_bar_enabled(sec,mini_bar))mini_bar=(uint8_t)mini_first_bar(sec);
    mini_apply_mutes();mini_play_from=mini_play_due=256u;mini_direct_pending=1;
}
/* PERFORM loops the playing section until a jump; SONG follows the section order. */
static int mini_perform(void) { return ms.play_mode == 1u; }
static uint32_t mini_request_bar(void)
{ return mini_bar_req ? mini_bar_req - 1u : mini_first_bar((uint32_t)mini_section_req); }
/* Turns a section on and makes it the playing one at once, keeping the musical position. */
static void mini_select_section(uint32_t sec)
{
    if (sec >= MINI_SECTIONS) return;
    ms.enabled[sec] = 1;
    mini_loop = 0;
    mini_cancel_section_request();
    if (!song.playing) mini_jump(sec, 0);
    else if (sec != mini_section) mini_switch_keep_position(sec);
    mini_changed();
}
/* SEL jumps to enabled sections in SONG and any section in PERFORM. Held SEQ in
 * PERFORM also accepts existing bars (bar < MINI_BARS). Neither gesture edits
 * section/bar membership. SECTION CHANGE controls timing: INSTANT keeps the musical position,
 * BAR END waits for the bar end, SEC END for the end of the playing section. Choosing
 * the pending target again cancels it; another target replaces it. */
static void ui_message(const char *text);
static void mini_request_jump(uint32_t sec, uint32_t bar)
{
    char message[24];
    if (sec >= MINI_SECTIONS || (!mini_perform() && !ms.enabled[sec])) return;
    if (bar < MINI_BARS && bar >= ms.bars[sec]) { ui_message("PICK AN EXISTING BAR"); return; }
    uint8_t target = bar < MINI_BARS ? (uint8_t)(bar + 1u) : 0u;
    if (mini_section_req == (int)sec && mini_bar_req == target) { mini_cancel_section_request(); ui_message("JUMP CANCELLED"); return; }
    mini_cancel_section_request();
    mini_loop = 0;
    int queued = ms.section_change != MINI_CHANGE_INSTANT && song.playing;
    if (queued) {
        mini_section_req = (int8_t)sec; mini_bar_req = target;
        mini_section_wait_end = ms.section_change == MINI_CHANGE_SECTION ? 1u : 2u;
    }
    else if (!song.playing) { mini_jump(sec, 0); if (target) mini_bar = (uint8_t)bar; }
    else if (sec != mini_section || (target && bar != mini_bar)) {
        mini_switch_keep_position(sec);
        if (target) mini_bar = (uint8_t)bar;
    }
    str_cpy(message, queued ? "QUEUED " : "JUMP ", sizeof message);
    uint32_t n = str_len(message); message[n] = (char)('A' + sec); message[n + 1u] = 0;
    if (target) { str_cpy(message + str_len(message), " BAR ", sizeof message - str_len(message)); fmt_int(message + str_len(message), (int32_t)bar + 1); }
    ui_message(message);
}
/* Disabled trailing bars retain their events, but do not extend the selected span. */
static void mini_trim_section_bars(uint32_t section)
{
    while (ms.bars[section] > 1u && (ms.bar_off[section] & (1u << (ms.bars[section] - 1u))))
        ms.bars[section]--;
}
static void mini_set_section_bars(uint32_t section, uint32_t bars)
{
    bars = (uint32_t)clamp((int32_t)bars, 1, 16);
    ms.bars[section] = (uint8_t)clamp((int32_t)bars, 1, 16);
    ms.bar_off[section] &= (uint16_t)~((1u << ms.bars[section]) - 1u);
    mini_loop = 0;
    if (!song.playing && mini_section == section && mini_bar >= bars) mini_bar = 0;
    mini_changed();
}
static void mini_set_bars(uint32_t bars)
{
    uint32_t section = mini_section_req >= 0 ? (uint32_t)mini_section_req : mini_section;
    mini_set_section_bars(section, bars);
}
#include "minimal_arrange.c"
#include "breaks_keyseq.c"
static void mini_key_sound(uint32_t k, uint32_t velocity)
{
    if (brk_seq_sound(k, velocity)) return;   /* KIT SEQ: a step key */
    uint32_t ti = key_track[k];
    key_on[k] = 1;
    mini_repeat_fresh |= 1u << k;
    key_velocity[k] = (uint8_t)velocity;
    brk_hand_note[ti] = key_note[k];   /* BREAKS HIT edits this key (breaks.h) */
    mini_input_on(ti, key_note[k], velocity);
    uint32_t id=key_event[k]&MINI_RECORD_ID;
    if((key_pending_record&(1u<<k)) && id<MINI_EVENTS && ms.event[id].vel && mini_record_bound(key_event[k],key_record_owner[k])) {
        if(ms.event[id].vel!=velocity){ms.event[id].vel=(uint8_t)velocity;mini_changed();}
    }
    mini_key_mask_clear(&key_pending,1u<<k);
    mini_key_mask_clear(&key_pending_record,1u<<k);
}
/* Settings VEL CURVE on a panel key's normalised force 1..127, before GLOBAL2 VEL (note level, tone pull and
 * repeat velocity); punch-in FX pressure stays linear. LIGHT: 1 + 126 x^1.8, HEAVY: 1 + 126 x^0.6, x = (v - 1) / 126;
 * NORMAL is the identity. Two 128-byte flash tables. */
static const uint8_t MINI_VEL_CURVES[2][128] = {{
    0,1,1,1,1,1,1,2,2,2,2,2,3,3,3,3,4,4,4,5,5,6,6,6,7,7,8,8,9,9,10,11,
    11,12,12,13,14,14,15,16,16,17,18,18,19,20,21,22,22,23,24,25,26,27,28,28,29,30,31,32,33,34,35,36,
    37,38,39,40,41,43,44,45,46,47,48,49,51,52,53,54,55,57,58,59,60,62,63,64,66,67,68,70,71,73,74,75,
    77,78,80,81,83,84,86,87,89,90,92,93,95,96,98,100,101,103,105,106,108,110,111,113,115,116,118,120,122,123,125,127},{
    0,1,8,11,14,17,19,21,23,25,27,29,30,32,33,35,36,38,39,40,41,43,44,45,46,48,49,50,51,52,53,54,
    55,56,57,58,59,60,61,62,63,64,65,66,67,68,69,70,71,72,72,73,74,75,76,77,78,78,79,80,81,82,83,83,
    84,85,86,86,87,88,89,90,90,91,92,93,93,94,95,95,96,97,98,98,99,100,100,101,102,103,103,104,105,105,106,107,
    107,108,109,109,110,111,111,112,113,113,114,115,115,116,117,117,118,118,119,120,120,121,122,122,123,123,124,125,125,126,126,127}};
static uint32_t mini_vel_curve(uint32_t v)
{
    v = v < 1u ? 1u : v > 127u ? 127u : v;
    return ms.vel_curve == MINI_VEL_CURVE_LIGHT ? MINI_VEL_CURVES[0][v] : ms.vel_curve == MINI_VEL_CURVE_HEAVY ? MINI_VEL_CURVES[1][v] : v;
}
/* GLOBAL2 K3 RPT OFF / DIV / FREE (mini_repeat_mode), K4 RATE = song.g[G_ROLL].
 * DIV: 1..6 = 1/4 1/8 1/8T 1/16 1/16T 1/32 (larger locked values act as 1/32). A held panel key retriggers on
 * that grid: the sequencer's step clock while playing (so repeats land on its steps), else a free clock that
 * starts with the first held key. Each repeat is an ordinary key release + press through the key's own REC
 * owner; REC writes every repeat unquantised at its exact phase (only the press follows QNT), so triplets and
 * 1/32s keep their grid.
 * FREE: 1..100 = 1..20 Hz, exponential (MINI_REPEAT_HZ100; 60 % of the travel is 2..12 Hz). A sample clock that
 * starts with the first held key, independent of tempo and grid; it keeps its remainder, so there is no drift and
 * each hit is at most one control block (CTL, 32 samples) late. REC writes each hit unquantised at its real
 * phase, shifted by the first press's quantise offset (key_repeat_delta), so with QNT ON only the press snaps to
 * the grid and the roll keeps its spacing; with QNT OFF every hit is real time.
 * Both: with VEL ON the velocity is the key's held force. A rate turned while holding during REC is locked
 * (G_ROLL p-lock) on the step of each repeat that follows, if that step holds a note, until all keys are let go.
 * ARP tracks keep their ARP. */
static uint32_t mini_repeat_clock, mini_repeat_slot_last, mini_repeat_where;   /* where: previous << 16 | current */
static uint8_t mini_repeat_rate_last, mini_repeat_locked;
static int8_t key_repeat_delta[27];   /* FREE REC: the press's quantised minus real phase, 1/256 sixteenth */
/* Repeat REC, unquantised: the hit's real phase (FREE: plus the press offset), in the previous / current / next step. */
static uint16_t mini_repeat_record(uint32_t k, uint32_t ti, uint32_t note, uint32_t vel, mini_record_input_t stamp)
{
    int32_t phase = (int32_t)((stamp.start >> 8) & 255u) + (mini_repeat_mode() == MINI_RPT_FREE ? key_repeat_delta[k] : 0);
    uint32_t where = stamp.positions & 4095u;
    if (phase < 0) {   /* the previous step, once seen this take; else the start of this one */
        if ((mini_repeat_where & 0xffffu) == where && mini_repeat_where >> 16 != 0xffffu) { phase += 256; where = mini_repeat_where >> 16; }
        else phase = 0;
    }
    else if (phase > 255) { phase -= 256; where = (stamp.positions >> 16) & 4095u; }
    return mini_record_at(ti, note, vel, where, (uint32_t)phase << 8);
}
static MINI_RARE void mini_repeat_key(uint32_t k)
{
    uint32_t ti = key_track[k], note = key_note[k], vel = key_velocity[k];
    if (mini_vel_on() && mini_touch[k].active && mini_touch[k].force) vel = mini_vel_curve(mini_touch[k].force);
    mini_key_finish(k);
    key_event[k] = MINI_NONE;
    mini_input_off(ti, note);
    if (song.playing && song.rec) {
        mini_record_input_t stamp = mini_record_snapshot(ti); key_start[k] = stamp.start;
        if (stamp.positions & MINI_RECORD_ARMED) {
            key_event[k] = mini_repeat_record(k, ti, note, vel, stamp);
            if (key_event[k] < MINI_EVENTS) key_record_owner[k] = mini_record_binding(key_event[k]);
        }
        if (mini_repeat_locked) mini_param_change(ti, -G_ROLL-1, song.g[G_ROLL], -1);
    }
    key_velocity[k] = (uint8_t)vel;
    mini_input_on(ti, note, vel);
}
static MINI_RARE void mini_repeat(uint32_t n, uint32_t adv)
{
    uint32_t held = 0, rate = (uint32_t)control_global(G_ROLL), slot = 0, k;
    for (k = 0; k < 27u; k++) if (key_on[k] && !control_all_local(key_track[k], P_AMODE)) held |= 1u << k;
    uint32_t mode = mini_repeat_mode();
    if (mode == MINI_RPT_OFF) { mini_repeat_fresh = 0; mini_repeat_locked = 0; mini_repeat_clock = 0; mini_repeat_rate_last = 0; return; }
    if (mode == MINI_RPT_FREE) {
        if (song.playing) {
            uint32_t w = mini_record_context[mini_record_context_serial & 1u].positions & 4095u;
            if (w != (mini_repeat_where & 0xffffu)) mini_repeat_where = (mini_repeat_where << 16) | w;
        }
        int fire = 0;
        if (held && rate) {
            uint32_t period = (uint32_t)FS * 100u / mini_repeat_hz100(rate);
            mini_repeat_clock += n;
            if (mini_repeat_clock >= period) { fire = 1; mini_repeat_clock -= period; if (mini_repeat_clock >= period) mini_repeat_clock %= period; }
        } else mini_repeat_clock = 0;
        if (fire) for (uint32_t m = held & ~mini_repeat_fresh; m; m &= m - 1u) mini_repeat_key((uint32_t)__builtin_ctz(m));
        mini_repeat_fresh = 0; mini_repeat_rate_last = 0;
        if (!held) mini_repeat_locked = 0;
        return;
    }
    if (rate > NDIV_SHORT) rate = NDIV_SHORT;
    if (rate) {
        uint32_t den = DIV_DEN[ARP_RATE_ORDER[rate - 1u]];
        /* Thirds of a 1/256 sixteenth keep the triplets exact: a beat is 3072. */
        slot = song.playing ? mini_time() * 3u / (3072u / den) : mini_repeat_clock / (BEAT_U / den);
    }
    if (held && rate && rate == mini_repeat_rate_last && slot != mini_repeat_slot_last)
        for (uint32_t m = held & ~mini_repeat_fresh; m; m &= m - 1u) mini_repeat_key((uint32_t)__builtin_ctz(m));
    mini_repeat_slot_last = slot; mini_repeat_rate_last = (uint8_t)rate; mini_repeat_fresh = 0;
    if (!held) { mini_repeat_clock = 0; mini_repeat_locked = 0; }
    else if (!song.playing) mini_repeat_clock = (mini_repeat_clock + adv) % BEAT_U;
}
static void mini_clear_key(int white,int black);
static void mini_key_down(uint32_t k)
{
    int w = mini_white(k), b = mini_black(k);
    uint32_t ti = song.sel, note;
    key_event[k] = MINI_NONE;
    if(mini_clear_active){mini_clear_key(w,b);return;}
    if (mini_rec_pending || (mini_rec_locks && (mini_button(B_REC) || mini_button(B_PLAY))) ||
        mini_fx_open || mini_button(B_FX)) return;
    if (mini_button(B_SEQ)) {
        /* Held SEQ, on every page: the only section gesture. No note, no page key action. */
        mini_gesture |= 2u;
        if (mini_perform()) mini_request_jump(b >= 0 ? (uint32_t)b : mini_section, b >= 0 ? MINI_BARS : (uint32_t)w);
        else mini_edit_toggle(mini_section, w, b);
        return;
    }
    if (mini_mute_edit) {
        /* SELECT: black keys jump; white keys keep their mute gesture. */
        if (b >= 0) {
            mini_request_jump((uint32_t)b, MINI_BARS);
            return;
        }
        if (b < 0 && w >= 0 && w < (int)NTRK) {
            uint8_t *mask=ms.mute_scope?&ms.section_mute[mini_section]:&ms.global_mute;
            *mask ^= (uint8_t)(1u << w);
            mini_apply_mutes();
            mini_changed();
        }
        return;
    }
    if (mini_seq_edit && !mini_button(B_PLAY)) { mini_edit_key(w, b); return; }
    if (mini_button(B_PLAY)) {
        mini_edit_reset();
        int first = !(mini_gesture & 1u);
        mini_gesture |= 1u;
        if (b >= 0) {
            /* Section membership is edited only with held SEQ. */
        } else if (mini_bar_enabled(mini_section, (uint32_t)w)) {
            if (first || mini_loop != 2u) mini_lo = mini_hi = (uint8_t)w;
            else {
                uint8_t a = mini_lo;
                mini_lo = (uint8_t)(w < a ? w : a);
                mini_hi = (uint8_t)(w > a ? w : a);
            }
            mini_loop = 2;
            mini_cancel_section_request();
            if (!song.playing) mini_jump(mini_section, mini_lo);
        }
        return;
    }
    int32_t brk_note = -1;
    if (brk_seq_on() && brk_seq_down(k, &brk_note)) return;   /* KIT SEQ: white keys are steps, black keys the hits */
    note = brk_note >= 0 ? (uint32_t)brk_note : (uint32_t)clamp(53 + (int32_t)k + 12 * mini_octave[ti], 0, 127);
    key_track[k] = (uint8_t)ti;
    key_note[k] = (uint8_t)note;
    mini_key_mask_clear(&key_pending_record,1u<<k);
    /* RECORD ARP ON prints ARP output instead of the held panel notes. */
    if(song.playing && song.rec && !(mini_arp_print && control_all_local(ti,P_AMODE))) {
        mini_record_input_t stamp=mini_record_snapshot(ti);key_start[k]=stamp.start;
        if(stamp.positions&MINI_RECORD_ARMED) {
            key_event[k]=mini_record_at(ti,note,100,stamp.positions,stamp.start);
            uint32_t phase=(stamp.start>>8)&255u;key_repeat_delta[k]=(int8_t)clamp((int32_t)mini_quantise_fraction(phase,stamp.start&127u)-(int32_t)phase,-128,127);
            if(key_event[k]<MINI_EVENTS){key_record_owner[k]=mini_record_binding(key_event[k]);key_pending_record|=1u<<k;}
        }
    }
    if (mini_vel_on()) {
        key_pending |= 1u << k;
        key_pending_since[k] = fm1_ms;
    } else mini_key_sound(k, 100);
}
static int mini_keys_due(void)                         /* 0: mini_keys would change nothing */
{
    uint32_t held_fx = mini_button(B_FX) || mini_fx_open;
    return fm1_in.notes != key_prev || key_pending || punch.keybit ||
           held_fx != punch.hold || (!held_fx && punch.req);
}
static MINI_RARE void mini_keys(void)
{
    uint32_t cur = fm1_in.notes, changed = cur ^ key_prev, k;
    uint32_t held_fx = mini_button(B_FX) || mini_fx_open;
    if (held_fx && !punch.hold) punch.used = 0;
    punch.hold = (uint8_t)held_fx;
    if (!held_fx) { punch.req = 0; punch.keybit = 0; }
    while (changed) {
        k = (uint32_t)__builtin_ctz(changed);
        changed &= changed - 1u;
        if (cur & (1u << k)) {
            if (held_fx) {
                int white = mini_white(k);
                if (white >= 0) {
                    punch.pressure[white] = mini_punch_sensitive() ? 1u : 127u;
                    punch.glide &= (uint16_t)~(1u << white);
                    key_pending_since[k] = fm1_ms;
                    punch.req |= (uint16_t)(1u << white); punch.keybit |= 1u << k; punch.used = 1;
                }
            } else mini_key_down(k);
        }
        else {
            /* A short tap still sounds and records even if it ends during measurement. */
            if (key_pending & (1u << k)) {
                uint32_t velocity = mini_touch[k].ready && mini_touch[k].serial != key_touch_serial[k] ? mini_vel_curve(mini_touch[k].velocity) : 100u;
                key_touch_serial[k] = mini_touch[k].serial;
                mini_key_sound(k, velocity);
            }
            key_touch_serial[k] = mini_touch[k].serial; /* Consume FX/menu landings too, across serial wrap. */
            if (punch.keybit & (1u << k)) {
                int white = mini_white(k);
                if (white >= 0) punch.req &= (uint16_t)~(1u << white);
                punch.keybit &= ~(1u << k);
            }
            brk_seq_up(k);
            if (!key_on[k]) continue;
            mini_key_finish(k);
            key_event[k] = MINI_NONE;
            key_on[k] = 0;
            mini_input_off(key_track[k], key_note[k]);
        }
    }
    uint32_t active = key_pending | punch.keybit;
    while (active) {
        k = (uint32_t)__builtin_ctz(active);
        active &= active - 1u;
        if (key_pending & (1u << k)) {
            uint32_t ready = mini_touch[k].ready && mini_touch[k].serial != key_touch_serial[k];
            if (ready || !mini_vel_on() || fm1_ms - key_pending_since[k] >= 24u) {
                key_touch_serial[k] = mini_touch[k].serial;
                mini_key_sound(k, ready && mini_vel_on() ? mini_vel_curve(mini_touch[k].velocity) : 100u);
            }
        }
        if (punch.keybit & (1u << k)) {
            int white = mini_white(k);
            if (white >= 0) {
                if (!mini_punch_sensitive()) punch.pressure[white] = 127;
                else if (mini_touch[k].active && mini_touch[k].force) {
                    /* 1 = unset: latch the onset velocity. A held key then stays put until force leaves a
                     * +/-11 deadband; it then glides an eighth of the gap a block (at least 1) until within 1,
                     * and holds again (hysteresis), so jitter cannot move the depth or its bar. Never returns to 1. */
                    int32_t pressure = punch.pressure[white], move = (int32_t)mini_touch[k].force - pressure;
                    uint16_t bit = (uint16_t)(1u << white);
                    if (pressure == 1) {
                        if (mini_touch[k].ready) punch.pressure[white] = mini_touch[k].velocity > 1u ? mini_touch[k].velocity : 2u;
                    } else {
                        if (move >= 12 || move <= -12) punch.glide |= bit;
                        if (punch.glide & bit) {
                            int32_t step = move / 8 ? move / 8 : move > 0 ? 1 : -1;
                            if (move >= -1 && move <= 1) step = 0;
                            pressure = clamp(pressure + step, 2, 127);
                            punch.pressure[white] = (uint8_t)pressure;
                            move = (int32_t)mini_touch[k].force - pressure;
                            if (move >= -1 && move <= 1) punch.glide &= (uint16_t)~bit;
                        }
                    }
                }
                else if (!mini_touch[k].active && fm1_ms - key_pending_since[k] >= 24u && punch.pressure[white] == 1u)
                    punch.pressure[white] = 127; /* No sensor reading: retain conventional punch operation. */
            }
        }
    }
    key_prev = cur;
}
/* Where PLAY begins: the current section (in SONG skip to the next enabled one if needed), at its first
 * bar, or at the loop's first bar while a bar loop is set. STOP shows this at once, so the position rows are never
 * left on the step where playback happened to stop. */
static void mini_start_position(void)
{
    if (!mini_perform() && !ms.enabled[mini_section]) {
        mini_loop = 0;
        for (uint32_t s = 1; s <= MINI_SECTIONS; s++) {
            uint32_t next = mini_order_next(mini_section, s);
            if (ms.enabled[next]) {
                mini_section = (uint8_t)next;
                break;
            }
        }
    }
    mini_bar = mini_loop == 2u ? mini_lo : (uint8_t)mini_first_bar(mini_section);
    mini_step = 0;
}
static void mini_start(void)
{
    mini_repeat_where = 0xffffffffu;
    mini_finish_recordings();mini_record_skip_reset();mini_record_epoch++;mini_record_clock_latch=0;
    mini_cancel_section_request();
    mini_history_end();
    mini_locks_restore();
    mini_edit_reset();
    mini_release_sequence();
    clk_beat = clk_pos = 0;
    mini_start_position();
    mini_apply_mutes();
    mini_last_grid = 0xFFFFFFFFu;
    mini_record_clock_publish();
    song.playing = 1;
    mini_count_in = ms.count_in ? 1u : 0u;
    mini_count_rec = mini_count_in ? song.rec : 0u;
    if (mini_count_in) song.rec = 0;
}
static void mini_stop(void)
{
    if (song.playing) mini_save_stop_pending = 1;
    mini_history_end();
    mini_locks_restore();
    mini_edit_reset();
    mini_finish_recordings();
    mini_release_sequence();
    int was_playing = song.playing;
    mini_count_in = mini_count_rec = 0;
    song.playing = song.rec = 0;mini_record_epoch++;mini_record_skip_reset();
    mini_cancel_section_request();
    mini_last_grid = 0xFFFFFFFFu;
    if (was_playing) { mini_start_position(); if(ms.instrument_scope)mini_apply_mutes(); }   /* the position rows show where PLAY will begin (they redraw on any change) */
}
static void mini_next_bar(void)
{
    uint32_t s, next = MINI_BARS, old_section = mini_section, old_bar = mini_bar;
    if (mini_section_req >= 0 && !ms.enabled[(uint32_t)mini_section_req] && !mini_perform()) mini_cancel_section_request();
    if (ms.enabled[mini_section] || mini_perform()) {
        uint32_t end = mini_loop == 2u ? mini_hi + 1u : ms.bars[mini_section];
        for (s = mini_bar + 1u; s < end; s++)
            if (mini_bar_enabled(mini_section, s)) { next = s; break; }
    }
    uint32_t wrap = next == MINI_BARS;
    if (mini_section_req >= 0 && (mini_section_wait_end!=1u || wrap)) {
        mini_finish_pass_recordings();
        mini_release_sequence();
        mini_bar = (uint8_t)mini_request_bar();
        mini_section = (uint8_t)mini_section_req;
        mini_cancel_section_request();
        mini_apply_mutes();
        return;
    }
    if (wrap) {
        if (!mini_loop && !mini_direct_pending && !mini_perform()) for (s = 1; s <= MINI_SECTIONS; s++) {
            uint32_t section = mini_order_next(mini_section, s);
            if (ms.enabled[section]) {
                mini_section = (uint8_t)section;
                break;
            }
        }
        next = mini_loop == 2u ? mini_lo : mini_first_bar(mini_section);
    }
    if (mini_section != old_section || (!wrap && next != old_bar + 1u)) {
        /* The following mini_locks_step restores released controls, keeping live turns. */
        mini_finish_pass_recordings();
        mini_release_sequence();
    }
    mini_bar = (uint8_t)next;
    if (mini_section != old_section) mini_apply_mutes();
}
/* Pure look-ahead uses the same enabled-bar/order/request rules as playback.
 * It snapshots where an early performed note belongs without moving transport. */
/* Out of line: the pinned hot caller stays within its cache slot (firmware/hot_layout.ld). */
static MINI_RARE uint32_t mini_record_next_bar(uint32_t section,uint32_t bar)
{
    uint32_t next=MINI_BARS;
    if(ms.enabled[section] || mini_perform())for(uint32_t b=bar+1u,end=mini_loop==2u?mini_hi+1u:ms.bars[section];b<end;b++)
        if(mini_bar_enabled(section,b)){next=b;break;}
    uint32_t wrap=next==MINI_BARS;
    if(mini_section_req>=0 && (ms.enabled[(uint32_t)mini_section_req] || mini_perform()) && (mini_section_wait_end!=1u || wrap))
        return ((uint32_t)mini_section_req<<8)|(mini_request_bar()<<4);
    if(wrap) {
        if(!mini_loop && !mini_direct_pending && !mini_perform())for(uint32_t n=1;n<=MINI_SECTIONS;n++) {
            uint32_t candidate=mini_order_next(section,n);if(ms.enabled[candidate]){section=candidate;break;}
        }
        next=mini_loop==2u?mini_lo:mini_first_bar(section);
    }
    return (section<<8)|(next<<4);
}
static uint32_t mini_record_next_position(uint32_t where)
{
    return (where&15u)<15u ? where+1u : mini_record_next_bar(where>>8,(where&255u)>>4);
}
static uint32_t mini_record_positions(void)
{
    uint32_t current=((uint32_t)mini_section<<8)|(mini_bar*16u+mini_step),next=mini_record_next_position(current);
    /* Between audio blocks the published clock can have crossed one grid
     * before the pattern cursor catches up. That window is <32 samples. */
    if(song.playing && mini_last_grid!=0xffffffffu && (mini_record_clock()>>8)!=(mini_last_grid&0xffffffu)) {
        current=next;next=mini_record_next_position(current);
    }
    return current|(next<<16);
}
static int mini_event_recording(uint32_t id)
{
    uint32_t k;
    uint32_t track=ms.event[id].track;
    if(mini_arp_record[track].event!=MINI_NONE && (mini_arp_record[track].event&MINI_RECORD_ID)==id && mini_record_bound(mini_arp_record[track].event,mini_arp_record[track].owner))return 1;
    if (key_prev | key_pending) for (k = 0; k < 27u; k++) if ((key_on[k] || (key_pending&(1u<<k))) && key_event[k]!=MINI_NONE && (key_event[k]&MINI_RECORD_ID) == id && mini_record_bound(key_event[k],key_record_owner[k])) return 1;
    return mini_midi_recording(id);
}
/* 0: mini_event_recording is 0 for every event (nothing is bound to a recording). */
static int mini_recording_any(void)
{
    uint32_t k;
    for (k = 0; k < NTRK; k++) if (mini_arp_record[k].event != MINI_NONE) return 1;
    if (key_prev | key_pending) for (k = 0; k < 27u; k++) if ((key_on[k] || (key_pending&(1u<<k))) && key_event[k]!=MINI_NONE) return 1;
    for (k = 0; k < mini_midi_high; k++) if (mini_midi_state.event[k] != MINI_NONE) return 1;
    return 0;
}
static uint32_t mini_compact_gates(uint32_t track)
{
    uint32_t mask=mini_notes.on[track];
    /* A low-bit prefix is already in arrival order; leave its cells untouched.
     * The complemented eight-bit mask is nonzero, including a full queue. */
    if(!(mask&(mask+1u)))return (uint32_t)__builtin_ctz(~mask);
    uint32_t kept=0;
    for(uint32_t i=0;i<NVOICE;i++)if(mini_gate_on(track,i)) {
        mini_notes.note[track][kept]=mini_notes.note[track][i];
        mini_notes.off[track][kept++]=mini_notes.off[track][i];
    }
    mini_notes.on[track]=(uint8_t)((1u<<kept)-1u);return kept;
}
static void mini_arp_sequence_compact(uint32_t ti,uint32_t now)
{
#ifdef MINI_ARP_SEQUENCE_PROBE
    MINI_ARP_SEQUENCE_PROBE(ti);
#endif
    uint32_t kept=0,due=now+65536u;
    for(uint32_t i=0;i<mini_arp_sequence.count[ti];i++) {
        uint32_t off=mini_arp_sequence.off[ti][i];
        if((int32_t)(off-now)<=0)continue;
        mini_arp_sequence.note[ti][kept]=mini_arp_sequence.note[ti][i];
        mini_arp_sequence.velocity[ti][kept]=mini_arp_sequence.velocity[ti][i];
        mini_arp_sequence.order[ti][kept]=mini_arp_sequence.order[ti][i];
        mini_arp_sequence.off[ti][kept++]=off;
        if((int32_t)(off-due)<0)due=off;
    }
    mini_arp_sequence.count[ti]=(uint8_t)kept;mini_arp_sequence.due[ti]=due;
}
/* Keep the growing source-cache update outside the pinned onset walker. */
static MINI_RARE void mini_arp_sequence_add(uint32_t ti,uint32_t event,uint32_t start,uint32_t now)
{
#ifdef MINI_ARP_SEQUENCE_PROBE
    MINI_ARP_SEQUENCE_PROBE(ti);
#endif
    const mini_event_t *ev=&ms.event[event];
    uint32_t note=ev->note,off=start+mini_gate(event);
    if(mini_tick-mini_arp_sequence.stamp[ti]>256u)mini_arp_sequence.count[ti]=0;
    else if(mini_arp_sequence.count[ti] && (int32_t)(now-mini_arp_sequence.due[ti])>=0)mini_arp_sequence_compact(ti,now);
    uint32_t count=mini_arp_sequence.count[ti],i;
    for(i=0;i<count && mini_arp_sequence.note[ti][i]!=note;i++);
    if(i<count) {
        /* Repeated pitches keep any still-held owner, with the latest velocity/order. */
        if((int32_t)(mini_arp_sequence.off[ti][i]-off)>0)off=mini_arp_sequence.off[ti][i];
    } else if(count==MINI_ARP_KEYS)i=0;
    else i=count++;
    for(uint32_t j=i+1u;j<count;j++) {
        mini_arp_sequence.note[ti][j-1u]=mini_arp_sequence.note[ti][j];
        mini_arp_sequence.velocity[ti][j-1u]=mini_arp_sequence.velocity[ti][j];
        mini_arp_sequence.off[ti][j-1u]=mini_arp_sequence.off[ti][j];
        mini_arp_sequence.order[ti][j-1u]=mini_arp_sequence.order[ti][j];
    }
    mini_arp_sequence.note[ti][count-1u]=(uint8_t)note;
    mini_arp_sequence.velocity[ti][count-1u]=ev->vel;
    /* Active source gates are shorter than half the packed onset clock.
     * Event IDs break ties in recording order even when the bar list is rebuilt. */
    mini_arp_sequence.order[ti][count-1u]=(start << MINI_ARP_EVENT_BITS)|event;
    mini_arp_sequence.off[ti][count-1u]=off;
    if(!mini_arp_sequence.count[ti] || (int32_t)(off-mini_arp_sequence.due[ti])<0)mini_arp_sequence.due[ti]=off;
    mini_arp_sequence.count[ti]=(uint8_t)count;mini_arp_sequence.stamp[ti]=mini_tick;
}
static void mini_play_onsets(uint32_t now, uint32_t phase);
static void mini_play_notes(uint32_t now, uint32_t phase)
{
    uint32_t ti, i;
    for (ti = 0; ti < NTRK; ti++) if (mini_notes.on[ti]) for (i = 0; i < NVOICE; i++)
        if (mini_gate_on(ti, i) && (int32_t)(now - mini_notes.off[ti][i]) >= 0) {
            uint32_t note = mini_notes.note[ti][i];
            mini_notes.on[ti] &= (uint8_t)~(1u << i);
            if (mini_seq_direct(ti) && !mini_live_sounding(ti, note) && !mini_seq_has(ti, note)) trk_note_off(&trk[ti], note);
        }
    if (phase >= mini_play_due) mini_play_onsets(now, phase);
}
static MINI_RARE void mini_play_onsets(uint32_t now, uint32_t phase)   /* the step's notes due by phase */
{
    uint32_t ti, i, e, pos = mini_bar * 16u + mini_step;
    mini_play_due = 256u;
    uint32_t shift[NTRK];
    int recording = mini_recording_any();               /* playing a note binds none: one answer serves the step */
    if (mini_step_present(0)) mini_swing_shifts(pos, shift);
    if (mini_step_present(0)) for (e = mini_step_first(mini_section,pos); e != MINI_NONE && ms.event[e].step == pos; e = mini_event_next(&ms.event[e])) {
#ifdef MINI_NOTE_PROBE
        MINI_NOTE_PROBE(e);
#endif
        const mini_event_t *ev = &ms.event[e];
        if (mini_is_lock(ev) || ev->step != pos) continue;
        uint32_t onset = mini_onset(e, shift);
        if (onset < mini_play_from) continue;
        if (onset > phase) {
            if (onset < mini_play_due) mini_play_due = onset;
            continue;
        }
        ti = ev->track;
        if(mini_record_skip_play(e))continue;
        /* RECORD ARP ON: live ARP recording owns this pass; replay must not double its printed notes. */
        if(mini_arp_print && song.rec && control_all_local(ti,P_AMODE) && trk[ti].nheld)continue;
        /* A held recording still owns its live voice when its onset loops back. */
        if (trk_silent(&trk[ti]) || (recording && mini_event_recording(e))) continue;
        uint32_t probability=control_all_prob?control_all_prob-1u:mini_probability(ti);
        if(!probability || (probability<100u && rng()%100u>=probability))continue;
        if(!mini_arp_print)mini_arp_sequence_add(ti,e,mini_tick*256u+onset,now);
        /* Keep gate records in arrival order, even when short gates leave holes.
         * Off deadlines cannot order voices with different authored lengths. */
        uint32_t kept=mini_compact_gates(ti);
        if (kept == NVOICE) {
            uint32_t displaced = mini_notes.note[ti][0];
            mini_notes.on[ti] &= (uint8_t)~1u;
            if (mini_seq_direct(ti) && !mini_live_sounding(ti, displaced) && !mini_seq_has(ti, displaced)) trk_note_off(&trk[ti], displaced);
            for (i = 1; i < NVOICE; i++) {
                mini_notes.note[ti][i-1u] = mini_notes.note[ti][i];
                mini_notes.off[ti][i-1u] = mini_notes.off[ti][i];
            }
            kept--;
            mini_notes.on[ti] = (uint8_t)((1u << kept) - 1u);
        }
        i = kept;
        mini_notes.note[ti][i] = ev->note;
        mini_notes.on[ti] |= (uint8_t)(1u << i);
        mini_notes.off[ti][i] = mini_tick * 256u + onset + mini_gate(e);
        if (mini_arp_print || (!control_all_local(ti,P_AMODE) && !arp_was[ti])) trk_note_on(&trk[ti], ev->note, mini_vel_note(&trk[ti], ev->vel));
    }
    mini_play_from = phase + 1u;
}
static uint32_t mini_key_velocity(uint32_t track, uint32_t note)
{
    for (uint32_t k = 0; k < 27u; k++)
        if (key_on[k] && key_track[k] == track && key_note[k] == note) return key_velocity[k];
    for (uint32_t i = 0; i < trk[track].nheld; i++)
        if (trk[track].held[i] == note) return trk[track].input.velocity[i];
    return 100;
}
#include "minimal_arp.c"
static void mini_track_panic(uint32_t i)
{
    mini_midi_panic(i);
    trk_all_off(&trk[i]);
    trk[i].nheld = 0;
    trk[i].arp_note = 0;
    memset(mini_refs[i],0,sizeof mini_refs[i]);
    for (uint32_t k = 0; k < 27u; k++) if (key_track[k] == i) {
        mini_key_mask_clear(&key_pending,1u<<k); mini_key_mask_clear(&key_pending_record,1u<<k);
        mini_key_finish(k); key_event[k] = MINI_NONE; key_on[k] = 0;
    }
}
static MINI_RARE void events_requests(void)             /* RECORD ARP mode, transport and panic requests */
{
    uint32_t i;
    if(mini_arp_prints()!=mini_arp_print)mini_arp_mode_change();
    if (transport_req) {
        if (transport_req == 1u) mini_start(); else mini_stop();
        transport_req = 0;
    }
    for (i = 0; i < NTRK; i++) if ((panic_req >> i) & 1u) {
        mini_track_panic(i);

    }
    panic_req = 0;
}
static MINI_RARE void events_step(uint32_t grid)        /* a sixteenth starts */
{
    if (mini_last_grid != 0xFFFFFFFFu) {
        /* A block can cross an onset just before the grid boundary. */
        mini_play_notes(mini_time() + 256u, 255u);
        mini_tick++;mini_record_skip_advance();
        mini_step = (uint8_t)((mini_step + 1u) & 15u);
        if (!mini_step) mini_next_bar();
    }
    if(song.rec || mini_midi_high)mini_record_saturate();
    mini_direct_pending = 0;
    mini_last_grid = grid;
    if (control_global(G_CLOCK) && control_global(G_DRLVL)) {
        if (!mini_step) click_on(1);
        else if (!(mini_step & 3u)) click_on(0);
    }
    mini_locks_step();
    mini_play_from = mini_play_due = 0;
}
/* Per block only the checks run; whatever is due (requests, a step, onsets, keys, MIDI, ARP) is out of line. */
static MINI_RARE void mini_step_reprime(void) { (void)mini_step_first(mini_section, mini_bar * 16u + mini_step); }
static void events_block(uint32_t n)
{
    uint32_t i, grid, adv;
    if (mini_count_in && clk_beat >= 4u) {
        clk_beat -= 4u; mini_count_in = 0; song.rec = mini_count_rec; mini_count_rec = 0;
        mini_record_epoch++; mini_record_clock_publish();
    }
    if(song.playing && !mini_count_in)mini_record_clock_update();
    if(transport_req || panic_req || mini_arp_prints()!=mini_arp_print)events_requests();
    if(usync_on)usync_block(n);   /* USB SYNC FOLLOW: the sender's START / STOP (usb_sync.c) */
    for (i = 0; i < NTRK; i++) engine_block(&trk[i]);
    strum_block(n);
    if (song.playing && mini_count_in) {
        if (mini_count_in != clk_beat + 2u) { click_on(!clk_beat); mini_count_in = (uint8_t)(clk_beat + 2u); }
    } else if (song.playing) {
        grid = mini_grid();
        if (grid != mini_last_grid) events_step(grid);
        mini_play_notes(mini_time(), mini_phase());
    }
    if(song.playing && !mini_count_in)mini_record_context_publish();
    if(mini_keys_due())mini_keys();
    if(mini_midi_due())mini_midi();else mini_midi_has_stamp=0;
    adv = n * (uint32_t)clamp(control_global(G_BPM), 20, 300);
    if(usync_on)adv=usync_adv(n,adv);   /* USB SYNC: SEND queues its pulses, FOLLOW takes the sender's tempo */
    if(control_global(G_ROLL) || mini_repeat_fresh || mini_repeat_locked)mini_repeat(n,adv);
    for (i = 0; i < NTRK; i++) {
        /* Every block: only a live Control All overlay pays for the lookup. */
        int32_t mode = control_all_count ? control_all_local(i,P_AMODE) : trk[i].p[P_AMODE];
        if ((mode && (trk[i].nheld || mini_notes.on[i] || mini_arp_sequence.count[i] || trk[i].arp_note || mini_arp_pattern[i].count)) || arp_was[i] != !!mode) mini_arp(i, adv);
    }
    if (song.playing) {
        clk_pos += adv;
        while (clk_pos >= BEAT_U) { clk_pos -= BEAT_U; clk_beat++; }
        song.tick++;mini_record_clock_publish();
        /* An edit dropped the step cursor: walk the bar's list again now, not inside the next step's note burst. */
        if ((mini_step_position & MINI_STEP_INVALID) == MINI_STEP_INVALID) mini_step_reprime();
    }
}
