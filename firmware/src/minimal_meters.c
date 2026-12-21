/* SPDX-License-Identifier: GPL-3.0-only */
static uint32_t mini_meter_ms;
static uint8_t mini_meter_frame_invalid = 1;
static uint8_t mini_meter_level[NTRK];
static int mini_meter_update(void)
{
    /* Existing post-volume peaks include insert/filter processing, before shared FX. */
    static uint8_t muted[NTRK];
    static const int32_t threshold[] = {184,260,368,520,735,1039,1468,2075,
                                      2931,4140,5848,8261,11669,16484,23284,32767};
    if (fm1_ms - mini_meter_ms < 50u) return 0;
    uint32_t elapsed = fm1_ms - mini_meter_ms;
    mini_meter_ms = fm1_ms;
    int32_t peak[NTRK];
    fm1_irq_off();
    for (uint32_t i = 0; i < NTRK; i++) { peak[i] = trk[i].peak; trk[i].peak = 0; }
    fm1_irq_on();
    int changed = 0;
    for (uint32_t i = 0; i < NTRK; i++) {
        uint32_t level = 0, fall = elapsed / 25u;
        while (level < NELEM(threshold) && peak[i] >= threshold[level]) level++;
        uint32_t tail = mini_meter_level[i] > fall ? mini_meter_level[i] - fall : 0;
        if (level < tail) level = tail;
        if (trk[i].p[P_MUTE]) level = 0;
        uint8_t mute = trk[i].p[P_MUTE] != 0;
        changed |= mini_meter_level[i] != level || muted[i] != mute;
        muted[i] = mute;
        mini_meter_level[i] = (uint8_t)level;
    }
    return changed;
}
static void mini_meter_draw(uint32_t refresh)
{
    static uint8_t previous[NTRK], muted[NTRK], volume[NTRK], bank = 255;
    refresh = mini_meter_frame_invalid;
    mini_meter_frame_invalid = 0;
    uint8_t current_bank = mini_meter_bank;
    refresh |= bank != current_bank;
    bank = current_bank;
    for (uint32_t i = 0; i < NTRK; i++) {
        uint32_t level = mini_meter_level[i];
        uint8_t mute = trk[i].p[P_MUTE] != 0;
        if (!refresh && previous[i] == level && muted[i] == mute && volume[i] == trk[i].p[P_LEVEL]) continue;
        previous[i] = (uint8_t)level;
        muted[i] = mute;
        volume[i] = (uint8_t)trk[i].p[P_LEVEL];
        uint32_t height = MINI_KNOB_TOP + MINI_KNOB_LABEL_Y + MINI_KNOB_LABEL_INK_BOTTOM + 1u - MINI_METER_TOP;
        cv_begin(30,height,C_BLACK);
        for (uint32_t segment = 0; segment < 16u; segment++)
            cv_rect(6,(int32_t)height-5-(int32_t)(segment*(height-8u)/15u),18,5,segment < level ?
                    (segment >= 14u ? C_REC : C_HI) : mute ? rgb565_over(C_LINE,1,3) : C_LINE);
        int32_t marker = (int32_t)height-2 - (int32_t)volume[i] * (int32_t)(height-5u) / 127;
        cv_rect(2,marker,26,2,i >= current_bank && i < current_bank + 4u ? C_WHITE : C_DIM);
        cv_blit(i*MINI_TRACK_W,MINI_METER_TOP);
    }
}
