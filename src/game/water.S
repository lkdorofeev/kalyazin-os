/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Horizontal liquid planes in the controller compositor. The worker
 * still owns terrain spans and populates the same 20:12 depth buffer.
 * This code runs only for spans with invariant inverse depth. */
#if defined(__arm__) && !defined(C_WATER_SPANS)
    .syntax unified
    .arch armv5te
    .arm
    .text
    .align 5
    .global over_water
    .type over_water,%function
over_water:
    push {r4-r11,lr}
    ldr ip,[sp,#36]                @ Glaze
    ldr r8,[sp,#40]                @ epoch plus constant depth
    ldr r9,[sp,#44]                @ unsigned cutoff and Q12 slope
    add ip,ip,#8
    ldmia ip,{r4-r7}               @ u, v, du, dv
    ldr r10,=0x07e0f81f
    .align 5
1:
    ldr r11,[r1],#4
    and lr,r4,#0xf000
    and ip,r5,#0xf000
    subs r11,r8,r11,lsr #12
    bls 2f                         @ a solid sample at or nearer than water
    orr ip,lr,ip,lsl #4
    cmp r11,r9,lsr #16
    ldr lr,[r3,ip,lsr #10]         @ expanded lit RGB565 texel
    smulbblo r11,r9,r11            @ caller bounds positive operands to s16
    movhs r11,#0x11000             @ deep or clear sky behind surface
    ldrh ip,[r0]
    mov r11,r11,lsr #12
    add r11,r11,#11
    orr ip,ip,ip,lsl #16
    and ip,ip,r10
    sub lr,lr,ip
    mov ip,ip,lsl #5
    mla ip,lr,r11,ip               @ base*32 + (water-base)*opacity
    ldr lr,=0x02008010
    add ip,ip,lr
    and ip,r10,ip,lsr #5
    orr ip,ip,ip,lsr #16
    strh ip,[r0]
2:
    subs r2,r2,#1
    add r0,r0,#2
    add r4,r4,r6
    add r5,r5,r7
    bne 1b
    pop {r4-r11,pc}
    .size over_water,.-over_water
    .ltorg
#endif
    .section .note.GNU-stack,"",%progbits
