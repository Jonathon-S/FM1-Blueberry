// Exercise hidden material with the firmware's existing single-note test save.
// Only modify the temporary fixture. No connection to a device.
#include "FixtureEngine.h"
int main(void){
    assert(fread(nor,1,sizeof nor,stdin)==sizeof nor);
    panel_init();settings_init();mini_user_refresh();
    assert(load_project(0));
    uint8_t *bank=nor+mini_bank_offset(mini_bank);
    mini_header_t header;
    memcpy(&header,bank,sizeof header);
    ms.enabled[0]=0;ms.enabled[1]=1;ms.section=1;
    ms.mute_scope=1;ms.section_mute[0]=1;
    ms.param[0][P_REV]=ms.param[0][P_DLY]=ms.param[0][P_CHOR]=96;
    uint8_t *raw=bank+MINI_PAYLOAD;
    memcpy(raw,&ms,MINI_STORE_PREFIX);
    memcpy(raw+MINI_STORE_PREFIX,&ms.quantise,MINI_STORE_SUFFIX);
    header.crc=st_crc32(raw,header.size);
    header.hcrc=st_crc32(&header,sizeof header-4);
    memcpy(bank,&header,sizeof header);
    write_all(stdout,nor,sizeof nor);
}
