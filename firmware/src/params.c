/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Parameter descriptors, formatting and the page table. */
static const char *const N_LWAVE[] = {"SIN", "TRI", "SAW", "SQR", "S&H"};
/* LFO TRIG: NOTE restarts it on a fresh phrase, FREE never */
static const char *const N_LTRIG[] = {"NOTE", "FREE"};
/* ENV owns kick decay. Calibrate the nearest normal511.3ms step to the
 * approved522ms source default, then retain Q24 resolution through10seconds.
 * All work is next-hit/cache preparation, never sample-rate division. */
static uint32_t dd_dec_x10(const int16_t *p)
{
    uint32_t time=TIME_MS_X10[(uint32_t)clamp(p[P_DEC],0,127)];
    return time<10u?10u:time;
}
static int32_t dd_kick_env_fall(const int16_t *p)
{return (int32_t)((4864u*5113u)/dd_dec_x10(p));}
/* SNARE/CLAP/HAT: the same calibration, the default DEC step (69/79/55) giving exactly the
 * approved 154/298/55 ms T60, so default hits are unchanged; at most 10 s. */
static uint32_t dd_dec_ms(uint32_t kind,const int16_t *p)
{
    static const uint16_t ms[3]={154,298,55},ref[3]={1490,3077,540}; /* TIME_MS_X10[69], [79], [55] */
    uint32_t k=kind-2u,t=(dd_dec_x10(p)*ms[k]+ref[k]/2u)/ref[k];
    return t>10000u?10000u:t;
}
/* the INSERT's types (fx.c IT_*; append-only: stored). Its three values A B C mean what the type says (ins_desc) */
static const char *const N_ITYPE[] = {"OFF", "SOFT", "HARD", "FOLD", "FUZZ", "CRUSH", "PHASR", "FLANG", "CHOR"};
/* CRUSH BITS (F_CBITS): 3 .. 12.07 bits of a voice's full scale, 14 knob steps a bit (whole bits at 0, 14 .. 126;
 * default 70 = 8). The quantiser step is INS_STEP[k % 14] >> (k / 14), in 1/256 of a 16-bit LSB (2^21 = 8192: 3 bits);
 * INS_RECIP is 2^36 / INS_STEP */
static const uint32_t INS_STEP[14] = {2097152, 1995849, 1899440, 1807688, 1720368, 1637266, 1558178, 1482910, 1411279, 1343107, 1278228, 1216484, 1157722, 1101798};
static const uint16_t INS_RECIP[14] = {32768, 34431, 36179, 38015, 39945, 41972, 44102, 46341, 48693, 51165, 53762, 56490, 59357, 62370};
/* CRUSH RATE (F_CRATE): the held sample's phase step less one, Q16 (65536: every sample), exponential 689 Hz .. 44.1 kHz
 * over the knob. The 16 former whole-sample holds (64 .. 1) keep their step (65536 / hold, rounded up) at knob 0, 9, 14,
 * 21, 30, 36, 42, 51, 57, 64, 72, 78, 85 (11 kHz, the default), 93, 106 and 127 */
