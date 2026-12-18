/* ARM926EJ-S, little-endian ARMv5TE, AAPCS.
 * sb_fade_xrgb(a565,b565,out8888,lut,n,step)
 * Four-byte aligned, n a positive multiple of 16. For 3/4, swap the
 * inputs and select step 1. Never read back from the scanout buffer. */
#ifdef __arm__
.syntax unified
.arch armv5te
.arm
.text
.p2align 5
.global sb_fade_xrgb
.type sb_fade_xrgb,%function

/* Two RGB565 pixels in a word. Clear the low bit of each of the six
 * components before shifting. a & ~(a ^ b) is a & b, so the final
 * average can reuse both source registers. */
.macro fade_half a,b
    eor \b,\a,\b
    bic \a,\a,\b
    and \b,\b,ip
    add \a,\a,\b,lsr #1
.endm

/* First half of a quarter mix. Keep a live for the second floor. */
.macro fade_keep a,b,tmp
    eor \tmp,\a,\b
    and \b,\a,\b
    and \tmp,\tmp,ip
    add \b,\b,\tmp,lsr #1
.endm

/* Expand all eight pixels via the panel's exact lookup table. Position
 * the low index in bits 31:16 and use a shifted address, avoiding an
 * extra mask register. Each dependent use is after independent loads. */
.macro fade_write last
    mov r5,r4,lsr #16
    mov r4,r4,lsl #16
    mov r7,r6,lsr #16
    mov r6,r6,lsl #16
    ldr r4,[r3,r4,lsr #14]
    ldr r5,[r3,r5,lsl #2]
    mov r9,r8,lsr #16
    mov r8,r8,lsl #16
    ldr r6,[r3,r6,lsr #14]
    ldr r7,[r3,r7,lsl #2]
    mov r11,r10,lsr #16
    mov r10,r10,lsl #16
    ldr r8,[r3,r8,lsr #14]
    ldr r9,[r3,r9,lsl #2]
    ldr r10,[r3,r10,lsr #14]
    ldr r11,[r3,r11,lsl #2]
.if \last
    subs lr,lr,#16
.else
    pld [r1,#48]
.endif
    stmia r2!,{r4-r11}
.endm

.macro fade_octet quarter,last
    ldmia r0!,{r4,r6,r8,r10}
.if \quarter
    /* Hold back the fourth B word to free r11 for the first pair.
     * Once that pair is complete, r5 is free for the other three. */
    ldmia r1!,{r5,r7,r9}
    fade_keep r4,r5,r11
    ldr r11,[r1],#4
    fade_half r4,r5
    fade_keep r6,r7,r5
    fade_keep r8,r9,r5
    fade_keep r10,r11,r5
.else
    ldmia r1!,{r5,r7,r9,r11}
    fade_half r4,r5
.endif
    fade_half r6,r7
    fade_half r8,r9
    fade_half r10,r11
    fade_write \last
.endm

sb_fade_xrgb:
    push {r4-r12,lr}
    ldr r4,[sp,#44]
    ldr lr,[sp,#40]
    ldr ip,=0xf7def7de
    cmp r4,#2
    beq .Lfade_middle
.p2align 5
.Lfade_quarter:
    pld [r0,#64]
    fade_octet 1,0
    fade_octet 1,1
    bne .Lfade_quarter
    pop {r4-r12,lr}
    bx lr
.p2align 5
.Lfade_middle:
    pld [r0,#64]
    fade_octet 0,0
    fade_octet 0,1
    bne .Lfade_middle
    pop {r4-r12,lr}
    bx lr
.size sb_fade_xrgb,.-sb_fade_xrgb
.ltorg

/* Same arguments, with just the two 256-entry tables built in overlay_mix.
 * The complete-table entry above remains the arbitrary-LUT reference. */
.p2align 5
.global sb_fade_split
.type sb_fade_split,%function

/* RGB565 to XRGB8888 is a bitwise expansion. Splitting green across
 * the two byte lookups works even with the low replicated bits.
 * Use two 1024-byte tables instead of a 256 KiB random read. */
.macro split_four
    and r5,r4,#0xff0000
    and r7,r4,#0xff00
    mov r8,r4,lsr #24
    and r4,r4,#255
    ldr r4,[r3,r4,lsl #2]
    ldr r7,[r10,r7,lsr #6]
    ldr r5,[r3,r5,lsr #14]
    ldr r8,[r10,r8,lsl #2]
    and r9,r6,#0xff00
    mov r11,r6,lsr #24
    orr r4,r4,r7
    and r7,r6,#0xff0000
    and r6,r6,#255
    ldr r6,[r3,r6,lsl #2]
    ldr r9,[r10,r9,lsr #6]
    ldr r7,[r3,r7,lsr #14]
    ldr r11,[r10,r11,lsl #2]
    orr r5,r5,r8
    orr r6,r6,r9
    orr r7,r7,r11
    stmia r2!,{r4-r7}
.endm
.macro split_blend quarter
    ldmia r0!,{r4,r6}
    ldmia r1!,{r5,r7}
.if \quarter
    fade_keep r4,r5,r8
    fade_keep r6,r7,r8
.endif
    fade_half r4,r5
    fade_half r6,r7
    split_four
.endm
.macro split_pass quarter
.p2align 5
1:
    pld [r0,#64]
    split_blend \quarter
    split_blend \quarter
    pld [r1,#48]
    split_blend \quarter
    subs lr,lr,#16
    split_blend \quarter
    bne 1b
    pop {r4-r12,lr}
    bx lr
.endm
sb_fade_split:
    push {r4-r12,lr}
    ldr r4,[sp,#44]
    ldr lr,[sp,#40]
    add r10,r3,#1024
    ldr ip,=0xf7def7de
    cmp r4,#2
    beq 2f
    split_pass 1
2:
    split_pass 0
.size sb_fade_split,.-sb_fade_split
.ltorg

/* The two fade endpoints have the same color expansion as interior
 * frames. Here r0 is the RGB565 source, r1 the positive multiple of
 * 16 pixels, r2 the linear destination and r3 the split table. */
.p2align 5
.global sb_scene_xrgb
.type sb_scene_xrgb,%function
sb_scene_xrgb:
    push {r4-r11}
    add r10,r3,#1024
1:  pld [r0,#64]
    .rept 4
        ldmia r0!,{r4,r6}
        split_four
    .endr
    subs r1,r1,#16
    bne 1b
    pop {r4-r11}
    bx lr
.size sb_scene_xrgb,.-sb_scene_xrgb
#endif
.section .note.GNU-stack,"",%progbits
