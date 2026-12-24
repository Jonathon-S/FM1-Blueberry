/* SPDX-License-Identifier: GPL-3.0-only */
static uint32_t mini_save_revision, mini_save_ms;
#ifndef MINI_STORE_PREERASE
#define MINI_STORE_PREERASE 1   /* 0: every save erases its own bank (tests of that fallback path) */
#endif
#ifndef MINI_STORE_UNSLICED_ERASE
#define MINI_STORE_UNSLICED_ERASE 0
#endif
static int mini_save_audio_live(void)
{
    /* Keep time for effect tails between their audible outputs. */
    return !audio_quiet() || fm1_ms - audio_last_signal_ms < 2000u;
}
static int mini_prepare_spare(void)
{
    if (!MINI_STORE_UNSLICED_ERASE) return mini_store_prepare(1);
    if (mini_spare_blank < 0) {
        int rc = mini_store_prepare(0);
        if (rc) return rc;
    }
    audio_hold();
    int rc = mini_store_prepare(1);
    audio_resume();
    return rc;
}
/* Capture and completion each exclude the MIDI/audio IRQ, including the final dirty clear. */
static int mini_save_now(void)
{
    fm1_irq_off();
    uint32_t revision = mini_revision;
    mini_capture();
    fm1_irq_on();
    int rc = mini_store_save();
    fm1_irq_off();
    if (!rc && mini_revision == revision) mini_dirty = 0;
    mini_save_failed = rc != 0;
    mini_save_revision = mini_revision;
    mini_save_ms = fm1_ms;
    fm1_irq_on();
    return rc;
}
static void autosave_tick(void)
{
    /* STOP used to bypass the quiet check on Puya. Even programming a blank
     * bank blocks foreground scope updates. Keep the STOP request pending
     * through releases and delayed echoes. Bound the wait for sustained sound
     * on Puya only, where the erase can be sliced without muting the output. */
    if (!song.playing && !transport_req &&
        (MINI_STORE_UNSLICED_ERASE || (MINI_STORE_PREERASE && (mini_dirty || mini_spare_blank != 1))) &&
        (MINI_STORE_UNSLICED_ERASE || !mini_save_stop_pending || fm1_ms - mini_save_ms < 10000u) &&
        mini_save_audio_live()) return;
    if (MINI_STORE_PREERASE && mini_dirty && flash_ok && !song.playing && !transport_req) {
        if (mini_spare_blank < 0) (void)mini_store_prepare(0);
        /* Prepare one sector at a time once the chip's erase path is safe for audio. */
        if (mini_spare_blank != 1 && mini_prepare_spare() >= 0) return;
        if (mini_spare_blank == 1) {
            if (mini_save_revision != mini_revision) { mini_save_revision = mini_revision; mini_save_ms = fm1_ms; }
            if (!mini_save_stop_pending && fm1_ms - mini_save_ms < 1000u) return;
            mini_save_stop_pending = 0;
            if (MINI_STORE_UNSLICED_ERASE) audio_hold();
            int rc = mini_save_now();
            if (MINI_STORE_UNSLICED_ERASE) audio_resume();
            if (rc == -2) ui_message("SAVE AREA IN USE - RAM ONLY");
            if (rc) ui.force = 1;
            return;
        }
    }
    if (song.playing || transport_req) {
        mini_save_revision = mini_revision;
        mini_save_ms = fm1_ms;
        return;
    }
    int stopped = mini_save_stop_pending;
    if (!stopped && mini_save_revision != mini_revision) {
        mini_save_revision = mini_revision;
        mini_save_ms = fm1_ms;
        return;
    }
    if (!mini_dirty) {
        mini_save_stop_pending = 0;
        /* Prepare a program-only save for the next STOP. */
        if (MINI_STORE_PREERASE && flash_ok && mini_spare_blank != 1 && fm1_ms - mini_save_ms >= 300u) (void)mini_prepare_spare();
        return;
    }
    /* Flash stalls audio and LEDs: start the idle interval after the last note/FX tail,
     * not the last edit. Two seconds also spans the longest (1.49 s) delayed echo. */
    int live = mini_save_audio_live();
    /* Each erase zeroes the DMA halves mid-tail, then audio jumps back: STOP crackled.
     * Since stop (mini_save_ms), wait for the tails; after 10 s save under a faded hold. */
    if (stopped && live && fm1_ms - mini_save_ms < 10000u) return;
    if (!stopped && !audio_quiet()) { mini_save_ms = fm1_ms; return; }
    if (!stopped && (fm1_ms - mini_save_ms < 2000u || fm1_ms - ui_input_ms < 2000u || live)) return;
    mini_save_stop_pending = 0;
    if (!flash_ok) { mini_save_failed = 1; return; }
    /* Puya can use the existing faded timeout. UCUN waits for quiet before any automatic erase. */
    int hold = live || MINI_STORE_UNSLICED_ERASE;
    if (hold) audio_hold();
    int rc = mini_save_now();
    if (hold) audio_resume();
    if (rc == -2) ui_message("SAVE AREA IN USE - RAM ONLY");
    if (rc) ui.force = 1;
}
