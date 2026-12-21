/* SPDX-License-Identifier: GPL-3.0-only */
/* Shared live/sequence chord generator; scheduled gates remain in minimal_seq.c. */
enum { MINI_ARP_UP, MINI_ARP_DOWN, MINI_ARP_OSC, MINI_ARP_RANDOM, MINI_ARP_REPEAT, MINI_ARP_ORDER };
typedef struct {
    uint8_t notes[32], order[128], count, octaves, direction, source;
} mini_arp_pattern_t;
static mini_arp_pattern_t mini_arp_pattern[NTRK];
static uint32_t mini_arp_index(uint32_t ti, const uint8_t *notes, uint32_t count, uint32_t octaves, uint32_t direction)
{
    track_t *t = &trk[ti];
    uint32_t total = count * octaves;
    if (t->arp_new || mini_arp_pattern[ti].count != count || mini_arp_pattern[ti].octaves != octaves ||
        mini_arp_pattern[ti].direction != direction || memcmp(mini_arp_pattern[ti].notes, notes, count)) {
        mini_arp_pattern[ti].count = count;
        mini_arp_pattern[ti].octaves = (uint8_t)octaves;
        mini_arp_pattern[ti].direction = (uint8_t)direction;
        memcpy(mini_arp_pattern[ti].notes, notes, count);
        t->arp_idx = 0;
        if (direction == MINI_ARP_REPEAT) {
            for (uint32_t i = 0; i < total; i++) mini_arp_pattern[ti].order[i] = (uint8_t)i;
            for (uint32_t i = total; i > 1u; i--) {
                uint32_t j = rng() % i;
                uint8_t v = mini_arp_pattern[ti].order[i-1u];
                mini_arp_pattern[ti].order[i-1u] = mini_arp_pattern[ti].order[j];
                mini_arp_pattern[ti].order[j] = v;
            }
        }
    }
    uint32_t index = t->arp_idx % total;
    if (direction == MINI_ARP_DOWN) return total - 1u - index;
    if (direction == MINI_ARP_OSC && total > 1u) {
        index = t->arp_idx % (2u * (total - 1u));
        return index < total ? index : 2u * (total - 1u) - index;
    }
    if (direction == MINI_ARP_RANDOM) return rng() % total;
    if (direction == MINI_ARP_REPEAT) return mini_arp_pattern[ti].order[index];
    return index;
}
static void mini_arp_sequence_expire(uint32_t ti)
{
    /* Saved gates span at most255 steps; grid age rejects stale phase-wrap aliases. */
    if(mini_tick-mini_arp_sequence.stamp[ti]>256u){mini_arp_sequence.count[ti]=0;return;}
    uint32_t now=mini_time();
    if(mini_arp_sequence.count[ti] && (int32_t)(now-mini_arp_sequence.due[ti])>=0)mini_arp_sequence_compact(ti,now);
}
static int mini_arp_sequence_has(uint32_t ti,uint32_t note)
{
    for(uint32_t i=0;i<mini_arp_sequence.count[ti];i++)if(mini_arp_sequence.note[ti][i]==note)return 1;
    return 0;
}
/* RECORD ARP ON replays printed notes directly; never cut a direct gate of the same pitch. */
static void mini_arp_note_off(uint32_t ti)
{
    track_t *t=&trk[ti];
    if(t->arp_note && (!mini_arp_print || !mini_seq_has(ti,t->arp_note-1u)))trk_note_off(t,t->arp_note-1u);
    t->arp_note=0;
}
/* Only source ownership changes here: sequence gates never enter live refs/REC. */
static void mini_arp_release(uint32_t ti)
{
    track_t *t=&trk[ti];
    if(!control_all_local(ti,P_AMODE) && !arp_was[ti])return;
    if(arp_was[ti] && t->arp_note &&
       !mini_live_has(ti,mini_arp_pattern[ti].source) && !mini_arp_sequence_has(ti,mini_arp_pattern[ti].source)) {
        if(mini_arp_print)mini_arp_record_finish(ti);
        mini_arp_note_off(ti);
    }
    if(!t->nheld && !mini_arp_sequence.count[ti]) {
        if(mini_arp_print)mini_arp_record_finish(ti);
        t->arp_pos=0;t->arp_new=1;mini_arp_pattern[ti].count=0;
    }
}
/* Keep normal direct FIFO owners for off; the generator can recover all16 sources. */
static uint32_t mini_arp_chord(uint32_t ti,uint8_t notes[32],int direct)
{
    track_t *t=&trk[ti];uint32_t count=0,limit=direct?NVOICE:mini_arp_sequence.count[ti];
    uint8_t order[MINI_ARP_KEYS];
    int ordered=!direct && control_all_local(ti,P_AORDER)==MINI_ARP_ORDER;
    if(ordered)for(uint32_t i=0;i<limit;i++) {
        const uint32_t *key=mini_arp_sequence.order[ti];
        uint32_t j=i;
        while(j && (int32_t)(key[order[j-1u]]-key[i])>0){order[j]=order[j-1u];j--;}
        order[j]=(uint8_t)i;
    }
    for(uint32_t i=0;i<limit;i++) {
        if(direct && !mini_gate_on(ti,i))continue;
        uint32_t slot=ordered?order[i]:i;
        uint32_t n=direct?mini_notes.note[ti][slot]:mini_arp_sequence.note[ti][slot],j;
        for(j=0;j<t->nheld && t->held[j]!=n;j++);
        if(j<t->nheld)continue;
        for(j=0;j<count && notes[j]!=n;j++);
        if(j<count)for(uint32_t k=j+1u;k<count;k++)notes[k-1u]=notes[k];
        else count++;
        notes[count-1u]=(uint8_t)n;
    }
    memcpy(notes+count,t->held,t->nheld);
    return count+t->nheld;
}
static uint32_t mini_arp_velocity(uint32_t ti,uint32_t note)
{
    if(mini_live_has(ti,note))return mini_key_velocity(ti,note);
    for(uint32_t i=mini_arp_sequence.count[ti];i-->0;)if(mini_arp_sequence.note[ti][i]==note)return mini_arp_sequence.velocity[ti][i];
    return mini_key_velocity(ti,note);
}
/* RECORD ARP ON: store the emitted note through the ordinary REC owner path. */
static void mini_arp_print_note(uint32_t ti,uint32_t velocity)
{
    if(!song.playing || !song.rec)return;
    mini_record_input_t stamp=mini_record_snapshot(ti);
    if(!(stamp.positions&MINI_RECORD_ARMED))return;
    /* The generated pulse already follows the ARP rate. Sixteenth snapping here
     * would collapse faster rates and distort triplets. Keep the performed gate. */
    stamp.start &= ~127u;
    uint16_t id=mini_record_at(ti,trk[ti].arp_note-1u,velocity,stamp.positions,stamp.start);
    if(id<MINI_EVENTS){mini_arp_record[ti].event=id;mini_arp_record[ti].start=stamp.start;mini_arp_record[ti].owner=mini_record_binding(id);}
}
static MINI_RARE void mini_arp(uint32_t ti, uint32_t adv)
{
    track_t *t=&trk[ti];uint32_t on=control_all_local(ti,P_AMODE)!=0;
    if((on || arp_was[ti]) && mini_arp_sequence.count[ti])mini_arp_sequence_expire(ti);
    if(on!=arp_was[ti]) {
        if(mini_arp_print) {
            /* Printed replay keeps its direct sequence gates; only live keys change owner. */
            mini_arp_record_finish(ti);mini_arp_note_off(ti);
            for(uint32_t i=0;i<t->nheld;i++)if(!mini_seq_has(ti,t->held[i]))trk_note_off(t,t->held[i]);
        } else {
            if(t->arp_note)trk_note_off(t,t->arp_note-1u);
            /* Close the direct chord before enabling; one owner per pitch is enough. */
            if(on) {
                for(uint32_t i=0;i<t->nheld;i++)trk_note_off(t,t->held[i]);
                for(uint32_t i=0;i<NVOICE;i++)if(mini_gate_on(ti,i))trk_note_off(t,mini_notes.note[ti][i]);
            }
        }
        t->arp_note=0;t->arp_pos=0;t->arp_idx=0;t->arp_new=1;
        arp_was[ti]=(uint8_t)on;mini_arp_pattern[ti].count=0;
        if(!on && mini_arp_print) {
            for(uint32_t i=0;i<t->nheld;i++)trk_note_on(t,t->held[i],mini_vel_note(t,mini_key_velocity(ti,t->held[i])));
        } else if(!on) {
            uint8_t notes[32];uint32_t count=mini_arp_chord(ti,notes,1);
            for(uint32_t i=0;i<count;i++)trk_note_on(t,notes[i],mini_vel_note(t,mini_arp_velocity(ti,notes[i])));
        }
    }
    if(!on)return;
    mini_arp_release(ti);
    if(!t->nheld && !mini_arp_sequence.count[ti])return;
    uint32_t duration=div_units((uint32_t)control_all_local(ti,P_ARATE)%NDIV_SHORT);
    if(t->arp_new == 1u) {
        t->arp_pos=duration;
        uint32_t strength=song.playing && t->nheld && !mini_arp_sequence.count[ti] ? mini_quantise_strength(ti) : 0u;
        if(strength) {
            /* Live audio can only move forward. Accept a grid just crossed
             * by this block, preserving its residual phase for later pulses. */
            uint32_t phase=clk_pos%duration;
            if(phase<=adv)t->arp_pos+=phase;
            else t->arp_pos-=(duration-phase)*strength/100u;
        }
        t->arp_new=2;
    }
    if(t->arp_new==2u && t->arp_pos<duration &&
       (!song.playing || mini_arp_sequence.count[ti] || !mini_quantise_strength(ti))) t->arp_pos=duration;
    if(t->arp_pos>=duration) {
        uint8_t notes[32];uint32_t count=mini_arp_chord(ti,notes,0);
        uint32_t direction=(uint32_t)control_all_local(ti,P_AORDER);
        if(direction!=MINI_ARP_ORDER)for(uint32_t a=0;a<count;a++)for(uint32_t b=a+1u;b<count;b++)
            if(notes[b]<notes[a]){uint8_t v=notes[a];notes[a]=notes[b];notes[b]=v;}
        uint32_t octs=(uint32_t)clamp(control_all_local(ti,P_AOCT),1,4);
        if(mini_arp_print)mini_arp_record_finish(ti);
        mini_arp_note_off(ti);
        t->arp_pos%=duration;
        uint32_t index=mini_arp_index(ti,notes,count,octs,direction);
        t->arp_new=0;mini_arp_pattern[ti].source=notes[index%count];
        uint32_t note=notes[index%count]+12u*(index/count);
        t->arp_note=(uint8_t)(clamp((int32_t)note,0,127)+1);
        uint32_t velocity=mini_arp_velocity(ti,notes[index%count]);
        trk_note_on(t,t->arp_note-1u,mini_vel_note(t,velocity));
        if(mini_arp_print)mini_arp_print_note(ti,velocity);
        t->arp_idx++;
    }
    if(t->arp_note && t->arp_pos>=duration*(uint32_t)control_all_local(ti,P_AGATE)/127u) {
        if(mini_arp_print)mini_arp_record_finish(ti);
        mini_arp_note_off(ti);
    }
    t->arp_pos+=adv;
}
/* A RECORD ARP change closes every sequence/ARP owner under the outgoing mode first. */
static void mini_arp_mode_change(void)
{
    for(uint32_t ti=0;ti<NTRK;ti++) {
        track_t *t=&trk[ti];
        mini_release_track_sequence(ti);
        mini_arp_record_finish(ti);
        if(t->arp_note){trk_note_off(t,t->arp_note-1u);t->arp_note=0;}
        t->arp_pos=0;t->arp_idx=0;t->arp_new=1;mini_arp_pattern[ti].count=0;
    }
    mini_arp_print=(uint8_t)mini_arp_prints();
}
