/* SPDX-License-Identifier: GPL-3.0-only */
/* Real RAM driver with SPI completion/MMIO seams; no silicon timing claim. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <setjmp.h>
#define FM1_FLASH_HOST_TEST 1
#define FELUCCA_LOADER 1
static uint32_t sfc, spi, buf, iomap, pdout, pddir, cache, ticks;
#define SFC_CON sfc
#define SPI0_CON spi
#define SPI0_BUF buf
#define IOMAP_CON0 iomap
#define PORTD_OUT pdout
#define PORTD_DIR pddir
#define CACHE_CON cache
#define T4_CNT ticks
static uint32_t transfers, fail_at, persistent, cmd, pos, busy, stuck, confirmed, resets, invalidated;
static uint32_t jedec;
static uint32_t erase_left, suspended, suspends, resumes;   /* erase suspend/resume model (75h / 7Ah, SR2 bit 7) */
static jmp_buf reset_jump;
static void fl_csync(void) { if (sfc) assert(!busy && confirmed); ticks += 24000u; }
static void fl_cache_idle(void) {}
static void fl_delay(uint32_t n) { (void)n; }
static void flash_test_inval(uint32_t off, uint32_t n) { (void)off; (void)n; invalidated++; }
static void flash_test_reset(void) { assert(!sfc && (pdout & 1u)); resets++; longjmp(reset_jump,1); }
static void flash_test_cs(int high)
{
    if (!high) { cmd=pos=0; return; }
    if (cmd==2u || cmd==0x20u) { busy=1; confirmed=0; }
    if (cmd==0x75u && busy) { suspended=1; busy=0; confirmed=1; suspends++; }
    if (cmd==0x7Au && suspended) { suspended=0; busy=1; confirmed=0; resumes++; }
}
static void flash_test_transfer(void)
{
    transfers++;
    spi &= ~0x8000u;
    uint32_t rx=spi & 0x1000u;
    if (!pos) cmd=buf;
    pos++;
    if (rx) {
        if (cmd==5u) {
            if (busy && !stuck && !(erase_left && erase_left--)) { busy=0; confirmed=1; }
            buf = busy ? 1u : 2u;
        } else if (cmd==0x35u) buf = suspended ? 0x80u : 0u;
        else if (cmd==0x9Fu && pos>=2 && pos<=4) buf=(jedec>>(8u*(4u-pos)))&0xFFu;
        else buf=0x85u;
    }
    if (fail_at && (transfers==fail_at || (persistent && transfers>=fail_at))) return;
    spi |= 0x8000u;
}
/* The firmware keeps its LED multiplex running in the busy wait (felucca.c fl_led_step): count the calls made while
 * the flash is still busy, so an erase or a program can never again leave one column lit for its whole duration. */
