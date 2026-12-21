/* SPDX-License-Identifier: GPL-3.0-only */
static int persist_flush_now(void)
{
    if (!mini_dirty) return 0;
    if (!flash_ok) { mini_save_failed = 1; return -1; }
    int rc = mini_save_now();
    return rc ? rc : mini_dirty ? -1 : 0;
}
/* Stop the IRQ consumer before capturing; an aborted exit resumes usable audio. */
static int persist_prepare_exit(void)
{
    fm1_irq_off();
    fm1_audio_stop();
    fm1_audio_ack_half();
    mini_stop();
    transport_req = 0;
    fm1_irq_on();
    if (!persist_flush_now()) return 0;
    audio_init();
    ui_message("SAVE FAILED - RETRY UPDATE");
    ui.force = 1;
    return -1;
}
