/* SPDX-License-Identifier: GPL-3.0-only */
/* r0 dst, r1 src, r2 bytes; only caller-saved r0-r3 change. No stack or IRQ changes. */
.section .text.fm1_checkpoint_copy,"ax",@progbits
.globl fm1_checkpoint_copy
fm1_checkpoint_copy:
    if (r2 < 64) goto 2f
1:
    r3 = [r1+0]
    [r0+0] = r3
    r3 = [r1+4]
    [r0+4] = r3
    r3 = [r1+8]
    [r0+8] = r3
    r3 = [r1+12]
    [r0+12] = r3
    r3 = [r1+16]
    [r0+16] = r3
    r3 = [r1+20]
    [r0+20] = r3
    r3 = [r1+24]
    [r0+24] = r3
    r3 = [r1+28]
    [r0+28] = r3
    r3 = [r1+32]
    [r0+32] = r3
    r3 = [r1+36]
    [r0+36] = r3
    r3 = [r1+40]
    [r0+40] = r3
    r3 = [r1+44]
    [r0+44] = r3
    r3 = [r1+48]
    [r0+48] = r3
    r3 = [r1+52]
    [r0+52] = r3
    r3 = [r1+56]
    [r0+56] = r3
    r3 = [r1+60]
    [r0+60] = r3
    r0 += 64
    r1 += 64
    r2 += -64
    if (r2 >= 64) goto 1b
2:
    if (r2 < 16) goto 5f
6:
    r3 = [r1+0]
    [r0+0] = r3
    r3 = [r1+4]
    [r0+4] = r3
    r3 = [r1+8]
    [r0+8] = r3
    r3 = [r1+12]
    [r0+12] = r3
    r0 += 16
    r1 += 16
    r2 += -16
    if (r2 >= 16) goto 6b
5:
    if (r2 == 0) goto 4f
    r3 = [r1+0]
    [r0+0] = r3
    if (r2 == 4) goto 4f
    r3 = [r1+4]
    [r0+4] = r3
    if (r2 == 8) goto 4f
    r3 = [r1+8]
    [r0+8] = r3
4:
    rts
