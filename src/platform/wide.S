/* Write the even scanlines of the inactive page, or a single half-height
 * RGB565 conversion source. RGB565 input length must be a positive multiple of 16. */
.syntax unified
.arch armv5te
.arm
.text
/* Stage RGB565 in 32-byte bursts. Halfword loads already zero
 * extend each word. This avoids a pair of shifts per source pair and
 * the load/multiple interlock on the ARM926EJ-S. 400 is a multiple of 16. */
.macro pair_tile
.rept 2
    pld [r0,#64]
    ldrh r4,[r0]
    ldrh r5,[r0,#2]
    ldrh r6,[r0,#4]
    ldrh r7,[r0,#6]
    ldrh r8,[r0,#8]
    ldrh r9,[r0,#10]
    ldrh r10,[r0,#12]
    ldrh r11,[r0,#14]
    add r0,r0,#16
.irp v,r4,r5,r6,r7,r8,r9,r10,r11
    orr \v,\v,\v,lsl #16
.endr
    stmia r1!,{r4-r11}
.endr
.endm
.p2align 5
.global sb_wide16
.type sb_wide16,%function
sb_wide16:
    push {r4-r11}
1:
    pair_tile
    subs r2,r2,#16
    bne 1b
    pop {r4-r11}
    bx lr
.size sb_wide16,.-sb_wide16
.p2align 5
.global sb_wide32
.type sb_wide32,%function
sb_wide32:
    push {r4-r11}
1:  pld [r0,#64]
    ldrh r4,[r0],#2
    ldrh r6,[r0],#2
    ldrh r8,[r0],#2
    ldrh r10,[r0],#2
.macro unpack x,y
    and \y,\x,#0xf800
    and ip,\x,#0x7e0
    mov \y,\y,lsl #8
    and \x,\x,#31
    orr \y,\y,ip,lsl #5
    orr \x,\y,\x,lsl #3
    mov \y,\x
.endm
    unpack r4,r5
    unpack r6,r7
    unpack r8,r9
    unpack r10,r11
    subs r2,r2,#4
    stmia r1!,{r4-r11}
    bne 1b
    pop {r4-r11}
    bx lr
.size sb_wide32,.-sb_wide32
/* r0 and r1 point at the first input and output rows in this band.
 * r2 addresses MSB-first dirty words. r3 is the positive row count.
 * Every high bit covers 32 input bytes and 64 output bytes. Move both
 * cursors over holes without touching memory, then consume complete
 * adjacent runs using the next bit as the branch condition. */
.section .text.sb_wide_tiles,"ax",%progbits
.p2align 5
.global sb_wide_tiles
.type sb_wide_tiles,%function
sb_wide_tiles:
    cmp r3,#0
    bxle lr
    push {r4-r11,lr}
1:  ldr r12,[r2],#4
    add lr,r0,#800
    bics r12,r12,#127
    beq 4f
2:  clz r4,r12
    add r0,r0,r4,lsl #5
    add r1,r1,r4,lsl #6
    mov r12,r12,lsl r4
3:  pair_tile
    movs r12,r12,lsl #1
    bmi 3b
    bne 2b
4:  sub r4,lr,r0
    mov r0,lr
    add r1,r1,r4,lsl #1
    subs r3,r3,#1
    bne 1b
    pop {r4-r11,pc}
.size sb_wide_tiles,.-sb_wide_tiles
.section .note.GNU-stack,"",%progbits
