/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Voice allocation, envelopes, LFO and per-track rendering. Runs in the
 * audio ISR.
 *
 * Twenty shared DSP identities retain track ownership until finished. Silent
 * reservations and accepted future notes protect capacity before borrowing.
 * At pool/track capacity, only an owning-track FIFO replacement is allowed. */
static volatile uint8_t mini_voice_full;
static int16_t voice_requests[NPART];
static uint32_t voice_reserved[NPART];
static uint8_t voice_reserved_mask;
static uint8_t voice_quota_count[NPART]; /* runtime admission, separate from saved AUTO/COUNT */
/* Logical slots are stable track metadata; DSP bindings use the shared pool. */
static uint32_t voice_layout_full[NPART];
static volatile uint32_t voice_own_fifo_replacements[NPART] __attribute__((used));
static uint32_t vage;                                   /* voice ages: one clock for every part */
/* Eight slot IDs (1..8), oldest first; zero ends a partial queue. DSP age is
 * also an audible drift seed, so FIFO must not renumber held voices at wrap. */
static uint32_t voice_fifo_order[NPART];
static int voice_slot_free(const track_t *,const voice_t *);
/* free: bit per slot below cap that voice_slot_free holds for now (a caller that has just tested them all). */
static uint32_t voice_oldest_of(const track_t *t,uint32_t cap,uint32_t free)
{
    uint32_t order=voice_fifo_order[t-trk];
    for(uint32_t i=0;i<NVOICE;i++,order>>=4) {
        uint32_t id=order&15u;
        if(!id)break;
        if(id<=cap && !((free>>(id-1u))&1u))return id-1u;
    }
    /* Directly constructed diagnostics may not have an arrival record. */
    for(uint32_t i=0;i<cap;i++)if(!((free>>i)&1u))return i;
    return cap;
}
static uint32_t voice_oldest(const track_t *t,uint32_t cap)
{
    uint32_t free=0;
    for(uint32_t i=0;i<cap;i++)free|=(uint32_t)voice_slot_free(t,&t->v[i])<<i;
    return MINI_FAR(voice_oldest_of)(t,cap,free);
}
static void voice_fifo_started(track_t *t,uint32_t slot)
{
    uint32_t order=voice_fifo_order[t-trk],next=0,shift=0;
    for(uint32_t i=0;i<NVOICE;i++,order>>=4) {
        uint32_t id=order&15u;
        if(!id)break;
        if(id-1u==slot || !t->v[id-1u].active)continue;
        next|=id<<shift;shift+=4u;
    }
    voice_fifo_order[t-trk]=next|((slot+1u)<<shift);
}
static void voice_fifo_swap(uint32_t track,uint32_t a,uint32_t b)
{
    uint32_t order=voice_fifo_order[track],next=0;
    for(uint32_t i=0;i<NVOICE;i++,order>>=4) {
        uint32_t id=order&15u;
        if(id==a+1u)id=b+1u;else if(id==b+1u)id=a+1u;
        next|=id<<(4u*i);
    }
    voice_fifo_order[track]=next;
}
/* engines that play recorded material (a position, not a phase): no phases kept or spread */
static int eng_sampled(const engine_t *e) { (void)e; return 1; }
static int32_t lfo_wave(track_t *t, uint32_t ph)
{
    switch (t->p[P_LWAVE]) {
    case 1:
        return osc_tri(ph);
    case 2:
        return (int32_t)(ph >> 16) - 32768;
    case 3:
        return ph < 0x80000000u ? 32767 : -32767;
    case 4:
        return (int32_t)(t->lfo_rnd >> 16) - 32768;
    default:
        return osc_sine(ph);
    }
}

static void track_lfo_tick(track_t *t)
{
    uint32_t old = t->lfo_ph;
    t->lfo_ph += LFO_INC[t->p[P_LRATE] & 127];
    if (t->lfo_ph < old) {
        // A track owns its sample-and-hold stream on either rendering core.
        uint32_t r=t->lfo_rnd;
        if(!r)r=0x9e3779b9u ^ ((uint32_t)(t-trk)+1u)*747796405u;
        r^=r<<13;r^=r>>17;r^=r<<5;t->lfo_rnd=r;
    }
    t->lfo_val = lfo_wave(t, t->lfo_ph);
    t->lfo_fade = 32767;                                /* no LFO fade-in: full from the first tick */
}

#include "voice_slot_free.h"
#include "voice_limit_plan.h"
#include "map_caller.h"
static uint32_t voice_instrument_max(const track_t *t);
static void voice_limit_apply(track_t *t);
/* One category ceiling drives allocation, reservations, UI and saved loads. */
static uint32_t voice_engine_cap(uint32_t engine)
{return engine==ENGI_DRUM?1u:engine==3u?FM1_KEYS_ROLE_CAP:FM1_POLY_ROLE_CAP;}
static uint32_t voice_role_limit(uint32_t track)
{return track<NPART?voice_engine_cap(trk[track].engine):NVOICE;}
static uint32_t trk_nvoice(const track_t *t)
{
    if(dd_selected(t->eng_req,(uint32_t)t->p[P_E7]) || t->p[P_VOICE]==V_MONO || t->p[P_VOICE]==V_LEGATO)return 1u;
    return !FM1_TRACK_LIMIT_POLICY?NVOICE:voice_role_limit((uint32_t)(t-trk));
}
#define STQ 16u
static struct { uint8_t on, trk, note, vel; uint32_t left; } stq[STQ];
/* Zero only while every stq[].on is zero: lets each note skip the queue scans. Set with any entry; strum_block
 * clears it after a block's full scan finds none. */
static uint8_t stq_live;
#include "voice_shared.c"

#include "voice_alloc_plan.h"
/* ------------------------------------------------- the shared voice budgets --- */
static uint32_t voice_budget(const track_t *t)
{
    return t->engine == ENGI_DRUM ? DRUM_VOICE_BUDGET : SYNTH_VOICE_BUDGET;
}
static uint32_t voices_busy(const track_t *t)           /* this pool's sounding voices (not the fading ones) */
{
    uint32_t p, i, n = 0;
    for (p = 0; p < NPART; p++)
        if ((trk[p].engine == ENGI_DRUM) == (t->engine == ENGI_DRUM))
            for (i = 0; i < NVOICE; i++)
                n += trk[p].v[i].active && (t->engine == ENGI_DRUM || trk[p].v[i].stage != 4u);
    return n;
}

