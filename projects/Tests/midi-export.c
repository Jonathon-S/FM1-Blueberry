// SPDX-License-Identifier: GPL-3.0-only
// Drive the real USB event parser, foreground handler and SysEx TX queue.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define FELUCCA_OTA 1
#define FELUCCA_ID "FM-1_25830001"
#define MQ 4
#define RING_PUBLISH() ((void)0)
#define midi_in_record_stamp(...) assert(0)
static uint32_t mi_r,mi_w,midi_in_q[MQ],midi_in_dropped[1];
static struct {uint8_t sysex[16],sx_on,sx_len,uboot_req,rx_bad,ota_req,config,suspended;} usb;
static struct {int playing;} song;
static uint32_t fm1_ms, transport_req, mini_dirty, flash_ok=1, usb_project_next, reads;
static uint8_t flash[1048576];
static uint32_t ota_now_ms(void) { return fm1_ms; }
static void ota_idle(void) { assert(0); }
static int st_read(uint32_t off,void *out,uint32_t n) {
    assert(n==128 && ((off>=0xc2000 && off+n<=0xfb000) || (off>=0xfc000 && off+n<=0xff000)));
    memcpy(out,flash+off,n);
    reads++;
    return 0;
}
#include "midi-transport.h"
#include "ota.c"
#include "usb_projects.c"

static uint8_t reply[162];
static int get(unsigned id,unsigned b) {
    uint8_t req[]={0xf0,0x7d,66,66,1,id&127,id>>7,b&127,b>>7,0xf7};
    for(unsigned i=0;i<9;i+=3)
        midi_in_event(4u | (uint32_t)req[i]<<8 | (uint32_t)req[i+1]<<16 | (uint32_t)req[i+2]<<24);
    midi_in_event(5u | 0xf700u);
    assert(sx_ready);
    usb_projects_poll();
    assert(!sx_ready && !usb.uboot_req && !usb.ota_req && !usb.rx_bad && !mi_w);
    unsigned n=0;
    while (so_w!=so_r) {
        uint32_t pkt=sx_out_q[so_r++%SXQ];
        unsigned cin=pkt&15;
        assert(so_w==so_r ? cin>=5 && cin<=7 : cin==4);
        for(unsigned i=0;i<(cin==4?3:cin-4);i++) {
            assert(n<sizeof reply);
            reply[n++]=(uint8_t)(pkt>>(8*(1+i)));
        }
    }
    assert(n==(reply[9]?11:162) && reply[n-1]==0xf7 && reply[4]==2);
    assert(!memcmp(req,reply,4) && !memcmp(req+5,reply+5,4));
    return reply[9];
}

int main(void) {
    assert(fread(flash,1,sizeof flash,stdin)==sizeof flash && getchar()==EOF);
    usb.config=1;
    assert(get(0,0)==2 && get(1,1920)==2 && get(1,16383)==2 && get(1,1)==2);
    song.playing=1; assert(get(1,0)==1); song.playing=0;
    mini_dirty=1; assert(get(1,0)==1); mini_dirty=0;
    flash_ok=0; assert(get(1,0)==3); flash_ok=1;
    assert(!reads && !get(1,0) && get(2,1)==2);
    assert(!get(1,0) && get(1,2)==2);
    assert(!get(1,0)); fm1_ms+=5001; assert(get(1,1)==2);
    assert(!get(1,0)); usb_project_next=0; assert(get(1,1)==2);
    assert(!get(1,0) && !get(1,1) && !get(1,1));
    for (unsigned i=0;i<1920;i++) {
        assert(!get(513,i));
        assert(fwrite(reply,1,sizeof reply,stdout)==sizeof reply);
    }
}
