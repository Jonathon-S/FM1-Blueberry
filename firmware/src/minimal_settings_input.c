/* SPDX-License-Identifier: GPL-3.0-only */
static uint32_t mini_global_since, mini_global_released;
static uint8_t mini_global_held;
/* Keep conditional page calls out of pi32v2 predicated packets interrupted by the scan timer. */
static void __attribute__((noinline,optnone)) mini_settings_input(uint32_t buttons, uint32_t pressed, uint32_t released)
{
    uint32_t mask = 1u << panel.btn[B_GLO];
    if (pressed & mask) {
        /* Release chatter must not turn a completed hold into a fresh tap. */
        if (!(mini_global_held && ui.page == MP_SETTINGS && fm1_ms - mini_global_released < 50u)) {
            mini_global_since = fm1_ms;
            mini_global_held = 0;
        }
    }
    if (released & mask) {
        mini_global_released = fm1_ms;
        if (!mini_history_gesture && !mini_global_held) {
            /* A slow LCD transfer can hide the final held poll. */
            mini_global_held = fm1_ms - mini_global_since >= 900u;
            uint32_t page = ui.page == MP_GLOBAL ? MP_GLOBAL2 : ui.page == MP_GLOBAL2 ? MP_GLOBAL3 : MP_GLOBAL;
            mini_page(mini_global_held ? MP_SETTINGS : page);
        }
    }
    if ((buttons & mask) && !mini_global_held && !mini_history_gesture &&
        !(mini_clear_release_mask & mask) && fm1_ms - mini_global_since >= 900u) {
        mini_global_held = 1;
        mini_page(MP_SETTINGS);
    }
}
