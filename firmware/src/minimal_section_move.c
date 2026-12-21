/* SPDX-License-Identifier: GPL-3.0-only */
#define MINI_MOVE_MS 180u
static int16_t mini_move_x[MINI_SECTIONS], mini_move_y[MINI_SECTIONS];
static uint32_t mini_move_since;
static uint8_t mini_move_lifted, mini_move_running;
static int32_t mini_move_target(uint32_t section, int vertical)
{
    uint32_t position = mini_order_position(section);
    return vertical ? (mini_move_lifted && section == mini_edit_section ? 0 : 4) :
                      10 + (int32_t)position * 20;
}
static int32_t mini_move_position(uint32_t section, int vertical)
{
    int32_t target = mini_move_target(section, vertical);
    uint32_t age = fm1_ms - mini_move_since;
    if (!mini_move_running || age >= MINI_MOVE_MS) return target;
    int32_t from = vertical ? mini_move_y[section] : mini_move_x[section];
    uint32_t ease = age * (2u * MINI_MOVE_MS - age);
    return from + (target - from) * (int32_t)ease / (int32_t)(MINI_MOVE_MS * MINI_MOVE_MS);
}
static void mini_move_capture(void)
{
    for (uint32_t i = 0; i < MINI_SECTIONS; i++) {
        mini_move_x[i] = (int16_t)mini_move_position(i, 0);
        mini_move_y[i] = (int16_t)mini_move_position(i, 1);
    }
    mini_move_since = fm1_ms;
    mini_move_running = 1;
}
static void mini_move_select(uint32_t section)
{
    mini_move_capture();
    mini_edit_section = (uint8_t)section;
    mini_move_lifted = 1;
}
static void mini_move_reset(void) { mini_move_lifted = mini_move_running = 0; }
