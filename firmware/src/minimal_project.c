/* SPDX-License-Identifier: GPL-3.0-only */
#define proj_tmp main_scratch.st
#include "minimal_store.c"
static uint32_t MINI_LATE_CODE mini_store_cleanup(void);   /* minimal_store_cleanup.c */
static void persist_boot(void)
{
    uint32_t f = irq_save();
    flash_ok = FL_FAR(fl_jedec_ram)() == 0x856014u;
    irq_restore(f);
    if (!flash_ok) return;
    fl_plain_window_init();
    (void)mini_store_cleanup();   /* foreign/old-format leftovers would block saving */
    voice_steal_policy = VOICE_STEAL_SHARED;
    (void)mini_user_refresh();
    if (!mini_store_load() && ms.magic == MINI_MAGIC) {
        panel.magic = PANEL_MAGIC;
        memcpy(panel.btn, ms.panel_btn, sizeof panel.btn);
        memcpy(panel.enc, ms.panel_enc, sizeof panel.enc);
        memcpy(panel.dir, ms.panel_dir, sizeof panel.dir);
    }
}
#include "minimal_init.c"
#include "minimal_autosave.c"
#include "minimal_flush.c"
#include "minimal_projects.c"
#include "minimal_store_cleanup.c"
static void settings_save(void) { mini_changed(); }
static void ed_service(void) {} /* Reserved editor pages are deliberately absent from this UI. */
