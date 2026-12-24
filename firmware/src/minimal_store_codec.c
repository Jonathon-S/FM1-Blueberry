/* SPDX-License-Identifier: GPL-3.0-only */
/* GLOBAL uses 53 bits per note, 46 per lock. With section sounds, group
 * events by section on save, keeping their order within each section. This
 * saves four bits per event without rounding gates, velocities or timing.
 * Only the foreground writer does the extra passes. */
static int (*mini_decode_read)(uint32_t off, void *dst, uint32_t n);
static uint8_t mini_decode_io_failed;
static int mini_payload_read(uint32_t off, void *dst, uint32_t n)
{
    int rc = mini_decode_read ? mini_decode_read(off,dst,n) : st_read(off,dst,n);
    if (rc) mini_decode_io_failed = 1;
    return rc;
}
typedef struct { uint32_t acc,bits,index,field,count,section; } mini_store_encoder_t;
static uint32_t mini_store_size(uint32_t *count)
{
    uint32_t bits = 0;
    *count = 0;
    memset(ms.section_events,0,sizeof ms.section_events);
    for (uint32_t i = 0; i < MINI_EVENTS; i++) {
        const mini_event_t *e = &ms.event[i];
        if (!e->vel) continue;
        if (e->section >= MINI_SECTIONS || e->track >= NTRK ||
            (mini_is_lock(e) ? e->note >= MINI_LOCK_PARAMS : e->note > 127u)) return 0;
        bits += mini_is_lock(e) ? 46u : 53u;
        if(ms.instrument_map){ms.section_events[e->section]++;bits-=4u;}
        (*count)++;
    }
    uint32_t size=MINI_STORE_META_BYTES+2u+(bits+7u)/8u;
    return size<=MINI_STORE_MAX_BYTES?size:0;
}
static uint8_t mini_store_next(mini_store_encoder_t *s)
{
    while (s->bits < 8u) {
        if (!s->field) {
            while(s->index<MINI_EVENTS) {
                const mini_event_t *e=&ms.event[s->index];
                if(e->vel && (!ms.instrument_map || e->section==s->section))break;
                s->index++;
            }
            if(s->index==MINI_EVENTS) {
                if(!ms.instrument_map || ++s->section==MINI_SECTIONS){s->bits=8u;break;}
                s->index=0;
                continue;
            }
        }
        const mini_event_t *e = &ms.event[s->index];
        uint32_t value, width;
        int lock = mini_is_lock(e);
        switch (s->field++) {
        case 0: value = e->section | (e->track << 4) | (e->step << 7); width = 15;
            if(ms.instrument_map){value>>=4;width=11;}
            break;
        case 1: value = lock ? 0 : e->vel; width = 7; break;
        case 2: value = e->note; width = lock ? 8 : 7; break;
        case 3: value = lock ? ((e->vel & 127u) << 8) | e->gate : e->gate; width = lock ? 15 : 8; break;
        default:
            value = lock ? !!(mini_timing[s->index]&MINI_LOCK_ENV) : mini_timing[s->index];
            width = lock ? 1 : 16;
            s->index++; s->field = 0;
            break;
        }
        s->acc |= value << s->bits;
        s->bits += width;
    }
    uint8_t byte = (uint8_t)s->acc;
    s->acc >>= 8; s->bits -= 8;
    return byte;
}
/* All callers stream consecutive blocks; offset zero restarts a verification pass. */
static void mini_store_block(uint8_t *block,uint32_t off,uint32_t n,mini_store_encoder_t *s)
{
    if(!off) {
        s->acc=s->bits=s->index=s->field=s->section=0;
    }
    for(uint32_t j=0;j<n;j++,off++) {
        if(off<MINI_STORE_PREFIX)block[j]=((const uint8_t *)&ms)[off];
        else if(off<MINI_STORE_META_BYTES)block[j]=((const uint8_t *)&ms.quantise)[off-MINI_STORE_PREFIX];
        else {
            uint32_t ext=off-MINI_STORE_META_BYTES;
            if(ext<2u)block[j]=(uint8_t)(s->count>>(ext*8u));
            else block[j]=mini_store_next(s);
        }
    }
}
typedef struct {
    uint32_t base, size, pos, acc, bits;
    uint8_t block[256];
} mini_store_reader_t;
static int mini_store_bits(mini_store_reader_t *s, uint32_t width, uint32_t *value)
{
    uint32_t acc = s->acc, bits = s->bits;
    while (bits < width) {
        if (s->pos >= s->size) return -1;
        if (!(s->pos & 255u)) {
            uint32_t n = s->size - s->pos;
            if (n > sizeof s->block) n = sizeof s->block;
            fm1_wdt_feed();
            if (mini_payload_read(s->base + s->pos, s->block, n)) return -1;
        }
        acc |= (uint32_t)s->block[s->pos++ & 255u] << bits;
        bits += 8u;
    }
    *value = acc & ((1u << width) - 1u);
    s->acc = acc >> width; s->bits = bits - width;
    return 0;
}

