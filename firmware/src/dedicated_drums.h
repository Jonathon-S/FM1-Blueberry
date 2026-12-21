/* SPDX-License-Identifier: GPL-3.0-only */
/* Original fixed-point drum machines. No samples, heap, shared oscillator state,
 * or hidden voices. The caller checkpoints this entire state before C1 work. */
typedef struct {
    uint32_t phase[6],age,random;
    int32_t body,noise,sweep,attack,lp,hp,dc; /* dc is Q16 PCM; retain fractional error. */
    int16_t p[7];
    uint8_t kind,on;
    uint32_t inc,metal_inc[6];
    int32_t body_fall,noise_fall,sweep_fall,low,high,dc_fall,pitch,fine;
    uint32_t spacing,burst_end,pending_end,cache_magic;
} dd_state_t;
_Static_assert(sizeof(dd_state_t)==152 && __builtin_offsetof(dd_state_t,cache_magic)==148,"independent dedicated state and exact control cache");
#define DD_CACHE_MAGIC 0x44445234u
#define HAT_NOISE 40 /* NOISE MIX gain per step up to the default 48, against 192 for the metal; */
#define HAT_NOISE_TOP 170 /* above it the noise rises faster, so the top half is a real blend, not a fade */
#define CLAP_AIR 1800
/* KICK beater: chirp end pitch (phase increment) at CLICK 0 and per step, its drop per step
 * at the click envelope's full Q15, phase grit per step, and the level terms. */
#define KICK_BEAT 58400000u
#define KICK_BEAT_STEP 1900000u
#define KICK_BEAT_DROP 90
#define KICK_BEAT_GRIT 24
#define KICK_CLICK 60
#define KICK_CLICK2 3
#define KICK_HARD 5
#define KICK_HARD_TRIM 14
static int32_t dd_kick_env_fall(const int16_t *p);
static uint32_t dd_dec_ms(uint32_t kind,const int16_t *p);
static uint32_t dd_kind(uint32_t recipe)
{return recipe==19u?DD_KICK:recipe==20u?DD_SNARE:recipe==21u?DD_CLAP:recipe==22u?DD_HAT:0u;}
static uint32_t dd_selected(uint32_t engine,uint32_t selector)
{
    _Static_assert(A_PRESET_COUNT_4==4 && DD_KICK==1 && DD_SNARE==2 && DD_CLAP==3 && DD_HAT==4,"fixed dedicated selector order");
    return engine==ENGI_DRUM?1u+selector%4u:0u;
}
/* Times are T60 (to -60 dB), not a hidden filter time constant. */
static uint32_t dd_time(int32_t v){return 10u+(uint32_t)(v*v)/8u;}
/* KICK SWEEP TIME: 1 ms .. 0.58 s T60; the quartic term opens long drops and zaps (39 = the approved 12 ms). */
static uint32_t dd_short(int32_t v){uint32_t q=(uint32_t)(v*v);return 1u+q/200u+q*q/520000u;}
static int32_t dd_fall(uint32_t ms)
{uint32_t samples=ms*441u/10u,fall=452707u/(samples?samples:1u);return fall?(int32_t)fall:1; /* at most ~10 s */}
static int32_t dd_decay(int32_t e,int32_t fall)
{return e>0?e-((e>>8)*fall>>8)-1:0;}
static int32_t dd_noise(dd_state_t *s)
{uint32_t x=s->random;x^=x<<13;x^=x>>17;x^=x<<5;s->random=x;return (int32_t)(x>>16)-32768;}
static void dd_hit(dd_state_t *s,uint32_t kind,const int16_t *p,uint32_t seed,uint32_t velocity)
{
    int16_t values[7];int same=s->cache_magic==DD_CACHE_MAGIC && s->kind==kind;
    /* A hat hit fades the tail it chokes (about 2 ms) instead of cutting it. */
    uint32_t tail=kind==DD_HAT && s->kind==DD_HAT && s->on?(uint32_t)s->body+s->spacing:0;
    for(uint32_t k=0;k<7;k++) {
        values[k]=(int16_t)clamp(p[dd_parameter_code(kind,k)],DD_CONTROLS[kind-1u][k].min,DD_CONTROLS[kind-1u][k].max);
        if(k==1u && kind!=DD_KICK)values[1]=(int16_t)dd_dec_ms(kind,p); /* ENV DEC as a T60 in ms */
        if(k<6u && same && s->p[k]!=values[k])same=0; /* p[6] (retired DRIVE) carries the hit velocity. */
    }
    int32_t kick_fall=kind==DD_KICK?dd_kick_env_fall(p):0;
    if(same && kind==DD_KICK && s->body_fall!=kick_fall)same=0;
    if(!same){memset((uint8_t *)s+76,0,sizeof *s-76);memcpy(s->p,values,sizeof values);if(kind==DD_KICK)s->body_fall=kick_fall;}
    memset(s,0,60); /* Evolving DSP only: retriggers retain exact derived controls. */
    *(volatile uint8_t *)&s->kind=(uint8_t)kind;*(volatile uint8_t *)&s->on=1;s->random=seed?seed:1;
    s->p[6]=(int16_t)clamp((int32_t)velocity,1,127);
    s->body=s->sweep=1<<24;
    s->noise=(kind==DD_SNARE && s->p[2]) || (kind==DD_KICK && s->p[5]) || kind==DD_HAT?1<<24:0;
    /* HAT only: spacing is the choked tail's level, burst_end the hit's detune step (0..40, centre 20). */
    if(kind==DD_HAT){s->spacing=tail>1u<<24?1u<<24:tail;s->burst_end=s->random%41u;}
    /* Deterministic metal phases give a repeatable attack, independent of RNG. */
    for(uint32_t k=0;k<6;k++)s->phase[k]=k*0x1729ab31u;
    if(kind==DD_CLAP)s->phase[1]=0; /* the clap's even burst grid */
}
/* HAT voicing: oscillator ratios (256 = the 932 Hz root), high-pass coefficient at
 * COLOUR 0 and per COLOUR step (Q12, 2*pi*fc/fs), damping (Q12) and the level
 * (Q24) under which the fast first decay stage hands over to DEC. */
