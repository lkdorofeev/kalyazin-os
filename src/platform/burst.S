/* ARMv5TE / AAPCS, RGB565 input. n must be positive and divisible by 8.
 * Each stmia writes a contiguous 32-byte cache line. The live WMT scanout
 * uses XRGB8888, so keep an equally unrolled lookup version for that ABI. */
#ifdef __arm__
.syntax unified
.arch armv5te
.arm
.text
.p2align 5
.global sb_burst565
.type sb_burst565,%function
.macro pair src,lo,hi
    mov \hi, \src, lsr #16
    orr \hi, \hi, \hi, lsl #16
    mov \lo, \src, lsl #16
    orr \lo, \lo, \lo, lsr #16
.endm
sb_burst565:
    push {r4-r11}
1:  pld [r0,#64]
    ldmia r0!, {r4-r7}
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
.size sb_burst565,.-sb_burst565
.p2align 5
.global sb_burst8888
.type sb_burst8888,%function
sb_burst8888:
    push {r4-r11}
    ldr ip,[sp,#32]
2:  pld [r0,#64]
    ldrh r4,[r0],#2
    ldrh r6,[r0],#2
    ldrh r8,[r0],#2
    ldrh r10,[r0],#2
    ldr r4,[ip,r4,lsl #2]
    ldr r6,[ip,r6,lsl #2]
    ldr r8,[ip,r8,lsl #2]
    ldr r10,[ip,r10,lsl #2]
    mov r5,r4
    mov r7,r6
    mov r9,r8
    mov r11,r10
    stmia r1!,{r4-r11}
    subs r3,r3,#4
    stmia r2!,{r4-r11}
    bne 2b
    pop {r4-r11}
    bx lr
.size sb_burst8888,.-sb_burst8888
.p2align 5
.global sb_xrgb
.type sb_xrgb,%function
sb_xrgb:
    push {r4-r11}
3:  pld [r0,#64]
    ldrh r4,[r0],#2
    ldrh r5,[r0],#2
    ldrh r6,[r0],#2
    ldrh r7,[r0],#2
    ldr r4,[r3,r4,lsl #2]
    ldr r5,[r3,r5,lsl #2]
    ldr r6,[r3,r6,lsl #2]
    ldr r7,[r3,r7,lsl #2]
    ldrh r8,[r0],#2
    ldrh r9,[r0],#2
    ldrh r10,[r0],#2
    ldrh r11,[r0],#2
    ldr r8,[r3,r8,lsl #2]
    ldr r9,[r3,r9,lsl #2]
    ldr r10,[r3,r10,lsl #2]
    ldr r11,[r3,r11,lsl #2]
    subs r2,r2,#8
    stmia r1!,{r4-r11}
    bne 3b
    pop {r4-r11}
    bx lr
.size sb_xrgb,.-sb_xrgb
/* r0 RGB565 row, r1 destination, r2 byte offsets, r3 conversion table.
 * Fetch offsets, samples and colors in groups, with three independent
 * loads between dependent operations on ARM926. */
.p2align 5
.global sb_zoom_xrgb
.type sb_zoom_xrgb,%function
sb_zoom_xrgb:
    push {r4-r11}
    ldr ip,[sp,#32]
4:  ldrh r4,[r2],#2
    ldrh r5,[r2],#2
    ldrh r6,[r2],#2
    ldrh r7,[r2],#2
    ldrh r4,[r0,r4]
    ldrh r5,[r0,r5]
    ldrh r6,[r0,r6]
    ldrh r7,[r0,r7]
    ldr r4,[r3,r4,lsl #2]
    ldr r5,[r3,r5,lsl #2]
    ldr r6,[r3,r6,lsl #2]
    ldr r7,[r3,r7,lsl #2]
    ldrh r8,[r2],#2
    ldrh r9,[r2],#2
    ldrh r10,[r2],#2
    ldrh r11,[r2],#2
    ldrh r8,[r0,r8]
    ldrh r9,[r0,r9]
    ldrh r10,[r0,r10]
    ldrh r11,[r0,r11]
    ldr r8,[r3,r8,lsl #2]
    ldr r9,[r3,r9,lsl #2]
    ldr r10,[r3,r10,lsl #2]
    ldr r11,[r3,r11,lsl #2]
    subs ip,ip,#8
    stmia r1!,{r4-r11}
    bne 4b
    pop {r4-r11}
    bx lr
.size sb_zoom_xrgb,.-sb_zoom_xrgb

/* On the smaller frames of a zoom, sparse source samples compete with
 * the offset array and palette. Load eight offsets in a single burst,
 * then issue all eight texel reads before following any palette index.
 * r2 points at an aligned table of little-endian 16-bit byte offsets. */
.section .text.sb_zoom_packed,"ax",%progbits
.p2align 5
.global sb_zoom_packed
.type sb_zoom_packed,%function
sb_zoom_packed:
    push {r4-r11,lr}
    ldr lr,[sp,#36]
    ldr ip,=0xffff
.p2align 5
5:  ldmia r2!,{r4,r6,r8,r10}
    mov r5,r4,lsr #16
    mov r7,r6,lsr #16
    mov r9,r8,lsr #16
    mov r11,r10,lsr #16
    and r4,r4,ip
    and r6,r6,ip
    and r8,r8,ip
    and r10,r10,ip
    ldrh r4,[r0,r4]
    ldrh r5,[r0,r5]
    ldrh r6,[r0,r6]
    ldrh r7,[r0,r7]
    ldrh r8,[r0,r8]
    ldrh r9,[r0,r9]
    ldrh r10,[r0,r10]
    ldrh r11,[r0,r11]
    ldr r4,[r3,r4,lsl #2]
    ldr r5,[r3,r5,lsl #2]
    ldr r6,[r3,r6,lsl #2]
    ldr r7,[r3,r7,lsl #2]
    ldr r8,[r3,r8,lsl #2]
    ldr r9,[r3,r9,lsl #2]
    ldr r10,[r3,r10,lsl #2]
    ldr r11,[r3,r11,lsl #2]
    subs lr,lr,#8
    stmia r1!,{r4-r11}
    bne 5b
    pop {r4-r11,pc}
.size sb_zoom_packed,.-sb_zoom_packed
.ltorg
#endif
.section .note.GNU-stack,"",%progbits
