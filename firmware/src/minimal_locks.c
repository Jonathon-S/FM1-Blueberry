/* SPDX-License-Identifier: GPL-3.0-only */
/* Locks share the existing event pool, bar index and arrangement edits with notes. */
static int mini_voice_accept(uint32_t track,uint32_t engine,uint32_t selector,uint32_t request,uint32_t mode,int preserve_base);
static void mini_voice_rebuild(void);
#define MINI_LOCK_BASES (NTRK * MINI_LOCAL_PARAMS + G_COUNT)
#define MINI_LOCK_ENV 0x8000u /* Locks use no fractional timing; retain their envelope enable here. */
static int16_t mini_lock_base[MINI_LOCK_BASES];
static uint8_t mini_lock_active[(MINI_LOCK_BASES + 3u) / 4u]; /* Two bits: base, step lock or live turn. */
#define MINI_LOCK_TOUCH_MS 250u
static uint16_t mini_lock_touch_ms[MINI_LOCK_BASES] __attribute__((section(".pool")));   /* (was .lowram: that SRAM now holds hot code, app.ld) */
static uint32_t mini_lock_state(uint32_t index)
{
    return (mini_lock_active[index / 4u] >> ((index % 4u) * 2u)) & 3u;
}
static void mini_lock_state_set(uint32_t index, uint32_t state)
{
    uint32_t shift = (index % 4u) * 2u;
    mini_lock_active[index / 4u] = (uint8_t)((mini_lock_active[index / 4u] & ~(3u << shift)) | (state << shift));
}

static uint32_t mini_lock_touch_epoch[NTRK+1u];
static uint32_t mini_lock_touch_group(uint32_t index)
{
    return index<NTRK*MINI_LOCAL_PARAMS?index/MINI_LOCAL_PARAMS:NTRK;
}
static void mini_lock_touch(uint32_t index)
{
    uint32_t group=mini_lock_touch_group(index);
    int expired=fm1_ms-mini_lock_touch_epoch[group]>=MINI_LOCK_TOUCH_MS;
    uint32_t first=group*MINI_LOCAL_PARAMS,last=group==NTRK?MINI_LOCK_BASES:first+MINI_LOCAL_PARAMS;
    for(uint32_t i=first;i<last;i++)if(expired || (uint16_t)((uint16_t)fm1_ms-mini_lock_touch_ms[i])>=MINI_LOCK_TOUCH_MS) {
        if(mini_lock_state(i)==2u)mini_lock_state_set(i,1);
        /* Keep expired role stamps expired while another knob keeps the epoch alive. */
        mini_lock_touch_ms[i]=(uint16_t)(fm1_ms-MINI_LOCK_TOUCH_MS);
    }
    mini_lock_touch_epoch[group]=fm1_ms;mini_lock_touch_ms[index]=(uint16_t)fm1_ms;
}

static int mini_lock_touch_recent(uint32_t index)
{
    return fm1_ms-mini_lock_touch_epoch[mini_lock_touch_group(index)]<MINI_LOCK_TOUCH_MS &&
           (uint16_t)((uint16_t)fm1_ms-mini_lock_touch_ms[index])<MINI_LOCK_TOUCH_MS;
}

static int mini_lock_live(uint32_t index)
{
    return mini_lock_state(index) == 2u && song.rec && song.playing &&
           mini_lock_touch_recent(index);
}
static void mini_locks_end_touch(void)
{
    for (uint32_t i = 0; i < MINI_LOCK_BASES; i++)
        if (mini_lock_state(i) == 2u) mini_lock_state_set(i, 1);
}