static uint32_t voices_committed(const track_t *self)
{
    uint32_t n=voices_busy(self);
    if(!voice_reserved_mask)return n;
    for(uint32_t p=0;p<NPART;p++)if(voice_quota_count[p]>0 &&
        ((trk[p].eng_req==ENGI_DRUM)==(self->engine==ENGI_DRUM))) {
        uint32_t actual=0;
        if(trk[p].engine==trk[p].eng_req || ((trk[p].engine==ENGI_DRUM)==(trk[p].eng_req==ENGI_DRUM)))
            for(uint32_t v=0;v<NVOICE;v++)actual+=trk[p].v[v].active && (self->engine==ENGI_DRUM || trk[p].v[v].stage!=4u);
        if((uint32_t)voice_quota_count[p]>actual)n+=(uint32_t)voice_quota_count[p]-actual;
    }
    return n;
}

static int voice_reserved_room(const track_t *t)
{
    uint32_t request=(uint32_t)voice_quota_count[t-trk],active=0;
    if(!request)return 0;
    for(uint32_t v=0;v<NVOICE;v++)active+=t->v[v].active && t->v[v].stage!=4u;
    return active<request;
}

static uint32_t lowest_held(const track_t *t)           /* index of the lowest held note (the bass), NVOICE = none */
{
    uint32_t i, low = NVOICE;
    for (i = 0; i < NVOICE; i++)
        if (t->v[i].active && t->v[i].gate && (low == NVOICE || t->v[i].note < t->v[low].note))
            low = i;
    return low;
}

static int32_t track_level_at(const track_t *t, int32_t level)
{
    return (int32_t)(((int64_t)LEVEL_Q12[clamp(level, 0, 127)] *
                      TRIM_Q12[clamp(t->p[P_ED_FX], -64, 63) + 64]) >> 12);
}
static int32_t track_level(const track_t *t) { return track_level_at(t, t->p[P_LEVEL]); }
static uint64_t voice_level(const track_t *t, const voice_t *v)
{
    return (uint64_t)v->peak * (uint32_t)(t->mix_on ? t->lvl : track_level(t));
}
static int voice_quieter(const track_t *a,const voice_t *av,const track_t *b,const voice_t *bv)
{
    uint64_t al=voice_level(a,av),bl=voice_level(b,bv);
    return al<bl || (al==bl && av->age<bv->age);
}

/* Shared capacity never takes another track's allocated voice, including AUTO.
 * Optional unison lanes wait for room; an ordinary note replaces our oldest. */
static uint32_t voice_victim(const track_t *self, int soft, track_t **pp)
{
    uint32_t best=soft?NVOICE:voice_oldest(self,trk_nvoice(self));
    if(best>=trk_nvoice(self))return NVOICE;
    *pp=(track_t *)self;return best;
}

static volatile uint32_t voice_kills __attribute__((used));                            /* voices given up (budget, overload): console, hostsim */
#define KILL_BLOCKS 2u                                  /* 1.5 ms: no click on a bass, little extra load */
static void voice_kill(voice_t *v)                      /* fade out over the next blocks (env_tick stage 4) */
{
    v->gate = 0;
    if (v->stage != 4u)
        v->kill = KILL_BLOCKS;
    v->stage = 4;
    voice_kills++;
}

/* Sustained >85% load fades a quiet released voice first, then a quiet extra
 * voice, and finally a protected lead if that is the only way to recover. */
static volatile uint32_t shed_count __attribute__((used));

/* Brief admission hold prevents bursts from immediately replacing faded work.
 * Healthy halves count it down; overload refreshes it without delaying note-offs. */
static uint8_t voice_pressure;
static uint8_t voice_work_dirty,voice_shed_mask;
static uint32_t voice_unattributed_pressure;
static volatile uint32_t voice_denied __attribute__((used));
static int voice_capacity(const track_t *t,uint32_t note);
static int voice_activate(track_t *t);
static int budget_admit(const track_t *t, const voice_t *slot, uint32_t note);
static int budget_blocked(const track_t *t);
static void budget_note_started(const track_t *t, const voice_t *v);
static void budget_note_queued(void);
/* Attribute only the just-completed half. Unknown/global or multiple local
 * changes hold new admission; they cannot nominate an unrelated victim. */
static void voice_load_tick(int high)
{
    if(!FM1_BUDGET_SHED_POLICY){voice_pressure=voice_work_dirty=voice_shed_mask=0;return;}
    voice_shed_mask=high?voice_work_dirty:0;
    voice_work_dirty=0;
    if(high)voice_pressure=8;
    else if(voice_pressure)voice_pressure--;
}
static void shed_voice(void)
{
    if(!FM1_BUDGET_SHED_POLICY)return;
    uint32_t mask=voice_shed_mask;voice_shed_mask=0;
    if(!mask || (mask&(mask-1u))) {voice_unattributed_pressure++;return;}
    uint32_t track=0;while(!(mask&(1u<<track)))track++;
    track_t *t=&trk[track];uint32_t slot=voice_oldest(t,trk_nvoice(t));
    if(slot<trk_nvoice(t) && t->v[slot].stage!=4u){voice_kill(&t->v[slot]);shed_count++;}
}

/* the budget is full: free a voice for part t. 0 = nothing to take (soft) */
static int voice_room(track_t *t, int soft)
{
    if(!FM1_CPU_ADMISSION_POLICY)return 1;
    track_t *vp = 0;
    uint32_t k;
    if (voice_reserved_room(t) || voices_committed(t) < voice_budget(t))
        return 1;
    k = voice_victim(t, soft, &vp);
    if (k == NVOICE)
        return 0;
    voice_kill(&vp->v[k]);
    return 1;
}

/* With room, same pitch restarts its existing identity. Finished slots retain ROTATE/REUSE
 * and glide behavior. At the configured count, replace the oldest sounding
 * identity, including released tails, without borrowing another track. */
