/* SPDX-License-Identifier: GPL-3.0-only */
/* Device vendor IN 0xBB, index 'BB'. No interface claim or mode change.
 * The EP0 ISR only copies a bounded, aligned block from the plain XIP window.
 * The reply stays valid until its final packet even if a save begins meanwhile.
 * The host checks the epoch on every block and again at the end. */
static int usb_project_control(uint16_t block, uint16_t index, uint16_t length)
{
    enum { PAGE = 256, HEADER = 16, FIRST = (FL_SAVE_HI-FL_SAVE_LO)/PAGE,
           TOTAL = FIRST + (FL_TOP_HI-FL_TOP_LO)/PAGE };
    static struct {
        uint32_t magic, epoch;
        uint16_t block, status;
        uint32_t crc;
        uint8_t payload[PAGE];
    } reply;
    _Static_assert(sizeof reply == HEADER+PAGE && TOTAL == 960, "project USB layout");
    int info = block == 0xffffu;
    if (!usb.config || index != 0x4242u || (info ? length != HEADER :
        (length != sizeof reply || block >= TOTAL))) return 0;
    uint32_t epoch = usb_store_epoch;
    reply.magic = 0x31504242u; /* BBP1 */
    reply.epoch = epoch;
    reply.block = block;
    reply.status = !flash_ok ? 3u :
        ((epoch & 1u) || song.playing || transport_req || mini_dirty) ? 1u : 0u;
    reply.crc = 0;
    if (!info && !reply.status) {
        uint32_t off = block < FIRST ? FL_SAVE_LO + block*PAGE : FL_TOP_LO + (block-FIRST)*PAGE;
        if (!FL_STORE_OK(off,PAGE)) return 0;
        memcpy(reply.payload, fm1_xip_ptr(off), PAGE);
        reply.crc = st_crc32(reply.payload, PAGE);
    }
    e0_send((const uint8_t *)&reply, reply.status ? HEADER : length, length);
    return 1;
}