#define HAT_RATIOS 512,726,1158,1370,1822,2123
#define HAT_CUTOFF 2400
#define HAT_COLOUR 16
#define HAT_DAMP 2458
#define HAT_KNEE 11184810
#define HAT_DARK 70 /* band share of the output at full velocity, of 256 */
#define HAT_SHIMMER 12
#define HAT_CHOKE 190650u /* a full-level choked tail fades in 2 ms */
#define HAT_FAST 256 /* first stage: T60 40 ms down to the knee */
static void dd_prepare(dd_state_t *s,int32_t pitch16,int32_t fine)
{
    /* A valid cache already binds kind and all next-hit controls. */
    uint32_t pitch_only=s->cache_magic==DD_CACHE_MAGIC;
    s->cache_magic=0;CPU1_CHECKPOINT(86,0);
    const int16_t *p=s->p;uint32_t kind=s->kind;
    int32_t body_fall=s->body_fall,noise_fall=s->noise_fall,sweep_fall=s->sweep_fall;
    if(!pitch_only) {
        if(kind!=DD_KICK)body_fall=dd_fall((uint32_t)p[1]);
        noise_fall=dd_fall(kind==DD_KICK?5u:kind==DD_HAT?3u:dd_time(p[4])); /* HAT: 3 ms stick click */
        if(kind==DD_SNARE) {   /* the wires follow DEC; WIRE (default 48) scales their length 0.25x .. 2.2x */
            uint32_t wire=(uint32_t)p[1]*298u/154u;if(p[4]!=48){wire=wire*(16u+(uint32_t)p[4])/64u;if(!wire)wire=1;}
            noise_fall=dd_fall(wire);
        }
        sweep_fall=dd_fall(dd_short(p[3]));
    }
    int32_t root=kind==DD_KICK?33:kind==DD_SNARE?55:kind==DD_HAT?82:60;
    uint32_t inc=pitch_inc(clamp(root*16+pitch16+(kind==DD_CLAP?0:p[0]*16),0,1900));
    if(kind!=DD_HAT && inc>0x08000000u)inc=0x08000000u;
    if(fine)inc+=(uint32_t)(((int64_t)inc*fine)>>12);
    uint32_t *metal_inc=s->metal_inc;
    if(kind==DD_HAT) {
        /* Six sines in the 808 cymbal ratios; the sample loop sums nine of their
         * products (18 sum/difference partials, no square-wave foldback). Each
         * frequency stays below 0.22 fs so every product stays below Nyquist. */
        static const uint16_t ratios[6]={HAT_RATIOS};
        uint32_t base=inc>>8;
        for(uint32_t k=0;k<6;k++){uint64_t f=(uint64_t)base*ratios[k];metal_inc[k]=f>0x38000000u?0x38000000u:(uint32_t)f;}
        if(!pitch_only) {
            uint32_t closed_ms=(uint32_t)p[1];
            /* OPEN blends the decay times (closed .. 9.8 times longer), so the travel opens evenly. */
            body_fall=dd_fall(closed_ms+closed_ms*483u/55u*(uint32_t)p[5]/127u);
        }
    }
    if(!pitch_only && kind==DD_CLAP)noise_fall=dd_fall((uint32_t)p[1]);
    int32_t color=kind==DD_HAT?p[4]:kind==DD_SNARE?p[3]:p[0];
    int32_t low=kind==DD_KICK?7000:kind==DD_HAT?HAT_CUTOFF+p[4]*HAT_COLOUR:kind==DD_SNARE?900:550; /* HAT: high-pass coefficient, Q12 */
    /* SNARE / CLAP NOISE TONE: 120 per step (default 33 / 32 keep the former 66 / 64 at 60 per step). */
    int32_t high=(kind==DD_KICK?20000:kind==DD_HAT?17000:kind==DD_SNARE?5000:2400)+clamp(color,0,127)*(kind==DD_SNARE || kind==DD_CLAP?120:60);
    int32_t dc_fall=kind==DD_HAT?6000+p[4]*40:kind==DD_CLAP?2000:kind==DD_SNARE?400:94;
    /* Noise-only machines transpose their spectral bands as well as metal.
     * Keep every one-pole coefficient inside its stable, overflow-proven bound. */
    if(kind==DD_CLAP || kind==DD_HAT) {
        int32_t scale=(int32_t)(inc/(pitch_inc(root*16)>>10));
        low=clamp((low*scale)>>10,64,16000);high=clamp((high*scale)>>10,500,28000);
        if(kind==DD_HAT){dc_fall=clamp((dc_fall*scale)>>10,400,12000);low=clamp(low,1200,4600);}
    }
    if(!pitch_only && kind==DD_CLAP)body_fall=dd_fall((uint32_t)p[2]*7u/11u? (uint32_t)p[2]*7u/11u:1u);
    if(!pitch_only && kind==DD_SNARE)sweep_fall=dd_fall(8);
    s->inc=inc;CPU1_CHECKPOINT(86,1);s->body_fall=body_fall;s->noise_fall=noise_fall;s->sweep_fall=sweep_fall;CPU1_CHECKPOINT(86,2);
    s->low=low;s->high=high;s->dc_fall=dc_fall;s->pitch=pitch16;s->fine=fine;CPU1_CHECKPOINT(86,3);
    if(!pitch_only && kind==DD_CLAP){s->spacing=(uint32_t)p[2]*441u/10u;s->burst_end=(uint32_t)(p[3]-1)*s->spacing;s->pending_end=(uint32_t)(p[3]-1)*p[2]*441u/10u;}
    CPU1_CHECKPOINT(86,4);s->cache_magic=DD_CACHE_MAGIC;CPU1_CHECKPOINT(86,5);
}
/* One clap burst, kept out of the RAM-resident sample loop. DIFFUSE loosens the
 * hands: bursts land up to a quarter of SPREAD early and at uneven strength;
 * phase[0] is the next burst's sample and phase[1] the even grid. */