static voice_t *voice_alloc(track_t *t, uint32_t note, voice_t **victim, uint8_t *next_rr,uint8_t *shared_admitted)
{
    uint32_t i, np = trk_nvoice(t), best = np, match = np, nfree = 0, free = 0;
    int32_t bd = 0x7FFFFFFF;
    *next_rr = t->rr;
    if(shared_admitted)*shared_admitted=0;
    for (i = 0; i < np; i++) {                           /* nothing below frees or starts a voice: test each slot once */
        if (t->v[i].active && t->v[i].note == note) match = i;
        uint32_t f = (uint32_t)voice_slot_free(t,&t->v[i]);
        free |= f << i;
        nfree += f;
    }

    if (nfree && match < np) return &t->v[match];
    int shared_ok=0;
    if(nfree && !(shared_ok=voice_shared_add((uint32_t)(t-trk),1u))) {
        uint32_t shared=voice_steal_find((uint32_t)(t-trk),0);
        if(shared<NPART*NVOICE) {
            if(shared/NVOICE==(uint32_t)(t-trk))return &t->v[shared%NVOICE];
        } else {
        uint32_t oldest=MINI_FAR(voice_oldest_of)(t,np,free);
        if(oldest>=np || ((free>>oldest)&1u)){mini_voice_full=1;return 0;}
        voice_layout_full[t-trk]++;voice_own_fifo_replacements[t-trk]++;return &t->v[oldest];
        }
    }
    /* Only the immediate unmapped/no-CPU-admission transaction has no
     * intervening reservation/queue mutation. Never cache across notes. */
    if(shared_admitted)*shared_admitted=(uint8_t)(shared_ok && !FM1_CPU_ADMISSION_POLICY && !NV_MAP_COUNT);
    if (FM1_CPU_ADMISSION_POLICY && nfree && !voice_reserved_room(t) && voices_committed(t) >= voice_budget(t)) {
        track_t *vp = 0;
        uint32_t k = voice_victim(t, 0, &vp);
        if (k < np && vp == t)
            return &t->v[k];                            /* our own: restart it in place (no click) */
        if (k < NVOICE)
            *victim = &vp->v[k];
        else return 0;
    }
    if (t->p[P_ALLOC] || t->p[P_GLIDE]) {
        for (i = 0; i < np; i++) {
            int32_t d = t->v[i].pitch_cur - (int32_t)note * 16;
            if (!((free >> i) & 1u))
                continue;
            d = d < 0 ? -d : d;
            if (!t->v[i].pitch_cur)
                d = 0x7FFFFFF0;                          /* never played: last choice */
            if (d < bd) {
                bd = d;
                best = i;
            }
        }
    } else {
        for (i = 0; i < np && best == np; i++) {
            uint32_t k = (t->rr + i) % np;
            if ((free >> k) & 1u)
                best = k;
        }
        *next_rr = (uint8_t)((best == np ? t->rr : best) + 1u) % np;
    }
    if (best < np)
        return &t->v[best];
#if !NV_MAP_COUNT
    if(!FM1_CPU_ADMISSION_POLICY){voice_layout_full[t-trk]++;voice_own_fifo_replacements[t-trk]++;}
#endif
    uint32_t oldest=MINI_FAR(voice_oldest_of)(t,np,free);return oldest<np?&t->v[oldest]:0;
}

/* Glide, in 1/4096 semitone a control tick: TIME is the duration of any interval. A sequencer SLIDE with
 * GLIDE 0 glides in SLIDE_T (TIME), as an acid slide */
#define SLIDE_T 54                                       /* TIME_MS index: ~50 ms */
static int32_t glide_ticks(int32_t g)                    /* control ticks of TIME_MS index g */
{
    int32_t k = (int32_t)ENV_LIN[g & 127];
    return k ? (int32_t)((1u << 24) / (uint32_t)k) : 1;
}
static void glide_set(track_t *t, voice_t *v, int glide)
{
    int32_t d, ticks;
    if (!glide || !v->pitch_cur) {
        v->pitch_cur = v->pitch16;
        v->pitch_frac = 0;
        v->gstep = 0;
        return;
    }
    d = (v->pitch16 << 8) - ((v->pitch_cur << 8) + v->pitch_frac);
    d = d < 0 ? -d : d;
    ticks = glide_ticks(t->p[P_GLIDE] ? 32 + t->p[P_GLIDE] * 72 / 127 : SLIDE_T);   /* GLIDE 1..127: 10 ms .. 1.8 s */
    v->gstep = d / ticks > 0 ? d / ticks : 1;
}

static void voice_phrase(track_t *t)
{
    uint32_t any = 0;
    for (uint32_t i = 0; i < NVOICE; i++) any |= t->v[i].gate;
    if (!any) {
        if (!t->p[P_LTRIG]) t->lfo_ph = 0;
        t->lfo_fade = 0;
    }
}
/* Drums with AENV on are attack-decay one-shots: the note's length never shortens or extends them. */
static int mini_drum_ad_enabled(const track_t *t)
{return a_is_percussion(t->engine) && t->p[P_AON];}
#if NV_MAP_COUNT
#include "voice_replacement.h"
#endif
static void kick_sidechain_trigger(const track_t *t,uint32_t velocity,uint32_t note);
static void kick_sidechain_cancel(const track_t *t);
/* KICK's P_ANALOG slot is SIDECHAIN; every other instrument (SNARE/CLAP/HAT included) takes the next card per voice. */
static uint32_t voice_analog_amount(const track_t *t,const int16_t *p)
{return t->engine==ENGI_DRUM && dd_selected(ENGI_DRUM,(uint32_t)p[P_E7])==DD_KICK?0u:(uint32_t)clamp(p[P_ANALOG],0,127);}
static void voice_start_admitted(track_t *t,voice_t *v,uint32_t note,uint32_t vel,int glide,int shared_admitted)
{
    if(!a_map_can_start(t,v,note) || !voice_shared_bind_admitted(t,v,shared_admitted)){mini_voice_full=1;voice_denied++;return;}
#if NV_MAP_COUNT
    voice_replacement_committed(t,v,note);
#endif
    const engine_t *e = ENGINES[t->engine];
    int sounding = v->active && v->stage != 0;
    voice_work_dirty|=(uint8_t)(1u<<(uint32_t)(t-trk));
    v->note = (uint8_t)note;
    v->vel = (uint8_t)vel;
    v->gate = 1;
    v->active = 1;
    v->stage = 1;
    v->analog_profile=t->analog_next;
    t->analog_next=(uint8_t)((t->analog_next+1u)&7u);
    v->analog_amount=255u;
    analog_voice_refresh(v,voice_analog_amount(t,t->p));
    v->filter_env = v->filter_lp = 0;
    v->filter_stage = 1;
    voice_fifo_started(t,(uint32_t)(v-t->v));
    v->age = ++vage;
    v->pitch16 = (int32_t)note * 16;
    glide_set(t, v, glide);
    v->penv = 32767;                                    /* the pitch envelope starts over (not on legato) */
    if (!sounding) {
        v->env = 0;
        v->env_out = 0;
        v->peak = 0;
    }                                                   /* sounding: the attack starts from the current level */
    if(a_is_percussion(t->engine) && t->p[P_AON]) {
        v->env=v->env_out=0;v->kill=0;
    }

    e->note_on(t, v);
    kick_sidechain_trigger(t,vel,note);
    voice_global_started(t,(uint32_t)(v-t->v));
    budget_note_started(t, v);

}

