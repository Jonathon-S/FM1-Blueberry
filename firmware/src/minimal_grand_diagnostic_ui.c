/* SPDX-License-Identifier: GPL-3.0-only */
static int audio_quiet(void);
static uint32_t mini_grand_previous[7] __attribute__((section(".pool")));
static int mini_grand_quiet(void)
{return !song.playing && !song.rec && !fm1_in.notes && audio_quiet();}
static int mini_grand_exit_ready(void) {return 1;}
static void mini_grand_reset(void)
{
    fm1_irq_off();
    memset((void *)&grand_diag,0,sizeof grand_diag);
    grand_diag.active=1;grand_diag.cpu1_base=cpu1_timeouts;grand_diag.draw_ms=fm1_ms-250u;
    fm1_irq_on();
}
static void mini_grand_sync(void)
{
    uint32_t active=ui.page==MP_SETTINGS && MINI_GRAND_PAGE(mini_setting);
    if(active && !grand_diag.active)mini_grand_reset();
    else if(!active)grand_diag.active=0;
}
static void mini_grand_knob(uint32_t knob,int32_t delta)
{
    (void)delta;
    if(knob!=1u)return;
    if(!mini_grand_quiet()){grand_diag.notice=1;grand_diag.draw_ms=fm1_ms-250u;return;}
    mini_grand_reset();
}
static void mini_grand_snapshot(uint32_t values[7])
{
    /* Foreground runs after the audio IRQ has joined/held its worker. Block a
     * new dispatch while reading counters and the small logical-voice snapshot. */
    fm1_irq_off();cpu1_sync();
    uint32_t max_us=grand_diag.max_us,total=0;
    for(uint32_t t=0;t<NPART;t++)total+=MINI_FAR(voice_shared_active)(t);
    values[0]=grand_diag.misses;values[1]=grand_diag.dma_late;values[2]=max_us;
    values[3]=cpu1_timeouts-grand_diag.cpu1_base;values[4]=total;
    values[5]=grand_diag.notice;values[6]=cpu1_on();
    fm1_irq_on();
    values[2]=(uint32_t)((uint64_t)max_us*FS*100u/((uint64_t)HALF_FRAMES*1000000u));
}
static void mini_grand_row(uint32_t y,const char *label,uint32_t value)
{
    char text[32],number[12];fmt_int(number,value>9999999u?9999999u:value);
    str_cpy(text,label,sizeof text);str_cpy(text+str_len(text),number,sizeof text-str_len(text));
    draw_text_box(8,y,224,&FONT_S,text,C_WHITE,0);
}
static void mini_grand_draw(const char *number,int frame)
{
    if(!frame && fm1_ms-grand_diag.draw_ms<250u)return;
    grand_diag.draw_ms=fm1_ms;uint32_t v[7];mini_grand_snapshot(v);
    if(!frame && !memcmp(v,mini_grand_previous,sizeof v))return;
    memcpy(mini_grand_previous,v,sizeof v);
    lcd_fill(0,0,240,240,C_BLACK);
    draw_text_box(8,MINI_TITLE_Y,160,&FONT_M,"POLY TEST",C_WHITE,0);
    draw_text_box(176,MINI_TITLE_META_Y,56,&FONT_C,number,C_GRAY,2);
    char text[32],n[12];draw_text_box(8,43,224,&FONT_C,"ALL TRACKS",C_HI,0);
    fmt_int(n,v[4]);str_cpy(text,"VOICES GLOBAL ",sizeof text);str_cpy(text+str_len(text),n,sizeof text-str_len(text));
    str_cpy(text+str_len(text),"/20",sizeof text-str_len(text));draw_text_box(8,66,224,&FONT_S,text,C_WHITE,0);
    mini_grand_row(130,"TIME MISSES ",v[0]);mini_grand_row(150,"DMA LATE ",v[1]);
    mini_grand_row(170,"MAX IRQ % ",v[2]);mini_grand_row(190,"CPU1 ERR ",v[3]);
    const char *footer=v[3]?"CPU1 ERR: RESULTS INVALID":!v[6]?"CPU1 OFF: RESULTS INVALID":v[5]?"STOP / RELEASE / WAIT TAIL":"K2 RESET";
    draw_text_box(8,218,224,&FONT_S,footer,C_GRAY,0);
}
