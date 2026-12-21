/* SPDX-License-Identifier: GPL-3.0-only */
/* Channel 1..8 plays track 1..8; USB, TRS and panel keys own notes independently. */
#define MINI_MIDI_GATES 128u
static uint8_t mini_midi_pedal[2], mini_midi_high;
static mini_record_input_t mini_midi_stamp __attribute__((section(".pool")));
static uint8_t mini_midi_has_stamp __attribute__((section(".pool")));
static uint32_t mini_midi_record_owner[MINI_MIDI_GATES] __attribute__((section(".pool")));   /* (was .lowram: that SRAM now holds hot code, app.ld) */
static uint32_t mini_midi_dropped[2];
static struct {
    uint32_t start[MINI_MIDI_GATES];
    uint16_t event[MINI_MIDI_GATES];
} mini_midi_state; /* ordinary SRAM reserves low RAM for the additive audio bank */
_Static_assert(sizeof mini_midi_state == 768u, "MIDI recording metadata stays compact");
_Static_assert(sizeof(((track_t *)0)->input) <= sizeof(((track_t *)0)->step), "MIDI reuses existing track storage");

static uint32_t mini_midi_bit(const uint8_t bits[16], uint32_t note)
{
    return bits[note >> 3] & (1u << (note & 7u));
}
static void mini_midi_set(uint8_t bits[16], uint32_t note, int on)
{
    uint8_t mask = (uint8_t)(1u << (note & 7u));
    if (on) bits[note >> 3] |= mask;
    else bits[note >> 3] &= (uint8_t)~mask;
}
static int mini_midi_owns(uint32_t source, uint32_t track, uint32_t note)
{
    return mini_midi_bit(trk[track].input.midi_held[source], note) ||
           mini_midi_bit(trk[track].input.midi_sustain[source], note);
}
static void mini_midi_finish_slot(uint32_t slot)
{
    if(mini_record_bound(mini_midi_state.event[slot],mini_midi_record_owner[slot]))mini_finish_event_at(mini_midi_state.event[slot],mini_midi_state.start[slot],mini_midi_has_stamp?mini_midi_stamp.start>>8:mini_record_clock());
    mini_midi_state.event[slot] = MINI_NONE;
    while (mini_midi_high && mini_midi_state.event[mini_midi_high - 1u] == MINI_NONE) mini_midi_high--;
}
static void mini_midi_finish_track_before(uint32_t track,int keep_future)
{
    for (uint32_t i = 0; i < mini_midi_high; i++) {
        uint16_t id = mini_midi_state.event[i]&MINI_RECORD_ID;
        if (id < MINI_EVENTS && (track >= NTRK || ((mini_midi_record_owner[i]>>7)&7u) == track) &&
            (!keep_future || (mini_midi_state.event[i]&MINI_RECORD_SATURATED) || !mini_record_future(mini_midi_state.start[i]))) {
            if(mini_record_bound(mini_midi_state.event[i],mini_midi_record_owner[i]) && mini_live_has(ms.event[id].track,ms.event[id].note)) {
                mini_finish_event_at(mini_midi_state.event[i],mini_midi_state.start[i],mini_midi_has_stamp?mini_midi_stamp.start>>8:mini_record_clock());
                mini_midi_state.event[i]|=MINI_RECORD_READONLY;
            }else mini_midi_finish_slot(i);
        }
    }
}
static void mini_midi_finish_track(uint32_t track){mini_midi_finish_track_before(track,0);}
static void mini_midi_finish_note(uint32_t track, uint32_t note)
{
    for (uint32_t i = 0; i < mini_midi_high; i++) {
        uint16_t id = mini_midi_state.event[i]&MINI_RECORD_ID;
        if (id < MINI_EVENTS && ((mini_midi_record_owner[i]>>7)&7u)==track && (mini_midi_record_owner[i]&127u)==note) mini_midi_finish_slot(i);
    }
}
static int mini_midi_recording(uint32_t id)
{
    for (uint32_t i = 0; i < mini_midi_high; i++) if (mini_midi_state.event[i]!=MINI_NONE && (mini_midi_state.event[i]&MINI_RECORD_ID) == id && mini_record_bound(mini_midi_state.event[i],mini_midi_record_owner[i])) return 1;
    return 0;
}
static void mini_midi_on(uint32_t source, uint32_t track, uint32_t note, uint32_t velocity)
{
    int owned = mini_midi_owns(source, track, note);
    mini_midi_set(trk[track].input.midi_held[source], note, 1);
    mini_midi_set(trk[track].input.midi_sustain[source], note, 0);
    if (!owned) mini_input_on(track, note, velocity);
    else {
        for (uint32_t i = 0; i < trk[track].nheld; i++)
            if (trk[track].held[i] == note) trk[track].input.velocity[i] = (uint8_t)velocity;
        if (!control_all_local(track,P_AMODE) && !arp_was[track]) trk_note_on(&trk[track], note, mini_vel_note(&trk[track], velocity));
    }
    mini_midi_finish_note(track, note);
    mini_record_input_t stamp=mini_midi_has_stamp?mini_midi_stamp:mini_record_snapshot(track);
    /* RECORD ARP ON prints ARP output instead of the held MIDI notes. */
    if ((stamp.positions&MINI_RECORD_ARMED) && stamp.epoch==mini_record_epoch && !(mini_arp_print && control_all_local(track,P_AMODE))) {
        uint32_t slot;
        for (slot = 0; slot < MINI_MIDI_GATES && mini_midi_state.event[slot] != MINI_NONE; slot++);
        uint16_t id = mini_record_at(track,note,velocity,stamp.positions,stamp.start);
        /* shortcut: 128 concurrent recorded MIDI gates; expand metadata if larger held chords are needed. */
        if (id < MINI_EVENTS && slot < MINI_MIDI_GATES) {
            mini_midi_state.event[slot] = id;mini_midi_record_owner[slot]=mini_record_binding(id);
            mini_midi_state.start[slot] = stamp.start;
            if (mini_midi_high <= slot) mini_midi_high = (uint8_t)(slot + 1u);
        }
    }
}
static void mini_midi_off(uint32_t source, uint32_t track, uint32_t note, int hard)
{
    if (!mini_midi_owns(source, track, note)) return;
    mini_midi_set(trk[track].input.midi_held[source], note, 0);
    if (!hard && (mini_midi_pedal[source] & (1u << track))) {
        mini_midi_set(trk[track].input.midi_sustain[source], note, 1);
        return;
    }
    mini_midi_set(trk[track].input.midi_sustain[source], note, 0);
    if (!mini_midi_owns(source ^ 1u, track, note)) mini_midi_finish_note(track, note);
    mini_input_off(track, note);

}
static void mini_midi_sustain(uint32_t source, uint32_t track, int on)
{
    if (on) mini_midi_pedal[source] |= (uint8_t)(1u << track);
    else {
        mini_midi_pedal[source] &= (uint8_t)~(1u << track);
        for (uint32_t note = 0; note < 128u; note++)
            if (mini_midi_bit(trk[track].input.midi_sustain[source], note)) mini_midi_off(source, track, note, 0);
    }
}
static void mini_midi_hush(uint32_t track)
{
    track_t *t = &trk[track];
    if(control_all_local((uint32_t)(t-trk),P_AMODE) && mini_arp_print) {
        for (uint32_t note = 0; note < 128u; note++) if (mini_live_count(track, note)) return;
    } else if(control_all_local((uint32_t)(t-trk),P_AMODE)) {
        if(mini_arp_sequence.count[track])mini_arp_sequence_expire(track);
        if(t->nheld || mini_notes.on[track] || mini_arp_sequence.count[track])return;
    }
    for (uint32_t i = 0; i < NVOICE; i++) {
        voice_t *v = &t->v[i];
        if (v->active && !mini_live_count(track, v->note) && !mini_seq_has(track, v->note)) v->active = v->gate = 0;
    }
    if (!t->nheld) t->arp_note = 0;
}
static int mini_midi_all_off(uint32_t source, uint32_t track, int hard)
{
    if (hard) mini_midi_pedal[source] &= (uint8_t)~(1u << track);
    int owned = 0;
    for (uint32_t note = 0; note < 128u; note++) if (mini_midi_owns(source, track, note)) {
        owned = 1;
        mini_midi_off(source, track, note, hard);
    }
    return owned;
}
static void mini_midi_panic(uint32_t track)
{
    mini_midi_finish_track(track);
    for (uint32_t source = 0; source < 2u; source++) {
        memset(trk[track].input.midi_held[source], 0, 16);
        memset(trk[track].input.midi_sustain[source], 0, 16);
    }
    for(uint32_t i=0;i<mini_midi_high;i++) {
        uint32_t id=mini_midi_state.event[i]&MINI_RECORD_ID;
        if(id<MINI_EVENTS && ((mini_midi_record_owner[i]>>7)&7u)==track)mini_midi_finish_slot(i);
    }
}
static void mini_midi_reset(void)
{
    memset(&mini_midi_state, 0, sizeof mini_midi_state);
    memset(mini_midi_state.event, 255, sizeof mini_midi_state.event);
    for (uint32_t track = 0; track < NTRK; track++) memset(&trk[track].input, 0, sizeof trk[track].input);
    memset(mini_midi_pedal, 0, sizeof mini_midi_pedal);
    mini_midi_high = 0;
    for (uint32_t source = 0; source < 2u; source++) mini_midi_dropped[source] = midi_in_dropped[source];
    mi_r = mi_w;
}
static void mini_midi_cc(uint32_t source, uint32_t track, uint32_t cc, uint32_t value)
{
    int32_t param = cc == 1u ? P_COUNT + MOD_VIB_DEPTH : cc == 7u ? P_LEVEL :
                    cc == 10u ? P_PAN : cc == 74u ? P_TFLT : -1;
    if (param >= 0) {
        int16_t *target;
        const param_desc_t *d = mini_param_at(track, (uint32_t)param, &target);
        mini_param_change(track, param, (int16_t)(d->min + ((d->max - d->min) * (int32_t)value + 63) / 127), -1);
    } else if (cc == 64u) mini_midi_sustain(source, track, value >= 64u);
    else if (cc == 120u || cc == 123u) {
        mini_midi_all_off(source, track, cc == 120u);
        if (cc == 120u) mini_midi_hush(track);
    }
    else if (cc == 121u) {
        mini_midi_sustain(source, track, 0);
        trk[track].bend = 0;
        mini_param_change(track, P_COUNT + MOD_VIB_DEPTH, 0, -1);
    }
}
static int mini_midi_due(void)
{return mi_r!=mi_w || mini_midi_dropped[0]!=midi_in_dropped[0] || mini_midi_dropped[1]!=midi_in_dropped[1];}
static MINI_RARE void mini_midi(void)
{
    uint32_t stop = mi_w, discard = 0;mini_midi_has_stamp=0;
    for (uint32_t source = 0; source < 2u; source++) if (mini_midi_dropped[source] != midi_in_dropped[source]) {
        mini_midi_dropped[source] = midi_in_dropped[source];
        discard |= 1u << source;
        for (uint32_t track = 0; track < NTRK; track++)
            if (mini_midi_all_off(source, track, 1)) mini_midi_hush(track);
    }
    while (mi_r != stop) {
        uint32_t pkt = midi_in_q[mi_r % MQ];
        mini_midi_stamp=midi_in_record[mi_r%MQ].serial==mi_r+1u?midi_in_record[mi_r%MQ].input:mini_record_snapshot((pkt>>8)&15u);
        RING_PUBLISH(); /* Read the packet before freeing its ring slot to the ISR. */
        mi_r++;
        uint32_t source = (pkt >> 4) & 1u, status = (pkt >> 8) & 255u, track = status & 15u;
        uint32_t note = (pkt >> 16) & 127u, value = pkt >> 24;
        if (track >= NTRK || (discard & (1u << source))) continue;
        mini_midi_has_stamp=1;
        switch (status >> 4) {
        case 9: if (value) { mini_midi_on(source, track, note, value); break; }
                /* A velocity-zero Note On is a Note Off. */
        case 8: mini_midi_off(source, track, note, 0); break;
        case 11: mini_midi_cc(source, track, note, value); break;
        case 14: trk[track].bend = (int16_t)(note + value * 128u - 8192u); break;
        }
        mini_midi_has_stamp=0;
    }
}