static void voice_start(track_t *t,voice_t *v,uint32_t note,uint32_t vel,int glide)
{MINI_FAR(voice_start_admitted)(t,v,note,vel,glide,0);}

/* MONO / LEGATO / UNISON: one note on one voice (eight for UNISON, or the
 * engine's voice cap, spread by DETUNE over the same width) */
static void mono_play_ready(track_t *t, uint32_t note, uint32_t vel, int retrig, int glide, int prechecked MAP_MONO_ARG)
{
    uint32_t mode = (uint32_t)t->p[P_VOICE], nv = mode == V_UNISON ? trk_nvoice(t) : 1u, i;
    for (i = 0; i < nv; i++) {
        voice_t *v = &t->v[i];
        int32_t k = 2 * (int32_t)i - (int32_t)(nv - 1u);   /* -7 .. 7 */
        if (nv > 1u && nv < NVOICE)
            k = k * (NVOICE - 1) / (int32_t)(nv - 1u);      /* fewer voices: the outer ones as wide */
        if (retrig || !v->active || !v->gate) {
            if ((!prechecked && FM1_CPU_ADMISSION_POLICY && (voice_pressure || budget_blocked(t) || !voice_activate(t))) ||
                (!v->active && !voice_capacity(t,UINT32_MAX)) ||
                ((i || !prechecked) && !budget_admit(t,v,note))) {voice_denied++;continue;}
            if ((!v->active || v->stage == 4u) && !voice_room(t, i > 0))
                continue;                                   /* no room for this extra UNISON voice */
            v->fine = nv > 1u ? k * VOICE_DETUNE * 56 / 889 : 0;
            /* level: about the same sum for 8 or 4 voices at random phases */
            voice_start(t, v, note, nv >= NVOICE ? vel * 36u / 100u : nv > 1u ? vel / 2u : vel, glide);

        } else {                                            /* legato: new pitch, same envelope */
#if NV_MAP_COUNT
            if(mapped && (mapped->mapped&(1u<<i)))continue;
#endif
            v->fine = nv > 1u ? k * VOICE_DETUNE * 56 / 889 : 0;
            v->note = (uint8_t)note;
            v->pitch16 = (int32_t)note * 16;
            if (vel > v->vel && nv == 1u)
                v->vel = (uint8_t)vel;
            glide_set(t, v, glide);
        }
    }
    t->mono_note = (uint8_t)note;
}

static void mono_play(track_t *t,uint32_t note,uint32_t vel,int retrig,int glide,int prechecked MAP_MONO_ARG)
{mono_play_ready(t,note,vel,retrig,glide,prechecked MAP_MONO_PASS(mapped));}

/* Most recently pressed held note wins, including return after note-off. */
static uint32_t mono_pick(const track_t *t)
{return t->nmono?t->mono_stack[t->nmono-1u]:0;}

static void mono_remove(track_t *t, uint32_t note)
{
    uint32_t j, k = 0;
    for (j = 0; j < t->nmono; j++)
        if (t->mono_stack[j] != note)
            t->mono_stack[k++] = t->mono_stack[j];
    t->nmono = (uint8_t)k;
}

/* the notes each synth part started since the UI last looked (menu NOTES: a short note lights its key
 * for a few frames, as a drum hit does; ui_studio.c pads_tick). Set here (mostly the audio ISR), taken
 * by the UI with the IRQ off */
static volatile uint8_t note_hits[NPART];
/* the visualiser (ui_vis.c): the tracks a note started on (bit per track), each one's last note, a kick */
static volatile uint8_t vis_hit, vis_kick_hit, vis_note[NTRK];

static void trk_note_on_ready(track_t *t, uint32_t note, uint32_t vel);


