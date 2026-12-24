/* SPDX-License-Identifier: GPL-3.0-only */
static void mini_init_mode(int startup)
{
    uint32_t i, k;
    voice_steal_policy=VOICE_STEAL_SHARED;
    mini_record_epoch++;mini_record_clock_latch=0;mini_record_skip_reset();
    memset((void *)&grand_diag,0,sizeof grand_diag);
    memset(&a_parallel,0,sizeof a_parallel);
    memset(a_voice_ids,0,sizeof a_voice_ids);
    memset(wt_drift_states,0,sizeof wt_drift_states);
    memset(voice_xp_growth,0,sizeof voice_xp_growth);
    memset(stq,0,sizeof stq);voice_shared_claim_hint=voice_shared_delivery=0;
    memset(voice_global_fifo,0,sizeof voice_global_fifo);memset(voice_drop_value,0,sizeof voice_drop_value);
    memset(voice_drop_left,0,sizeof voice_drop_left);
    memset(&a_voice_empty,0,sizeof a_voice_empty);a_voice_empty.slot=255u;
    a_ram_sine_init();
    key_pending = key_pending_record = 0;
    memset(mini_lock_active, 0, sizeof mini_lock_active);
    memset(mini_scope_samples, 0, sizeof mini_scope_samples);
    memset((void *)mini_scope_head, 0, sizeof mini_scope_head);
    memset(mini_scope_filter, 0, sizeof mini_scope_filter);
    memset(mini_scope_count, 0, sizeof mini_scope_count);
    memset(&mini_master_scope, 0, sizeof mini_master_scope);
    mini_master_scope_open = 0;
    mini_master_reset();
    kick_sidechain_reset();
    memset(trk,0,sizeof trk);memset(voice_requests,0,sizeof voice_requests);
    int loaded = ms.magic == MINI_MAGIC;
    if (!loaded) {
        memset(&ms, 0, sizeof ms);
        ms.magic = MINI_MAGIC;
        ms.quantise = 1;
        ms.velocity_sensitivity = MINI_VEL_NEW_PROJECT; /* VEL ON 50 %; PUNCH FX VELOCITY OFF */
        ms.punch_velocity = 1;
        ms.play_colour = 1;   /* PLAY COLOUR GREEN in a new or reset song */
        ms.master_attack = 10; ms.master_release = 100; ms.master_threshold = 12;
        ms.tone_mode = 1; /* New/reset songs use the complete-track DJ filter. HOME always uses this contract. */
        memset(ms.track_probability,100,sizeof ms.track_probability);
        ms.seq_mode = 1;
        ms.preset_order = 1; /* PRESET ORDER defaults to SHUFFLE; saved stores keep their choice. */
        ms.seq_section_mode = 2;
        ms.drum_track = NTRK;
        for (i = 0; i < NTRK; i++) ms.track_quantise[i] = 1;
        memset(mini_timing, 0, sizeof mini_timing);
        for (i = 0; i < MINI_SECTIONS; i++) ms.bars[i] = 1;
        ms.enabled[0] = 1;
    }
    ms.mute_scope=ms.mute_scope==1u;
    for(i=0;i<NTRK;i++)if(ms.track_probability[i]>100u)ms.track_probability[i]=100u;
    ms.count_in = ms.count_in == 1u;
    if (ms.repeat_rate > 100u) ms.master_compression = 0;   /* REPEAT reuses the retired COMP amount byte. */
    if (ms.master_threshold > 36u) ms.master_threshold = 12;
    if (ms.master_ratio > 8u) ms.master_ratio = 0;
    if (ms.master_makeup > 24u) ms.master_makeup = 24;
    ms.comp_knob = ms.comp_knob == 1u;
    ms.eq_high = 0;   /* Retired TONE EQ byte. */
    if (ms.play_colour > 2u) ms.play_colour = 1; ms.fx_note_names = ms.fx_note_names == 1u;   /* DISPLAY 2 */
    ms.vel_scope = ms.vel_scope == 1u; ms.rec_locks_off = ms.rec_locks_off == 1u;   /* Settings VEL scope, RECORD P-LOCKS */
    for (i = 0; i < NTRK; i++) if (ms.track_vel[i] && mini_vel_level((uint8_t)(ms.track_vel[i] - 1u)) > 100u) ms.track_vel[i] = 0;
    ms.preset_order = ms.preset_order == 1u;
    ms.delay_glide = ms.delay_glide == 1u;
    if (ms.master_attack < 1u || ms.master_attack > 100u) ms.master_attack = 10;
    if (ms.master_release < 30u || ms.master_release > 1000u) ms.master_release = 100;
    mini_order_validate();
    if (ms.quantise < 0 || ms.quantise > 199) ms.quantise = 1;
    if (ms.colour_scheme < 1u || ms.colour_scheme > NELEM(MINI_COLOUR_SCHEMES)) ms.colour_scheme = 1;
    mini_colour_validate();
    mini_colour_sync();
    mini_draw_page = MP_COUNT;
    mini_track_invalid = mini_position_invalid = mini_settings_frame_invalid = 1;
    ms.shuffle_scope = ms.shuffle_scope == 1u;
    for (i = 0; i < NTRK; i++) ms.track_shuffle[i] = (int16_t)clamp(ms.track_shuffle[i], 0, 100);
    if (ms.knob_sensitivity < 1u || ms.knob_sensitivity > 5u) ms.knob_sensitivity = 1;
    if (ms.button_brightness < 1u || ms.button_brightness > 11u) ms.button_brightness = 5;
    if (ms.rec_brightness < 1u || ms.rec_brightness > 11u) ms.rec_brightness = ms.button_brightness;
    if (ms.play_glow < 1u || ms.play_glow > 2u) ms.play_glow = 2;
    if (ms.spare_startup > 2u) ms.spare_startup = 0;   /* BETA KIT SEQ: 0 OFF, 1 LANES, 2 SHARED (minimal_song.h union) */
    if (ms.vel_curve != MINI_VEL_CURVE_LIGHT && ms.vel_curve != MINI_VEL_CURVE_HEAVY) ms.vel_curve = 0;   /* NORMAL; old saves too */
    if (mini_vel_level(ms.velocity_sensitivity) > 100u) ms.velocity_sensitivity = 0;
    ms.fx_send_post = ms.fx_send_post == 1u;
    ms.tone_mode=1; /* Retired Engine/low-pass choice cannot disable HOME DJ Tone. */
    if(ms.section_change<MINI_CHANGE_INSTANT || ms.section_change>MINI_CHANGE_SECTION)ms.section_change=MINI_CHANGE_SECTION;
    ms.play_mode=ms.play_mode==1u;
    ms.spare_quantise_scope=ms.spare_quantise_scope==1u;if(ms.spare_jump>100u)ms.spare_jump=0;   /* PROB scope, GLOBAL PROB (the unions in minimal_song.h; these names for tests/minimal_cpu_sequence_test.py) */
    mini_cancel_section_request();
    if (ms.punch_velocity < 1u || ms.punch_velocity > 2u) ms.punch_velocity = 1u;
    mini_touch_settings();
    if (ms.drum_track > NTRK) ms.drum_track = NTRK;
    for (i=0;i<NTRK;i++) {
        if(ms.startup_category[i]>MINI_CATEGORIES)ms.startup_category[i]=0;
        if(!ms.startup_category[i] || ms.startup_preset[i]>mini_preset_count(ms.startup_category[i]-1u))ms.startup_preset[i]=0;
    }
    if(ms.edit_random_mode>1u)ms.edit_random_mode=0;
    mini_random_pending=mini_random_done=mini_random_overlay=0;
    /* Power-on (mode 2) sounds follow the STARTUP rows only in an empty song; any other song loads as saved. */
    mini_startup_random = startup == 2 && mini_song_empty();
    if (startup && (mini_startup_random || ms.preset_order)) {
        rng_state ^= ms.startup_seed;
        if (!rng_state) rng_state = 0x1234567u;
        if (ms.preset_order) mini_preset_key = rng();
    }
    if (ms.preset_order && !mini_preset_key) mini_preset_key = rng() | 1u; /* a project loaded after a FIXED boot */
    for (i = 0; i < NTRK; i++)
        if (ms.track_quantise[i] < 0 || ms.track_quantise[i] > 199) ms.track_quantise[i] = 1;
    /* RPT reuses the retired length-quantise byte: unknown bits, or 1 (the former FREE flag), load as OFF. */
    if ((ms.repeat_mode & 0xE0u) || ((ms.repeat_mode >> 2) & 7u) > 6u) ms.repeat_mode = 0;
    if ((ms.repeat_mode & 3u) == 1u) ms.repeat_mode &= (uint8_t)~3u;
    ms.record_arp = ms.record_arp == 1u;
    ms.locks_hidden = ms.locks_hidden == 1u;
    ms.seq_mode = 1;
    ms.seq_hold_bars = 1;
    ms.seq_section_mode = 2;
    for (i = 0; i < MINI_SECTIONS; i++) {
        ms.bars[i] = (uint8_t)clamp(ms.bars[i], 1, 16);
        ms.enabled[i] = ms.enabled[i] != 0;
        uint32_t mask = (1u << ms.bars[i]) - 1u;
        if ((ms.bar_off[i] & mask) == mask) ms.bar_off[i] &= (uint16_t)~1u;
        if (ms.seq_mode) mini_trim_section_bars(i);
    }
    song.g[G_RVOL]=loaded?(int16_t)clamp(ms.reverb_volume,0,127):GP[G_RVOL].def;
    for (i = 0; i < G_RVOL; i++) song.g[i] = loaded ? (int16_t)clamp(ms.global[i], GP[i].min, GP[i].max) : GP[i].def;
    song.g[G_ROLL] = (int16_t)mini_repeat_mode_rate(mini_repeat_mode());   /* the stale legacy global slot is ignored */
    song.g[G_BPM] = (int16_t)clamp(song.g[G_BPM], 20, 300);
    memset(&click, 0, sizeof click);
    mini_count_in = mini_count_rec = 0;
    song.g[G_CLOCK] = song.g[G_CLOCK] != 0;
    for (k = 0; k < NTRK; k++) {
        track_t *t = &trk[k];
        voice_requests[k]=0;voice_quota_count[k]=0;voice_fifo_order[k]=0;voice_reserved[k]=0;mini_voice_history[k][0]=mini_voice_history[k][1]=0;
        track_defaults(t);
        /* Restore saved track controls without a factory recall. */
        if(loaded)t->eng_req=ms.engine[k]<NENGINES?ms.engine[k]:TRK_DEF[k][0];
        else set_engine_of(t,TRK_DEF[k][0]);
        if (loaded) {
            for (i = 0; i < P_COUNT; i++) {
                const param_desc_t *d = (i >= P_E0 && i<=P_E7) ? (dd_selected(t->eng_req,(uint32_t)clamp(ms.param[k][P_E7],0,ENGINES[t->eng_req]->edit[7].max)) ? additive_desc_for(t->eng_req,(uint32_t)ms.param[k][P_E7],i-P_E0) : &ENGINES[t->eng_req]->edit[i-P_E0]) : &TP[i];
                const param_desc_t *source=dd_source_desc(t->eng_req,(uint32_t)ms.param[k][P_E7],i);if(source)d=source;
                int32_t raw=ms.param[k][i];if(i==P_E5 && t->eng_req!=ENGI_DRUM)raw=wt_drift_value(raw);
                t->p[i] = (int16_t)clamp(raw, d->min, d->max);
                if(i==P_ANALOG && (t->eng_req==ENGI_DRUM || wt_sidechain_sound(t->eng_req,(uint32_t)ms.param[k][P_E7])))t->p[i]=(int16_t)clamp(raw,-127,127); /* KICK SIDECHAIN or other drums' ANALOG; retained through selector locks. */
            }
            /* Removed bank ordinals have one explicit safe fallback. Notes,
             * expression, effects and all unrelated project data survive. */
            t->preset = ms.preset[k]<a_preset_count(t->eng_req)?ms.preset[k]:0;
            if(ms.param[k][P_E7]<0 || ms.param[k][P_E7]>ENGINES[t->eng_req]->edit[7].max)t->p[P_E7]=0;
            if(mini_preset_retired(t->eng_req,t->preset)){t->preset=MINI_BASIC_SINE;t->p[P_E7]=(int16_t)mini_preset_def(8u,MINI_BASIC_SINE)->e[7];}   /* a retired preset plays SINE */

        } else apply_preset_selected(t, mini_preset_fixed_at(t->eng_req,TRK_DEF[k][1])); /* factory sounds ignore PRESET ORDER */
        for (i = 0; i < MOD_COUNT; i++)
            if(loaded) t->mod[i]=(int16_t)clamp(ms.mod[k][i],0,127);
        if (mini_startup_random) {
            /* ALGORITHM RANDOM: a random one; PRESET RANDOM: a random preset of it; otherwise exactly that preset. */
            uint32_t category=ms.startup_category[k],browse=category?category-1u:rng()%MINI_CATEGORIES;
            mini_set_category(t, browse);   /* a category; its presets may play on other engines */
            apply_preset_selected(t, category && ms.startup_preset[k] ? mini_preset_fixed_at(browse,ms.startup_preset[k]-1u)
                                                                      : mini_preset_at(browse,rng() % mini_preset_count(browse)));
        }
        t->engine = t->eng_req;
        t->xf_on = t->xf = t->pold = 0;
        mini_octave[k] = loaded ? (int8_t)clamp(ms.octave[k], -3, 3) : 0;
    }
    song.sel = loaded && ms.selected < NTRK ? ms.selected : 0;
    song.octave = mini_octave[song.sel];
    mini_section = loaded && ms.section < MINI_SECTIONS ? ms.section : 0;
    if (!ms.enabled[mini_section]) {
        for (i = 0; i < MINI_SECTIONS && !ms.enabled[ms.section_order[i]]; i++);
        if (i == MINI_SECTIONS) ms.enabled[mini_section] = 1;
        else mini_section = ms.section_order[i];
    }
    mini_instruments_init();
    mini_apply_mutes();
    mini_bar = (uint8_t)mini_first_bar(mini_section);
    mini_step = 0;
    mini_edit_section = mini_section;
    song.master_q12 = 2048;
    for (k = 0; k < 27u; k++) key_event[k] = MINI_NONE;
    memset(arp_was,0,sizeof arp_was);
    mini_arp_print=mini_arp_prints();
    memset(mini_arp_record,0,sizeof mini_arp_record);for(k=0;k<NTRK;k++)mini_arp_record[k].event=MINI_NONE;
    memset(mini_arp_pattern,0,sizeof mini_arp_pattern);
    memset(&mini_arp_sequence,0,sizeof mini_arp_sequence);
    memset(&mini_notes,0,sizeof mini_notes);
    memset(mini_refs,0,sizeof mini_refs);
    mini_midi_reset();
    mini_reindex();
    mini_voice_rebuild();
    budget_begin_half(); /* A loaded project cannot inherit another scene's admission ledger. */
    voice_pressure=0;
    panic_req = 0;
    mini_dirty = 0;
    if (startup && (mini_startup_random || ms.preset_order)) {
        ms.startup_seed = rng();
        mini_changed(); /* Autosave also advances the next boot's random sequence. */
    }
    mini_history_reset();
    voice_work_dirty=voice_shed_mask=0;
    control_all_reset();mini_oct_pending=0;mini_oct_chord=mini_home_cycle=0;
    mini_record_clock_publish();
    go_home();
}
static void mini_init(void) { mini_init_mode(1); }
/* Power-on: also applies the STARTUP rows to an empty song. */
static void mini_power_on(void) { mini_init_mode(2); }

static int audio_quiet(void)
{
    uint32_t i, j;
    if (song.playing || fm1_in.notes) return 0;
    for (i = 0; i < NTRK; i++) {
        if(trk[i].nheld)return 0;
 else if((trk[i].tail && (lal_drive_active(&trk[i].dist,(uint32_t)trk[i].p[P_DIST]) || trk[i].p[P_ITYPE])) || !ins_quiet(&trk[i]))return 0;
        for (j = 0; j < NVOICE; j++) if (trk[i].v[j].active) return 0;
    }
    return 1;
}
