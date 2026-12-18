/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Assemble all spans for one convex, near-clipped actor face.
 * The projection and handedness are exactly those of actors.c.
 * One stack frame for all edges, one 32-byte STMIA per covered row.
 * Default layout has two interleaved [value,step] crossing edges, then first, last, row,
 *     bottom, stop, tag, brush, left pointer, right pointer and band index.
 * R11 holds the span count in its low half. polygon() has already reserved
 * bottom-top slots or folded the queue. Only this routine changes the count.
 */
#if defined(__arm__)
.syntax unified
.arch armv5te
.arm
.text
.p2align 5

/* Same normalization and three 16.16 Newton refinements as inv_pos().
 * d > 0. R0 in and out. R1, R2, R3 and IP scratch. */
.macro inverse tiny
    cmp r0,#4
    blo \tiny
    clz r1,r0
    ldr r2,=30840
    mov r0,r0,lsl r1
#ifdef ACTIVE_POSE
    @ Compute the negative seed in one signed 32 by 16 operation.
    @ Both operands are positive. R2 = floor(m*30840/65536) - 92521.
    ldr r3,=-92521
    mov r0,r0,lsr #15
    smlawb r2,r0,r2,r3
    rsb ip,r2,#0
    mul r3,r0,ip
    rsb r1,r1,#29
    smlawt ip,r2,r3,ip
#else
    mov r0,r0,lsr #15
    mul r3,r0,r2
    ldr r2,=92521
    rsb r1,r1,#29
    sub r2,r2,r3,lsr #16
    mul r3,r0,r2
    rsb ip,r2,#0
    smlawt ip,ip,r3,r2
#endif
    mul r3,r0,ip
    rsb r2,ip,#0
    smlawt r2,r2,r3,ip
    mul r3,r0,r2
    rsb ip,r2,#0
    smlawt ip,ip,r3,r2
    mov ip,ip,lsl #14
    mov r0,ip,lsr r1
.endm

/* Interpolate the position and derivative of a crossing edge. R5/R6 point
 * to the two endpoints. R0 is inverse delta Y and R1 is the sample weight.
 *
 * For every valid crossing, 0 <= offset < width. Across all normalized
 * mantissas m, ((m+1)*r-1)>>16 <= 65537 after the three original Newton
 * steps. Thus 0 <= weight <= 65537. Its signed low half PLUS 65536 when
 * weight >= 32768 gives the exact weight, including 65536 and 65537.
 * SMLAWB then ADDHS implements the same signed floor as SMULL >> 16.
 * C is shared by all attributes. For inverse >= 32768 retain SMULL for
 * derivatives and the initial weight, as a derivative is not bounded.
 *
 * X is stored with the +32767 edge rounding bias once. This preserves
 * the edge order and width. Undo it in the sample offset below. */
