/* SPDX-License-Identifier: GPL-3.0-only */
/* Fractions of a sixteenth: onset in the low byte, gate fraction in the high byte.
 * Flash stores these in place of rebuildable event links. Locks use the word for flags. */
static uint16_t mini_timing[MINI_EVENTS] __attribute__((section(".pool")));
static uint32_t mini_phase(void) { return (clk_pos % (BEAT_U / 4u)) * 256u / (BEAT_U / 4u); }
static uint32_t mini_grid(void) { return clk_beat*4u+clk_pos/(BEAT_U/4u); }
static uint32_t mini_time(void) { return mini_tick * 256u + mini_phase(); }
static int16_t *mini_quantise_value(uint32_t track)
{
    (void)track;return &ms.quantise;
}
/* Keep the existing 0/1 save values: bit 0 enables, bits 1..7 remember strength.
 * A zero strength field means 100%, so older songs retain full quantisation. */
static int16_t mini_quantise_setting(int on, uint32_t level)
{
    return (int16_t)(((level == 100u ? 0u : level) << 1) | !!on);
}
static uint32_t mini_quantise_level(int16_t value)
{
    return value >> 1 ? (uint32_t)value >> 1 : 100u;
}
static MINI_RARE uint32_t mini_quantise_strength(uint32_t track)   /* out of line: keeps the pinned MIDI-in IRQ its size */
{
    int16_t value = control_all_qnt ? (int16_t)(control_all_qnt - 1) : ms.quantise;   /* Control All QNT overlay */
    (void)track;
    return value & 1 ? mini_quantise_level(value) : 0u;
}
/* Halfway ties go forward. Partial strength interpolates toward that same grid. */
static uint32_t mini_quantise_fraction(uint32_t phase,uint32_t strength)
{
    uint32_t nearest=phase>=128u?256u:0u;
    return (phase*(100u-strength)+nearest*strength)/100u;
}
static uint32_t mini_quantise_phase(uint32_t strength)
{return mini_quantise_fraction(mini_phase(),strength);}
/* Settings PROB, as SHUFFLE: one GLOBAL chance for every track, or each TRACK's own (kept while GLOBAL is on). */
static uint32_t mini_probability(uint32_t track)
{return ms.prob_scope ? 100u-ms.prob_global_miss : ms.track_probability[track];}
static void mini_probability_set(uint32_t track,uint32_t percent)
{if(ms.prob_scope)ms.prob_global_miss=(uint8_t)(100u-percent);else ms.track_probability[track]=(uint8_t)percent;}
static int16_t *mini_shuffle_value(uint32_t track)
{
    return ms.shuffle_scope ? &ms.track_shuffle[track] : &song.g[G_SWING];
}
/* The swing shift of a track's odd sixteenths (1/256 of a sixteenth), as mini_swing_shifts plays it. */
static uint32_t mini_swing_shift(uint32_t track)
{return (uint32_t)(control_global_mask >> G_SWING & 1u ? control_global_value[G_SWING] : *mini_shuffle_value(track)) * 128u / 100u;}
/* Swing delays alternate sixteenths up to 75%, retaining fractional timing. Every event
 * of one step shares its parity, so a playback walk computes the per-track shifts once. */
static void mini_swing_shifts(uint32_t pos, uint32_t shift[NTRK])
{
    for (uint32_t t = 0; t < NTRK; t++)
        shift[t] = pos & 1u ? (uint32_t)(control_global_mask >> G_SWING & 1u ? control_global_value[G_SWING] : *mini_shuffle_value(t)) * 128u / 100u : 0u;
}
static uint32_t mini_onset(uint32_t id, const uint32_t shift[NTRK])
{
    uint32_t onset = (mini_timing[id] & 255u) + shift[ms.event[id].track];
    return onset > 255u ? 255u : onset;
}
/* One coherent audio-clock publication for IRQ producers, in 1/256 sixteenths. */
static volatile uint32_t mini_record_clock_latch __attribute__((section(".pool")));
static uint32_t mini_record_epoch __attribute__((section(".pool")));
static uint32_t mini_record_clock(void){return mini_record_clock_latch;}
static uint32_t mini_record_positions(void);
static struct {uint32_t clock,positions,epoch;} mini_record_context[2] __attribute__((section(".pool")));
static volatile uint32_t mini_record_context_serial __attribute__((section(".pool")));
static void mini_record_clock_update(void)
{mini_record_clock_latch=clk_beat*1024u+clk_pos*1024u/BEAT_U;}
static void mini_record_context_publish(void)
{
    uint32_t next=mini_record_context_serial+1u,b=next&1u;
    mini_record_context[b].clock=mini_record_clock();mini_record_context[b].positions=mini_record_positions();mini_record_context[b].epoch=mini_record_epoch;
    __asm__ volatile("" ::: "memory");mini_record_context_serial=next;
}
static void mini_record_clock_publish(void)
{mini_record_clock_update();mini_record_context_publish();}
static uint32_t mini_record_start(uint32_t track)
{return mini_record_clock()*256u+mini_quantise_strength(track);}
static int mini_record_future(uint32_t start)
{
    uint32_t phase=(start>>8)&255u;int32_t delta=(int32_t)mini_quantise_fraction(phase,start&127u)-(int32_t)phase;
    return delta>=0 && ((mini_record_clock()-(start>>8))&0xffffffu)<=(uint32_t)delta;
}
static uint32_t mini_record_positions(void);
static void mini_record_claim(uint32_t id);
#define MINI_RECORD_ARMED 0x80000000u
#define MINI_RECORD_READONLY 0x4000u
#define MINI_RECORD_SATURATED 0x8000u
#define MINI_RECORD_ID 0x3fffu
_Static_assert(MINI_EVENTS<MINI_RECORD_READONLY,"record ownership tag fits existing event IDs");
static uint32_t mini_record_binding(uint32_t id)
{
    const mini_event_t *e=&ms.event[id];return ((uint32_t)(mini_timing[id]&255u)<<22)|((uint32_t)e->section<<18)|((uint32_t)e->step<<10)|((uint32_t)e->track<<7)|e->note;
}
static int mini_record_bound(uint32_t tagged,uint32_t binding)
{
    uint32_t id=tagged&MINI_RECORD_ID;
    return id<MINI_EVENTS && ms.event[id].vel && !mini_is_lock(&ms.event[id]) && mini_record_binding(id)==binding;
}