static int mini_param_lockable(uint32_t code)
{
    return code < MINI_LOCK_PARAMS && code != P_AMODE && code != MINI_LOCAL_PARAMS + G_BPM && code != MINI_LOCAL_PARAMS + G_SWING &&
           code != MINI_LOCAL_PARAMS + G_CLOCK && code != MINI_LOCAL_PARAMS + G_DRLVL;
}
static uint32_t mini_lock_code(int32_t id)
{
    return id < 0 ? MINI_LOCAL_PARAMS + (uint32_t)(-id - 1) : (uint32_t)id;
}
static uint32_t mini_lock_index(uint32_t track, uint32_t code)
{
    return code < MINI_LOCAL_PARAMS ? track * MINI_LOCAL_PARAMS + code : NTRK * MINI_LOCAL_PARAMS + code - MINI_LOCAL_PARAMS;
}
static const param_desc_t *mini_param_at_base(uint32_t track, uint32_t code, int16_t **value)
{
    const param_desc_t *d = 0;
    *value = 0;
    if (track >= NTRK || code >= MINI_LOCK_PARAMS) return 0;
    if(!wt_param_enabled(trk[track].eng_req,(uint32_t)trk[track].p[P_E7],code)){*value=0;return 0;}
    if (code >= MINI_LOCAL_PARAMS) {
        *value = &song.g[code - MINI_LOCAL_PARAMS];
        return &GP[code - MINI_LOCAL_PARAMS];
    }
    if (code >= P_COUNT) {
        *value = &trk[track].mod[code - P_COUNT];
        return &MOD_DESC[code - P_COUNT];
    }
    *value = &trk[track].p[code];
    if (code < P_E0 || code > P_E7) {
        d=dd_source_desc(trk[track].eng_req,(uint32_t)trk[track].p[P_E7],code);
        return d?d:&TP[code];
    }
    const engine_t *e = ENGINES[trk[track].eng_req];
    if (e->desc) d = e->desc(&trk[track], code - P_E0);
    return d ? d : &e->edit[code - P_E0];
}



