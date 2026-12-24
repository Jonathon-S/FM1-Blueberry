/* SPDX-License-Identifier: GPL-3.0-only */
/* USB MIDI, foreground only. F0 7D 'B' 'B' 01 session14 block14 F7.
 * Reply 02 echoes session/block, then status and, on success, 7-bit packed
 * data + little-endian CRC32. One request per block, no loader or writes.
 * Only the 60 save sectors, skipping the reserved sector at FB000. */
static void usb_projects_poll(void)
{
    const uint8_t *p;
    uint32_t n;
    static uint32_t session, last;
    if (!ota_frame_get(&p, &n) || n < 3u || p[0] != 0x7d || p[1] != 'B' || p[2] != 'B')
        return;
    if (n == 8u && p[3] == 1u && usb.config && !usb.suspended &&
        !sx_busy && so_w == so_r) {
        uint32_t token = p[4] + 128u*p[5], block = p[6] + 128u*p[7];
        uint8_t wire[162] = {0xf0,0x7d,'B','B',2,p[4],p[5],p[6],p[7],0};
        _Static_assert((sizeof wire+2u)/3u <= SXQ, "reserve the entire reply before sending");
        n = 10;
        if (!token || block >= 1920u)
            wire[9] = 2;
        else if (song.playing || transport_req || mini_dirty)
            wire[9] = 1;
        else if (block && (token != session || fm1_ms-last > 5000u ||
                          (block != usb_project_next && block+1u != usb_project_next)))
            wire[9] = 2;
        else {
            /* Reuse the decoder only while this frame owns the receive slot. */
            uint32_t addr = 0xc2000u + block*128u + (block >= 1824u ? 4096u : 0u);
            if (!flash_ok || st_read(addr, ota_dec, 128u))
                wire[9] = 3;
            else {
                session = token;
                usb_project_next = block + 1u;
                last = fm1_ms;
                ota_wr32(ota_dec+128, st_crc32(ota_dec,128));
                n += ota_pack7(ota_dec,132,wire+n);
            }
        }
        if (wire[9]) usb_project_next = 0;
        wire[n++] = 0xf7;
        ota_wire_send(wire,n);
    }
    ota_frame_done();
}
