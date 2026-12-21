/* SPDX-License-Identifier: GPL-3.0-only */
static uint32_t mini_save_revision, mini_save_ms;
#ifndef MINI_STORE_PREERASE
#define MINI_STORE_PREERASE 1   /* 0: every save erases its own bank (tests of that fallback path) */
#endif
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
    /* A program-only save (the next bank is pre-erased, mini_store_prepare) never silences the output: it runs at
     * once after STOP and 1 s after the last change while stopped, without waiting for the tails to end (a power
     * cycle soon after STOP lost the song). Nothing is saved while the sequence plays (user decision). */
    if (MINI_STORE_PREERASE && mini_dirty && flash_ok && !song.playing && !transport_req) {
        if (mini_spare_blank < 0) (void)mini_store_prepare(0);
        /* Not blank yet: erase it first, a sector a tick. An erase runs in ~1 ms slices (felucca.c st_erase, erase
         * suspend), so it shows on neither the keys nor the audio; only if that fails the erasing save below is used. */
        if (mini_spare_blank != 1 && mini_store_prepare(1) >= 0) return;
        if (mini_spare_blank == 1) {
            if (mini_save_revision != mini_revision) { mini_save_revision = mini_revision; mini_save_ms = fm1_ms; }
            if (!mini_save_stop_pending && fm1_ms - mini_save_ms < 1000u) return;
            mini_save_stop_pending = 0;
            int rc = mini_save_now();
            if (rc == -2) ui_message("SAVE AREA IN USE - RAM ONLY");
            ui.force = 1;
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
        /* Saved and stopped: pre-erase the next save's bank, a sector a tick, so the next STOP is a program-only save.
         * Never while playing; the sliced erase is invisible, so it need not wait for quiet. */
        if (MINI_STORE_PREERASE && flash_ok && mini_spare_blank != 1 && fm1_ms - mini_save_ms >= 300u) (void)mini_store_prepare(1);
        return;
    }
    /* Flash stalls audio and LEDs: start the idle interval after the last note/FX tail,
     * not the last edit. Two seconds also spans the longest (1.49 s) delayed echo. */
    int live = !audio_quiet() || fm1_ms - audio_last_signal_ms < 2000u;
    /* Each erase zeroes the DMA halves mid-tail, then audio jumps back: STOP crackled.
     * Since stop (mini_save_ms), wait for the tails; after 10 s save under a faded hold. */
    if (stopped && live && fm1_ms - mini_save_ms < 10000u) return;
    if (!stopped && !audio_quiet()) { mini_save_ms = fm1_ms; return; }
    if (!stopped && (fm1_ms - mini_save_ms < 2000u || fm1_ms - ui_input_ms < 2000u || live)) return;
    mini_save_stop_pending = 0;
    if (!flash_ok) { mini_save_failed = 1; return; }
    /* STOP still commits within 10 s; playing never incurs a flash erase. */
    if (live) audio_hold();
    int rc = mini_save_now();
    if (live) audio_resume();
    if (rc == -2) ui_message("SAVE AREA IN USE - RAM ONLY");
    ui.force = 1;
}
