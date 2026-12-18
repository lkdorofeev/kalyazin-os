/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Prefetch cacheable RGB565. Use full 32-byte store bursts for fbdev.
 * Uncached/write-combined behaviour is determined by the WMT kernel mapping.
 * No RGB conversion table ever competes for L1. XR24 ignores the top byte. */
.syntax unified
.arch armv5te
.arm
.text
.p2align 5
.global vx_burst565
.type vx_burst565,%function
.macro pair src,lo,hi
    mov \hi,\src,lsr #16
    orr \hi,\hi,\hi,lsl #16
    mov \lo,\src,lsl #16
    orr \lo,\lo,\lo,lsr #16
.endm
vx_burst565:
    push {r4-r11}
1:  pld [r0,#64]
    ldmia r0!,{r4-r7}
    pair r7,r10,r11
    pair r6,r8,r9
    pair r5,r6,r7
    pair r4,r4,r5
    stmia r1!,{r4-r11}
    subs r3,r3,#8
    stmia r2!,{r4-r11}
    bne 1b
    pop {r4-r11}
    bx lr
.size vx_burst565,.-vx_burst565

.macro expand src,t
    and \t,\src,#0xf800
    and ip,\src,#0x07e0
    mov \t,\t,lsl #8
    and \src,\src,#31
    orr \t,\t,ip,lsl #5
    orr \src,\t,\src,lsl #3
.endm
.p2align 5
.global sb_dbl32
.type sb_dbl32,%function
sb_dbl32:
    push {r4-r11,lr}
1:  pld [r0,#64]
    ldrh r4,[r0],#2
    ldrh r6,[r0],#2
    ldrh r8,[r0],#2
    ldrh r10,[r0],#2
    expand r4,r5
    expand r6,r7
    expand r8,r9
    expand r10,r11
    mov r5,r4
    mov r7,r6
    mov r9,r8
    mov r11,r10
    stmia r1!,{r4-r11}
    subs r3,r3,#4
    stmia r2!,{r4-r11}
    bne 1b
    pop {r4-r11,pc}
.size sb_dbl32,.-sb_dbl32
.section .text.sb_line32,"ax",%progbits
.p2align 5
.global sb_line32
.type sb_line32,%function
sb_line32:
    push {r4-r11,lr}
1:  pld [r0,#64]
    ldrh r4,[r0],#2
    ldrh r5,[r0],#2
    ldrh r6,[r0],#2
    ldrh r7,[r0],#2
    expand r4,lr
    expand r5,lr
    expand r6,lr
    expand r7,lr
    ldrh r8,[r0],#2
    ldrh r9,[r0],#2
    ldrh r10,[r0],#2
    ldrh r11,[r0],#2
    expand r8,lr
    expand r9,lr
    expand r10,lr
    expand r11,lr
    subs r2,r2,#8
    stmia r1!,{r4-r11}
    bne 1b
    pop {r4-r11,pc}
.size sb_line32,.-sb_line32
.section .note.GNU-stack,"",%progbits