/* A rejected flood must not enter the allocation/render path's stack frame. */
static inline __attribute__((always_inline)) void trk_note_on(track_t *t, uint32_t note, uint32_t vel)
{
    if (FM1_CPU_ADMISSION_POLICY && (voice_pressure || budget_blocked(t) || !voice_activate(t))) {voice_denied++;return;}
    MINI_FAR(trk_note_on_ready)(t,note,vel);
}
static __attribute__((noinline)) void trk_note_on_ready(track_t *t, uint32_t note, uint32_t vel)
{
    uint32_t i, mode = dd_selected(t->eng_req,(uint32_t)t->p[P_E7])?V_POLY:(uint32_t)t->p[P_VOICE];
#if NV_MAP_COUNT
    if(map_caller_needed(t)){map_note_on_staged(t,note,vel);return;}
#endif
    if (trk_silent(t))
        return;                                         /* MUTE, or another track soloed */
    vis_hit |= (uint8_t)(1u << ((uint32_t)(t - trk) & 3u));
    vis_note[(uint32_t)(t - trk) & 3u] = (uint8_t)note;

    if ((uint32_t)(t - trk) < NPART && note < 128u)
        note_hits[t - trk] = 1u;
    if (t->xf_on || t->eng_req != t->engine || t->pold) {   /* engine switch / preset under way: after the fade */
        if (!budget_admit(t,0,note)) {voice_denied++;return;}
        for (i = 0; i < t->xp_n && t->xp_note[i] != note; i++)
            ;
        if(i==t->xp_n && t->xp_n<trk_nvoice(t)) {
            uint32_t growth;if(!voice_shared_queue((uint32_t)(t-trk),&growth)){mini_voice_full=1;voice_denied++;return;}
            voice_xp_growth[t-trk][i]=(uint8_t)growth;
        }
        if (i == t->xp_n && t->xp_n < trk_nvoice(t))
            t->xp_n++;
        i = i < t->xp_n ? i : t->xp_n - 1u;             /* (full: the last one is replaced) */
        t->xp_note[i] = (uint8_t)note;
        t->xp_vel[i] = (uint8_t)vel;
        budget_note_queued();
        return;
    }
    voice_limit_apply(t);
    if (mode == V_POLY) {
        uint8_t next_rr,shared_admitted;
        voice_t *victim = 0, *v = voice_alloc(t,note,&victim,&next_rr,&shared_admitted);
        if (!v || !voice_capacity(t,note) || !budget_admit(t,v,note)) {voice_denied++;return;}
        voice_phrase(t);
        if (victim) voice_kill(victim);
        t->rr = next_rr;
        /* A stolen voice's fade no longer owns a place in the shared budget. */
        if (v->stage == 4u && !voice_room(t, 0))
            return;
        t->nmono = 0;                                   /* no stale mono stack after a mode change */
        t->mono_note = 0;
        v->fine = 0;
        MINI_FAR(voice_start_admitted)(t,v,note,vel,!dd_selected(t->eng_req,(uint32_t)t->p[P_E7]) && t->p[P_GLIDE]!=0,shared_admitted);
        return;
    }
    {
        uint32_t sounding = t->mono_note && t->v[0].active && t->v[0].gate, want;
        int starts = mode == V_MONO || !sounding;
        if (starts && ((!t->v[0].active && !voice_shared_add((uint32_t)(t-trk),1u) && voice_steal_find((uint32_t)(t-trk),1)>=NPART*NVOICE) || !budget_admit(t,&t->v[0],note))) {mini_voice_full=1;voice_denied++;return;}
        voice_phrase(t);
        mono_remove(t, note);
        if (t->nmono >= 8u)
            mono_remove(t, t->mono_stack[0]);
        t->mono_stack[t->nmono++] = (uint8_t)note;
        want = mono_pick(t);
        if (sounding && want == t->mono_note && (mode != V_MONO || note != want))
            return;                                     /* LOW / HIGH priority: this key does not win */
        if (mode == V_MONO)                             /* MONO: always retrigger, glide when GLIDE is set */
            MINI_FAR(mono_play)(t, want, vel, 1, t->p[P_GLIDE] != 0 || t->slide_glide, 1 MAP_MONO_PASS(0));
        else                                            /* LEGATO / UNISON: glide only between held notes */
            MINI_FAR(mono_play)(t, want, vel, !sounding, sounding && (t->p[P_GLIDE] != 0 || t->slide_glide), starts MAP_MONO_PASS(0));
    }
}

/* STRUM (2.4): a chord's notes start one after the other, |strum| ms apart (> 0 from the lowest up, as
 * a guitar's down stroke; < 0 from the highest down). The later ones wait here, in samples; a note-off before its
 * start cancels it, a track's all-off (STOP) clears them */

static void strum_cancel(const track_t *t, uint32_t note, int all)
{
    uint32_t i;
    if (!stq_live) return;
    for (i = 0; i < STQ; i++)
        if (stq[i].on && stq[i].trk == (uint8_t)(t - trk) && (all || stq[i].note == note))
            stq[i].on = 0;
}
#include "map_caller.c"
static void trk_note_off(track_t *t, uint32_t note)
{
    uint32_t i, k = 0, mode = dd_selected(t->eng_req,(uint32_t)t->p[P_E7])?V_POLY:(uint32_t)t->p[P_VOICE];
#if NV_MAP_COUNT
    if(map_caller_needed(t)){map_note_off_staged(t,note);return;}
#endif
    strum_cancel(t, note, 0);
    for (i = 0; i < t->xp_n; i++)                       /* not sounding yet (engine switch): forget it */
        if (t->xp_note[i] != note) {
            t->xp_note[k] = t->xp_note[i];
            voice_xp_growth[t-trk][k]=voice_xp_growth[t-trk][i];
            t->xp_vel[k++] = t->xp_vel[i];
        }
    t->xp_n = (uint8_t)k;
    mono_remove(t, note);                               /* in any mode: a key let go after a VOICE change must
                                                         * not stay in the MONO stack (after Felucca 1.0) */
    if (mode != V_POLY) {
        uint32_t nv = mode == V_UNISON ? trk_nvoice(t) : 1u;
        if (t->mono_note == note) {
            uint32_t next = mono_pick(t);
            if (next) {                                 /* fall back to a held note, legato */
                MINI_FAR(mono_play)(t, next, t->v[0].vel, 0, t->p[P_GLIDE] != 0, 0 MAP_MONO_PASS(0));
            } else {
                for (i = 0; i < nv; i++)
                    if (t->v[i].gate) {
                        t->v[i].gate = 0;
                        if(!mini_drum_ad_enabled(t))t->v[i].stage=3;
                    }
                t->mono_note = 0;
            }
        }
    }
    for (i = 0; i < NVOICE; i++)                        /* POLY voices (also ones left from another mode: */
        if (t->v[i].note == note && t->v[i].gate &&     /* VOICE changed while they were held) */
            (mode == V_POLY || i >= (mode == V_UNISON ? trk_nvoice(t) : 1u) || t->mono_note != note)) {
            t->v[i].gate = 0;
            if(!mini_drum_ad_enabled(t))t->v[i].stage=3;
        }
}

static void trk_all_off(track_t *t)
{
    uint32_t i;
    kick_sidechain_cancel(t);
    strum_cancel(t, 0, 1);
    for (i = 0; i < NVOICE; i++) {
        t->v[i].gate = 0;
        t->v[i].stage = t->v[i].active ? 3 : 0;
    }
    t->nmono = 0;
    t->mono_note = 0;
    t->xp_n = 0;
}