static __attribute__((noinline)) void dd_clap_burst(dd_state_t *s)
{
    uint32_t random=s->random,diffuse=(uint32_t)s->p[5];
    s->body=(1<<24)-(int32_t)((random>>16&255u)*diffuse*96u);
    if(s->phase[1]==s->burst_end)s->noise=1<<24; /* The last hand starts the tail. */
    s->phase[1]+=s->spacing;s->phase[0]=s->phase[1]-(((random>>8&255u)*diffuse*s->spacing)>>17);
}
/* Per-block HAT set-up from the hit's velocity and detune, kept out of the
 * RAM-resident sample loop (reached through MINI_FAR). */
typedef struct {uint32_t inc[6];int32_t fall,fast,low,metal,noise,dark;} dd_hat_block_t;
static __attribute__((noinline)) void dd_hat_block(const dd_state_t *s,dd_hat_block_t *b)
{
    int32_t soft=127-s->p[6],detune=(int32_t)s->burst_end-20; /* +-0.5 %, opposite on alternate oscillators */
    for(uint32_t k=0;k<6;k++)b->inc[k]=s->metal_inc[k]+(uint32_t)((int32_t)(s->metal_inc[k]>>12)*(k&1u?-detune:detune));
    b->fall=s->body_fall+((s->body_fall*soft)>>8); /* A soft hit decays up to 1.5 times faster, */
    b->low=s->low-((s->low*soft)>>9);              /* sits up to a quarter lower */
    b->dark=HAT_DARK+soft;                         /* and leans on the darker band output. */
    b->fast=b->fall>HAT_FAST?b->fall:HAT_FAST;
    b->metal=(127-s->p[3])*192;b->noise=s->p[3]<=48?s->p[3]*HAT_NOISE:48*HAT_NOISE+(s->p[3]-48)*HAT_NOISE_TOP;
}
/* SNARE / CLAP NOISE TONE keep their level (Q14 gain, 16384 at the default): the noise band passes more as
 * its cutoff rises, about with its square root (generated: 16384*(default cutoff/cutoff)^0.5, CLAP ^0.6). */