static const param_desc_t *mini_param_at(uint32_t track,uint32_t code,int16_t **value)
{
    return mini_param_at_base(track,code,value);
}
/* The caller has just resolved and normalized this value; restore resolves afresh. */
static void mini_lock_assign_resolved(uint32_t track,uint32_t code,int32_t value,const param_desc_t *d,int16_t *v)
{
    if (!d->label || d->max <= d->min) return;
    if(*v!=(int16_t)value)voice_work_dirty|=code>=MINI_LOCAL_PARAMS?255u:(uint8_t)(1u<<track);
    *v = (int16_t)value;
}
static void mini_lock_assign(uint32_t track, uint32_t code, int32_t value)
{
    int16_t *v;
    const param_desc_t *d = mini_param_at_base(track, code, &v);
    if (!d || !v) return;
    if(code==P_ANALOG && ((d->fmt==F_SIDECHAIN && value>0) || (d->fmt!=F_SIDECHAIN && value<0)))return;
    if(code==P_E5 && trk[track].eng_req!=ENGI_DRUM)value=wt_drift_value(value);
    value = clamp(value, d->min, d->max);
    mini_lock_assign_resolved(track,code,value,d,v);
}
static void mini_lock_set(uint32_t track, uint32_t code, int32_t value, int temporary)
{
    int16_t *v;
    const param_desc_t *d=mini_param_at_base(track,code,&v);
    if(!d || !v)return;
    if(code==P_ANALOG && ((d->fmt==F_SIDECHAIN && value>0) || (d->fmt!=F_SIDECHAIN && value<0)))return;
    uint32_t index=mini_lock_index(track,code);
    if(code==P_E5 && trk[track].eng_req!=ENGI_DRUM)value=wt_drift_value(value);
    value=clamp(value,d->min,d->max);

    if (temporary && !mini_lock_state(index)) {
        mini_lock_base[index] = *v;
        mini_lock_state_set(index, 1);
    } else if (!temporary && mini_lock_state(index)) {
        mini_lock_base[index] = (int16_t)value;
        mini_lock_state_set(index, 1);
    }
    mini_lock_assign_resolved(track,code,value,d,v);
}
static void mini_lock_restore_range(uint32_t start, uint32_t end, int keep_live)
{
    for (uint32_t index = start; index < end; index++) {
        if(!(index&15u) && end-index>=16u) {
            uint32_t byte=index/4u;
            if(!(mini_lock_active[byte]|mini_lock_active[byte+1u]|mini_lock_active[byte+2u]|mini_lock_active[byte+3u])) {
                index+=15u;continue; /* All16 states are already inactive. */
            }
        }
        if(!mini_lock_state(index))continue;
        if (keep_live && mini_lock_live(index)) continue;
        uint32_t track = index < NTRK * MINI_LOCAL_PARAMS ? index / MINI_LOCAL_PARAMS : 0;
        uint32_t code = index < NTRK * MINI_LOCAL_PARAMS ? index % MINI_LOCAL_PARAMS : MINI_LOCAL_PARAMS + index - NTRK * MINI_LOCAL_PARAMS;
        mini_lock_state_set(index, 0);
        mini_lock_assign(track, code, mini_lock_base[index]);
    }
}
static void mini_locks_restore(void) { mini_lock_restore_range(0,MINI_LOCK_BASES,0); }
static void mini_locks_release_track(uint32_t track)
{
    mini_lock_restore_range(track * MINI_LOCAL_PARAMS, (track + 1u) * MINI_LOCAL_PARAMS, 0);
}
static int16_t mini_lock_base_value(uint32_t track, uint32_t code, int16_t value)
{
    uint32_t index = mini_lock_index(track, code);
    return mini_lock_state(index) ? mini_lock_base[index] : value;
}
static uint16_t mini_lock_find(uint32_t track, uint32_t code)
{
    uint32_t pos = mini_bar * 16u + mini_step;
    for (uint32_t i = mini_step_first(mini_section,pos); i != MINI_NONE && ms.event[i].step == pos; i = mini_event_next(&ms.event[i])) {
        const mini_event_t *e = &ms.event[i];
        if (mini_is_lock(e) && e->step == pos && e->note == code &&
            (code >= MINI_LOCAL_PARAMS || e->track == track)) return (uint16_t)i;
    }
    return MINI_NONE;
}
static void mini_lock_store(uint32_t id, uint32_t track, uint32_t code, int16_t value)
{
    mini_event_t *e = &ms.event[id];
    if (!e->vel) {
        mini_step_insert(id,mini_section,mini_bar*16u+mini_step);
        mini_used++;
    }
    if (mini_extent <= id) mini_extent = id + 1u;
    mini_timing[id] = 0;
    e->section = mini_section; e->track = (uint8_t)track;
    e->step = (uint8_t)(mini_bar * 16u + mini_step); e->note = (uint8_t)code;
    /* The tag leaves 15 signed bits for a value; exposed parameters fit -64..240. */
    e->vel = (uint8_t)(128u | (((uint16_t)value & 0x7FFFu) >> 8));
    e->gate = (uint8_t)value;
    mini_voice_remember(e);
    mini_step_added(1);
    if (!song.playing) ms.enabled[mini_section] = 1;
}
static int mini_lock_has_note(uint32_t track, uint32_t code)
{
    uint32_t pos = mini_bar * 16u + mini_step;
    for (uint32_t i = mini_step_first(mini_section,pos); i != MINI_NONE && ms.event[i].step == pos; i = mini_event_next(&ms.event[i])) {
        const mini_event_t *e = &ms.event[i];
        if (!mini_is_lock(e) && e->step == pos && (code >= MINI_LOCAL_PARAMS || e->track == track)) return 1;
    }
    return 0;
}
static void mini_lock_remove(uint16_t id)
{
    if (id == MINI_NONE) return;
    uint16_t prev = MINI_NONE, current = mini_head[mini_section][mini_bar];
    while (current != MINI_NONE && current != id) {
        prev = current;
        current = mini_event_next(&ms.event[current]);
    }
    if (current == MINI_NONE) return;
    if (prev == MINI_NONE) mini_head[mini_section][mini_bar] = mini_event_next(&ms.event[id]);
    else mini_event_link(&ms.event[prev], mini_event_next(&ms.event[id]));
    mini_step_invalidate();
    ms.event[id].vel = 0;
    mini_step_mask_maybe_stale = 1;
    mini_timing[id] = 0;
    mini_used--;
    if (mini_free > id) mini_free = id;
}
static void mini_param_change_impl(uint32_t track, int32_t id, int16_t value, int32_t enable)
{
    if(track>=NTRK)return;
    uint32_t code = mini_lock_code(id);
    if(code>=MINI_LOCK_PARAMS)return;
    if(code==P_E5 && trk[track].eng_req!=ENGI_DRUM)value=(int16_t)wt_drift_value(value);
    if(code==P_E7 || code==P_VOICE) {
        uint32_t engine=trk[track].eng_req,selector=code==P_E7?(uint32_t)clamp(value,0,ENGINES[engine]->edit[7].max):(uint32_t)trk[track].p[P_E7];
        uint32_t request=(uint32_t)voice_requests[track];
        uint32_t mode=code==P_VOICE?(uint32_t)clamp(value,V_POLY,V_LEGATO):(uint32_t)trk[track].p[P_VOICE];
        if(!mini_voice_accept(track,engine,selector,request,mode,song.rec && song.playing))return;
    }
    /* Settings RECORD P-LOCKS OFF: the turn is heard (and the base value moves) but no step lock is written. Every
     * lock write is below: knobs, MIDI CC, ARP on/off, REPEAT rate, a KIT hit swap. */
    int record = song.rec && song.playing && !ms.rec_locks_off && mini_param_lockable(code);
    uint16_t event = MINI_NONE, flag = MINI_NONE;
    if (record && mini_lock_has_note(track, code)) {
        event = mini_lock_find(track, code);
        if (enable >= 0) flag = mini_lock_find(track, (uint32_t)enable);
        int folded = enable == P_AON;
        uint32_t envelope = event == MINI_NONE ? 0 : mini_timing[event] & MINI_LOCK_ENV;
        /* Reserve both the parameter and its envelope flag before changing the song. */
        uint32_t free = 0, need = (event == MINI_NONE) + (enable >= 0 && !folded && flag == MINI_NONE);
        uint16_t slots[2];
        uint32_t start = need ? mini_first_free() : MINI_EVENTS;
        if (folded && flag != MINI_NONE && flag != event && start > flag) start = flag;
        while (start < MINI_EVENTS && free < need) {
            slots[free++] = (uint16_t)start;
            if (free < need) start = mini_find_free(start + 1u);
        }
        if (free < need) { mini_full = 1; record = 0; }
        else {
            if (folded && flag != MINI_NONE && flag != event) {
                mini_history_event(flag, track);
                mini_lock_remove(flag);
            }
            free = 0;
            if (event == MINI_NONE) event = slots[free++];
            mini_history_event(event, track);
            mini_lock_store(event, track, code, value);
            mini_timing[event] = (uint16_t)(envelope | (folded ? MINI_LOCK_ENV : 0));
            if (enable >= 0 && !folded) {
                if (flag == MINI_NONE) flag = slots[free++];
                mini_history_event(flag, track);
                mini_lock_store(flag, track, (uint32_t)enable, 1);
            }
        }
    }
    mini_lock_set(track, code, value, record);
    if (enable >= 0) mini_lock_set(track, (uint32_t)enable, 1, record);
    if (record) {
        uint32_t index = mini_lock_index(track, code);
        mini_lock_touch(index);
        mini_lock_state_set(index, 2);
        if (enable >= 0) {
            index = mini_lock_index(track, (uint32_t)enable);
            mini_lock_touch(index);
            mini_lock_state_set(index, 2);
        }
    }

    mini_changed();
}
static void mini_param_change(uint32_t track,int32_t id,int16_t value,int32_t enable)
{mini_param_change_impl(track,id,value,enable);}
static void mini_locks_step(void)
{
    /* Step playback must not pull a knob away from an ongoing recording gesture. */
    mini_lock_restore_range(0, MINI_LOCK_BASES, 1);
    if (!mini_step_present(1)) return;
    uint32_t pos = mini_bar * 16u + mini_step;
    for (uint32_t i = mini_step_first(mini_section,pos); i != MINI_NONE && ms.event[i].step == pos; i = mini_event_next(&ms.event[i])) {
#ifdef MINI_LOCK_PROBE
        MINI_LOCK_PROBE(i);
#endif
        const mini_event_t *e = &ms.event[i];
        if (mini_is_lock(e) && mini_param_lockable(e->note) && e->step == pos) {
            if(!mini_lock_live(mini_lock_index(e->track,e->note)))
                mini_lock_set(e->track,e->note,mini_lock_value(e),1);
            if((mini_timing[i]&MINI_LOCK_ENV) && !mini_lock_live(mini_lock_index(e->track,P_AON)))
                mini_lock_set(e->track,P_AON,1,1);
        }
    }
}

#include "minimal_voice_config.c"