/* note i of a chord of n (notes[]): at once, or strummed (rank: its place from the lowest, or the highest) */
static void trk_note_chord(track_t *t, const uint8_t *notes, uint32_t n, uint32_t i, uint32_t vel, int32_t s)
{
    uint32_t rank = 0, j, q;
    if (!s || n < 2u) {
        trk_note_on(t, notes[i], vel);
        return;
    }
    for (j = 0; j < n; j++)                             /* its place: lowest first (down), highest first (up) */
        if (j != i && (s > 0 ? notes[j] < notes[i] || (notes[j] == notes[i] && j < i)
                             : notes[j] > notes[i] || (notes[j] == notes[i] && j < i)))
            rank++;
    if (!rank) {
        trk_note_on(t, notes[i], vel);
        return;
    }
    for (q = 0; q < STQ; q++)
        if (stq[q].on && stq[q].trk == (uint8_t)(t-trk) && stq[q].note == notes[i]) break;
    if (q == STQ) for (q = 0; q < STQ && stq[q].on; q++);
    if (q == STQ) {                                     /* (full: at once) */
        trk_note_on(t, notes[i], vel);
        return;
    }
    uint8_t next_rr, old_on=stq[q].on;
    voice_t *victim = 0, *slot = 0;
    if(FM1_CPU_ADMISSION_POLICY)slot=t->p[P_VOICE] == V_POLY ? voice_alloc(t,notes[i],&victim,&next_rr,0) : &t->v[0];
    stq[q].on=0;                                       /* same-note reservation is replaced only if accepted */
    uint32_t growth=0;
    int fits=voice_shared_queue((uint32_t)(t-trk),&growth) && (!FM1_CPU_ADMISSION_POLICY || (!voice_pressure && !budget_blocked(t) && voice_activate(t))) && budget_admit(t,slot,notes[i]);
    stq[q].on=old_on;
    if (!fits) {mini_voice_full=1;voice_denied++;return;}
    stq[q].trk = (uint8_t)(t - trk);
    stq[q].note = (uint8_t)notes[i];
    stq[q].vel = (uint8_t)vel;
    stq[q].left = rank * (uint32_t)(s < 0 ? -s : s) * (uint32_t)FS / 1000u;
    stq[q].on = (uint8_t)(3u|((growth&1u)<<2)|((growth>>1)<<3));                                      /* accepted future work reserves admission */
    stq_live = 1;
    budget_note_queued();
}
/* each audio block: the strummed notes due */
static void strum_block(uint32_t n)
{
    uint32_t i, live = 0;
    if (!stq_live) return;
    for (i = 0; i < STQ; i++)
        if (stq[i].on) {
            if (stq[i].left <= n) {
                uint8_t delivery=voice_shared_delivery;voice_shared_delivery=(uint8_t)(stq[i].on>>3);
                stq[i].on = 0;
                trk_note_on(&trk[stq[i].trk % NTRK], stq[i].note, stq[i].vel);
                voice_shared_delivery=delivery;
            } else {
                stq[i].left -= n;
                live = 1;
            }
        }
    stq_live = (uint8_t)live;
}

/* engine switch, at each block start (events_block), before any note of the block. The UI writes
 * eng_req and the new engine's P_E0..P_E7 together (IRQ off). The part's sounding voices (released by
 * the preset change) then fade out over XF_BLOCKS blocks on the old engine, rendered with its own
 * parameters (pe_old: an engine never reads another engine's values, which index its tables); only
 * then the engine switches and the notes that came during the fade start on it. A part with nothing
 * sounding switches at once. */
#define XF_BLOCKS 8u                                    /* 8 x 32 samples: 5.8 ms (2.6, as Clipper: a bass fades
                                                         * without a thump; 2.9 ms before) */
/* SLOOP 2.6: a preset (factory or user) about to load on t: the sound as it is now kept for the fade (UI, before the
 * new values; IRQ off). The voices sounding then fade out over XF_BLOCKS rendered with these values, the part's DIST,
 * INSERT, level trim and sends included (fx.c mix_part), as for an engine switch: no jump of a filter, a drive or a
 * release in the middle of a note (a click). A fade under way keeps the sound it started from */
static void sound_change(track_t *t)
{
    voice_work_dirty|=(uint8_t)(1u<<(uint32_t)(t-trk));

    if (!t->pold) {                                     /* (the ISR reads p_old only once pold is set: no IRQ-off
                                                         * here, the caller's own IRQ-off section stays whole; an
                                                         * engine fade without a preset takes it too, never an old
                                                         * p_old) */
        memcpy(t->p_old, t->p, sizeof t->p_old);
        __asm__ volatile("" ::: "memory");
        t->pold = 1;
    }
}
static MINI_RARE int engine_switch(track_t *t)          /* 1: the fade is still running */
{
    uint32_t i, any = 0;
    voice_limit_apply(t); /* COUNT also bounds an already-running preset fade. */
    if (!t->xf_on) {
        for (i = 0; i < NVOICE; i++)
            any |= t->v[i].active;
        if (any) {
            t->xf_on = 1;
            t->xf = XF_BLOCKS;
            return 1;
        }
    } else if (t->xf) {
        return 1;                                   /* still fading (track_render counts down) */
    }
    for (i = 0; i < NVOICE; i++) {                  /* faded to 0: gone */
        voice_t *v = &t->v[i];
        v->active = v->gate = 0;
        v->stage = 0;
        v->env = v->env_out = 0;
    }
    t->engine = t->eng_req % NENGINES;
    t->xf_on = 0;
    t->pold = 0;
    t->nmono = 0;
    t->mono_note = 0;
    {
        while(t->xp_n) {
            uint8_t note=t->xp_note[0],vel=t->xp_vel[0],delivery=voice_shared_delivery;
            voice_shared_delivery=(uint8_t)(voice_xp_growth[t-trk][0]>>1);t->xp_n--;
            for(unsigned q=0;q<t->xp_n;q++){t->xp_note[q]=t->xp_note[q+1u];t->xp_vel[q]=t->xp_vel[q+1u];voice_xp_growth[t-trk][q]=voice_xp_growth[t-trk][q+1u];}
            trk_note_on(t,note,vel);voice_shared_delivery=delivery;
        }
    }
    return 0;
}
static void engine_block(track_t *t)
{
    uint32_t i;
    if ((t->xf_on || t->eng_req != t->engine || t->pold) && engine_switch(t)) return;
    voice_limit_apply(t);
    for (i = 0; i < 8u; i++)                            /* the engine's own values, for a later fade */
        t->pe_old[i] = t->p[P_E0 + i];
}

