// Test the two USB-MIDI events against Blueberry 0.1.6's own parser.
// Non-SysEx ring access should never be needed.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#define FELUCCA_OTA 0
#define MQ 4
#define RING_PUBLISH() ((void)0)
#define midi_in_record_stamp(...) assert(0)
static uint32_t mi_r,mi_w,midi_in_q[MQ],midi_in_dropped[1];
static struct {uint8_t sysex[16],sx_on,sx_len,uboot_req,rx_bad;} usb;
#include "midi-parser.h"

int main(void) {
    uint8_t bytes[6];
    assert(fread(bytes,1,6,stdin)==6 && getchar()==EOF);
    for(unsigned i=0;i<6;i+=3) {
        assert(!usb.uboot_req);
        midi_in_event((i ? 7u : 4u) | ((uint32_t)bytes[i]<<8) |
                      ((uint32_t)bytes[i+1]<<16) | ((uint32_t)bytes[i+2]<<24));
    }
    assert(usb.uboot_req==1 && !usb.rx_bad && !mi_w);
    puts("0.1.6 USB MIDI parser accepted the app's download request");
}
