/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Development worker only. The low halfword holds RGB565 and the high
 * halfword holds the same inverse-Z key relative to the row epoch. */
.macro tex8 offset,pre=0
    ldr r11,[r0,#\offset]
    mov r3,r8,lsr #10
    and ip,r5,#0xf000
    orr ip,ip,r4,lsr #20
    cmp r3,r11,lsr #16
.if \pre
    mov ip,ip,lsr #8
    add ip,r2,ip,lsl #1
    ldrhhi r11,[ip]
.else
    ldrbhi r11,[r2,ip,lsr #8]
.endif
    add r4,r4,r6
    add r5,r5,r7
    cmphi r11,#0
.if !\pre
    addhi ip,r1,r11,lsl #1
    ldrhhi r11,[ip]
.endif
    add r8,r8,r9
    orrhi r3,r11,r3,lsl #16
    strhi r3,[r0,#\offset]
.endm
.macro baked_scan name,hot
.p2align 5
.global \name
.type \name,%function
\name:
    pld [r2]
    mov r4,r4,lsl #16
    mov r6,r6,lsl #16
    tst r10,#1
    subne r0,r0,#4
    bne 2f
1:  tex8 0,\hot
2:  tex8 4,\hot
    add r0,r0,#8
    subs r10,r10,#2
    bgt 1b
    pop {r4-r11,pc}
.size \name,.-\name
.endm
baked_scan scan8_ready,0
baked_scan baked,1