/* The part's ATK step and DEC / REL coefficients (Q16), looked up once a block before its voices (track_render)
 * instead of once a voice in env_tick: the same numbers. Per track (dualcore: a part renders on each core at once) */
static uint32_t env_k[NTRK][3];
static __attribute__((noinline)) void env_coef(const track_t *t)
{
    const int16_t *p = t->p;
    uint32_t *ek = env_k[(uint32_t)(t - trk) % NTRK];
    /* The dedicated drums fade in over 0..60 ms: the synth range would hide the whole hit. */
    ek[0] = ENV_LIN[(t->engine == ENGI_DRUM ? (p[P_ATK] * 115) >> 8 : p[P_ATK]) & 127];   /* x 57 / 127 */
    ek[1] = ENV_EXP[p[P_DEC] & 127];
    ek[2] = ENV_EXP[p[P_REL] & 127];
}

/* one control tick (CTL samples) of the amplitude envelope; returns Q15 */
/* Independent filter envelope: per-voice attack, then decay to zero (the release follows DEC). */
static int32_t filter_env_tick(track_t *t, voice_t *v)
{
    if (!v->gate && !a_is_percussion(t->engine)) v->filter_stage = 3;   /* drums: attack-decay, never gated */
    if (v->filter_stage == 1) {
        v->filter_env += (int32_t)analog_env_step(ENV_LIN[t->p[P_FATK] & 127],v->analog_filter);
        if (v->filter_env >= (1 << 24)) {
            v->filter_env = 1 << 24;
            v->filter_stage = 2;
        }
    } else {
        uint32_t k = ENV_EXP[t->p[P_FDEC] & 127];
        k=(uint32_t)clamp((int32_t)analog_env_step(k,v->analog_filter),0,65535);
        v->filter_env -= mulq16(v->filter_env, k);
    }
    return v->filter_env >> 9;
}

static int32_t env_tick(track_t *t, voice_t *v)
{
    const uint32_t *ek = env_k[(uint32_t)(t - trk) % NTRK];   /* the part's steps (env_coef) */
    const int16_t *p = t->p;
    /* Drums: ATK, then DEC (stage 3). Dedicated machines decay in the source (ENV DEC is their
     * decay control) so the level holds; PERC/METAL decay here to zero on the synth DEC curve. */
    if(a_is_percussion(t->engine) && p[P_AON] && v->stage!=4u) {
        if(v->stage==1u) {
            uint32_t attack=analog_env_step(ek[0],v->analog_amp);
            if(attack>=(uint32_t)((1<<24)-v->env)){v->env=1<<24;v->stage=3;}
            else v->env+=(int32_t)(attack?attack:1u);
        } else if(t->engine!=ENGI_DRUM) {
            v->env-=mulq16(v->env,(uint32_t)clamp((int32_t)analog_env_step(ek[1],v->analog_amp),0,65535));
            if(v->env<(1<<12)){v->env=0;v->stage=0;v->active=v->gate=0;}
        }
        return v->env>>9;
    }
    int32_t sus = (int32_t)p[P_SUS] << 17;              /* Q24 */
    switch (v->stage) {
    case 1:
        v->env += (int32_t)analog_env_step(ek[0],v->analog_amp);
        if (v->env >= (1 << 24)) {
            v->env = 1 << 24;
            v->stage = 2;
        }
        break;
    case 2:
        v->env += mulq16(sus - v->env, (uint32_t)clamp((int32_t)analog_env_step(ek[1],v->analog_amp),0,65535));
        break;
    case 3:
        v->env -= mulq16(v->env, (uint32_t)clamp((int32_t)analog_env_step(ek[2],v->analog_amp),0,65535));
        if (v->env < (1 << 12)) {
            v->env = 0;
            v->stage = 0;
            v->active = 0;
        }
        break;
    case 4:                                             /* given up for another part: faded out over KILL_BLOCKS */
        if (v->kill > 1u) {
            v->env -= v->env / v->kill;
            v->kill--;
        } else {
            v->env = 0;
            v->stage = 0;
            v->active = 0;
            v->kill = 0;
        }
        break;
    default:
        v->env = 0;
        break;
    }
    return v->env >> 9;
}

/* Backups precede owner publication and mutation; recovery runs only after the worker is held. */
#ifndef CPU1_CHECKPOINT
#define CPU1_CHECKPOINT(phase, word) ((void)0)
#endif
#include "minimal_control_all.c"
#include "kick_sidechain.h"
static struct {
    track_t *volatile mix_owner, *volatile engine_owner;
    int16_t pnew[P_COUNT], pe_new[8];
} render_swap[2];
static void render_swap_recover(uint32_t worker)
{
    track_t *t;
    cpu1_sync();
    if ((t = render_swap[worker].engine_owner)) {
        memcpy(&t->p[P_E0], render_swap[worker].pe_new, sizeof render_swap[worker].pe_new);
        cpu1_sync();
        render_swap[worker].engine_owner = 0;
    }
    if ((t = render_swap[worker].mix_owner)) {
        memcpy(t->p, render_swap[worker].pnew, sizeof t->p);

        cpu1_sync();
        render_swap[worker].mix_owner = 0;
    }
}