static const uint16_t INS_INC[128] = {
    1023, 1057, 1092, 1129, 1166, 1205, 1245, 1287, 1330, 1365, 1420, 1467, 1516, 1566, 1638, 1673,
    1728, 1786, 1845, 1907, 1970, 2047, 2104, 2174, 2246, 2321, 2398, 2478, 2561, 2646, 2730, 2825,
    2919, 3016, 3117, 3221, 3276, 3439, 3553, 3671, 3794, 3920, 4095, 4185, 4325, 4469, 4618, 4771,
    4930, 5094, 5264, 5461, 5620, 5807, 6001, 6201, 6407, 6553, 6841, 7069, 7304, 7547, 7798, 8058,
    8191, 8603, 8890, 9186, 9492, 9808, 10134, 10472, 10922, 11180, 11553, 11937, 12335, 12745, 13107, 13608,
    14061, 14529, 15013, 15513, 16029, 16383, 17114, 17684, 18273, 18881, 19510, 20159, 20830, 21845, 22240, 22981,
    23746, 24536, 25353, 26197, 27069, 27970, 28901, 29863, 30858, 31885, 32767, 34043, 35176, 36347, 37557, 38808,
    40100, 41435, 42814, 44239, 45712, 47234, 48806, 50431, 52110, 53844, 55637, 57489, 59403, 61380, 63424, 65535
};
static const char *const N_AMODE[] = {"OFF", "UP", "DN", "UPDN", "RND", "ORD",   /* (append-only: seq.c AM_*) */
                                       "REPEAT", "DNUP", "UP+8", "CONV", "DIVG", "PINKY", "THUMB", "WALK", "CHORD"};
static const char *const N_DIV[] = {"1/4", "1/8", "1/16", "1/32", "8T", "16T"};
static const char *const N_DLY[] = {"1/4", "1/8", "1/16", "1/32", "8T", "16T", "1/8D", "1/16D", "1/4D"};   /* core.h dly_units
                                                                          * (2.6: 1/4D, after Felucca 1.5.1) */
