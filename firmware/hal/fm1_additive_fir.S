/* SPDX-License-Identifier: GPL-3.0-only */
/* 31-tap symmetric half-band: sixteen low-rate inputs, thirty-two outputs.
 * r0:31-sample window; r1:already delayed dry mix. All arithmetic matches C. */
.section .text.fm1_additive_fir,"ax",@progbits
.globl fm1_additive_fir
fm1_additive_fir:
    [--sp] = {rets, r15-r4}
    r2 = -28
    r3 = 138
    r4 = -382
    r5 = 843
    r6 = -1655
    r7 = 3116
    r8 = -6270
    r9 = 20622
    r14 = 16
1:
    r10 = [r0+60]
    r11 = [r0+0]
    r10 += r11
    r13_r12 = r10 * r2 (s)
    r10 = [r0+56]
    r11 = [r0+4]
    r10 += r11
    r13_r12 += r10 * r3 (s)
    r10 = [r0+52]
    r11 = [r0+8]
    r10 += r11
    r13_r12 += r10 * r4 (s)
    r10 = [r0+48]
    r11 = [r0+12]
    r10 += r11
    r13_r12 += r10 * r5 (s)
    r10 = [r0+44]
    r11 = [r0+16]
    r10 += r11
    r13_r12 += r10 * r6 (s)
    r10 = [r0+40]
    r11 = [r0+20]
    r10 += r11
    r13_r12 += r10 * r7 (s)
    r10 = [r0+36]
    r11 = [r0+24]
    r10 += r11
    r13_r12 += r10 * r8 (s)
    r10 = [r0+32]
    r11 = [r0+28]
    r10 += r11
    r13_r12 += r10 * r9 (s)
    r13_r12 >>= 15
    [r1+0] += r12
    r10 = [r0+32]
    [r1+4] += r10
    r0 += 4
    r1 += 8
    if (--r14 != 0) goto 1b
    {pc, r15-r4} = [sp++]