.macro edge_part offset,wide
    ldr r2,[r5,#\offset]
    ldr r3,[r6,#\offset]
    sub r3,r3,r2
    smlawb r4,r3,r1,r2
    addhs r4,r4,r3
    .if \wide
    smull ip,r3,r0,r3
    mov ip,ip,lsr #16
    orr ip,ip,r3,lsl #16
    .else
    smulwb ip,r3,r0
    .endif
    .if \offset==0
    add r4,r4,#32768
    sub r4,r4,#1
    .endif
    stmia r8!,{r4,ip}
.endm
#ifdef ACTIVE_POSE
/* Two independent attributes share each pair of loads. R5/R6 may
 * advance since .Lskip resets the previous endpoint from R10. The
 * first CMP keeps its carry for every ADDHS. Only the narrow path
 * can replace 64-bit derivative products with SMULWB. */
.macro paired_edge x
    ldmia r5!,{r2,r4}
    ldmia r6!,{r3,ip}
    sub r3,r3,r2
    sub ip,ip,r4
    smlawb r2,r3,r1,r2
    smlawb r4,ip,r1,r4
    addhs r2,r2,r3
    addhs r4,r4,ip
    smulwb r3,r3,r0
    smulwb ip,ip,r0
    .if \x
    add r2,r2,#32768
    sub r2,r2,#1
    .endif
    stmia r8!,{r2,r3,r4,ip}
.endm
.macro edge_steps wide
    cmp r1,#32768
    .if \wide
    edge_part 0,1
    edge_part 4,1
    edge_part 8,1
    edge_part 12,1
    .else
    paired_edge 1
    paired_edge 0
    .endif
.endm
#else
.macro edge_steps wide
    cmp r1,#32768
    edge_part 0,\wide
    edge_part 4,\wide
    edge_part 8,\wide
    edge_part 12,\wide
.endm
#endif
/* R9 is the row index in this band, always 0..239. One MLA computes
 * a + index*step bit for bit like index additions. No per-row rewrite
 * of either edge. Evaluate U, V and inverse Z only for covered rows. */
.macro advance dst,delta,result,wide,last
    .if \last
    ldmia r2,{\dst,ip}
    mla \dst,ip,r9,\dst
    ldmia r3,{\delta,ip}
    .else
    ldmia r2!,{\dst,r8}
    ldmia r3!,{\delta,ip}
    mla \dst,r8,r9,\dst
    .endif
    mla \delta,ip,r9,\delta
    sub \delta,\delta,\dst
    smlawb \dst,\delta,r1,\dst
    addhs \dst,\dst,\delta
    .if \wide
    smull ip,\delta,r0,\delta
    mov ip,ip,lsr #16
    orr \result,ip,\delta,lsl #16
    .else
    smulwb \result,\delta,r0
    .endif
.endm
.macro sample wide
    cmp r1,#32768
#ifdef ACTIVE_POSE
    @ Interleave U and V. Keep both left-edge derivatives available
    @ until their respective MLAs. Preserve the original Q16 floors.
    ldmia r2!,{r4,r5,r6,r8}
    ldmia r3!,{r7,ip}
    mla r4,r5,r9,r4
    mla r5,r8,r9,r6
    mla r6,ip,r9,r7
    ldmia r3!,{r7,ip}
    sub r6,r6,r4
    smlawb r4,r6,r1,r4
    mla r7,ip,r9,r7
    addhs r4,r4,r6
    sub r7,r7,r5
    .if \wide
    smull ip,r6,r0,r6
    mov ip,ip,lsr #16
    orr r6,ip,r6,lsl #16
    .else
    smulwb r6,r6,r0
    .endif
    smlawb r5,r7,r1,r5
    addhs r5,r5,r7
    .if \wide
    smull ip,r7,r0,r7
    mov ip,ip,lsr #16
    orr r7,ip,r7,lsl #16
    .else
    smulwb r7,r7,r0
    .endif
#else
    advance r4,r6,r6,\wide,0
    advance r5,r7,r7,\wide,0
#endif
    advance r8,r2,r9,\wide,1
.endm

.global actor_poly
.type actor_poly,%function
actor_poly:
    push {r4-r11,lr}
#ifdef ACTIVE_POSE
    @ Slots 0..11 hold left/right edge pointers and the initial counter,
    @ 12..75 the two [value,step] edges, 76..87 the limit and End range,
    @ 88..107 the tag and brush. Total stack with saved registers is 144.
    @ R11 bits 0..15 are count (<16384), 16..23 current Y (<=240),
    @ 24..31 the negative number of rows remaining, zero between bands.
    sub sp,sp,#108
    ldr r4,[sp,#144]                @ fifth arg
    add r1,r1,r1,lsl #2
    add r1,r0,r1,lsl #2
    str r0,[sp,#80]
    str r1,[sp,#84]
    mov r1,r2,lsr #16
    str r1,[sp,#76]
    ldmia r4,{r4-r7}
    add r8,sp,#88
    stmia r8,{r3-r7}
    ldr r11,[r7]
    orr r11,r11,r2,lsl #16
.Lband:
    add r0,sp,#76
    ldmia r0,{r9,r10,lr}          @ stop, current End, past end
    bic r7,r11,#255
    bic r7,r7,#65280
    add r7,r7,#32768
    sub r5,lr,#20
    add r8,sp,#12
#else
    sub sp,sp,#116
    ldr r4,[sp,#152]                @ fifth arg
    add r1,r1,r1,lsl #2
    add r1,r0,r1,lsl #2
    str r0,[sp,#64]
    str r1,[sp,#68]
    mov r0,r2,lsl #16
    add r0,r0,#32768
    mov r1,r2,lsr #16
    str r0,[sp,#72]
    str r1,[sp,#76]
    ldmia r4,{r4-r7}
    add r8,sp,#84
    stmia r8,{r3-r7}
    ldr r11,[r7]
.Lband:
    add r0,sp,#64
    ldmia r0,{r10,lr}             @ current End, past end
    ldr r7,[sp,#72]                @ first sample y, 16.16
    ldr r9,[sp,#76]                @ stop, integer exclusive
    sub r5,lr,#20
    mov r8,sp
#endif
.Ledge:
    ldr r1,[r5,#16]
    ldr r2,[r10,#16]
    @ Opposite signs select precisely low <= sample < high.
    sub r3,r7,r1
    sub ip,r7,r2
    eors r0,r3,ip
    bpl .Lskip
    cmp r3,#0
    movpl r6,r10
    movmi r6,r5
    movmi r5,r10
    movpl r4,r3
    movmi r4,ip
    subpl r0,r2,r1
    submi r0,r1,r2
    movmi r2,r1
    add r3,r2,#32768
    sub r3,r3,#1
    cmp r9,r3,asr #16
    movgt r9,r3,asr #16
    inverse .Ltiny_edge
    cmp r0,#32768
    bhs .Lwide_edge
    smulwb r1,r4,r0
    edge_steps 0
.Ledge_done:
#ifdef ACTIVE_POSE
    add r0,sp,#76
    cmp r8,r0
#else
    add r0,sp,#64
    cmp r8,r0
#endif
    beq .Lspan_start
.Lskip:
    mov r5,r10
    add r10,r10,#20
    cmp r10,lr
    blo .Ledge
    b .Lexit
.Lspan_start:
#ifdef ACTIVE_POSE
    @ Every selected band contains 1..240 rows. Save the initial
    @ high byte with the ordered edges. Subtract it once per row
    @ to recover the original 0-based interpolation index.
    ldr r0,[sp,#12]
    ldr r1,[sp,#44]
    add r2,sp,#12
    add r3,sp,#44
    cmp r0,r1
    addgt r2,sp,#44
    addgt r3,sp,#12
    rsb r4,r9,r11,lsr #16
    orr r11,r11,r4,lsl #24
    and r4,r4,#255
    stmia sp,{r2-r4}
.Lrow:
    ldmia sp,{r4,r5,r9}
    ldmia r4!,{r6,r8}
    ldmia r5!,{r7,ip}
    rsb r9,r9,r11,lsr #24
#else
    ldr r0,[sp]
    ldr r1,[sp,#32]
    mov r2,sp
    add r3,sp,#32
    cmp r0,r1
    strle r2,[sp,#104]
    strle r3,[sp,#108]
    strgt r3,[sp,#104]
    strgt r2,[sp,#108]
    str r9,[sp,#80]
    mov r9,#0
.Lrow:
    add r1,sp,#104
    ldmia r1,{r4,r5}
    ldmia r4!,{r6,r8}
    ldmia r5!,{r7,ip}
#endif
    mla r6,r8,r9,r6
    mla r7,ip,r9,r7
    movs r1,r6,asr #16
    movmi r1,#0
    mov r2,r7,asr #16
    cmp r2,#400
    movgt r2,#400
#ifdef ACTIVE_POSE
    @ On the fallthrough 0 <= x0 < x1 <= 400. Thus C is clear until
    @ RSC below and 31 - ((x1 - 1) >> 4) equals (512 - x1) >> 4.
    subs r8,r1,r2
    bge .Lnext_row
    add r11,r11,#1
    sub r10,r1,r8,lsl #16
    rsb r2,r2,#512
    mov r2,r2,lsr #4
#else
    subs r8,r2,r1                  @ n > 0
    ble .Lnext_row
    add r11,r11,#1
    orr r10,r1,r8,lsl #16
    sub r2,r2,#1
    mov r2,r2,lsr #4
    rsb r2,r2,#31
#endif
    mvn r3,#0
    mov ip,r1,lsr #4
    mov ip,r3,lsr ip
    and lr,ip,r3,lsl r2
    @ ((x0 + 1) << 16) - 1 - (left + 32767) = x0*ONE + HALF - left.
    add r8,r1,#1
#ifdef ACTIVE_POSE
    rsc r8,r6,r8,lsl #16
#else
    rsb r8,r6,r8,lsl #16
    sub r8,r8,#1
#endif
    sub r0,r7,r6
    inverse .Ltiny_span
.Lspan_weight:
    mov r2,r4
    mov r3,r5
#ifndef ACTIVE_POSE
    str r9,[sp,#112]
#endif
    cmp r0,#32768
    bhs .Lwide_step
    smulwb r1,r8,r0
    sample 0
.Lappend:
#ifdef ACTIVE_POSE
    @ STRH writes only the low count. Index the span array with those
    @ same sixteen bits and retain the packed state across STMIA.
    add r0,sp,#88
    ldmia r0,{r0-r3}              @ tag, pool, heads, mask
    mov ip,r11,lsl #8
    cmp r10,#131072
    movlo r9,#0
    mov ip,ip,lsr #24
    add r2,r2,ip,lsl #1
    add r3,r3,ip,lsl #2
    mov ip,r11,lsl #16
    add r1,r1,ip,lsr #11
    ldrh ip,[r2]
    strh r11,[r2]
    mov r2,r11
    orr r10,r10,r0,lsl #16
    mov r0,r0,lsr #16
    orr r11,ip,r0,lsl #16
    ldr ip,[r3]
    stmia r1,{r4-r11}
    orr ip,ip,lr
    str ip,[r3]
    mov r11,r2
.Lnext_row:
    add r11,r11,#65536
    @ Y and count cannot carry. The last row wraps the high byte.
    adds r11,r11,#16777216
    bcc .Lrow
    ldr r0,[sp,#76]
    cmp r0,r11,lsr #16
    bgt .Lband
.Lexit:
    ldr r0,[sp,#104]
    bic r11,r11,#0xff0000
    str r11,[r0]
    add sp,sp,#108
#else
    add r0,sp,#84
    ldmia r0,{r0-r3}              @ tag, pool, heads, mask
    ldr ip,[sp,#72]
    cmp r10,#131072
    movlo r9,#0
    mov ip,ip,lsr #16
    add r2,r2,ip,lsl #1
    add r3,r3,ip,lsl #2
    ldrh ip,[r2]
    strh r11,[r2]
    add r1,r1,r11,lsl #5
    mov r2,r11
    orr r10,r10,r0,lsl #16
    mov r0,r0,lsr #16
    orr r11,ip,r0,lsl #16
    ldr ip,[r3]
    orr ip,ip,lr
    str ip,[r3]
    stmia r1,{r4-r11}
    mov r11,r2
    ldr r9,[sp,#112]
.Lnext_row:
    ldr r7,[sp,#72]
    ldr r8,[sp,#80]
    add r7,r7,#65536
    add r9,r9,#1
    str r7,[sp,#72]
    cmp r8,r7,lsr #16
    bgt .Lrow
    ldr r0,[sp,#76]
    cmp r8,r0
    blt .Lband
.Lexit:
    ldr r0,[sp,#100]
    str r11,[r0]
    add sp,sp,#116
#endif
    pop {r4-r11,pc}
.Ltiny_edge:
    mvn r0,#0xc0000000
.Lwide_edge:
    smull r1,r3,r0,r4
    mov r1,r1,lsr #16
    orr r1,r1,r3,lsl #16
    edge_steps 1
    b .Ledge_done
.Ltiny_span:
    mvn r0,#0xc0000000
    b .Lspan_weight
.Lwide_step:
    smull r1,ip,r0,r8
    mov r1,r1,lsr #16
    orr r1,r1,ip,lsl #16
    sample 1
    b .Lappend
.ltorg
.size actor_poly,.-actor_poly

/* Revisit only the player's close equipment. Match the worker's
 * complete depth+shade+index word before writing. Row pointers start
 * at the first sample. R4 carries U in its top half like actor_line.
 * A zero table entry denotes a hole even if its depth is tied. */
.p2align 4
.global cloth_span
.type cloth_span,%function
cloth_span:
    push {r4-r10,lr}
    ldmia r0,{r4-r10}
    ldr lr,[sp,#32]
    mov r4,r4,lsl #16
    mov r6,r6,lsl #16
    mov r10,r10,lsl #4
    mov r10,r10,lsr #20
    add r8,r8,lr,lsl #10
.Lcloth:
    mov r0,r4,lsr #28
    and ip,r5,#0xf000
    orr r0,r0,ip,lsr #8
    ldr ip,[r1,r0,lsl #2]
    ldr lr,[r2],#4
    mov r0,r8,lsr #10
    add r4,r4,r6
    eor lr,lr,r0,lsl #12
    add r5,r5,r7
    cmp ip,#0x10000
    cmphs lr,ip,lsr #16
    strheq ip,[r3]
    add r3,r3,#2
    add r8,r8,r9
    subs r10,r10,#1
    bne .Lcloth
    pop {r4-r10,pc}
.size cloth_span,.-cloth_span
#endif
.section .note.GNU-stack,"",%progbits