static const uint16_t DD_SNARE_TONE_TRIM[128]={
    21933,21674,21424,21183,20950,20724,20506,20294,20089,19889,19696,19508,19326,19148,18975,18807,
    18643,18484,18328,18176,18028,17884,17743,17605,17471,17339,17211,17085,16962,16841,16723,16608,
    16495,16384,16275,16169,16064,15962,15862,15763,15666,15571,15478,15386,15296,15207,15120,15035,
    14951,14868,14787,14707,14628,14551,14474,14399,14326,14253,14181,14110,14041,13972,13905,13838,
    13773,13708,13644,13581,13519,13458,13397,13338,13279,13221,13164,13107,13051,12996,12942,12888,
    12835,12783,12731,12680,12629,12579,12530,12481,12433,12385,12338,12291,12245,12200,12155,12110,
    12066,12023,11979,11937,11895,11853,11812,11771,11730,11690,11650,11611,11572,11534,11496,11458,
    11421,11384,11347,11311,11275,11239,11204,11169,11135,11100,11066,11033,10999,10966,10934,10901
};
static const uint16_t DD_CLAP_TONE_TRIM[128]={
    29067,28229,27452,26729,26055,25425,24834,24277,23753,23259,22790,22346,21925,21524,21141,20777,
    20429,20096,19777,19471,19177,18895,18624,18363,18111,17869,17635,17409,17190,16979,16774,16576,
    16384,16198,16017,15842,15671,15506,15345,15188,15036,14888,14743,14602,14465,14331,14200,14073,
    13948,13827,13708,13591,13478,13367,13258,13152,13048,12946,12846,12748,12652,12558,12466,12376,
    12287,12200,12115,12031,11949,11868,11789,11711,11635,11559,11485,11413,11341,11271,11202,11134,
    11067,11001,10936,10872,10809,10748,10687,10627,10567,10509,10452,10395,10339,10284,10230,10177,
    10124,10072,10021,9970,9920,9871,9822,9774,9727,9680,9634,9588,9543,9499,9455,9412,
    9369,9326,9285,9243,9202,9162,9122,9083,9044,9005,8967,8929,8892,8855,8819,8783
};
/* Specialize each sample loop once per block. Keeping the machine literal
 * removes per-sample type dispatch without changing any DSP arithmetic. */
