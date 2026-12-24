/* SPDX-License-Identifier: GPL-3.0-only */
/* cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined tests/usb_project_control_test.c -lz -o build/usb-control-test */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <zlib.h>

#define FL_SAVE_LO 0xc2000u
#define FL_SAVE_HI 0xfb000u
#define FL_TOP_LO  0xfc000u
#define FL_TOP_HI  0xff000u
#define FL_STORE_OK(a,n) (((a)>=FL_SAVE_LO && (a)+(n)<=FL_SAVE_HI) || ((a)>=FL_TOP_LO && (a)+(n)<=FL_TOP_HI))
static struct { int config; } usb;
static struct { int playing; } song;
static unsigned flash_ok=1, transport_req, mini_dirty, usb_store_epoch=2, reads, sends;
static uint8_t flash[1048576], response[272];
static const uint8_t *fm1_xip_ptr(uint32_t off)
{
    assert(FL_STORE_OK(off,256));
    reads++;
    return flash+off;
}
static uint32_t st_crc32(const void *p, uint32_t n) { return (uint32_t)crc32(0,p,n); }
static void e0_send(const uint8_t *data, unsigned n, unsigned limit)
{
    assert(n<=limit && (n==16 || n==272));
    assert(n==16 || (!data[10] && !data[11]));
    memcpy(response,data,n);
    sends++;
}
#include "../firmware/src/usb_project_control.c"

int main(void)
{
    assert(!usb_project_control(0,0x4242,272));
    usb.config=1;
    assert(!usb_project_control(0,0,272));
    assert(!usb_project_control(0xffff,0x4242,272));
    assert(!usb_project_control(0,0x4242,16));
    for (unsigned i=960;i<65535;i++) assert(!usb_project_control(i,0x4242,272));
    assert(!reads && !sends);
    assert(usb_project_control(0xffff,0x4242,16));
    assert(!memcmp(response,"BBP1",4) && response[4]==2 && response[10]==0);
    for (unsigned i=0;i<5;i++) {
        mini_dirty=i==0; song.playing=i==1; transport_req=i==2;
        usb_store_epoch=2+(i==3); flash_ok=i!=4;
        assert(usb_project_control(0,0x4242,272));
        assert(response[10]==(i==4?3:1) && !reads);
    }
    flash_ok=1;
    for (unsigned i=0;i<960;i++) {
        const unsigned off=0xc2000+i*256+(i>=912?4096:0);
        memcpy(flash+off,&i,sizeof i);
        assert(usb_project_control(i,0x4242,272));
        assert(response[8]+256u*response[9]==i && !response[10]);
        assert(!memcmp(response+16,flash+off,256));
        uint32_t crc;
        memcpy(&crc,response+12,4);
        assert(crc==st_crc32(flash+off,256));
    }
    assert(reads==960 && sends==966);
    puts("PASS USB control request bounds, busy states and all 960 pages");
}
