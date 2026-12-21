/* SPDX-License-Identifier: GPL-3.0-only */
#define MINI_MASTER_METER_MS 33u   /* ~30 Hz: a long release falls smoothly */
static uint32_t mini_master_meter_ms;
static uint8_t mini_master_meter_level[3];
/* Keep foreground paint growth from moving hot DSP code and flash constants. */
static void __attribute__((section(".master_ui"),noinline)) mini_master_meter_draw(int refresh)
{
    if(ui.page!=MP_MASTER || (!refresh && fm1_ms-mini_master_meter_ms<MINI_MASTER_METER_MS))return;
    mini_master_meter_ms=fm1_ms;
    int32_t peak,gr;
    fm1_irq_off();
    peak=mini_master_input_peak;gr=mini_master_gr;
    mini_master_input_peak=mini_master_gr=0;
    fm1_irq_on();
    /* IN: -45..0 dBFS, 3dB steps. GR: 0..24dB before makeup, to the pixel (14 px per 1.5 dB). */
    static const int32_t input[]={184,260,368,520,735,1039,1468,2075,2931,4140,5848,8261,11669,16484,23284,32767};
    static const int32_t reduction[]={5197,9571,13250,16345,18950,21141,22985,24537,25842,26940,27865,28642,29296,29847,30310,30700};
    uint8_t level[2]={0,0};
    while(level[0]<NELEM(input) && peak>=input[level[0]])level[0]++;
    uint32_t k=0;
    while(k<NELEM(reduction) && gr>=reduction[k])k++;
    if(k<NELEM(reduction)) {                    /* interpolate inside the 1.5 dB step */
        int32_t lo=k?reduction[k-1]:0;
        level[1]=(uint8_t)(14u*k+(uint32_t)(14*(gr>lo?gr-lo:0)/(reduction[k]-lo)));
    } else level[1]=224;
    /* THR mark on the input scale (14 px per 3 dB, 0 dBFS at 224), from the gliding
     * threshold the compressor is actually using: 10885.6 log2-Q16 units per dB. */
    int32_t below=(int32_t)(15u<<16)-mini_master.threshold;
    int32_t mark=224-(int32_t)(((int64_t)(below>0?below:0)*14+16328)/32657);
    if(mark>220)mark=220;
    if(mark<0)mark=0;
    if(!refresh && level[0]==mini_master_meter_level[0] && level[1]==mini_master_meter_level[1] && (uint8_t)mark==mini_master_meter_level[2])return;
    mini_master_meter_level[0]=level[0];mini_master_meter_level[1]=level[1];mini_master_meter_level[2]=(uint8_t)mark;
    uint32_t left=14u*level[0],right=level[1];
    /* Two 4 px rows in the free band under the waveform: white reduction from the
     * right on top, mid-tone input from the left below, a 2 px black gap between. */
    cv_begin(224,10,C_LINE);
    cv_rect(0,4,224,2,C_BLACK);
    if(right)cv_rect(224u-right,0,right,4,C_WHITE);
    if(left)cv_rect(0,6,left,4,C_GRAY);
    /* The 4 px THR mark is on the input row, always red: it contrasts both the input fill and the empty track. */
    cv_rect(mark,6,4,4,C_WHITE);
    cv_blit(8,89);
}