static const char *const N_ONOFF[] = {"OFF", "ON"};
static const char *const N_VOICE[] = {"POLY", "MONO", "LEG", "UNI"};   /* V_POLY .. V_UNISON */
static const char *const N_ALLOC[] = {"ROT", "REUSE"};
static const char *const N_ORDER[] = {"UP", "DOWN", "OSC", "RND", "RND REP", "ORDER"};
static const char *const N_CLICK[] = {"OFF", "ON"};
static const char *const N_NOTE[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const N_ROLL[] = {"OFF", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};   /* GLOBAL2 RATE in DIV (minimal_seq.c mini_repeat) */
static const char *const N_RPT[] = {"OFF", "DIV", "FREE"};   /* GLOBAL2 RPT */
/* GLOBAL2 RPT mode and the two remembered RATEs. ms.repeat_mode: bits 0-1 mode (0 OFF, 2 DIV, 3 FREE; 1, the
 * former FREE flag, reads OFF), bits 2-4 the DIV rate 1..6 (0: 1/16). ms.repeat_rate: the FREE rate 1..100 (0: 6 Hz).
 * song.g[G_ROLL] holds the active mode's rate (0 while OFF), so RATE p-locks reuse G_ROLL. */
enum { MINI_RPT_OFF, MINI_RPT_DIV, MINI_RPT_FREE };
#define MINI_RPT_DIV_DEFAULT 4u    /* 1/16 */
#define MINI_RPT_FREE_DEFAULT 60u  /* 5.9 Hz */
static uint32_t mini_repeat_mode(void) { uint32_t m = (control_all_rpt ? control_all_rpt - 1u : ms.repeat_mode) & 3u; return m == 2u ? MINI_RPT_DIV : m == 3u ? MINI_RPT_FREE : MINI_RPT_OFF; }
static uint32_t mini_repeat_div_rate(void) { uint32_t r = (ms.repeat_mode >> 2) & 7u; return r >= 1u && r <= 6u ? r : MINI_RPT_DIV_DEFAULT; }
static uint32_t mini_repeat_free_rate(void) { return ms.repeat_rate >= 1u && ms.repeat_rate <= 100u ? ms.repeat_rate : MINI_RPT_FREE_DEFAULT; }
static uint32_t mini_repeat_mode_rate(uint32_t mode) { return mode == MINI_RPT_DIV ? mini_repeat_div_rate() : mode == MINI_RPT_FREE ? mini_repeat_free_rate() : 0u; }
/* Remember a rate as its mode's own (DIV 1..6 / FREE 1..100). */
static void mini_repeat_keep(uint32_t mode, int32_t rate)
{
    if (mode == MINI_RPT_DIV) ms.repeat_mode = (uint8_t)((ms.repeat_mode & ~0x1Cu) | ((uint32_t)clamp(rate, 1, 6) << 2));
    else if (mode == MINI_RPT_FREE) ms.repeat_rate = (uint8_t)clamp(rate, 1, 100);
}
/* GLOBAL2 RATE in FREE: 1..100 = 1..20 Hz (minimal_seq.c mini_repeat). */
static const uint16_t MINI_REPEAT_HZ100[100] = {
    100,103,106,110,113,116,120,124,127,131,135,139,144,148,153,157,162,167,172,178,183,189,195,201,207,213,220,226,233,240,
    248,256,263,271,280,288,297,306,316,325,335,346,356,367,379,390,402,415,427,440,454,468,482,497,512,528,544,561,578,596,
    614,633,653,673,694,715,737,759,783,807,832,857,883,911,939,967,997,1028,1059,1092,1125,1160,1196,1232,1270,1309,1350,1391,1434,1478,
    1523,1570,1618,1668,1719,1772,1826,1883,1940,2000};   /* round(100 * 20^((v-1)/99)): 1..20 Hz, 60 % of the travel in 2..12 Hz */
static uint32_t mini_repeat_hz100(uint32_t v) { return MINI_REPEAT_HZ100[(v < 1u ? 1u : v > 100u ? 100u : v) - 1u]; }
#define PD(l, f, mn, mx, df) {l, f, mn, mx, df, 0, 0}
#define PE(l, n, df) {l, F_ENUM, 0, (int16_t)(sizeof(n) / sizeof(n[0]) - 1), df, n, 0}

static const char *const N_ENDPOINT_WAVES[]={"PRESET","REED","HOLLOW","ODD","FORMANT","SAW","PULSE","BUZZ","VOWEL","SOFTSAW","COMB","BELL","METAL","CHORD","SOFTRAMP","ODDGLASS","DENT","HOLLOW2","REED2","ODDREED","CLANG","RAMP","BRASS","EDGE","SINE","QUINT","EVENARCH","ODDCOMB","TRIAD","NASAL","AEIO","OOVOICE","FIFTHORN","WOODY","GLASSPIN","HARPWIRE","HARDPIPE","DARKBRAS","SPLITRED","BRUSHPIP","REZON","DOUBLEV","THROAT","SILKRING","CHIMETOP","BONE","CAVITY","TONGUE","BRIDGE","HONEY","COMET","SERRATE","PRONGS","ORGANUM","PRISM2","PAPERY","HIVE","AIRKEY","BRAID","SPARK","RIPPLE","GONGH","FARFORM","TUBEFAN","SEASHELL","TRI","SQUARE","CLEANSAW","BOW","TRUMPET","WARM","WARM2","GLASS","GLASS2","FMHOLLOW","FMICE"};
_Static_assert(NELEM(N_ENDPOINT_WAVES)==WT_BASE_WAVES+1u,"endpoint catalogue covers every shape");
static const param_desc_t TP[P_COUNT] = {
    [P_ANALOG] = PD("ANALOG", F_PCT, 0, 127, 0),
    [P_WAVE_A] = PE("WAVE A",N_ENDPOINT_WAVES,0),
    [P_WAVE_B] = PE("WAVE B",N_ENDPOINT_WAVES,0),
    [P_AON] = PD("AENV", F_ONOFF, 0, 1, 0),
    [P_FATK] = PD("ATK", F_TIME, 0, 127, 0),
    [P_FDEC] = PD("DEC", F_TIME, 0, 127, 55),
    [P_FCUT] = PD("CUT", F_CUTOFF, 0, 127, 127),   /* the sound's own low-pass, apart from the track TONE */
    [P_MOVE_RATE] = PD("MOVE RATE", F_PCT, 0, 127, 64),
    [P_MOVE_DEPTH] = PD("MOVE DEPTH", F_PCT, 0, 127, 0),
    [P_LEVEL] = PD("LVL", F_DB, 0, 127, 104),
    [P_ATK] = PD("ATK", F_TIME, 0, 127, 10),
    [P_DEC] = PD("DEC", F_TIME, 0, 127, 70),
    [P_SUS] = PD("SUS", F_PCT, 0, 127, 90),
    [P_REL] = PD("REL", F_TIME, 0, 127, 60),
    [P_ED_FLT] = PD("AMT", F_BIPCT, -64, 63, 0),   /* ENV 2/2: the filter envelope moves CUT up or down */
    [P_ED_PIT] = PD("PIT", F_BIPCT, -64, 63, 0),
    [P_ED_FX] = PD("TRIM", F_INT, -64, 63, 0),   /* the sound's level trim, 1/2 dB (presets set it) */
    [P_LRATE] = PD("RATE", F_LFOHZ, 0, 127, 60),
    [P_LWAVE] = PE("WAVE", N_LWAVE, 0),
    [P_LD_PIT] = PD("PIT", F_BIPCT, -64, 63, 0),
    [P_LD_FLT] = PD("FLT", F_BIPCT, -64, 63, 0),
    [P_LD_SHP] = PD("SHP", F_BIPCT, -64, 63, 0),
    [P_LD_AMP] = PD("AMP", F_PCT, 0, 127, 0),
    [P_AMODE] = PE("MODE", N_AMODE, 0),
    [P_ARATE] = PE("RATE", N_DIV, 2),
    [P_AOCT] = PD("OCT", F_INT, 1, 4, 1),
    [P_AGATE] = PD("GATE", F_PCT, 1, 127, 64),
    [P_AORDER] = PE("DIR", N_ORDER, 0),
    [P_TRANS] = PD("TRN", F_SEMI, -24, 24, 0),
    [P_DIST] = PD("DRIVE", F_PCT, 0, 127, 0),
    [P_CHOR] = PD("CHO", F_PCT, 0, 127, 0),
    [P_DLY] = PD("DLY", F_PCT, 0, 127, 0),
    [P_REV] = PD("REV", F_PCT, 0, 127, 0),
    [P_VOICE] = PE("VCE", N_VOICE, 0),
    [P_GLIDE] = PD("GLD", F_TIME, 0, 127, 0),
    [P_PRIO] = PD("DUCK", F_FOLLOW, -127, 0, 0), /* FLT2 K4: how much the track follows the kick SIDE dip, stored follow - 127
                                                * (0: full) */
    [P_ALLOC] = PE("ALLOC", N_ALLOC, 0),
    [P_PAN] = PD("PAN", F_BIPCT, -64, 63, 0),
    [P_MUTE] = PE("MUTE", N_ONOFF, 0),
    [P_TFLT] = PD("TONE", F_INT, -64, 0, 0),
    /* 2.6, after Felucca 1.5 / 1.4. The INSERT (fx.c track_insert): TYPE OFF = as before. A B C as the editor
     * protocol names them; the device shows the type's own labels (ins_desc) */
    [P_ITYPE] = PE("INSRT", N_ITYPE, 0),
    [P_IA] = PD("INS A", F_PCT, 0, 127, 70),      /* CRUSH defaults: 8 BITS, 11 kHz, LPF 7.6 kHz (audible grit; */
    [P_IB] = PD("INS B", F_PCT, 0, 127, 85),      /* 9 BITS and LPF 3.5 kHz before: mostly a darker tone) */
    [P_IC] = PD("INS C", F_PCT, 0, 127, 112),
    [P_IMIX] = PD("MIX", F_PCT, 0, 127, 127),
    [P_LTRIG] = PE("TRIG", N_LTRIG, 0),
};
/* a preset's extra parameters (preset_t.x) into p, each clamped to its range */
static void preset_extras(int16_t *p, const preset_t *pr)
{
    uint32_t i;
    for (i = 0; i + 1u < NELEM(pr->x); i += 2u) {
        int32_t id = pr->x[i] - 1;
        if (id >= 0 && (id < P_E0 || id == P_ANALOG))
            p[id] = (int16_t)clamp(pr->x[i + 1u], TP[id].min, TP[id].max);
    }
}


static const param_desc_t GP[G_COUNT] = {
    [G_BPM] = PD("BPM", F_BPM, 40, 240, 90),
    [G_SWING] = PD("SWING", F_SWING, 0, 100, 0),
    [G_CLOCK] = PE("METRO", N_CLICK, 0),            /* metronome on / off (minimal_metronome.c); id kept */
    [G_DTIME] = {"TIME", F_DELAY, 0, DLY_TIME_COUNT - 1, 1, N_DLY, 0},
    [G_DFDBK] = PD("FDBK", F_PCT, 0, 120, 60),
    [G_DCOLOR] = PD("COLR", F_PCT, 0, 127, 70),
    [G_DMIX] = PD("MIX", F_PCT, 0, 127, 90),
    [G_RSIZE] = PD("SIZE", F_PCT, 0, 127, 90),
    [G_RVOL] = PD("VOL", F_PCT, 0, 127, 127),
    [G_RDAMP] = PD("DAMP", F_PCT, 0, 127, 60),
    [G_CRATE] = PD("CRT", F_LFOHZ, 0, 127, 40),
    [G_CDEPTH] = PD("CDP", F_PCT, 0, 127, 60),
    [G_DRLVL] = PD("METRO", F_PCT, 0, 127, 0),     /* metronome level (the old drum-bus id; one knob with G_CLOCK) */
    [G_FILT] = PD("TONE", F_FILT, -64, 63, 0),   /* REVERB TONE: left low-pass, right high-pass */
    [G_ROLL] = PD("RATE", F_INT, 0, 100, 0),   /* the active RPT mode's RATE: DIV 1..6 (N_ROLL), FREE 1..100 (F_RPTHZ); minimal_ui.c mini_param */
};

static const param_desc_t MOD_DESC[MOD_COUNT] = {
    PD("RATE", F_LFOHZ, 0, 127, 82), PD("DEPTH", F_PCT, 0, 127, 0),
    PD("RATE", F_LFOHZ, 0, 127, 90), PD("DEPTH", F_PCT, 0, 127, 0),
    PD("RATE", F_LFOHZ, 0, 127, 60), PD("DEPTH", F_PCT, 0, 127, 0),
};




/* the INSERT's A B C as CRUSH means them (TP's ranges and defaults): BITS RATE LPF; any other type TP's own */
#define PU(l, f, df, n, u) {l, f, 0, 127, df, n, u}
static const param_desc_t INS_DESC[3] = {
    PU("BITS", F_CBITS, 70, 0, 0), PU("RATE", F_CRATE, 85, 0, 0), PU("LPF", F_CUTOFF, 112, 0, 0),
};
#undef PU
static const param_desc_t *ins_desc(int32_t type, uint32_t k)
{
    return type == IT_CRUSH ? &INS_DESC[k % 3u] : &TP[P_IA + k];
}
static const param_desc_t *track_desc(const track_t *t, uint32_t id)
{
    if (id >= P_IA && id <= P_IC)                     /* the INSERT's values as its TYPE names them */
        return ins_desc(t->p[P_ITYPE], id - P_IA);
    if (id >= P_E0 && id <= P_E7) {                   /* the engine asked for (t->engine follows after a fade) */
        const engine_t *e = ENGINES[t->eng_req % NENGINES];
        const param_desc_t *d = e->desc ? e->desc(t, id - P_E0) : 0;   /* a mode-dependent label / names */
        return d ? d : &e->edit[id - P_E0];
    }
    return &TP[id];
}

/* a knob turned `steps` on an F_INT with a 0-terminated name list (ENV SYNC's note values, the INSERT's BITS and
 * RATE): a name a detent, landing on the first value that shows it (2.6, as Felucca 1.5's ENV SYNC) */
static int32_t names_turn(const param_desc_t *d, int32_t v, int32_t steps)
{
    int32_t n = 0, range = d->max - d->min + 1, k;
    while (d->names[n])
        n++;
    k = clamp((clamp(v, d->min, d->max) - d->min) * n / range + steps, 0, n - 1);
    return d->min + (k * range + n - 1) / n;
}

/* value string (<= 5 chars) and unit for a parameter value */
static void param_format(const param_desc_t *d, int32_t v, char *val, const char **unit)
{
    *unit = "";
    switch (d->fmt) {
    case F_REV:                                       /* FWD, REV n %, REV */
        v=clamp(v,0,127);if(!v){str_cpy(val,"FWD",8);*unit="";}else if(v==127){str_cpy(val,"REV",8);*unit="";}else{fmt_int(val,(v*100+63)/127);*unit="%";}break;
    case F_SIDECHAIN:
        fmt_int(val,(-clamp(v,-127,0)*100+63)/127);*unit="%";break;
    case F_FOLLOW:
        fmt_int(val,((clamp(v,-127,0)+127)*100+63)/127);*unit="%";break;
    case F_RPTHZ:
        if (v <= 0) { str_cpy(val, "OFF", 6); break; }
        fmt_fix(val, (int32_t)((mini_repeat_hz100((uint32_t)v) + 5u) / 10u), 1);
        *unit = "HZ";
        break;
    case F_DRIFT:
        fmt_int(val,((clamp(v,64,127)-64)*100+31)/63);*unit="%";break;
    case F_PCT:                                       /* of the range: 0 .. 100 % */
        fmt_int(val, d->max > 0 ? (v * 100 + d->max / 2) / d->max : v);
        *unit = "%";
        break;
    case F_SWING:                                     /* 0 straight .. 100 the most (2.5: it showed MPC's 50..75 %,
                                                       * the share of a step pair the first one gets: confusing) */
        fmt_int(val, clamp(v, 0, 100));
        break;
    case F_FILT:                                      /* LP 1..100 % closed, HP 1..100 % */
        if (!v) {
            str_cpy(val, "OFF", 6);
        } else {
            str_cpy(val, v < 0 ? "LP" : "HP", 6);
            fmt_int(val + 2, v < 0 ? (-v * 100 + 32) / 64 : (v * 100 + 31) / 63);
            *unit = "%";
        }
        break;
    case F_BIPCT:
        fmt_int(val, v * 100 / 64);
        if (v > 0) {
            char t[8];
            fmt_int(t, v * 100 / 64);
            val[0] = '+';
            str_cpy(val + 1, t, 6);
        }
        *unit = "%";
        break;
    case F_DTIME: case F_DSHORT: case F_DHAT: case F_DWIDTH:
        fmt_int(val,(int32_t)(d->fmt==F_DTIME?dd_time(v):d->fmt==F_DSHORT?dd_short(v):d->fmt==F_DWIDTH?2u+(uint32_t)v/5u:5u+(uint32_t)(v*v)/32u));
        *unit="ms";break;
    case F_GLIDE:
        if (!v) { str_cpy(val, "OFF", 6); break; }
        /* fall through */
    case F_DATK:
    case F_TIME: {
        uint32_t ms10 = TIME_MS_X10[(d->fmt == F_DATK ? (v * 115) >> 8 : d->fmt == F_GLIDE ? 32 + v * 72 / 127 : v) & 127];
        if (ms10 < 100u) {
            fmt_fix(val, (int32_t)ms10, 1);
            *unit = "ms";
        } else if (ms10 < 10000u) {
            fmt_int(val, (int32_t)((ms10 + 5u) / 10u));
            *unit = "ms";
        } else {
            fmt_fix(val, (int32_t)(ms10 / 100u), 2);
            if (ms10 >= 100000u)
                fmt_fix(val, (int32_t)(ms10 / 1000u), 1);
            *unit = "s";
        }
        break;
    }
    case F_LFOHZ: {
        uint32_t h = LFO_HZ_X100[v & 127];
        if (h < 1000u)
            fmt_fix(val, (int32_t)h, 2);
        else
            fmt_fix(val, (int32_t)(h / 10u), 1);
        *unit = "Hz";
        break;
    }
    case F_CUTOFF: {
        uint32_t h = CUTOFF_HZ[v & 127];
        if (h < 1000u) {
            fmt_int(val, (int32_t)h);
            *unit = "Hz";
        } else if (h < 10000u) {
            fmt_fix(val, (int32_t)(h / 100u), 1);
            *unit = "kHz";
        } else {
            fmt_int(val, (int32_t)((h + 500u) / 1000u));   /* "12 kHz": "12.5" would leave no room for the unit */
            *unit = "kHz";
        }
        break;
    }
    case F_CBITS:                                     /* the nearest whole number of bits */
        fmt_int(val, (clamp(v, 0, 127) + 7) / 14 + 3);
        break;
    case F_CRATE: {
        uint32_t h = ((INS_INC[clamp(v, 0, 127)] + 1u) * (uint32_t)(FS / 4) + 8192u) >> 14;
        if (h < 1000u) {
            fmt_int(val, (int32_t)h);
            *unit = "Hz";
        } else if (h < 10000u) {
            fmt_fix(val, (int32_t)(h / 100u), 1);
            *unit = "kHz";
        } else {
            fmt_int(val, (int32_t)((h + 500u) / 1000u));
            *unit = "kHz";
        }
        break;
    }
    case F_DB:
        if (v <= 0) {
            str_cpy(val, "OFF", 6);
        } else if (LEVEL_DB_X10[v] > -100) {
            fmt_fix(val, LEVEL_DB_X10[v], 1);
            *unit = "dB";
        } else {
            fmt_int(val, (LEVEL_DB_X10[v] - 5) / 10);   /* "-12 dB": five characters leave no room for the unit */
            *unit = "dB";
        }
        break;
    case F_SEMI:
        fmt_int(val, v);
        if (v > 0) {
            char t[8];
            fmt_int(t, v);
            val[0] = '+';
            str_cpy(val + 1, t, 6);
        }
        *unit = "st";
        break;
    case F_DELAY:
        v = clamp(v, d->min, d->max);
        if (v < NDIV_DLY) { str_cpy(val, N_DLY[v], 6); *unit = "BPM"; }
        else { fmt_int(val, dly_free_ms((uint32_t)v)); *unit = "ms"; }
        break;
    case F_ENUM:
        str_cpy(val, d->names[v < d->min ? d->min : v > d->max ? d->max : v], 6);
        if (d->unit)
            *unit = d->unit;
        break;
    case F_BPM:
        fmt_int(val, v);
        *unit = "BPM";
        break;
    case F_NOTE:
        str_cpy(val, N_NOTE[v % 12], 6);
        break;
    case F_ONOFF:
        str_cpy(val, N_ONOFF[v ? 1 : 0], 6);
        break;
    case F_STEPS:
        fmt_int(val, v);
        *unit = "STEP";
        break;
    default:
        if (d->names) {                               /* F_INT with a 0-terminated name list: the range */
            uint32_t k = 0;                           /* split evenly over the names (engine desc hooks) */
            while (d->names[k])
                k++;
            str_cpy(val, d->names[(uint32_t)(clamp(v, d->min, d->max) - d->min) * k / (uint32_t)(d->max - d->min + 1)], 6);
        } else {
            fmt_int(val, v);
        }
        if (d->unit)
            *unit = d->unit;
        break;
    }
}

