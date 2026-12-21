/* SPDX-License-Identifier: GPL-3.0-only */
static void mini_order_validate(void)
{
    uint32_t seen = 0;
    for (uint32_t i = 0; i < MINI_SECTIONS; i++) {
        uint32_t section = ms.section_order[i];
        if (section >= MINI_SECTIONS || (seen & (1u << section))) {
            for (i = 0; i < MINI_SECTIONS; i++) ms.section_order[i] = (uint8_t)i;
            return;
        }
        seen |= 1u << section;
    }
}
static uint32_t __attribute__((noinline)) mini_order_position(uint32_t section)
{
    for (uint32_t i = 0; i < MINI_SECTIONS; i++) if (ms.section_order[i] == section) return i;
    return 0;
}
static uint32_t mini_order_next(uint32_t section, uint32_t offset)
{
    return ms.section_order[(mini_order_position(section) + offset) % MINI_SECTIONS];
}
static int mini_order_move(uint32_t section, int32_t delta)
{
    uint32_t from = mini_order_position(section);
    int32_t to = (int32_t)from + delta;
    if (to < 0) to = 0;
    if (to >= (int32_t)MINI_SECTIONS) to = MINI_SECTIONS - 1;
    if ((uint32_t)to == from) return 0;
    for (uint32_t i = from; i != (uint32_t)to;) {
        uint32_t next = i < (uint32_t)to ? i + 1u : i - 1u;
        ms.section_order[i] = ms.section_order[next];
        i = next;
    }
    ms.section_order[to] = (uint8_t)section;
    mini_changed();
    return 1;
}