/* render one block of a part into out (cleared here); returns the voices rendered */
#include "voice_parallel.c"
static uint32_t track_render_worker(track_t *t, int32_t *out, uint32_t n, uint32_t worker)
{
    const engine_t *e = ENGINES[t->engine];
    const int16_t *p = t->p;
    uint32_t i;
    int32_t lfo = mulq15(t->lfo_val, t->lfo_fade);
    uint32_t nr = 0, fade = t->xf_on && t->xf;
    int32_t bendq;
    int16_t *pe_new = render_swap[worker].pe_new;
    MINI_FAR(memset)(out, 0, n * sizeof *out);            /* (far: this is inlined into RAM code, core.h) */
    if (fade) {                                         /* engine switch: the old engine, its own values */
        for (i = 0; i < 8u; i++) {
            pe_new[i] = t->p[P_E0 + i];
            CPU1_CHECKPOINT(11, i);
        }
        cpu1_sync();
        render_swap[worker].engine_owner = t;
        cpu1_sync();
        CPU1_CHECKPOINT(12, 0);
        for (i = 0; i < 8u; i++) {
            t->p[P_E0 + i] = t->pe_old[i];
            CPU1_CHECKPOINT(13, i);
        }
        if(control_all_track_mask & (1u<<(uint32_t)(t-trk)))control_all_patch(t,1);
    }
    int ownenv=e->ownenv;
    track_lfo_tick(t);
    mod_tick(t);
    int32_t trem = (t->mod[MOD_TREM_DEPTH] || punch.trem_active) ? mod_trem_gain(t) : 32767;
    int32_t vibrato = t->mod[MOD_VIB_DEPTH] ? mod_pitch(t) : 0;
    MINI_FAR(env_coef)(t);                              /* this block's envelope steps for env_tick */
    t->bend_s = (int16_t)(t->bend_s + ((t->bend - t->bend_s) >> 2) + (t->bend > t->bend_s) - (t->bend < t->bend_s));
    bendq = t->bend_s;                                  /* MIDI pitch bend, +-2 semitones: 1/4096 semitone,
                                                         * gliding (a quarter of the way a block) */
    if (e->block)                                       /* the engine's per-part work (DRAWBAR: bars, rotor) */
        e->block(t);
    /* Read the effective borrowed/ALL parameters after block setup, once. */
    uint32_t analog_amount=voice_analog_amount(t,p);
    for (i = 0; i < NVOICE; i++) {
        voice_t *v = &t->v[i];
        CPU1_CHECKPOINT(40, i);
        vmod_t m;m.worker=worker;
        int32_t env, pitch, fenv;
        if (!v->active)
            continue;
        if(v->analog_amount!=analog_amount)MINI_FAR(analog_voice_refresh)(v,analog_amount);
        {
            env = env_tick(t, v);
            if (ownenv && v->active) {               /* the engine's envelopes end the voice */
                if (e->done(t, v)) {
                    v->active = v->gate = 0;
                    v->stage = 0;
                    v->kill = 0;
                    v->env = v->env_out = 0;
                    continue;
                }
                if (v->stage != 4u && !p[P_AON]) {                   /* (the ADSR's release never ends it; a voice given up for
                                                         * another part still fades out: env_tick stage 4) */
                    v->env = 1 << 24;
                    env = 32767;
                }
            }
            if (e->amp)                                 /* the engine's own amplitude curve */
                env = e->amp(t, v, env);
            m.envq15 = ownenv ? 0 : env;
            m.amp1 = ownenv ? env : mulq15(env, v->vel * 258);
            if (p[P_LD_AMP])
                m.amp1 = mulq15(m.amp1, 32767 - mulq15((lfo + 32768) >> 1, p[P_LD_AMP] * 258));
            if (t->mod[MOD_TREM_DEPTH] || punch.trem_active) m.amp1 = mulq15(m.amp1, trem);
            if (fade)                                   /* linear to 0 over the fade */
                m.amp1 = m.amp1 * (int32_t)(t->xf - 1u) / (int32_t)XF_BLOCKS;
            m.amp0 = v->env_out;
            v->env_out = m.amp1;
        }
        if (v->pitch_cur != v->pitch16 || v->pitch_frac) {   /* glide, in 1/4096 semitone */
            int32_t q = (v->pitch_cur << 8) + v->pitch_frac, d = (v->pitch16 << 8) - q;
            int32_t st = v->gstep ? v->gstep : (d < 0 ? -d : d);
            if (st < 1)
                st = 1;
            q += d > 0 ? (d < st ? d : st) : (-d < st ? d : -st);
            v->pitch_cur = q >> 8;
            v->pitch_frac = (uint8_t)(q & 255);
        }
        if (v->penv)                                    /* the pitch envelope: ~40 ms */
            v->penv = (int16_t)(v->penv - ((v->penv * 590 + 32767) >> 15));
        if (!env && !m.amp0 && v->stage == 2 && !eng_sampled(e))
            continue;                                   /* held at a silent sustain (SUS 0): nothing to render */
        {   /* the pitch in 1/4096 semitone: glide, LFO, the pitch envelope; the fraction goes into the increment */
            int32_t q = (v->pitch_cur << 8) + v->pitch_frac + ((lfo * p[P_LD_PIT] * 3) >> 7) +
                        ((v->penv * p[P_ED_PIT] * 3) >> 7) + bendq + vibrato + control_pitch_q[t-trk]+punch.pitch_q+v->analog_pitch;
            pitch = q >> 8;
            m.pitch16 = clamp(pitch, 0, 2047);
            m.inc = pitch_inc(m.pitch16);
            q = (q & 255) * 3792 >> 16;                 /* the fraction, as fine (1/16 st = 14.8) */
            m.fine = v->fine + q;
            if (m.fine)                                 /* unison detune and the fraction */
                m.inc += (uint32_t)((int32_t)(m.inc >> 12) * m.fine);
        }
        fenv = filter_env_tick(t, v);
        m.filter_env = fenv;
        m.cutoff = ((lfo * p[P_LD_FLT]) >> 7) + mod_filter_env(t, fenv);   /* ENV 2/2 AMT (minimal_mod.c) */
        if (v->vel > 110)                               /* accent opens the filter with the env */
            m.cutoff += (m.envq15 * 24) >> 7;
        m.shape = (64 << 8) + ((lfo * p[P_LD_SHP]) >> 7);
        voice_render_dispatch(e,t,v,out,n,&m);
        CPU1_CHECKPOINT(43, i);
        nr++;
    }
    if (fade) {
        CPU1_CHECKPOINT(14, 0);
        for (i = 0; i < 8u; i++) {
            t->p[P_E0 + i] = pe_new[i];
            CPU1_CHECKPOINT(15, i);
        }
        cpu1_sync();
        render_swap[worker].engine_owner = 0;
        CPU1_CHECKPOINT(16, 0);
        t->xf--;
    }
    if(voice_drop_render((uint32_t)(t-trk),out,n))nr++;
    return nr;
}

static uint32_t track_render(track_t *t, int32_t *out, uint32_t n)
{
    return track_render_worker(t, out, n, 0);
}

#include "map_bootstrap.h"