static int mini_store_decode(uint32_t off, uint32_t size, uint32_t version)
{
    mini_decode_io_failed = 0;
    if(!mini_store_format(version,size))return -1;
    uint32_t meta=MINI_STORE_BASE,count;
    memset(&ms,0,sizeof ms);memset(mini_timing,0,sizeof mini_timing);
    if(mini_payload_read(off,&ms,MINI_STORE_PREFIX) ||
       mini_payload_read(off+MINI_STORE_PREFIX,&ms.quantise,meta-MINI_STORE_PREFIX))return -1;
    if(ms.instrument_scope>1 || ms.instrument_map>1 || ms.instrument_scope>ms.instrument_map)return -1;
    if(ms.instrument_map){
        if(size<MINI_STORE_FULL+2u || mini_payload_read(off+meta,(uint8_t *)&ms+__builtin_offsetof(mini_store_t,instrument),MINI_STORE_FULL-meta))return -1;
        meta=MINI_STORE_FULL;
    }
    if(ms.master_attack<1u || ms.master_attack>100u || ms.master_release<30u || ms.master_release>1000u)return -1;
    for(uint32_t t=0;t<NTRK;t++) {
        uint32_t engine=ms.engine[t],selector=(uint32_t)ms.param[t][P_E7];
        int32_t a=ms.param[t][P_WAVE_A],b=ms.param[t][P_WAVE_B];
        int32_t analog=ms.param[t][P_ANALOG];
        if(engine!=ENGI_DRUM) {
            if(ms.param[t][P_E5]<0 || ms.param[t][P_E5]>127)return -1;
            ms.param[t][P_E5]=(int16_t)wt_drift_value(ms.param[t][P_E5]);
        }
        if(engine==ENGI_DRUM || wt_sidechain_sound(engine,selector) ? analog< -127 || analog>127 : analog<0 || analog>127)return -1; /* SIDECHAIN <=0 (KICK sounds, kits), ANALOG >=0 */
        if(a<0 || a>WT_BASE_WAVES || b<0 || b>WT_BASE_WAVES || (!wt_endpoints_available(engine) && (a || b)))return -1;
        if(engine>=NENGINES || ms.preset[t]>=a_preset_count(engine) || selector>=a_selector_count(engine))return -1;
    }
    uint32_t total=0;
    if(ms.instrument_map)for(uint32_t j=0;j<MINI_SECTIONS;j++){
        total+=ms.section_events[j];
        for(uint32_t k=0;k<NTRK;k++){
            const mini_patch_t *p=&ms.instrument[j][k];
            if(p->engine>=NENGINES || p->preset>=a_preset_count(p->engine) || p->user>MINI_USER_SLOTS ||
               (uint8_t)p->p[P_E7]>=a_selector_count(p->engine))return -1;
            for(uint32_t i=0;i<P_E0;i++){
                const param_desc_t *d=dd_source_desc(p->engine,(uint8_t)p->p[P_E7],i);
                if(!d)d=&TP[i];
                if(p->p[i]<d->min || p->p[i]>d->max)return -1;
            }
            for(uint32_t i=0;i<MOD_COUNT;i++)if(p->mod[i]<0)return -1;
            if((uint8_t)p->p[P_WAVE_A]>WT_BASE_WAVES || (uint8_t)p->p[P_WAVE_B]>WT_BASE_WAVES)return -1;
            for(uint32_t h=0;h<sizeof p->hit;h++)if(p->hit[h]>BRK_POOL)return -1;
        }
    }
    mini_store_reader_t s={.base=off+meta,.size=size-meta};
    if(mini_store_bits(&s,16u,&count))return -1;
    if(count>MINI_EVENTS || ms.magic!=MINI_MAGIC || (ms.instrument_map && total!=count))return -1;
    uint32_t group=0,end=ms.section_events[0];
    for (uint32_t i = 0; i < count; i++) {
        mini_event_t *e = &ms.event[i];
        uint32_t pos, vel, note, gate, timing;
        if (mini_store_bits(&s,ms.instrument_map?11:15,&pos) || mini_store_bits(&s, 7, &vel) ||
            mini_store_bits(&s, vel ? 7 : 8, &note) || mini_store_bits(&s, vel ? 8 : 15, &gate) ||
            mini_store_bits(&s,vel?16u:1u,&timing)) return -1;
        if(ms.instrument_map){
            while(i>=end)end+=ms.section_events[++group];
            pos=(pos<<4)|group;
        }
        e->section = (uint8_t)(pos & 15u); e->track = (uint8_t)((pos >> 4) & 7u); e->step = (uint8_t)(pos >> 7);
        e->note = (uint8_t)note; e->gate = (uint8_t)gate;
        e->vel = (uint8_t)(vel ? vel : 128u | (gate >> 8));
        if(e->section>=MINI_SECTIONS || (!vel && note>=MINI_LOCK_PARAMS))return -1;
        /* A section lock can be dormant in GLOBAL mode. Accept either saved
         * instrument. Playback applies the active track's parameter limits. */
        uint32_t engine=ms.engine[e->track];
        uint32_t section=ms.instrument_map?ms.instrument[e->section][e->track].engine:engine;
        if(!vel && (note==P_WAVE_A || note==P_WAVE_B) && ((!wt_endpoints_available(engine) && !wt_endpoints_available(section)) || mini_lock_value(e)<0 || mini_lock_value(e)>WT_BASE_WAVES))return -1;
        if(!vel && note==P_ANALOG && (mini_lock_value(e)< -127 || mini_lock_value(e)>127))return -1;
        if(!vel && note==P_E7 && (mini_lock_value(e)<0 || (mini_lock_value(e)>=(int32_t)a_selector_count(engine) && mini_lock_value(e)>=(int32_t)a_selector_count(section))))return -1;
        mini_event_link(e, MINI_NONE);
        mini_timing[i]=(uint16_t)(vel?timing:timing?MINI_LOCK_ENV:0u);
    }
    return s.pos == s.size && !s.acc ? 0 : -1;
}