typedef struct {uint32_t start,positions,epoch;} mini_record_input_t;
static mini_record_input_t mini_record_snapshot(uint32_t track)
{
    mini_record_input_t r={.start=mini_record_clock()*256u,.epoch=mini_record_epoch};uint32_t serial,clock;
    if(track>=NTRK || !song.playing || !song.rec)return r;
    /* IRQ readers may interrupt a publisher: read the last completed buffer,
     * never spin on an in-progress writer on the same core. */
    do {
        serial=mini_record_context_serial;__asm__ volatile("" ::: "memory");
        clock=mini_record_context[serial&1u].clock;r.positions=mini_record_context[serial&1u].positions;r.epoch=mini_record_context[serial&1u].epoch;
        __asm__ volatile("" ::: "memory");
    }while(serial!=mini_record_context_serial);
    r.start=clock*256u;
    if(track<NTRK && song.playing && song.rec && r.epoch==mini_record_epoch) {
        r.start+=mini_quantise_strength(track);r.positions|=MINI_RECORD_ARMED;
    }else r.positions=0;
    return r;
}
#define MINI_RECORD_INPUT_TIMING 1
/* Two rotating bitmaps suppress only the monitored first pass. They need no
 * event-sized timestamps and no copying or scanning on the normal grid path. */
static uint8_t mini_record_skip[2][(MINI_EVENTS+7u)/8u] __attribute__((section(".pool")));
static uint16_t mini_record_skip_count[2] __attribute__((section(".pool")));
static uint8_t mini_record_skip_bank __attribute__((section(".pool")));
static void mini_record_skip_reset(void)
{
    memset(mini_record_skip,0,sizeof mini_record_skip);memset(mini_record_skip_count,0,sizeof mini_record_skip_count);mini_record_skip_bank=0;
}
static void mini_record_skip_remove(uint32_t id)
{
    uint8_t bit=(uint8_t)(1u<<(id&7u));
    for(unsigned b=0;b<2;b++)if(mini_record_skip[b][id>>3]&bit){mini_record_skip[b][id>>3]&=(uint8_t)~bit;mini_record_skip_count[b]--;}
}
static void mini_record_skip_mark(uint32_t id,uint32_t position)
{
    mini_record_skip_remove(id);if(!song.playing)return;
    uint32_t pair=mini_record_positions(),b=mini_record_skip_bank;
    if(position!=(pair&4095u)){if(position!=((pair>>16)&4095u))return;b^=1u;}
    mini_record_skip[b][id>>3]|=(uint8_t)(1u<<(id&7u));mini_record_skip_count[b]++;
}
static int mini_record_skip_play(uint32_t id)
{
    uint32_t b=mini_record_skip_bank;uint8_t bit=(uint8_t)(1u<<(id&7u));
    if(!mini_record_skip_count[b] || !(mini_record_skip[b][id>>3]&bit))return 0;
    mini_record_skip[b][id>>3]&=(uint8_t)~bit;mini_record_skip_count[b]--;return 1;
}
static void mini_record_skip_advance(void)
{
    unsigned b=mini_record_skip_bank;
    if(!mini_record_skip_count[0] && !mini_record_skip_count[1])return;
    if(mini_record_skip_count[b]){memset(mini_record_skip[b],0,sizeof mini_record_skip[b]);mini_record_skip_count[b]=0;}
    mini_record_skip_bank=(uint8_t)(b^1u);
}
static uint32_t mini_gate(uint32_t id) { return ms.event[id].gate * 256u + (mini_timing[id] >> 8); }
