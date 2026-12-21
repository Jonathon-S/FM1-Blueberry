/* SPDX-License-Identifier: GPL-3.0-only */
static uint32_t mini_sel_since;
static uint8_t mini_sel_held;
/* Match Settings: page calls must not sit in interruptible pi32v2 predicated packets. */
static void __attribute__((noinline,optnone)) mini_sel_input(uint32_t buttons, uint32_t pressed, uint32_t released)
{
    uint32_t mask = 1u << panel.btn[B_SCL];
    if (pressed & mask) {
        mini_sel_since = fm1_ms;
        mini_sel_held = 0;
    }
    if ((released & mask) && !mini_sel_held) {
        /* A slow LCD transfer may hide the final held poll. */
        mini_sel_held = fm1_ms - mini_sel_since >= 350u;
        uint32_t page = ui.page == MP_SEL ? MP_MASTER : MP_SEL;   /* SEL <-> COMP */
        mini_page(mini_sel_held ? MP_SCOPES : page);
    }
    if ((buttons & mask) && !mini_sel_held && fm1_ms - mini_sel_since >= 350u) {
        mini_sel_held = 1;
        mini_page(MP_SCOPES);
    }
}