static inline __attribute__((always_inline)) void dd_samples(dd_state_t *s,int32_t *out,uint32_t n,uint32_t kind,uint32_t attack_hold,int32_t colour,int32_t colour_step,uint32_t home_active)
{
    const int16_t *p=s->p;uint32_t inc=s->inc;
    int32_t body_fall=s->body_fall,noise_fall=s->noise_fall,sweep_fall=s->sweep_fall,low=s->low,high=s->high,dc_fall=s->dc_fall;
    /* Velocity shapes the source once per block: 129..256 of 256 for hits 1..127. */
    int32_t velocity=p[6],force=velocity+129;
    /* SWEEP depth v+v*v/32: up to 10.9 times the root (30 = the approved 58). CLICK level rises with its square. */
    int32_t kick_sweep=((p[2]+p[2]*p[2]/32)*force)>>8,kick_click=(p[5]*(KICK_CLICK+p[5]*KICK_CLICK2)*force)>>8;
    /* The beater is a falling sine chirp, never bare noise: CLICK raises its pitch, its drop and its grit together. */
    uint32_t click_inc=KICK_BEAT+(uint32_t)p[5]*KICK_BEAT_STEP;int32_t click_drop=p[5]*KICK_BEAT_DROP,click_grit=p[5]*KICK_BEAT_GRIT;
    int32_t snare_noise=kind==DD_SNARE?(p[2]*340*DD_SNARE_TONE_TRIM[p[3]&127])>>14:0,clap_trim=kind==DD_CLAP?DD_CLAP_TONE_TRIM[p[0]&127]:0;
    int32_t snare_wire=force*12*p[5]/50; /* SNAP is the wire crack: 50 the approved level, 0 none, 127 two and a half times */
    dd_hat_block_t hat;if(kind==DD_HAT){MINI_FAR(dd_hat_block)(s,&hat);body_fall=hat.fall;low=hat.low;}
    for(uint32_t i=0;i<n;i++) {
        int32_t y=0,band=0,noise=0;if(home_active)colour+=colour_step;
        uint32_t noisy=kind==DD_KICK?(p[5] && s->noise>=256):kind==DD_SNARE?p[2]!=0:1u;
        /* A broad noise band removes both low-frequency mud and harsh white hiss. */
        if(noisy){noise=dd_noise(s);
        if(home_active && kind!=DD_KICK) {
            noise=wt_grain(noise,kind==DD_HAT?&s->sweep:(int32_t *)&s->phase[4],s->age,s->random,colour);
            /* Held excitation has greater energy in snare/clap passbands.
             * Measured anchor compensation is continuous and unity at centre. */
            if(kind!=DD_HAT){int32_t amount=colour<0?-colour:colour;
                int32_t trim=colour<0?(kind==DD_CLAP?-12452:-10813):(kind==DD_CLAP?5000:3277);
                noise=mulq15(noise,32767+mulq15(amount,trim));}
        }
        if(kind==DD_KICK) {
            s->phase[1]+=click_inc+(uint32_t)((s->noise>>9)*click_drop)+(uint32_t)(noise*click_grit);
            band=osc_sine(s->phase[1]);
        } else if(kind!=DD_HAT) {
            s->lp+=((noise-s->lp)*high)>>15;
            s->hp+=((s->lp-s->hp)*low)>>15;band=s->lp-s->hp;
            /* The residue above the band is the snare's wires (a crack on the
             * 8 ms snap envelope, harder with velocity) and the clap's air. */
            if(kind==DD_SNARE)band+=mulq15(noise-s->lp,snare_wire+(s->sweep>>11));
            if(kind==DD_CLAP)band+=mulq15(noise-s->lp,CLAP_AIR);
            band=clamp(band,-30000,30000);
        }}
        if(kind==DD_KICK) {
            /* Squared-plus-linear pitch envelope: a fast first drop, then a short settle. */
            int32_t bend=s->sweep>>16;bend=((bend*bend)>>8)+bend;
            uint32_t swept=inc+((inc>>16)*(uint32_t)(bend*kick_sweep)*2u);
            if(swept>0x30000000u)swept=0x30000000u;
            int32_t body=osc_sine(s->phase[0]);
            if(home_active) {
                int32_t amount=mulq15(colour<0?-colour:colour,colour<0?8192:14000);
                if(amount) {
                    /* Phase-locked harmonics retain the original pitch/body envelope.
                     * The3rd fades to the2nd before Nyquist during extreme sweeps. */
                    int32_t third=colour>0 && swept<0x15555555u?clamp((int32_t)((0x15555555u-swept)>>12),0,32767):0;
                    int32_t harmonic=third==32767?osc_sine(s->phase[0]*3u):osc_sine(s->phase[0]*2u);
                    if(third>0 && third<32767)harmonic+=mulq15(osc_sine(s->phase[0]*3u)-harmonic,third);
                    int32_t normal=32767-amount/2; /* Peak-bounded phase-locked2nd/3rd mixture. */
                    body=mulq15(body,normal)+mulq15(harmonic,mulq15(amount,normal));
                }
                CPU1_CHECKPOINT(89,i);
            }
            s->phase[0]+=swept;
            int32_t punch_env=s->age<512u?32768-(int32_t)s->age*64:0;
            int32_t punch=p[4] && punch_env && swept<0x1c000000u?mulq15(osc_sine(s->phase[0]*4u),mulq15(p[4]*180,punch_env)):0;
            y=mulq15(body+punch,s->body>>9);
            if(home_active && colour>0)y+=mulq15(y,colour)*KICK_HARD; /* WAVE right also overdrives the body shaper */
            y=clamp(y,-32767,32767);
            y+=(y>>1)-(mulq15(mulq15(y,y),y)>>1); /* 1.5y-0.5y^3: body harmonics that follow the level */
            if(home_active && colour>0)y-=mulq15(y,colour)*KICK_HARD_TRIM>>5; /* loudness trim for the overdrive */
            y+=mulq15(band,mulq15(s->noise>>9,kick_click));
            s->sweep=dd_decay(s->sweep,sweep_fall);
        } else if(kind==DD_SNARE) {
            uint32_t swept=inc+((inc>>16)*(uint32_t)(s->sweep>>16)*p[5]>>1);
            int32_t body=(osc_sine(s->phase[0])*3+osc_sine(s->phase[1])*2)/5;
            s->phase[0]+=swept;
            int32_t ratio=377+(home_active?(colour*93)>>15:0);s->phase[1]+=(swept>>8)*(uint32_t)ratio;
            y=mulq15(mulq15(body,s->body>>9),(127-p[2])*180);
            y+=mulq15(mulq15(band,s->noise>>9),snare_noise);
            s->sweep=dd_decay(s->sweep,sweep_fall);
        } else if(kind==DD_CLAP) {
            if(s->age<=s->burst_end && s->age==s->phase[0])MINI_FAR(dd_clap_burst)(s);
            int32_t env=(s->body>>9)+((s->noise>>10)*p[5]>>7);
            y=(mulq15(band,env)*clap_trim)>>13;
        } else {
            int32_t a=osc_sine(s->phase[0]),b=osc_sine(s->phase[1]),c=osc_sine(s->phase[2]),d=osc_sine(s->phase[3]),e=osc_sine(s->phase[4]),g=osc_sine(s->phase[5]);
            for(uint32_t k=0;k<6;k++) {
                uint32_t step=hat.inc[k];if(home_active && (k&1u))step+=(uint32_t)((int32_t)(step>>17)*colour);
                /* Noise on the phase (opposite on alternate oscillators) widens each
                 * partial into a narrow band: a denser, less organ-like metal. */
                s->phase[k]+=step+((uint32_t)(k&1u?-noise:noise)<<HAT_SHIMMER);
            }
            /* Nine ring products in four multiplies: ab ac ae bd bg cd ce dg eg. */
            int32_t de=(d+e)>>2,metal=mulq15(a,(b+c+e)>>2)+mulq15(b,(d+g)>>2)+mulq15(c,de)+mulq15(g,de);
            /* s->noise is the stick click: a 3 ms burst of the same filtered noise. */
            int32_t x=mulq15(metal,hat.metal)+mulq15(noise,hat.noise+(s->noise>>11));
            /* 12 dB/oct state-variable high-pass; lp/hp hold its low and band states.
             * A soft hit leans on the band output, which is darker. */
            s->lp+=(s->hp*low)>>12;
            int32_t top=x-s->lp-((s->hp*HAT_DAMP)>>12);
            s->hp+=(top*low)>>12;
            y=top+(((s->hp-top)*hat.dark)>>8);
            /* The attack ramp shapes the new hit only; the choked tail (spacing) fades beside it. */
            y=mulq15(clamp(y,-32767,32767),mulq15(s->body>>9,s->attack)+(int32_t)(s->spacing>>9));
            s->spacing=s->spacing>HAT_CHOKE?s->spacing-HAT_CHOKE:0;
        }
        if(kind==DD_KICK) {
            /* Q24 coefficient, split into two bounded32-bit products. The
             * default4864 is exactly the original19/65536 decay. Fractional
             * precision keeps normal ENV's long values distinct. */
            if(!attack_hold && s->body>0)s->body-=(((s->body>>8)*(body_fall>>8))>>8)+(((s->body>>16)*(body_fall&255))>>8)+1;
        } else if(kind==DD_HAT)s->body=dd_decay(s->body,s->body>HAT_KNEE?hat.fast:body_fall); /* fast first stage, then DEC */
        else s->body=dd_decay(s->body,body_fall);
        s->noise=dd_decay(s->noise,noise_fall);
        /* 0.7 ms attack and a DC blocker precede the caller's bounded retrigger. */
        if(s->attack<32768)s->attack+=1024; /* 32 exact steps from the hit's zero */
        if(kind!=DD_HAT)y=mulq15(clamp(y,-32767,32767),s->attack);
        y-=s->dc>>16;
        int32_t delivered=clamp(y,-32767,32767);
        /* Extended ENV tails can reach the HP output bound. Preserve the approved
         * default arithmetic; extended tails feed back delivered PCM so
         * clipping cannot accumulate a DC offset during the long sustain. */
        s->dc+=(kind==DD_KICK && body_fall<4864?delivered:y)*dc_fall;
        out[i]=delivered;s->age++;
        CPU1_CHECKPOINT(85,i);
    }
    uint32_t pending=kind==DD_CLAP && s->age<s->pending_end;
    if(!pending && s->body<256 && (kind==DD_KICK || kind==DD_HAT || s->noise<256) && (s->dc>>16)>=-1 && (s->dc>>16)<=1)s->on=0;
}
static MINI_RAM_CODE void dd_run_held(dd_state_t *s,int32_t pitch16,int32_t fine,int32_t *out,uint32_t n,uint32_t attack_hold)
{
    if(s->cache_magic!=DD_CACHE_MAGIC || s->pitch!=pitch16 || s->fine!=fine)MINI_FAR(dd_prepare)(s,pitch16,fine);
    switch(s->kind) {
    case DD_KICK:dd_samples(s,out,n,DD_KICK,attack_hold,0,0,0);break;
    case DD_SNARE:dd_samples(s,out,n,DD_SNARE,0,0,0,0);break;
    case DD_CLAP:dd_samples(s,out,n,DD_CLAP,0,0,0,0);break;
    case DD_HAT:dd_samples(s,out,n,DD_HAT,0,0,0,0);break;
    }
}
static void dd_run_home(dd_state_t *s,int32_t pitch16,int32_t fine,int32_t *out,uint32_t n,uint32_t attack_hold,int32_t colour,int32_t step)
{
    if(!colour && !step){MINI_FAR(dd_run_held)(s,pitch16,fine,out,n,attack_hold);return;}
    if(s->cache_magic!=DD_CACHE_MAGIC || s->pitch!=pitch16 || s->fine!=fine)dd_prepare(s,pitch16,fine);
    switch(s->kind) {
    case DD_KICK:dd_samples(s,out,n,DD_KICK,attack_hold,colour,step,1);break;
    case DD_SNARE:dd_samples(s,out,n,DD_SNARE,0,colour,step,1);break;
    case DD_CLAP:dd_samples(s,out,n,DD_CLAP,0,colour,step,1);break;
    case DD_HAT:dd_samples(s,out,n,DD_HAT,0,colour,step,1);break;
    }
}
static void dd_run(dd_state_t *s,int32_t pitch16,int32_t fine,int32_t *out,uint32_t n)
{MINI_FAR(dd_run_held)(s,pitch16,fine,out,n,0);}