static uint32_t hook_busy;
#define FL_BUSY_HOOK() (hook_busy += busy)
#include "../firmware/hal/fm1_flash.h"
static void init(void)
{
    sfc=1; spi=0; iomap=0x20; pdout=1; ticks=0;
    transfers=fail_at=persistent=cmd=pos=busy=stuck=resets=invalidated=0; confirmed=1;
    erase_left=suspended=suspends=resumes=0;
    jedec=0x856014u;
}
int main(void)
{
    uint8_t b[4]={1,2,3,4}, dst[4]; uint32_t took;
    for (uint32_t at=1;at<=9;at++) {
        init(); fail_at=at; for (unsigned i=0;i<4;i++) dst[i]=0xCC;
        assert(fl_read_ram(0xC2000u,dst,4)==-5 && sfc==1 && (pdout&1) && transfers==at);
        if (at>=6) assert(dst[at-6]==0xCC); /* failed byte never published */
    }
    for (uint32_t erase=0;erase<2;erase++) {
        uint32_t total=erase ? 9 : 13;
        for (uint32_t at=1;at<=total;at++) {
            init(); fail_at=at;
            int rc=erase ? fl_erase4k_ram(0xC2000u,&took) : fl_prog_ram(0xC2000u,b,4,&took);
            assert(rc==-5 && sfc==1 && !busy && (pdout&1));
            /* No command/address/payload bytes after the first failed byte;
             * only a fresh status transaction may follow in recovery. */
            assert(transfers==at || transfers==at+2u);
        }
    }
    init(); fail_at=2; assert(fl_status_ram()==0xFFFFFFFFu);
    init(); fail_at=3; assert(fl_chip_kind(fl_jedec_ram())==FL_CHIP_UNKNOWN);
    init(); assert(fl_chip_kind(fl_jedec_ram())==FL_CHIP_PUYA);
    init(); jedec=0xB36014u; assert(fl_chip_kind(fl_jedec_ram())==FL_CHIP_UCUN);
    init(); jedec=0xB36114u; assert(fl_chip_kind(fl_jedec_ram())==FL_CHIP_UNKNOWN);
    /* The write guard is the save areas alone: not the bootloader, the program area, 0xFB000 or the key sector. */
    static const uint32_t refused[]={0u,0x3000u,0x4000u,0x93000u,0xC1000u,0xFB000u,0xFF000u};
    for(unsigned i=0;i<sizeof refused/sizeof *refused;i++) {
        init(); assert(fl_prog_ram(refused[i],b,4,&took)==-1 && fl_erase4k_ram(refused[i],&took)==-1 &&
                       fl_erase4k_slice_ram(refused[i],0,0)==-1 && !transfers);
    }
    /* UCUN erases run to completion with no suspend or resume. */
    init(); erase_left=6; hook_busy=0;
    assert(fl_erase4k_slice_ram(0xC2000u,0,0)==0);
    assert(sfc==1 && !busy && !suspends && !resumes && invalidated==1 && hook_busy>=6);
    init(); assert(fl_erase4k_slice_ram(0xC2000u,1,0)==-1 && !transfers);
    init(); stuck=1;
    if (!setjmp(reset_jump)) { fl_erase4k_slice_ram(0xC2000u,0,0); assert(0); }
    assert(resets==1 && !sfc && busy && !suspends && !resumes);
    init(); assert(fl_prog_ram(0xFAFFCu,b,4,&took)==0); init(); assert(fl_prog_ram(0xFAFFEu,b,4,&took)==-1 && !transfers);
    init(); assert(fl_erase4k_ram(0xFC000u,&took)==0); init(); assert(fl_erase4k_ram(0xFE000u,&took)==0);
    init(); assert(fl_prog_ram(0xC2000u,b,4,&took)==0 && invalidated==1);
    init(); assert(fl_erase4k_ram(0xC2000u,&took)==0 && invalidated==1);
    init(); fail_at=8; persistent=1;
    if (!setjmp(reset_jump)) { fl_prog_ram(0xC2000u,b,4,&took); assert(0); }
    assert(resets==1 && !sfc && busy && transfers<=10);
    init(); stuck=1;
    if (!setjmp(reset_jump)) { fl_erase4k_ram(0xC2000u,&took); assert(0); }
    assert(resets==1 && !sfc && busy && ticks<26000000u);
    init();hook_busy=0;assert(!fl_erase4k_ram(0xC2000u,&took) && hook_busy>=1);   /* the LED step runs while an erase is busy */
    init();hook_busy=0;assert(!fl_prog_ram(0xC2000u,b,4,&took) && hook_busy>=1);   /* and while a program is */
    /* The sliced erase (st_erase on the target): a long erase is suspended after each slice and resumed, with XIP back
     * on in between (sfc restored), until it finishes; the LED hook runs in every slice. */
    {
        init(); erase_left=6; hook_busy=0;
        int rc=fl_erase4k_slice_ram(0xC2000u,0,1000u),slices=1;
        while(rc==1){assert(sfc==1 && suspended && !busy);rc=fl_erase4k_slice_ram(0xC2000u,1,1000u);slices++;assert(slices<20);}
        assert(rc==0 && !suspended && !busy && slices>=3 && suspends==(uint32_t)slices-1u && resumes==suspends && hook_busy>=(uint32_t)slices && sfc==1);
        init(); assert(fl_erase4k_slice_ram(0xC2000u,0,1000u)==0 && !suspends);   /* short: done in one slice */
        init(); assert(fl_erase4k_slice_ram(0xFB000u,0,1000u)==-1 && !transfers);  /* the same write guard */
    }
    puts("flash HAL: command/address/payload/status completion faults, recovery, fail-closed reset and no unsafe XIP passed");
}
