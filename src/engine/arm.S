/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "code_layout.h"
/* 16.16 affine steps. All input to these inner loops is integer. */
.syntax unified
.arch armv5te
.arm
.text
.p2align AUX_ALIGN
/* Full precision normalized Q16.16 for the fractional Z and U/V end
 * points. SMLAWB performs r += r*(1-m*r) in one DSP instruction.
 * The error is bounded by 513, so the low 16 bits alone are sufficient.
 * No stack, signed inputs including negative near-clip deltas. */
.global recip
.type recip,%function
recip:
    add r1,r0,#3
    cmp r1,#6
    bls 9f
    cmp r0,#0
    rsblt r0,r0,#0
    clz r1,r0
    mov r0,r0,lsl r1
    mov ip,r0,lsr #24
    ldr r2,=seedtab
    bic ip,ip,#129
    ldrh r2,[r2,ip]
    mov r0,r0,lsr #15
    @ Only bits 16 through 31 are used as the signed error. Negate the
    @ coefficient rather than the product to keep floor rounding exact.
#ifdef SEED_DSP
    @ For 32768<=r<65536, m+((m*(int16_t)r)>>16) = (m*r)>>16.
    @ This holds for every seed and first refinement in seeds.inc.
    smlawb r3,r0,r2,r0
    rsb ip,r2,#0
    smlawb ip,ip,r3,r2
    smlawb r3,r0,ip,r0
    rsb r2,ip,#0
    smlawb r2,r2,r3,ip
#else
    mul r3,r0,r2
    rsb ip,r2,#0
    smlawt ip,ip,r3,r2
    mul r3,r0,ip
    rsb r2,ip,#0
    smlawt r2,r2,r3,ip
#endif
    sub r3,r1,#15
    rsb ip,r3,#0
    mov r0,r2,lsl r3
    orr r0,r0,r2,lsr ip
    rsblt r0,r0,#0
    bx lr
9:  cmp r0,#0
    mvn r0,#0x80000000
    rsblt r0,r0,#0
    bx lr
.ltorg
.size recip,.-recip
#ifndef INLINE_UV
/* Z endpoints have already passed the positive test in the scanline
 * caller. Move the scale left by fourteen in advance so the final
 * renormalization always uses a right shift. Saturate for 1..3. */
.p2align AUX_ALIGN
.global recip_pos
.type recip_pos,%function
recip_pos:
    clz r1,r0
#ifdef RECIP_RUN
    @ Called only by terrain_span. Clamp to the old Newton path when
    @ fewer than RECIP_RUN bits will be discarded, or in small mode.
    ldr r2,[r11,#76]
    cmp r1,#(15-RECIP_RUN)
    bhi .Lnewton_depth
    cmp r2,#0
    beq .Lnewton_depth
    mov r3,r0,lsl r1
    mov r3,r3,lsl #1
    mov ip,r3,lsr #(15+RECIP_RUN)
    bic ip,ip,#1
    ldrh r2,[r2,ip]
    mov r3,r3,lsr #16
    rsb r1,r1,#15
    mov r3,r3,lsl #(32-RECIP_RUN)
    cmp r3,r2,lsl #(32-RECIP_RUN)
    subhi r2,r2,#(1<<RECIP_RUN)
    mov r0,r2,lsr r1
    bx lr
.Lnewton_depth:
#endif
    ldr r2,=seedtab
    mov r0,r0,lsl r1
    mov ip,r0,lsr #24
    bic ip,ip,#129
    ldrh r2,[r2,ip]
    mov r0,r0,lsr #15
    rsbs r1,r1,#29
#ifdef SEED_DSP
    @ For 32768<=r<65536, m+((m*(int16_t)r)>>16) = (m*r)>>16.
    @ This holds for every seed and first refinement in seeds.inc.
    smlawb r3,r0,r2,r0
    rsb ip,r2,#0
    smlawb ip,ip,r3,r2
    smlawb r3,r0,ip,r0
    rsb r2,ip,#0
    smlawb r2,r2,r3,ip
#else
    mul r3,r0,r2
    rsb ip,r2,#0
    smlawt ip,ip,r3,r2
    mul r3,r0,ip
    rsb r2,ip,#0
    smlawt r2,r2,r3,ip
#endif
    mov r2,r2,lsl #14
    movpl r0,r2,lsr r1
    mvnmi r0,#0x80000000
    bx lr
.ltorg
.size recip_pos,.-recip_pos
#endif
#ifdef INLINE_NORMAL
.section .text.normalized,"ax",%progbits
#endif
.p2align AUX_ALIGN
/* Return a reciprocal mantissa and exponent before rounding to a slope.
 * Keep all 32 bits of dy in the final refinement:
 * r0 = 2^61 / (d << clz(d)) and r1 = clz(d). d is strictly positive. */
.global normalized
.type normalized,%function
.macro normalize_step
#ifdef INLINE_NORMAL
    ldr r3,=seedtab
#endif
    clz r1,r0
    mov r2,r0,lsl r1
#ifndef INLINE_NORMAL
    ldr r3,=seedtab
#endif
    mov r0,r2,lsr #24
    bic r0,r0,#129
    ldrh r3,[r3,r0]
    mov r0,r2,lsr #15
#ifdef SEED_DSP
    smlawb ip,r0,r3,r0
    rsb r0,r3,#0
    smlawb r0,r0,ip,r3
#else
    mul ip,r0,r3
    rsb r0,r3,#0
    smlawt r0,r0,ip,r3
#endif
#ifdef NORMAL_DSP
    @ At this step r0 is in [32768,65532] for every m>>15, so its
    @ signed low half equals r0-65536. With m = (uint32_t)r2, the
    @ next pair gives floor(m*r0 / 2^16) mod 2^32, exactly.
    smlawb r3,r2,r0,r2
    mov ip,#0x20000000
    add r3,r3,r0,lsl #16
    sub ip,ip,r3,lsr #2
    mov ip,ip,lsl #1
    @ Twice the residual times r0, shifted down by 16, is precisely
    @ the high word of ((r0<<14) * (residual<<3)), negatives too.
    smlawb r3,ip,r0,ip
    add r0,r3,r0,lsl #14
#else
    mov r0,r0,lsl #14
    umull r3,ip,r0,r2
    rsb ip,ip,#0x20000000
    mov ip,ip,lsl #3
    smull r2,r3,r0,ip
    add r0,r0,r3
#endif
.endm
normalized:
    normalize_step
    bx lr
.ltorg
.size normalized,.-normalized
#ifdef INLINE_NORMAL
    @ The exported symbol remains available for tests. In a renderer link
    @ with --gc-sections its unused out-of-line body is discarded.
#define DO_NORMALIZE normalize_step
.text
#else
#define DO_NORMALIZE bl normalized
#endif
.p2align 2
.global ray_steps
.type ray_steps,%function
ray_steps:
    push {r4-r11,lr}
    mov r11,r0
    ldmia r11,{r0-r2}       @ three next intersection times
    ldr r8,[r11,#80]        @ Aim
    mov r9,#0
    str r9,[r8,#24]
    str r9,[r8,#28]
    mov r10,#24
1:  cmp r0,r1
    movle r3,#0
    movgt r3,#4
    movle r4,r0
    movgt r4,r1
    cmp r2,r4
    movlt r3,#8
    movlt r4,r2
    cmp r4,#0x60000         @ six block reach
    bhi 5f
    str r4,[r8,#32]
    add ip,r11,#36
    ldmia ip,{r5-r7}
    add lr,r8,#12
    stmia lr,{r5-r7}        @ previous cell for placement
    add ip,r11,r3
    ldr r5,[ip,#36]
    ldr r6,[ip,#24]
    ldr r7,[ip,#48]
    add r5,r5,r6
    cmp r5,r7
    bhs 5f
    str r5,[ip,#36]
    ldr r5,[ip,#12]
    cmp r3,#4
    addlt r0,r0,r5
    addeq r1,r1,r5
    addgt r2,r2,r5
    add ip,r11,#36
    ldmia ip,{r4-r7}        @ x,y,z,width
    ldr ip,[r11,#60]        @ optional column indirection table
    cmp ip,#0
    bne .Lland
    ldr ip,[r11,#56]        @ length
    smlabb r9,r5,ip,r6      @ y*length+z. Do not truncate this result.
    mla r9,r7,r9,r4
    b .Lfetch
.Lland:
    mov r9,r6,lsr #4
    add r9,r9,r9,lsl #2
    mov r7,r4,lsr #4
    add r9,r7,r9,lsl #1
    ldrb r9,[ip,r9]
    subs r9,r9,#1
    bmi 5f
    and ip,r4,#15
    and r7,r6,#15
    orr ip,ip,r7,lsl #4
    orr ip,ip,r5,lsl #8
    ldr r7,[r11,#52]         @ ray.dim[1], active height in blocks
    mov r7,r7,lsl #8          @ 16 x height x 16 per slot
    mla r9,r7,r9,ip
.Lfetch:
    ldr ip,[r11,#72]
    add ip,ip,r9,lsl #1
    ldrh r9,[ip]
    ldr ip,[r11,#76]
    ldrb ip,[ip,r9]
    tst ip,#1
    bne 3f
    subs r10,r10,#1
    bne 1b
5:  mov r0,#0
    pop {r4-r11,pc}
3:  stmia r8,{r4-r6}
    mov r0,#1
    str r0,[r8,#24]
    str r9,[r8,#28]
    pop {r4-r11,pc}
.size ray_steps,.-ray_steps

.p2align DRAW_ALIGN
.global clear_row
.type clear_row,%function
clear_row:                  @ dst, halfword, positive multiple of 16 pixels
    push {r4-r9}
    orr r1,r1,r1,lsl #16
    mov r3,r1
    mov r4,r1
    mov r5,r1
    mov r6,r1
    mov r7,r1
    mov r8,r1
    mov r9,r1
#if ROW_BURST
#if ROW_BURST != 4 && ROW_BURST != 8 && ROW_BURST != 16
#error ROW_BURST must be 4, 8, or 16
#endif
    @ All callers provide positive multiples of 16 halfwords. Enter
    @ the first short group at the proper aligned STM, then count
    @ complete groups. No padding or out-of-bounds write is needed.
    rsb ip,r2,#0
    and ip,ip,#((ROW_BURST-1)*16)
    add pc,pc,ip,lsr #2
    nop
1:
.rept ROW_BURST
    stmia r0!,{r1,r3-r9}
.endr
    .if (.-1b) != 4*ROW_BURST
    .error "clear dispatch"
    .endif
    subs r2,r2,#(ROW_BURST*16)
    bgt 1b
#else
1:  stmia r0!,{r1,r3-r9}
    subs r2,r2,#16
    bne 1b
#endif
    pop {r4-r9}
    bx lr
.size clear_row,.-clear_row

/* Packed unsigned visibility record. 20 epoch + depth bits, 12 LUT bits.
 * Palette index 0 is a transparent hole.
 * A screen pixel is shaded exactly once by finish_row, even for split runs. */
/* First sample is known to be occluded. Delay UV and light until a
 * strictly closer sample is found. No speculative reads past the span. */
.p2align AUX_ALIGN
#if defined(ENGINE_PROFILE) || defined(ENGINE_SUB16) || defined(C_SPANS)
.global hidden_run
.type hidden_run,%function
hidden_run:
    push {r4-r7,lr}
    mov ip,#1
    add r0,r0,#4
    sub r3,r3,#1
#ifndef DISABLE_BLOCK_SKIP
    cmp r3,#4
    blt 3f
    cmp r2,#0
    movle lr,r1,lsr #10
    mlagt lr,r3,r2,r1
    movgt lr,lr,lsr #10
6:  ldmia r0,{r4-r7}
    cmp lr,r4,lsr #12
    cmpls lr,r5,lsr #12
    cmpls lr,r6,lsr #12
    cmpls lr,r7,lsr #12
    bhi 3f
    sub r3,r3,#4
    add r1,r1,r2,lsl #2
    add ip,ip,#4
    add r0,r0,#16
    cmp r3,#4
    bge 6b
#else
1:  cmp r3,#4
    blt 3f
    ldmia r0!,{r4-r7}
.irp reg,r4,r5,r6,r7
    add r1,r1,r2
    mov lr,r1,lsr #10
    cmp lr,\reg,lsr #12
    bhi 4f
    add ip,ip,#1
.endr
    sub r3,r3,#4
    b 1b
#endif
3:  cmp r3,#0
    beq 4f
    ldr r4,[r0],#4
    add r1,r1,r2
    mov lr,r1,lsr #10
    cmp lr,r4,lsr #12
    subls r3,r3,#1
    addls ip,ip,#1
    bls 3b
4:  mov r0,ip
    pop {r4-r7,pc}
.size hidden_run,.-hidden_run
#endif
#ifdef PRELIT
#include "../../tests/prelit_arm.inc"
#else
#if defined(TOP_CARRY) && (!defined(PAIR_TOP) || !defined(TOP_SCALE))
#error TOP_CARRY needs PAIR_TOP and TOP_SCALE
#endif
#ifdef PAIR_TOP
#if !defined(DOUBLE_LUT) || !defined(FLAT_ROW) || !defined(PIPE_TEX) || !defined(PAIR_LOOP) || !defined(ROW_CLEAR)
#error PAIR_TOP requires DOUBLE_LUT and the release scan and row loops
#endif
#if (defined(TEX_BAND) && !defined(TOP_CARRY)) || defined(SAME4) || defined(PEEL_FIRST) || defined(FREE_EXTENT) || defined(FREE_BUCKET) || defined(THIN_UNTIL) || defined(PAIR_MASK)
#error PAIR_TOP needs the standard indexed scan dispatch
#endif
#endif
.macro scan name,indexed
.p2align 2
.global \name
.type \name,%function
\name:
#ifdef KEPT_ROW
    @ Explicit C entry points need a normal ABI return. Terrain uses
    @ *_ready directly with its row continuation stored on the stack.
    push {r4-r11,lr}
    sub sp,sp,#28
    adr r3,.Lscan_end
    str r3,[sp,#24]
#else
    push {r4-r11,lr}
#endif
    ldmia r0,{r0-r10}      @ row, LUT byte offset, texture, unused, u,v,du,dv,iz,diz,n
#ifdef PAIR_TOP
    sub r8,r8,#1024         @ only the C entry supplies a biased Z
#endif
.global \name\()_ready
\name\()_ready:
    pld [r2]
#ifdef PAIR_TOP
#ifdef TOP_CARRY
    @ A small texture nibble selects a color within a group of 16.
    @ Keep the explicit zero test before adding this group to the tag.
    and ip,r1,#96
    bic r1,r1,#96
    mov r1,r1,lsl #13
    add r1,r1,ip,lsl #23
    sub r1,r1,#0x01000000
#else
    mov r1,r1,lsl #19
#endif
    add r1,r1,#1
1:  ldr r11,[r0]
    mov r3,r8,lsl #2
    and ip,r4,#0xf000
    cmp r3,r11,lsl #12
    blo 2f
    and r11,r5,#0xf000
    orr ip,ip,r11,lsl #4
    ldrb r11,[r2,ip,lsr #13]
    tst ip,#0x1000
    movne r11,r11,lsr #4
    add r3,r1,r8,lsr #10
    ands r11,r11,#15
#ifdef TOP_CARRY
    addne r3,r3,r11,lsl #24
#else
    orrne r3,r3,r11,lsl #20
#endif
#else
    mov r1,r1,lsr #1
1:  ldr r11,[r0]
    mov r3,r8,lsr #10
    and ip,r4,#0xf000
    cmp r3,r11,lsr #12
    bls 2f
    and r11,r5,#0xf000
    orr ip,ip,r11,lsl #4
.if \indexed
    ldrb r11,[r2,ip,lsr #12]
    orr r3,r1,r3,lsl #12
    cmp r11,#0
.else
    ldrb r11,[r2,ip,lsr #13]
    tst ip,#0x1000
    movne r11,r11,lsr #4
    orr r3,r1,r3,lsl #12
    ands r11,r11,#15
.endif
    orrne r3,r3,r11
#endif
    strne r3,[r0]
2:  add r4,r4,r6
    add r5,r5,r7
    add r8,r8,r9
    add r0,r0,#4
    subs r10,r10,#1
    bne 1b
#ifdef KEPT_ROW
#ifdef SKIP_R4
    ldmib sp,{r5-r9,pc}
#else
    ldmia sp,{r4-r9,pc}
#endif
#else
    pop {r4-r11,pc}
#endif
.size \name,.-\name
.endm
scan scan16,0

/* Two independently tested texels per iteration. Conditional stores
 * preserve cutout holes and skip all texture traffic on a hidden sample. */
/* U and dU wrap at one complete tile. Shift their fractions into
 * the top half so one barrel shift puts bits 12..15 below V's nibble.
 * Both comparisons use HI. When Z fails the second comparison is
 * skipped, preserving the failed condition even for a nonzero texel. */
.macro tex8 offset
#ifdef PAIR_TOP
    @ The low 20 bits are still (raw_Z >> 10) + 1. For a valid sample
    @ raw_Z << 2 >= old_word << 12 iff this key strictly beats old Z.
    @ CMPHS against one preserves C=0 on depth rejection or a cutout.
    ldr r11,[r0,#\offset]
#ifndef TOP_SCALE
    mov r3,r8,lsl #2
#endif
    and ip,r5,#0xf000
    orr ip,ip,r4,lsr #20
#ifdef TOP_SCALE
    @ Retain all ten fractional bits. Shifting the signed step in
    @ ADD produces 4*(Z+dZ) modulo 2^32 with no per-pixel MOV.
    cmp r8,r11,lsl #12
    ldrbhs r11,[r2,ip,lsr #8]
    add r3,r1,r8,lsr #12
    add r8,r8,r9,lsl #2
#else
    cmp r3,r11,lsl #12
    ldrbhs r11,[r2,ip,lsr #8]
    add r3,r1,r8,lsr #10
    add r8,r8,r9
#endif
    add r4,r4,r6
#ifdef TOP_CARRY
    @ Top byte starts at 255. A nonzero sample wraps it, setting C
    @ and producing the exact transposed index (texel-1, shade). When
    @ Z fails, this conditional ADDS leaves C clear and the hole open.
    addshs r3,r3,r11,lsl #24
#else
    cmphs r11,#1
    orrhs r3,r3,r11,lsl #20
#endif
    add r5,r5,r7
    strhs r3,[r0,#\offset]
#elif defined(PIPE_TEX)
    @ With a line miss the order of these independent operations cannot
    @ hide SDRAM latency. For L1, leave three slots before each consumer.
    ldr r11,[r0,#\offset]
    mov r3,r8,lsr #10
    and ip,r5,#0xf000
    orr ip,ip,r4,lsr #20
    cmp r3,r11,lsr #12
    ldrbhi r11,[r2,ip,lsr #8]
    add r8,r8,r9
    orr r3,r1,r3,lsl #12
    add r4,r4,r6
    cmphi r11,#0
    orrhi r3,r3,r11
    add r5,r5,r7
    strhi r3,[r0,#\offset]
#else
    ldr r11,[r0,#\offset]
    mov r3,r8,lsr #10
    and ip,r5,#0xf000
    cmp r3,r11,lsr #12
    orr ip,ip,r4,lsr #20
    ldrbhi r11,[r2,ip,lsr #8]
    orr r3,r1,r3,lsl #12
    add r4,r4,r6
    cmphi r11,#0
    add r8,r8,r9
    orrhi r3,r3,r11
    add r5,r5,r7
    strhi r3,[r0,#\offset]
#endif
.endm
#if TOP_BURST
#if !defined(TOP_CARRY) || !defined(KEPT_ROW) || defined(SAME4)
#error TOP_BURST needs the indexed carry path with a saved return address
#endif
#if (TOP_BURST & 4) && (!defined(TEX_BAND) || !defined(BAND2))
#error TOP_BURST bit 2 requires TEX_BAND and BAND2
#endif
    @ One register per pixel. After comparing the old word, reuse that
    @ register as UV address, sample, then the final depth and color.
    @ Delay adding the varying depth until after ADDS has tested opacity.
.macro burst_pixel old,off,fixed
#ifdef EARLY_ADDRESS
#if !defined(TOP_PACKED) || !defined(TOP_WEAVE) || !defined(TOP_CARRY)
#error EARLY_ADDRESS assumes packed slope steps and constant row shade
#endif
    @ r1 is free after the constant key was placed in r9. For a slope
    @ the packed accumulator no longer needs r5 until the color add.
    @ Keeping these ALU issues independent lets the LDM finish sooner.
.if (\off == -16) || (EARLY_ADDRESS > 1)
.if \fixed
    and r1,r5,#0xf000
    orr r1,r1,r4,lsr #20
    cmp r8,\old,lsl #12
    ldrbhs \old,[r2,r1,lsr #8]
.else
    and r5,r4,#0xf000
    orr r5,r5,r4,lsr #20
    cmp r8,\old,lsl #12
    ldrbhs \old,[r2,r5,lsr #8]
.endif
.else
#endif
    cmp r8,\old,lsl #12
#ifdef TOP_PACKED
.if !\fixed
    and \old,r4,#0xf000
.else
    and \old,r5,#0xf000
.endif
#else
    and \old,r5,#0xf000
#endif
    orr \old,\old,r4,lsr #20
    ldrbhs \old,[r2,\old,lsr #8]
#ifdef EARLY_ADDRESS
.endif
#endif
    add r4,r4,r6
.if \fixed
    add r5,r5,r7
    addshs \old,r9,\old,lsl #24
.else
#ifndef TOP_PACKED
    add r5,r5,r7
#endif
#if defined(TOP_PACKED) && defined(TOP_WEAVE)
    @ The packed iterator leaves r5 free. Prepare the depth and shade
    @ before the carry test, giving the LDRB three independent issues.
    add r5,r1,r8,lsr #12
    add r8,r8,r9,lsl #2
    addshs \old,r5,\old,lsl #24
#else
    addshs \old,r1,\old,lsl #24
    addhs \old,\old,r8,lsr #12
    add r8,r8,r9,lsl #2
#endif
.endif
    strhs \old,[r0,#\off]
.endm
.macro burst_group fixed
    @ Handle the initial remainder with exactly 1, 2 or 3 reads. No
    @ speculative access outside the clipped span. All stores use the
    @ post-incremented base, including spans starting or ending at a border.
    ands ip,r10,#3
    beq 1f
    cmp ip,#2
    ldrlo lr,[r0],#4
    blo 4f
    ldmeq r0!,{ip,lr}
    beq 3f
    ldmia r0!,{r11,ip,lr}
    b 2f
1:  ldmia r0!,{r3,r11,ip,lr}
    burst_pixel r3,-16,\fixed
2:  burst_pixel r11,-12,\fixed
3:  burst_pixel ip,-8,\fixed
4:  burst_pixel lr,-4,\fixed
    subs r10,r10,#4
    bgt 1b
.endm
#endif
.p2align PIX_ALIGN
.global scan8
.type scan8,%function
scan8:
#ifdef KEPT_ROW
    push {r4-r11,lr}
    sub sp,sp,#28
    adr r3,.Lscan_end
    str r3,[sp,#24]
#else
    push {r4-r11,lr}
#endif
    ldmia r0,{r0-r10}
#ifdef PAIR_TOP
    sub r8,r8,#1024
    mov ip,#1
#endif
#ifdef PEEL_FIRST
    @ The C and actor entries have no prior depth guarantee.
    b scan8_ready
.global scan8_first
scan8_first:
#ifndef NO_TILE_PLD
    pld [r2]
#endif
    @ terrain_span already proved this sample is nearer. The alpha
    @ test is still essential for leaves, transparent edges and glass.
    and ip,r5,#0xf000
    and r3,r4,#0xf000
    orr ip,r3,ip,lsl #4
    ldrb r11,[r2,ip,lsr #12]
    mov r3,r8,lsr #10
    mov r1,r1,lsr #1
    orr r3,r1,r3,lsl #12
    cmp r11,#0
    orrne r3,r3,r11
    strne r3,[r0]
    subs r10,r10,#1
#ifdef SKIP_R4
    ldmibeq sp,{r5-r9,pc}
#else
    ldmiaeq sp,{r4-r9,pc}
#endif
    add r8,r8,r9
    add r0,r0,#4
    add r4,r4,r6
    add r5,r5,r7
    b .Lmore8
#endif
.global scan8_ready
scan8_ready:
#ifndef NO_TILE_PLD
    pld [r2]
#endif
#ifdef PAIR_TOP
    @ ip = indexed = 1 at this entry. Fold the epoch into the shade.
#ifdef TOP_CARRY
    orr r1,ip,r1,lsl #11
    orr r1,r1,#0xff000000
#else
    orr r1,ip,r1,lsl #19
#endif
#else
    mov r1,r1,lsr #1
#endif
.Lmore8:
#ifdef SAME4
    @ Pick the inner loop once per span. Bound both original Q16.16
    @ slopes before discarding any whole-U bits. The three steps between
    @ endpoints can never alias across a 16-texel wrap.
    add ip,r6,#SAME4
    add lr,r7,#SAME4
    cmp ip,#(SAME4*2)
    cmpls lr,#(SAME4*2)
    adrls lr,.Ltry4
    adrhi lr,.Lplain4
#endif
    mov r4,r4,lsl #16
    mov r6,r6,lsl #16
#ifdef RIGHT_Z
    @ All UV slopes and left-hand trims are final at this point.
    @ Suppress a hidden suffix only. Unsigned comparison includes Z ties.
#if defined(PAIR_TOP) && defined(TOP_SHORT)
    @ Do not issue the endpoint address, read and multiply for spans
    @ too short to contain a three-sample suffix beyond their first pixel.
    cmp r10,#5
    blo .Lz_ready
    sub r3,r10,#1
    ldr r11,[r0,r3,lsl #2]
    mla lr,r9,r3,r8
#ifdef LEVEL_KEY
    @ The depth test uses only the upper bits, including ties. Restrict
    @ |dz| to at most 1024 so a 400-wide affine run cannot wrap back to
    @ the same key. If both end keys match every interior key matches.
    @ UV and fog have already been derived at full precision.
    eor ip,lr,r8
    cmp ip,#1024
    addlo ip,r9,#1024
    cmplo ip,#2048
    movlo r9,#0
#endif
    mov ip,r11,lsl #12
    cmp ip,lr,lsl #2
    bhi .Ltail_z
#else
    cmp r10,#5
    subhs r3,r10,#1
    ldrhs r11,[r0,r3,lsl #2]
    mlahs lr,r9,r3,r8
#ifdef PAIR_TOP
    @ The endpoint is blocked iff raw_Z < old_key * 1024. The previous
    @ count comparison leaves C clear when fewer than five pixels remain.
    movhs ip,r11,lsl #12
    cmphs ip,lr,lsl #2
    bhi .Ltail_z
#else
    movhs ip,lr,lsr #10
    cmphs r11,ip,lsl #12
    bhs .Ltail_z
#endif
#endif
.Lz_ready:
#endif
    @ A floor or axis-aligned facade has one exact depth key for the
    @ whole run. Preserve Z and cutout tests, remove the per-pixel step.
    cmp r9,#0
    beq .Lflat
#if defined(PAIR_TOP) && defined(TOP_SCALE)
    mov r8,r8,lsl #2
#endif
#ifdef TEX_BAND
    @ v_i mod 65536 is unchanged by replacing dV with (int16_t)dV.
    @ With 1..400 samples the signed displacement is strictly below 2^24.
    @ Equal unwrapped end rows therefore prove every intermediate sample
    @ selects exactly the same row, including at UV and int32 wraps.
    sub r3,r10,#1
    smlabb ip,r3,r7,r5
    eor ip,ip,r5
    movs ip,ip,lsr #12
    beq .Lband
#endif
#ifdef TOP_PACKED
#if TOP_PACKED != 1 && TOP_PACKED != 2
#error TOP_PACKED selects private (1) or shared (2) wrap handling
#endif
#if !defined(TEX_BAND) || !(TOP_BURST & 1) || defined(C_ACTORS)
#error TOP_PACKED requires the paired burst slope loop, TEX_BAND and ARM actors
#endif
    @ ip = (v0 ^ (v0 + (n-1)*(int16_t)dv)) >> 12. If ip fits
    @ four bits, every sample stays in the same unwrapped 16-row tile.
    @ Pack U in bits 16..31, V in bits 0..15. The signed dV in r6 can
    @ neither carry nor borrow into U for any sample that will be used.
    cmp ip,#16
#if TOP_PACKED == 2
#ifdef TOP_CHAIN
    movhs lr,#1
#else
    movhs lr,#0
#endif
    bhs .Lactor_pixel
#else
    bhs .Luv_wrap
#endif
    mov r5,r5,lsl #16
    smlabb r6,r7,r1,r6             @ low half of the biased shade is 1
    orr r4,r4,r5,lsr #16
#endif
#if TOP_BURST & 1
    burst_group 0
#else
    rsb ip,r10,#0
    and ip,ip,#3
    sub r0,r0,ip,lsl #2
#ifdef JUMP_TEX
    @ Enter at the first partial group. The stride is checked below.
#ifdef TOP_CARRY
    add r11,ip,ip,lsl #2
    add ip,ip,r11,lsl #1
    add pc,pc,ip,lsl #2
#else
    add r11,ip,ip,lsl #1
#if defined(PAIR_TOP) && defined(TOP_SCALE)
    add pc,pc,r11,lsl #4
#else
    add ip,ip,r11,lsl #2
    add pc,pc,ip,lsl #2
#endif
#endif
    nop
#else
    cmp ip,#2
    beq 3f
    bhi 4f
    cmp ip,#1
    beq 2f
#endif
.Lplain4:
1:  tex8 0
2:  tex8 4
3:  tex8 8
4:  tex8 12
.Ladvance4:
#ifdef JUMP_TEX
#ifdef TOP_CARRY
    .if (.Ladvance4-.Lplain4) != 4*11*4
#elif defined(PAIR_TOP) && defined(TOP_SCALE)
    .if (.Ladvance4-.Lplain4) != 4*12*4
#else
    .if (.Ladvance4-.Lplain4) != 4*13*4
#endif
    .error "tex8 dispatch stride"
    .endif
#endif
    add r0,r0,#16
    subs r10,r10,#4
#ifdef SAME4
    movgt pc,lr
#else
    bgt 1b
#endif
#endif
#ifdef KEPT_ROW
#ifdef SKIP_R4
    ldmib sp,{r5-r9,pc}
#else
    ldmia sp,{r4-r9,pc}
#endif
#else
    pop {r4-r11,pc}
#endif
#ifdef SAME4
.Ltry4:
    @ Four affine samples belong to the same texel iff the two ends
    @ agree on both unwrapped integral coordinates within this bound.
    add ip,r4,r6,lsl #1
    add r3,r5,r7,lsl #1
    add ip,ip,r6
    add r3,r3,r7
    eor ip,ip,r4
    eor r3,r3,r5
    mov ip,ip,lsr #28
    orrs ip,ip,r3,lsr #12
    bne .Lplain4
    and ip,r5,#0xf000
    orr ip,ip,r4,lsr #20
    ldrb ip,[r2,ip,lsr #8]
    add r4,r4,r6,lsl #2
    add r5,r5,r7,lsl #2
    cmp ip,#0
    addeq r8,r8,r9,lsl #2
    beq .Ladvance4
    orr ip,r1,ip
.irp n,0,4,8,12
    ldr r11,[r0,#\n]
    mov r3,r8,lsr #10
    add r8,r8,r9
    cmp r3,r11,lsr #12
    orrhi r3,ip,r3,lsl #12
    strhi r3,[r0,#\n]
.endr
    b .Ladvance4
#endif

#if TOP_PACKED == 1
.Luv_wrap:
    tex8 0
    add r0,r0,#4
    subs r10,r10,#1
    bne .Luv_wrap
#ifdef SKIP_R4
    ldmib sp,{r5-r9,pc}
#else
    ldmia sp,{r4-r9,pc}
#endif
#endif
.Lflat:
#ifdef PAIR_TOP
    add r9,r1,r8,lsr #10
    mov r8,r8,lsl #2
#else
    mov r8,r8,lsr #10
    orr r9,r1,r8,lsl #12
#endif
#if TOP_BURST & 2
    burst_group 1
#else
    rsb ip,r10,#0
    and ip,ip,#3
    sub r0,r0,ip,lsl #2
#ifdef JUMP_TEX
#ifdef TOP_CARRY
    add ip,ip,ip,lsl #3
    add pc,pc,ip,lsl #2
#else
    add ip,ip,ip,lsl #2
    add pc,pc,ip,lsl #3
#endif
    nop
#else
    cmp ip,#2
    beq 3f
    bhi 4f
    cmp ip,#1
    beq 2f
#endif
.macro flat_tex offset
    ldr r11,[r0,#\offset]
    and ip,r5,#0xf000
    orr ip,ip,r4,lsr #20
#ifdef PAIR_TOP
    cmp r8,r11,lsl #12
    ldrbhs r11,[r2,ip,lsr #8]
    add r4,r4,r6
    add r5,r5,r7
#ifdef TOP_CARRY
    addshs r3,r9,r11,lsl #24
#else
    orr r3,r9,r11,lsl #20
    cmphs r11,#1
#endif
    strhs r3,[r0,#\offset]
#else
    cmp r8,r11,lsr #12
    ldrbhi r11,[r2,ip,lsr #8]
    add r4,r4,r6
    add r5,r5,r7
#ifdef PIPE_TEX
    orr r3,r9,r11
    cmphi r11,#0
#else
    cmphi r11,#0
    orrhi r3,r9,r11
#endif
    strhi r3,[r0,#\offset]
#endif
.endm
1:  flat_tex 0
2:  flat_tex 4
3:  flat_tex 8
4:  flat_tex 12
#ifdef JUMP_TEX
#ifdef TOP_CARRY
    .if (.-1b) != 4*9*4
#else
    .if (.-1b) != 4*10*4
#endif
    .error "flat dispatch stride"
    .endif
#endif
    add r0,r0,#16
    subs r10,r10,#4
    bgt 1b
#endif
#ifdef KEPT_ROW
#ifdef SKIP_R4
    ldmib sp,{r5-r9,pc}
#else
    ldmia sp,{r4-r9,pc}
#endif
#else
    pop {r4-r11,pc}
#endif
#ifdef RIGHT_Z
#if !defined(KEPT_ROW) || defined(SAME4)
#error RIGHT_Z uses the ordinary retained scan8 dispatch
#endif
.Ltail_z:
    @ The last sample already failed Z. Inspect three more at a time
    @ against the largest inverse depth of that group. Keep at least
    @ one pixel and leave any uncertain final group to normal drawing.
#if defined(PAIR_TOP) && defined(TOP_TAIL)
    @ Keep the maximum in lr at the comparison scale. The original count
    @ is now dead, so r10 can receive a sample without displacing r1.
    add r3,r0,r3,lsl #2
    sub lr,lr,r9
    cmp r9,#0
    sublt lr,lr,r9,lsl #1
    mov lr,lr,lsl #2
1:  ldmdb r3!,{r10,r11,ip}
    cmp lr,r10,lsl #12
    cmplo lr,r11,lsl #12
    cmplo lr,ip,lsl #12
    addhs r3,r3,#12
    sub r10,r3,r0
    bhs 2f
    sub lr,lr,r9,lsl #2
    cmp r10,#16
    sub lr,lr,r9,lsl #3
    bhs 1b
2:  mov r10,r10,lsr #2
#else
    @ U and dU have zero low halves, so park shade there until done.
#ifdef PAIR_TOP
    orr r4,r4,r1,lsr #20
#else
    orr r4,r4,r1
#endif
    add r3,r0,r3,lsl #2
    sub lr,lr,r9
    cmp r9,#0
    sublt lr,lr,r9,lsl #1
1:  ldmdb r3!,{r1,r11,ip}
#ifdef PAIR_TOP
    @ Compare each old key against the unrounded maximum. A tie
    @ here is a potentially visible sample and cannot be trimmed.
    mov r10,lr,lsl #2
    cmp r10,r1,lsl #12
    cmplo r10,r11,lsl #12
    cmplo r10,ip,lsl #12
    addhs r3,r3,#12
    sub r10,r3,r0
    bhs 2f
#else
    mov r10,lr,lsr #10
    cmp r10,r1,lsr #12
    cmpls r10,r11,lsr #12
    cmpls r10,ip,lsr #12
    addhi r3,r3,#12
    sub r10,r3,r0
    bhi 2f
#endif
    sub lr,lr,r9
    cmp r10,#16
    sub lr,lr,r9,lsl #1
    bhs 1b
2:  mov r10,r10,lsr #2
#ifdef PAIR_TOP
    mov r1,r4,lsl #20
    orr r1,r1,#1
#else
    and r1,r4,#0xf00
#endif
#endif
    b .Lz_ready
#endif
#ifdef KEPT_ROW
.Lscan_end:
    add sp,sp,#28
    pop {r4-r11,pc}
#endif
#ifdef TEX_BAND
#if !defined(KEPT_ROW) || defined(SAME4)
#error TEX_BAND uses the ordinary retained scan8 dispatch
#endif
.Lband:
    and ip,r5,#0xf000
    add r2,r2,ip,lsr #8
#if TOP_BURST & 4
    @ Two adjacent old depths, with base update in the load itself.
    tst r10,#1
    ldrne ip,[r0],#4
    bne .Llast_pair
1:  ldmia r0!,{r11,ip}
    add r3,r1,r8,lsr #12
    cmp r8,r11,lsl #12
    ldrbhs r11,[r2,r4,lsr #28]
    add r8,r8,r9,lsl #2
    add r4,r4,r6
    addshs r3,r3,r11,lsl #24
    strhs r3,[r0,#-8]
.Llast_pair:
    add r3,r1,r8,lsr #12
    cmp r8,ip,lsl #12
    ldrbhs r11,[r2,r4,lsr #28]
    add r8,r8,r9,lsl #2
    add r4,r4,r6
    addshs r3,r3,r11,lsl #24
    strhs r3,[r0,#-4]
    subs r10,r10,#2
#elif defined(TOP_TWIN)
#if !defined(TOP_CARRY) || !defined(BAND2)
#error TOP_TWIN needs TOP_CARRY and BAND2
#endif
    @ Borrow ip for the second depth. Odd runs start at that sample
    @ with a single valid read. Every full pair has a word-aligned base.
    tst r10,#1
    subne r0,r0,#4
    ldrne ip,[r0,#4]
    bne .Ltwin_second
1:  ldmia r0,{r11,ip}
    add r3,r1,r8,lsr #12
    cmp r8,r11,lsl #12
    ldrbhs r11,[r2,r4,lsr #28]
    add r8,r8,r9,lsl #2
    add r4,r4,r6
    addshs r3,r3,r11,lsl #24
    strhs r3,[r0]
.Ltwin_second:
    add r3,r1,r8,lsr #12
    cmp r8,ip,lsl #12
    ldrbhs r11,[r2,r4,lsr #28]
    add r8,r8,r9,lsl #2
    add r4,r4,r6
    addshs r3,r3,r11,lsl #24
    strhs r3,[r0,#4]
    add r0,r0,#8
    subs r10,r10,#2
#else
#ifdef BAND2
    tst r10,#1
    subne r0,r0,#4
#ifdef TOP_CARRY
    addne pc,pc,#28
#else
    addne pc,pc,#36
#endif
1:
.irp off,0,4
#else
    rsb ip,r10,#0
    and ip,ip,#3
    sub r0,r0,ip,lsl #2
#ifdef TOP_CARRY
    add pc,pc,ip,lsl #5
#else
    add ip,ip,ip,lsl #2
    add pc,pc,ip,lsl #3
#endif
    nop
1:
.irp off,0,4,8,12
#endif
#ifdef TOP_CARRY
    @ V is constant on this run. Keep precisely the same key, carry
    @ test and signed step as tex8, without rebuilding the V address.
    ldr r11,[r0,#\off]
    add r3,r1,r8,lsr #12
    cmp r8,r11,lsl #12
    ldrbhs r11,[r2,r4,lsr #28]
    add r8,r8,r9,lsl #2
    add r4,r4,r6
    addshs r3,r3,r11,lsl #24
    strhs r3,[r0,#\off]
#else
    ldr r11,[r0,#\off]
    mov r3,r8,lsr #10
    add r8,r8,r9
    cmp r3,r11,lsr #12
    ldrbhi r11,[r2,r4,lsr #28]
    orr r3,r1,r3,lsl #12
    add r4,r4,r6
    cmphi r11,#0
    orrhi r3,r3,r11
    strhi r3,[r0,#\off]
#endif
.endr
#ifdef TOP_CARRY
#define BAND_WORDS 8
#else
#define BAND_WORDS 10
#endif
#ifdef BAND2
    .if (.-1b) != 2*BAND_WORDS*4
    .error "pair dispatch stride"
    .endif
    add r0,r0,#8
    subs r10,r10,#2
#else
    .if (.-1b) != 4*BAND_WORDS*4
    .error "band dispatch stride"
    .endif
    add r0,r0,#16
    subs r10,r10,#4
#endif
#endif
    bgt 1b
#ifdef SKIP_R4
    ldmib sp,{r5-r9,pc}
#else
    ldmia sp,{r4-r9,pc}
#endif
#endif
.size scan8,.-scan8

#if defined(FREE_EXTENT) || defined(FREE_BUCKET)
/* Destination is strictly outside the conservative bounds of every span
 * submitted so far on this row. This holds for cutout leaves too. Keep
 * the texel-zero test and the same Z key for later overlapping spans. */
.global scan8_fresh
.type scan8_fresh,%function
scan8_fresh:
#ifndef NO_TILE_PLD
    pld [r2]
#endif
    mov r1,r1,lsr #1
    mov r4,r4,lsl #16
    mov r6,r6,lsl #16
.macro fresh8 offset
    and ip,r5,#0xf000
    orr ip,ip,r4,lsr #20
    ldrb r11,[r2,ip,lsr #8]
    mov r3,r8,lsr #10
    add r4,r4,r6
    orr r3,r1,r3,lsl #12
    cmp r11,#0
    add r8,r8,r9
    orrne r3,r3,r11
    add r5,r5,r7
    strne r3,[r0,#\offset]
.endm
#ifdef FRESH_QUAD
    rsb ip,r10,#0
    and ip,ip,#3
    sub r0,r0,ip,lsl #2
    cmp ip,#2
    beq 3f
    bhi 4f
    cmp ip,#1
    beq 2f
1:  fresh8 0
2:  fresh8 4
3:  fresh8 8
4:  fresh8 12
    add r0,r0,#16
    subs r10,r10,#4
#else
    tst r10,#1
    subne r0,r0,#4
    bne 2f
1:  fresh8 0
2:  fresh8 4
    add r0,r0,#8
    subs r10,r10,#2
#endif
    bgt 1b
#ifdef KEPT_ROW
#ifdef SKIP_R4
    ldmib sp,{r5-r9,pc}
#else
    ldmia sp,{r4-r9,pc}
#endif
#else
    pop {r4-r11,pc}
#endif
.size scan8_fresh,.-scan8_fresh
#endif
#endif

/* Each 32-byte ActorSpan is naturally aligned. Consume the entire linked
 * row without unpacking and re-packing a temporary Span for every limb.
 * Stack holds ActorList *, epoch bias and current peak. lr is the next
 * list entry so it survives tex8 and a PLD can overlap with the loop. */
#ifndef C_ACTORS
.p2align AUX_ALIGN
.global actor_line
.type actor_line,%function
actor_line:
    push {r4-r11,lr}
    push {r0,r2,r3}
    ldr r3,[r0,#16]
    add lr,r3,r1,lsl #5
.Lactor_next:
#ifdef ACTOR_GATE
#if !defined(TOP_CARRY) || !defined(TOP_SCALE) || !defined(PAIR_TOP)
#error ACTOR_GATE needs the scaled carry depth format
#endif
    @ Save the second half address. Fetch UV only after finding a
    @ sample whose depth might beat its own previous pixel.
    add r7,lr,#16
    ldmia r7,{r8-r11}
#else
    ldmia lr,{r4-r11}          @ U,V,dU,dV,invZ,dZ,x|n,next|skin|light
#endif
    ldr ip,[sp]
#ifdef TOP_CHAIN
    @ The five list fields form one incrementing load. Preserve a zero
    @ next ticket in lr, yet prefetch the valid base on the final sample.
    @ PLD and LDM both leave the ticket test in the flags unchanged.
    movs lr,r11,lsl #16
    ldmia ip,{r0-r3,ip}
    pld [ip,lr,lsr #11]
    addne lr,ip,lr,lsr #11
#else
    mov lr,r11,lsl #16
    ldmia ip,{r0-r3}
    ldr ip,[ip,#16]
    add lr,ip,lr,lsr #11
    pld [lr]
#endif
    tst r11,#0x80000000
    moveq r2,r1
#ifdef ACTOR_GATE
    and r3,r10,#0xf0000000
    add r2,r2,r3,lsr #12
    mov ip,r10,lsl #16
    add r0,r0,ip,lsr #14
    mov r10,r10,lsl #4
    mov r10,r10,lsr #20
    @ Preserve the peak guard even on a completely hidden actor.
    sub r3,r10,#1
    mla ip,r3,r9,r8
    ldr r3,[sp,#8]
#if ACTOR_GATE != 2
    mov r6,r0
#endif
    cmp ip,r8
    movlt ip,r8
    cmp ip,r3
    strgt ip,[sp,#8]
#if ACTOR_GATE == 2
    @ Smaller scalar gate. Advance depth only while a hidden sample
    @ has a successor. The last comparison still uses its own Z.
    add ip,r0,r10,lsl #2
    mov r3,r8,lsl #2
.Lactor_test:
    ldr r4,[r0],#4
    cmp r3,r4,lsl #12
    cmplo r0,ip
    addlo r3,r3,r9,lsl #2
    blo .Lactor_test
    cmp r3,r4,lsl #12
    blo .Lactor_finished
    sub r0,ip,r10,lsl #2
#else
    @ ip counts samples after the current pair. On exit -1 means
    @ one final sample and -2 means none. CMN sets C only for -1.
    mov r3,r8,lsl #2
    subs ip,r10,#2
    blo .Lactor_last
.Lactor_test:
    ldmia r0!,{r4,r5}
    cmp r3,r4,lsl #12
    add r3,r3,r9,lsl #2
    cmplo r3,r5,lsl #12
    bhs .Lactor_open
    add r3,r3,r9,lsl #2
    subs ip,ip,#2
    bhs .Lactor_test
.Lactor_last:
    cmn ip,#1
    ldrhs r4,[r0]
    cmphs r3,r4,lsl #12
    blo .Lactor_finished
.Lactor_open:
    @ The first qualified sample need not be opaque. Restart this
    @ complete span with its original affine coordinates and tie rule.
    mov r0,r6
#endif
    and r3,r11,#0x00ff0000
    add r2,r2,r3,lsr #8
    and r1,r11,#0x0f000000
    mov r1,r1,lsr #4
    orr r1,r1,#0xff000000
    add r1,r1,#1
    ldmdb r7,{r4-r7}
    mov r8,r8,lsl #2
#else
    and r1,r11,#0x0f000000
    mov r1,r1,lsr #24
#ifdef TOP_CARRY
    orr r1,r1,#0xff0
#else
    mov r1,r1,lsl r3
#endif
#ifdef PRELIT
    ldr r3,=tables
    add r1,r3,r1,lsl #1
#endif
    and r3,r11,#0x00ff0000
    add r2,r2,r3,lsr #8
    and r3,r10,#0xf0000000
    add r2,r2,r3,lsr #12
    mov ip,r10,lsl #16
    add r0,r0,ip,lsr #14       @ first pixel
    mov r10,r10,lsl #4
    mov r10,r10,lsr #20
    sub r11,r10,#1
    mla ip,r11,r9,r8
    ldr r3,[sp,#8]
    pld [r2]
    cmp ip,r8
    movlt ip,r8
    cmp ip,r3
    strgt ip,[sp,#8]
#ifdef PAIR_TOP
    mov r1,r1,lsl #20
    add r1,r1,#1
#ifdef TOP_SCALE
    mov r8,r8,lsl #2
#endif
#else
    ldr r3,[sp,#4]
#endif
#endif
    mov r4,r4,lsl #16
    mov r6,r6,lsl #16
#ifndef PAIR_TOP
    add r8,r8,r3
#endif
.Lactor_pixel:
#ifdef TOP_DUET
#ifndef TOP_CARRY
#error TOP_DUET requires TOP_CARRY
#endif
    @ Two flexible UV samples leave lr untouched as the actor link.
    @ An odd run starts in the second lane, never before its start.
.macro actor_sample old,off
#if TOP_HIDE == 1
    @ A failed depth still advances the exact affine coordinates.
    cmp r8,\old,lsl #12
    blo 9f
    and ip,r5,#0xf000
    orr ip,ip,r4,lsr #20
    ldrb \old,[r2,ip,lsr #8]
    add ip,r1,r8,lsr #12
    adds \old,ip,\old,lsl #24
    strhs \old,[r0,#\off]
9:  add r8,r8,r9,lsl #2
    add r4,r4,r6
    add r5,r5,r7
#else
    and ip,r5,#0xf000
    cmp r8,\old,lsl #12
    orr ip,ip,r4,lsr #20
    ldrbhs \old,[r2,ip,lsr #8]
    add ip,r1,r8,lsr #12
    add r8,r8,r9,lsl #2
    add r4,r4,r6
    addshs \old,ip,\old,lsl #24
    add r5,r5,r7
    strhs \old,[r0,#\off]
#endif
.endm
    tst r10,#1
    ldrne r11,[r0],#4
    bne 2f
1:  ldmia r0!,{r3,r11}
#if TOP_HIDE == 2
    @ A pair can be dropped only if both biased old keys defeat
    @ their own incoming Z. Never infer either result from its neighbor.
    add ip,r8,r9,lsl #2
    cmp r8,r3,lsl #12
    cmplo ip,r11,lsl #12
    blo .Lduet_hidden
#endif
    actor_sample r3,-8
2:  actor_sample r11,-4
.Lduet_step:
    subs r10,r10,#2
    bgt 1b
#else
    tex8 0
    add r0,r0,#4
    subs r10,r10,#1
    bne .Lactor_pixel
#endif
.Lactor_finished:
#ifdef TOP_CHAIN
#if TOP_PACKED == 2
    @ Zero means the list ended. One is the private terrain return.
    @ Every valid actor address is aligned and strictly larger than one.
    cmp lr,#1
#ifdef SKIP_R4
    ldmibeq sp,{r5-r9,pc}
#else
    ldmiaeq sp,{r4-r9,pc}
#endif
#else
    cmp lr,#0
#endif
    bhi .Lactor_next
#else
#if TOP_PACKED == 2
    @ An actor list always has a valid base address, including slot 0.
    @ A zero link denotes a terrain span using this exact scalar loop.
    cmp lr,#0
#ifdef SKIP_R4
    ldmibeq sp,{r5-r9,pc}
#else
    ldmiaeq sp,{r4-r9,pc}
#endif
#endif
    ldr ip,[sp]
    ldr ip,[ip,#16]
    cmp lr,ip
    bne .Lactor_next
#endif
    ldr r0,[sp,#8]
    add sp,sp,#12
    pop {r4-r11,pc}
#if TOP_HIDE == 2
#ifndef TOP_DUET
#error TOP_HIDE requires TOP_DUET
#endif
.Lduet_hidden:
    add r8,r8,r9,lsl #3
    add r4,r4,r6,lsl #1
    add r5,r5,r7,lsl #1
    b .Lduet_step
#endif
.size actor_line,.-actor_line
#endif

.p2align AUX_ALIGN
.global finish_row
.type finish_row,%function
finish_row:
    push {r4-r11,lr}
#ifdef TOP_CARRY
    mov ip,r3                @ select 8-bit or 6-bit indexed palette
#else
    mov ip,#8192
    sub ip,ip,#2
#endif
    ldr lr,[sp,#36]
    mov lr,lr,lsr #3
#ifdef PRELIT
    ldrh r2,[r2]
#endif
1:  ldmia r0!,{r4-r11}
#ifdef PRELIT
.irp reg,r4,r5,r6,r7,r8,r9,r10,r11
    cmp \reg,r3
    movlo \reg,r2
.endr
.irp reg,r4,r6,r8,r10
    mov \reg,\reg,lsl #16
    mov \reg,\reg,lsr #16
.endr
#else
.irp reg,r4,r5,r6,r7,r8,r9,r10,r11
#ifdef PAIR_TOP
    and \reg,ip,\reg,lsr #19
#elif defined(ROW_CLEAR)
    and \reg,ip,\reg,lsl #1
#else
    cmp \reg,r3
    andhs \reg,ip,\reg,lsl #1
    movlo \reg,#0
#endif
.endr
.irp reg,r4,r5,r6,r7,r8,r9,r10,r11
    ldrh \reg,[r2,\reg]
.endr
#endif
    orr r4,r4,r5,lsl #16
    orr r5,r6,r7,lsl #16
    orr r6,r8,r9,lsl #16
    orr r7,r10,r11,lsl #16
    subs lr,lr,#1
    stmia r1!,{r4-r7}
    bne 1b
    pop {r4-r11,pc}
.size finish_row,.-finish_row

/* Keep a normal 400-wide view for the HUD and diagnostics. Fan out
 * while the palette result is in registers. Each STM drives a full
 * 32-byte line of the inactive DMA source. Length is exactly 400. */
.section .text.finish_pair,"ax",%progbits
.p2align PIX_ALIGN
.global finish_pair
.type finish_pair,%function
#if ROW_PREFIX && !defined(PAIR_LOOP)
#error ROW_PREFIX requires PAIR_LOOP
#endif
finish_pair:
    push {r4-r11,lr}
    ldr lr,[sp,#36]
#ifdef TOP_DIRECT
#if !defined(PAIR_TOP) || !defined(TOP_CARRY)
#error TOP_DIRECT requires the top-index carry path
#endif
    cmp r1,#0
    beq .Lfeed_alone
#endif
#ifdef PAIR_LOOP
#if !defined(ROW_CLEAR) || defined(PRELIT)
#error PAIR_LOOP relies on the released epoch register
#endif
#if ROW_PREFIX
#if !defined(TOP_CARRY) || !defined(TOP_PIPE) || !defined(PAIR_TOP) || !defined(DOUBLE_LUT)
#error ROW_PREFIX needs the TOP_CARRY paired loop and TOP_PIPE
#endif
#if defined(TOP_DIRECT) || defined(PAIR_MASK) || defined(THIN_UNTIL) || ROW_PREFIX > 3 || ROW_PREFIX < 1
#error ROW_PREFIX must be 1, 2, or 3 and own the fourth argument
#endif
    @ r3 is the count of leading 16-sample tiles in [0,25] for
    @ which only the DMA source is needed. CPU writes are a single
    @ contiguous suffix, even when previous HUD damage had holes.
    add ip,r0,#1600
    add r1,r1,r3,lsl #5
    add r3,r0,r3,lsl #6
#if ROW_PREFIX >= 2
    cmp r0,r3
    beq .Lrow_both
.Lrow_only:
#if ROW_PREFIX == 3
    ldmia r0!,{r4-r11}
.irp p,r4,r5,r6,r7,r8,r9,r10,r11
    ldr \p,[r2,\p,lsr #18]
.endr
    stmia lr!,{r4-r11}
#endif
    ldmia r0!,{r4-r11}
.irp p,r4,r5,r6,r7,r8,r9,r10,r11
    ldr \p,[r2,\p,lsr #18]
.endr
    cmp r0,r3
    stmia lr!,{r4-r11}
    blo .Lrow_only
    cmp r0,ip
    popeq {r4-r11,pc}
.Lrow_both:
    mov r3,ip
#endif
#elif !defined(PAIR_MASK)
    add r3,r0,#1600
#endif
#ifdef PAIR_TOP
    @ The indexed byte offset is already available as a barrel shift.
#elif defined(DOUBLE_LUT)
    mov ip,#16384
    sub ip,ip,#4
#else
    mov ip,#8192
    sub ip,ip,#2
#endif
#else
    add ip,r0,#1600
    push {ip}
#endif
#ifdef PRELIT
    ldrh r2,[r2]
#endif
1:  ldmia r0!,{r4-r11}
#ifdef PAIR_TOP
    @ The caller falls back to finish_row when any depth could reach
    @ bit 18. Thus every address is aligned even near the clipping plane.
.irp reg,r4,r5,r6,r7,r8,r9,r10,r11
    ldr \reg,[r2,\reg,lsr #18]
.endr
#elif defined(DOUBLE_LUT)
#if !defined(PAIR_LOOP) || defined(PRELIT)
#error DOUBLE_LUT needs the fixed indexed row format
#endif
    @ Top bits hold Z, the low twelve select a doubled RGB565 pair.
    @ Both addresses and the final STM are naturally word-aligned.
.irp reg,r4,r5,r6,r7,r8,r9,r10,r11
    and \reg,ip,\reg,lsl #2
.endr
.irp reg,r4,r5,r6,r7,r8,r9,r10,r11
    ldr \reg,[r2,\reg]
.endr
#elif defined(PRELIT)
.irp reg,r4,r5,r6,r7,r8,r9,r10,r11
    cmp \reg,r3
    movlo \reg,r2
    mov \reg,\reg,lsl #16
.endr
.irp reg,r4,r5,r6,r7,r8,r9,r10,r11
    orr \reg,\reg,\reg,lsr #16
.endr
#else
#ifndef PAIR_LOOP
    mov ip,#8192
    sub ip,ip,#2
#endif
.irp reg,r4,r5,r6,r7,r8,r9,r10,r11
#ifdef PAIR_TOP
    and \reg,ip,\reg,lsr #19
#elif defined(ROW_CLEAR)
    and \reg,ip,\reg,lsl #1
#else
    cmp \reg,r3
    andhs \reg,ip,\reg,lsl #1
    movlo \reg,#0
#endif
.endr
.irp reg,r4,r5,r6,r7,r8,r9,r10,r11
    ldrh \reg,[r2,\reg]
.endr
    orr r4,r4,r4,lsl #16
    orr r5,r5,r5,lsl #16
    orr r6,r6,r6,lsl #16
    orr r7,r7,r7,lsl #16
    orr r8,r8,r8,lsl #16
    orr r9,r9,r9,lsl #16
    orr r10,r10,r10,lsl #16
    orr r11,r11,r11,lsl #16
#endif
#if defined(PAIR_TOP) && defined(TOP_PIPE)
    @ Keep two independent issues between the last lookup and the DMA
    @ burst, using ip to preserve the first low half without a spill.
#if ROW_PREFIX != 1
    mov ip,r4,lsr #16
#endif
    cmp r0,r3
#endif
    stmia lr!,{r4-r11}
#if ROW_PREFIX == 1 && defined(ROW_CMP)
    @ CMP marked the last DMA-only burst EQ. Allow the pack to run
    @ on that boundary, then predicate the one store below.
    blo 1b
#elif ROW_PREFIX == 1
    bls .Lrow_next
#endif
#ifdef THIN_UNTIL
#ifndef PAIR_LOOP
#error THIN_UNTIL needs PAIR_LOOP
#endif
    cmp r1,#0
#ifdef THIN_EARLY
    bne .Lkeep
    cmp r0,r3
    blo 1b
    pop {r4-r11,pc}
.Lkeep:
#else
    beq .Lthin
#endif
#elif defined(PAIR_MASK)
#ifndef PAIR_LOOP
#error PAIR_MASK needs PAIR_LOOP
#endif
    @ r3 has one bit per two iterations. The sentinel in bit 6
    @ reaches bit 31 after exactly 25 pairs. Never run on past it.
    tst r3,#0x80000000
    addeq r1,r1,#16
    beq .Lmaskadvance
#endif
#if defined(PAIR_SHIFT) || defined(PAIR_LOOP)
    @ Keep ip as the table mask across the entire PAIR_LOOP.
    @ Each word now has the same 16 bits twice. No mask construction.
#if !defined(PAIR_TOP) || !defined(TOP_PIPE) || ROW_PREFIX == 1
    mov r4,r4,lsr #16
#endif
    mov r6,r6,lsr #16
    mov r8,r8,lsr #16
    mov r10,r10,lsr #16
#else
    mov ip,#65536
    sub ip,ip,#1
    and r4,ip,r4
    and r6,ip,r6
    and r8,ip,r8
    and r10,ip,r10
#endif
#if defined(PAIR_TOP) && defined(TOP_PIPE) && ROW_PREFIX != 1
    orr r4,ip,r5,lsl #16
#else
    orr r4,r4,r5,lsl #16
#endif
    orr r5,r6,r7,lsl #16
    orr r6,r8,r9,lsl #16
    orr r7,r10,r11,lsl #16
#ifdef PAIR_MASK
    stmia r1!,{r4-r7}
.Lmaskadvance:
    tst r1,#16
    moveq r3,r3,lsl #1
    cmp r3,#0x80000000
    bne 1b
#elif defined(PAIR_LOOP)
#if !defined(PAIR_TOP) || !defined(TOP_PIPE)
    cmp r0,r3
#endif
#if ROW_PREFIX == 1 && defined(ROW_CMP)
    stmiahi r1!,{r4-r7}
    cmp r0,ip
#else
    stmia r1!,{r4-r7}
#if ROW_PREFIX == 1
.Lrow_next:
    cmp r0,ip
#endif
#endif
    blo 1b
#else
    ldr ip,[sp]
    stmia r1!,{r4-r7}
    cmp r0,ip
    blo 1b
    add sp,sp,#4
#endif
    pop {r4-r11,pc}
#if defined(THIN_UNTIL) && !defined(THIN_EARLY)
.Lthin:
    cmp r0,r3
    blo 1b
    pop {r4-r11,pc}
#endif
#ifdef TOP_DIRECT
    @ The controller granted lazy reconstruction for this entire row.
    @ Select the narrow-store policy once instead of branching on each
    @ eight-pixel group. Keep one aligned burst per DMA cache line.
.Lfeed_alone:
    add r3,r0,#1600
.Lfeed_block:
#if TOP_DIRECT == 2
    ldmia r0!,{r4-r11}
.irp p,r4,r5,r6,r7,r8,r9,r10,r11
    ldr \p,[r2,\p,lsr #18]
.endr
    stmia lr!,{r4-r11}
#endif
    ldmia r0!,{r4-r11}
.irp p,r4,r5,r6,r7,r8,r9,r10,r11
    ldr \p,[r2,\p,lsr #18]
.endr
    cmp r0,r3
    stmia lr!,{r4-r11}
    blo .Lfeed_block
    pop {r4-r11,pc}
#endif
.size finish_pair,.-finish_pair
.section .note.GNU-stack,"",%progbits

.text
.p2align 2
.global copy_depth
.type copy_depth,%function
copy_depth:
    push {r4-r10}
    mov r2,r2,lsr #3
1:  pld [r1,#64]
    ldmia r1!,{r3-r10}
    subs r2,r2,#1
    stmia r0!,{r3-r10}
    bne 1b
    pop {r4-r10}
    bx lr
.size copy_depth,.-copy_depth


#ifndef C_QUADS
/* Project one axis-aligned, sixteenth-pixel grid face. r0 addresses six
 * Points. Return 4 for an ordinary face, zero for a near rejection, and
 * -1 to use the scalar polygon clipper. Point four carries the depth
 * range. Unclipped corners are cached in the same bytes later used for Z.
 *
 * r5 basis, r6 xy cursor, r7/r8 min/max z, r10 key cursor, r11 cell.
 * Product shifts match locate(), including negative coordinates. */
.section .text.project4,"ax",%progbits
.p2align DRAW_ALIGN
.global project4
.type project4,%function
project4:
    push {r4-r11,lr}
    sub sp,sp,#20
#ifdef GRID_HASH
    @ Descend to SP, so the stack pointer itself is the loop sentinel.
    @ Reversed storage preserves exactly k,k+u,k+u+v,k+v traversal.
    mov ip,r1
    add r1,r1,r3
    add r3,ip,r2
    add r2,r1,r2
#else
    add r2,r1,r2
    add ip,r1,r3
    add r3,r2,r3
#endif
    stmia sp,{r1-r3,ip}
    mov r6,r0
    ldr r5,=basis
    mvn r7,#0x80000000
    mov r8,#0
#ifdef GRID_HASH
    add r10,sp,#16
.Lcorner:
    ldr lr,[r10,#-4]!
    ldr r11,=scratch
    @ Mix all three grid axes into address bits 4..10 with shifts
    @ on the ARM barrel shifter. Still compare the complete tag.
    add r0,lr,lr,lsr #5
    add r0,r0,r0,lsr #10
    and r0,r0,#0x7f0
    ldr r0,[r11,r0]!
#else
    mov r10,sp
.Lcorner:
    ldr lr,[r10],#4
    ldr r9,=0x9e3779b9
    ldr r11,=scratch
#ifdef HASH_SHORT
    @ Only the low 24 coordinate bits matter for cache conflicts
    @ within this chunk. The full serial remains in the match tag.
    bic r0,lr,#0xff000000
    mul r0,r9,r0
#else
    mul r0,r9,lr
#endif
    mov r0,r0,lsr #25
    add r11,r11,r0,lsl #4
    ldr r0,[r11]
#endif
    cmp r0,lr
    beq .Lremembered
    str lr,[r11]
#ifdef GRID_COLUMN
    @ With the batch serial and X,Z fixed, all Y values share the X
    @ coordinate and the pitch-rotated horizontal terms of Y and Z.
    @ Keep the two per-component floors from locate() on both paths.
    bic r3,lr,#0xff00
    add r0,r3,r3,lsr #14
    add r0,r0,r3,lsr #16
    ldr r9,=scratch+2048
    and r0,r0,#0x1f0
    ldr r2,[r9,r0]!
    add r0,r5,#8
    cmp r2,r3
    bne .Lcolumn_miss
    ldmia r0,{r0,r1}             @ cp,sp
    add r9,r9,#4
    ldmia r9,{r2,r3,ip}
.Lcolumn_y:
    add r9,r5,#32
    mov lr,lr,lsr #8
    ldmia r9,{r4,r9}             @ yc,ys
    and lr,lr,#255
    mla r4,r0,lr,r4
    mla r9,r1,lr,r9
    rsb r4,r3,r4,asr #4
    add r0,r2,r9,asr #4
    cmp r0,#0x4000
    str r0,[r11,#12]
    blt .Lremembered
#else
    ldmia r5,{r0,r1}             @ cy,sy
    ldr ip,[r5,#16]
    and r2,lr,#255
    ldr r4,[r5,#20]
    mla ip,r0,r2,ip
    mov r3,lr,lsl #8
    mla r4,r1,r2,r4
    mov r3,r3,lsr #24
    ldr r9,[r5,#24]
    ldr r2,[r5,#28]
    mla r9,r0,r3,r9
    mla r2,r1,r3,r2
    mov ip,ip,asr #4
    mov r4,r4,asr #4
    sub ip,ip,r2,asr #4          @ camera x
    add r4,r4,r9,asr #4          @ horizontal distance
    add r0,r5,#8
    add r2,r5,#32
    ldmia r0,{r0,r1}             @ cp,sp
    ldmia r2,{r2,r3}
    mov lr,lr,lsr #8
    and lr,lr,#255
    mla r2,r0,lr,r2
    mla r3,r1,lr,r3
#ifdef PITCH_DSP
    @ d = hi*65536 + (int16_t)d. hi is camera distance rounded to
    @ whole blocks and shared across both pitch products. Keep hi
    @ in the early-terminating Rs slot on the ordinary multiplies.
    add r9,r4,#32768
    mov r9,r9,asr #16
    mul lr,r0,r9
    mul r9,r1,r9
    smlawb r0,r0,r4,lr
    smlawb r1,r1,r4,r9
    add r0,r0,r3,asr #4
#else
    smull r9,lr,r4,r0
    mov r0,r9,lsr #16
    orr r0,r0,lr,lsl #16
    smull r9,lr,r4,r1
    add r0,r0,r3,asr #4
    mov r1,r9,lsr #16
    orr r1,r1,lr,lsl #16
#endif
    cmp r0,#0x4000
    str r0,[r11,#12]
    blt .Lremembered
    rsb r4,r1,r2,asr #4          @ camera y
#endif
    mov r9,ip
    @ Retain six extra fractional bits up to the final product.
    DO_NORMALIZE
    rsb r1,r1,#23
    mov r0,r0,lsr r1
#ifdef LENS_FRAME
    ldr r1,[r5,#40]              @ Basis.lens_half
#else
    mov r1,#107
#endif
    mul r3,r0,r1
    ldr lr,=517734400             @ +/- 7900, same guard as projected()
    smull r1,r2,r9,r3
    mov r0,r1,lsr #21
    orr r0,r0,r2,lsl #11
    cmp r2,lr,asr #11
    movge r0,lr
    cmn r2,lr,asr #11
    rsblt r0,lr,#0
    smull r1,r2,r4,r3
    add r0,r0,#0xc80000
    mov r1,r1,lsr #21
    orr r1,r1,r2,lsl #11
    cmp r2,lr,asr #11
    movge r1,lr
    cmn r2,lr,asr #11
    rsblt r1,lr,#0
    rsb r1,r1,#0x780000
    str r0,[r11,#4]
    str r1,[r11,#8]
    ldr r2,[r11,#12]
    b .Lgot_point
.Lremembered:
    add ip,r11,#4
    ldmia ip,{r0-r2}
.Lgot_point:
    stmia r6!,{r0,r1}
    cmp r2,r7
    movlt r7,r2
    cmp r2,r8
    movgt r8,r2
#ifdef GRID_HASH
    cmp r10,sp
    bhi .Lcorner
#else
    sub ip,r10,sp
    cmp ip,#16
    blo .Lcorner
#endif
    stmia r6,{r7,r8}
    mov r0,#4
    cmp r7,#0x4000
    mvnlt r0,#0
    cmp r8,#0x4000
    movlt r0,#0
    add sp,sp,#20
    pop {r4-r11,pc}
#ifdef GRID_COLUMN
.Lcolumn_miss:
    str r3,[r9],#4
    ldmia r5,{r0,r1}
    ldr ip,[r5,#16]
    and r2,lr,#255
    ldr r4,[r5,#20]
    mla ip,r0,r2,ip
    mov r3,lr,lsr #16
    mla r4,r1,r2,r4
    and r3,r3,#255
    ldr r2,[r5,#28]
    mov ip,ip,asr #4
    mla r2,r1,r3,r2
    ldr r1,[r5,#24]
    mov r4,r4,asr #4
    mla r1,r0,r3,r1
    sub ip,ip,r2,asr #4
    add r4,r4,r1,asr #4
    add r0,r5,#8
    ldmia r0,{r0,r1}
#ifdef PITCH_DSP
    add r2,r4,#32768
    mov r2,r2,asr #16
    mul r3,r1,r2
    mul r2,r0,r2
    smlawb r3,r1,r4,r3
    smlawb r2,r0,r4,r2
#else
    smull r2,r3,r4,r0
    mov r2,r2,lsr #16
    orr r2,r2,r3,lsl #16
    smull r3,r4,r1,r4
    mov r3,r3,lsr #16
    orr r3,r3,r4,lsl #16
#endif
    stmia r9,{r2,r3,ip}
    b .Lcolumn_y
#endif
.ltorg
.size project4,.-project4
#endif

#ifdef COLUMN_WALK
/* Prior-cell opaque masks, one 13-word row per scanline. r0 addresses
 * mask[top], r1 is the row count, r2/r3 the half-open pixel interval.
 * Return two packed Q13 side interpolation factors, or ~0 if no column
 * has a gap. Only complete uncovered extents can affect the frustum. */
.section .text.patch_columns,"ax",%progbits
.p2align 2
.global patch_columns
.type patch_columns,%function
patch_columns:
    push {r4-r8,lr}
    mov r4,r2,lsr #5
    sub r5,r3,#1
    mov r5,r5,lsr #5
    and r2,r2,#31
    rsb r3,r3,#0
    and r3,r3,#31
    mvn ip,#0
    mov r2,ip,lsl r2
    mov r3,ip,lsr r3
    mvn r6,#0
.Lseek_word:
    cmp r4,r5
    andeq r2,r2,r3
    add ip,r0,r4,lsl #2
    mov r7,r2
    mov lr,r1
.Lscan_height:
    ldr r8,[ip],#52
    ands r7,r7,r8
    subsne lr,lr,#1
    bne .Lscan_height
    bics r7,r2,r7
    bne .Lopen_word
    cmp r4,r5
    mvneq r0,#0
    popeq {r4-r8,pc}
    cmp r6,#0
    addlt r4,r4,#1
    subge r4,r4,#1
    mvn r2,#0
    b .Lseek_word
.Lopen_word:
    cmp r6,#0
    bge .Lright_edge
    rsb ip,r7,#0
    and ip,ip,r7
    clz ip,ip
    rsb r6,ip,#43
    add r6,r6,r4,lsl #5
    cmp r4,r5
    beq .Lright_edge
    @ The first gap guarantees the reverse scan must terminate before
    @ crossing the left boundary, even when all other words are solid.
    mov r4,r5
    mov r2,r3
    mvn r5,#0
    b .Lseek_word
.Lright_edge:
    clz ip,r7
    add ip,ip,#380
    sub ip,ip,r4,lsl #5
    orr r6,r6,ip,lsl #16
    mov r0,#19
    mul r0,r6,r0
    pop {r4-r8,pc}
.size patch_columns,.-patch_columns
#endif

/* The five coefficients of the active support plane are laid out
 * exactly like the five signed face components. One register pair
 * covers X and Y. Another covers Z and the width. */
.section .text.supports,"ax",%progbits
.p2align AUX_ALIGN
.global supports
.type supports,%function
supports:
    push {r4-r8,lr}
    ldmia r0,{r3-r5}
1:  ldmia r1!,{r6-r8,ip}
    smlabb ip,r3,r6,ip
    smlatt ip,r3,r6,ip
    smlabb ip,r4,r7,ip
    smlatt ip,r4,r7,ip
    smlabb ip,r5,r8,ip
    cmp ip,#0
    movlt r0,#0
    poplt {r4-r8,pc}
    subs r2,r2,#1
    bne 1b
    mov r0,#1
    pop {r4-r8,pc}
.size supports,.-supports


/* Intersect an ordered convex polygon with a scanline at y + 1/2.
 * A lower endpoint is excluded. Use the same clamped slope and the
 * same tie order as the reference loop. The entry point accepts
 * (xy, end, center_y, trap). Return the exclusive lower row or zero.
 * r11 holds the first bottom and the most recent in 16-bit lanes. */
.section .text.walk_edges,"ax",%progbits
.p2align DRAW_ALIGN
.global walk_edges
.type walk_edges,%function
walk_edges:
    push {r4-r11,lr}
    sub sp,sp,#4
    mov r4,r0
    mov r5,r1
    mov r6,r2
    mov r7,r3
    mov r11,#0
    ldmdb r5,{r2,r3}
.Lcross:
    ldmia r4!,{r0,r1}
    sub ip,r6,r3
    sub lr,r6,r1
    eors r9,ip,lr
    bmi .Lhit
    cmp r4,r5
    mov r2,r0
    mov r3,r1
    blo .Lcross
.Lmissing:
    mov r0,#0
    add sp,sp,#4
    pop {r4-r11,pc}
.Lhit:
    cmp ip,#0
    movge r8,r2
    movlt r8,r0
    movge r9,ip
    movlt r9,lr
#ifdef EDGE_SLOPE
    @ r4 follows xy[i]. The memo slot at xy[i+6] survives until the
    @ face ends. Zero slopes are cheap to recompute and never alias.
    ldr lr,[r4,#40]
#endif
    subge r10,r0,r2
    sublt r10,r2,r0
    subge r0,r1,r3
    sublt r0,r3,r1
    movlt r1,r3
    add r1,r1,#32768
    sub r1,r1,#1
    mov r1,r1,lsr #16
    orr r11,r11,r1,lsl #16
#ifdef VERTICAL_EDGE
    cmp r10,#0
    beq .Lvertical
#endif
#ifdef EDGE_SLOPE
    cmp lr,#0
    movne r10,lr
    bne .Lstartslope
#endif
    @ Normalize before division. Short edges can overflow Q16.16.
    DO_NORMALIZE
#ifdef EDGE_BAND
    @ v=(delta * normalized) >> (45-clz(height)). For clz<=13
    @ the answer comes directly from an arithmetic high-word shift.
    rsbs r2,r1,#13
    smull r1,r3,r0,r10
    movpl r10,r3,asr r2
    bpl .Lnewedge
    rsb r2,r2,#0
    rsb ip,r2,#32
    mov r10,r3,lsl r2
    orr r10,r10,r1,lsr ip
    @ At heights >=1px, |v| <= |delta| <= 15800px after the guard.
    @ The 64-bit Newton mantissa never exceeds 2^30.
    cmp r2,#2
    ble .Lnewedge
    @ Bound is divisible by 2^20. For each possible left shift
    @ 1..18, its high-word comparisons are exact even on overflow.
    ldr ip,=2070937600
    cmp r3,ip,lsr r2
    movge r10,ip
    cmn r3,ip,lsr r2
    rsblt r10,ip,#0
#else
    subs r2,r1,#13
    smull r1,r3,r0,r10
    bgt .Lshortedge
    rsb r2,r2,#0
    mov r10,r3,asr r2
    b .Lnewedge
.Lshortedge:
    rsb ip,r2,#32
    mov r10,r3,lsl r2
    orr r10,r10,r1,lsr ip
    ldr ip,=2070937600
    cmp r3,r10,asr r2
    cmpeq r10,ip
    movgt r10,ip
    cmp r3,r10,asr r2
    cmneq r10,ip
    rsblt r10,ip,#0
#endif
.Lnewedge:
#ifdef EDGE_SLOPE
    str r10,[r4,#40]
#endif
.Lstartslope:
    smull r1,r2,r9,r10
    mov r1,r1,lsr #16
    orr r1,r1,r2,lsl #16
    add r8,r8,r1
.Lvertical:
    movs r0,r11,lsl #16
    bne .Lboth
    cmp r4,r5
    bhs .Lmissing
    stmia r7,{r8,r10}
    ldmdb r4,{r2,r3}
    mov r11,r11,lsr #16
    b .Lcross
.Lboth:
    ldmia r7,{r1,r3}
    mov r0,r0,lsr #16
    cmp r0,r11,lsr #16
    movgt r0,r11,lsr #16
    @ Startup rounding can reverse a nearly coincident top pair.
    @ Compare midway along both active edges, before applying bias.
    sub r9,r0,r6,lsr #16
    mov r9,r9,lsr #1
    mla lr,r9,r3,r1
    mla ip,r9,r10,r8
    cmp lr,ip
    movle r2,r8
    movle ip,r10
    movgt r2,r1
    movgt ip,r3
    movgt r1,r8
    movgt r3,r10
    @ Allow 1/1024 pixel of error along each projected axis.
    sub r1,r1,#64
    add r2,r2,#64
    cmp r3,#0
    subge r1,r1,r3,asr #10
    addlt r1,r1,r3,asr #10
    cmp ip,#0
    addge r2,r2,ip,asr #10
    sublt r2,r2,ip,asr #10
    stmia r7,{r1-r3,ip}
    add sp,sp,#4
    pop {r4-r11,pc}
.ltorg
.size walk_edges,.-walk_edges

#if defined(RECT_BOUNDS) || defined(RECT_ROWS)
/* First three points guaranteed by project_face, 4th/5th run as a
 * tight loop. All x,y retain Q16 precision until after the min/max.
 * RECT_BOUNDS returns the x and y half-open intervals in r0,r1.
 * The right/bottom ends are signed. Every projection fits in int16
 * pixels including the guard. RECT_ROWS tests the clipped rectangle
 * in registers, returning only visible rows or a rejection code. */
#ifdef RECT_ROWS
.section .text.rect_rows,"ax",%progbits
.p2align 2
.global rect_rows
.type rect_rows,%function
rect_rows:
    push {r4-r11,lr}
    mov r8,r2
    mov r9,r3
#else
.section .text.bounds4,"ax",%progbits
.p2align 2
.global bounds4
.type bounds4,%function
bounds4:
    push {r4-r7}
#endif
    ldmia r0!,{r2-r7}
    cmp r2,r4
    movgt ip,r2
    movgt r2,r4
    movgt r4,ip
    cmp r3,r5
    movgt ip,r3
    movgt r3,r5
    movgt r5,ip
    sub r1,r1,#2
1:  cmp r6,r2
    movlt r2,r6
    cmp r6,r4
    movgt r4,r6
    cmp r7,r3
    movlt r3,r7
    cmp r7,r5
    movgt r5,r7
    subs r1,r1,#1
    ldmiane r0!,{r6,r7}
    bne 1b
    mov ip,#32768
    sub ip,ip,#1
    adds r0,r2,ip
    movmi r0,#0
    adds r1,r3,ip
    movmi r1,#0
    add r4,r4,ip
    add r5,r5,ip
    cmp r4,#(400<<16)
    movgt r4,#(400<<16)
    cmp r5,#(240<<16)
    movgt r5,#(240<<16)
    mov r0,r0,lsr #16
    mov r1,r1,lsr #16
    mov r4,r4,asr #16
    mov r5,r5,asr #16
#ifdef RECT_ROWS
    @ r8 points at the 50x30 depth grid. r9 is the conservative
    @ near depth in Q8.8. Empty intervals cannot touch either grid.
    cmp r0,r4
    cmplt r1,r5
    movge r0,#0
    popge {r4-r11,pc}
.Lbox_rows:
    mov r2,r0,lsr #3
    mov r3,r1,lsr #3
    mov ip,#100
    mla r6,ip,r3,r8
    add r6,r6,r2,lsl #1
    ldrh r10,[r6]
    sub r7,r4,#1
    sub r11,r5,#1
    cmp r10,r9
    blo .Lmore_tiles
.Lopen_tile:
    @ Mask begins at the next cache line after HIZ. Derive the top
    @ and bottom pointers only once. Even for a multi-word face, any
    @ bit missing from both heads proves no trimming is necessary.
    add r8,r8,#3008
    mov r2,r0,lsr #5
    add r8,r8,r2,lsl #2
    mov ip,#52
    mla r3,ip,r1,r8
    mla r11,ip,r11,r8
    rsbs r6,r2,r7,lsr #5
    ldr r10,[r3]
    rsb r4,r4,#0
    ldr lr,[r11]
    and r0,r0,#31
    and r4,r4,#31
    mvn ip,#0
    mov r0,ip,lsl r0
    mov r4,ip,lsr r4
    andeq r0,r0,r4
    orr r9,r10,lr
    bics r9,r0,r9
    bne .Lkept_rows
    mov r8,#52
.Lcheck_row:
    @ r0 head, r4 tail, r6 number of additional words. Inspect both
    @ end words before entering the interior loop, just like masked().
    and ip,r10,r0
    cmp ip,r0
    bne .Lrow_gap
    cmp r6,#0
    beq .Lrow_full
    ldr ip,[r3,r6,lsl #2]
    and ip,ip,r4
    cmp ip,r4
    bne .Lrow_gap
    subs r9,r6,#1
    beq .Lrow_full
.Lmiddle_words:
    ldr ip,[r3,r9,lsl #2]
    cmn ip,#1
    bne .Lrow_gap
    subs r9,r9,#1
    bne .Lmiddle_words
.Lrow_full:
    cmp r8,#0
    addgt r1,r1,#1
    sublt r5,r5,#1
    cmp r1,r5
    ldrlt r10,[r3,r8]!
    blt .Lcheck_row
    mov r0,#2
    pop {r4-r11,pc}
.Lrow_gap:
    @ At the first incomplete row, reverse once and trim from below.
    cmp r8,#0
    rsbgt r8,r8,#0
    movgt r3,r11
    movgt r10,lr
    bgt .Lcheck_row
.Lkept_rows:
    orr r0,r1,r5,lsl #16
    pop {r4-r11,pc}

.Lmore_tiles:
    @ One open tile anywhere defeats the conservative depth rejection.
    @ r6 and r10 delimit the current row, with r10 inclusive.
    rsb r2,r2,r7,lsr #3
    rsb r3,r3,r11,lsr #3
    add r10,r6,r2,lsl #1
    add r2,r6,#2
    b .Lnext_tile
.Lnext_band:
    add r6,r6,#100
    add r10,r10,#100
    mov r2,r6
.Lcheck_tile:
    ldrh ip,[r2],#2
    cmp ip,r9
    bhs .Lopen_tile
.Lnext_tile:
    cmp r2,r10
    bls .Lcheck_tile
    subs r3,r3,#1
    bpl .Lnext_band
    mov r0,#1
    pop {r4-r11,pc}
.size rect_rows,.-rect_rows
#ifdef WINDOW_ROWS
/* Whole patch with an integer bounding box. Rectangles outside the
 * screen or empty are rejected by reject_bounds before this entry.
 * Return the same bounds or rejection codes as rect_rows. */
.global window_rows
.type window_rows,%function
window_rows:
    push {r4-r11,lr}
    ldr r8,[sp,#36]
    ldr r9,[sp,#40]
    mov r4,r2
    mov r5,r3
    b .Lbox_rows
.size window_rows,.-window_rows
#endif
#else
    orr r0,r0,r4,lsl #16
    orr r1,r1,r5,lsl #16
    pop {r4-r7}
    bx lr
.size bounds4,.-bounds4
#endif
#endif




#ifdef FRONT_FACE
/* AAPCS: shared page, face base, ordered indices, end.
 * Preserve the caller's front-to-back order. The queue owns the five
 * signed plane products, the depth-side test and camera-facing plants.
 * A rejection touches no C stack frame and spills no polygon state. */
.section .text.front,"ax",%progbits
.p2align AUX_ALIGN
.global project_front
.type project_front,%function
project_front:
    cmp r2,r3
    bxeq lr
    push {r3-r11,lr}
    mov r4,r0
    mov r5,r1
    mov r6,r2
    mov r7,r3
    ldr r8,=front_data
.Lfront_next:
    ldrh ip,[r6],#2
    ldr lr,[r8,#12]
    add r1,r5,ip,lsl #4
#ifdef FRONT_PLD
    @ At the last face issue a redundant hint for this same valid face.
    cmp r6,r7
    ldrhlo ip,[r6]
    pld [r5,ip,lsl #4]
#endif
    ldmia r1,{r9-r11}
    mov r3,r11,lsr #16
    cmp r3,#6
    beq .Lfront_plant
    cmp lr,#0
    beq .Lfront_side
    bic ip,r3,#1
    add ip,r8,ip,lsl #5
    add ip,ip,#16
.Lfront_test:
    ldmia ip!,{r0,r2,r3,r8}
    smlabb r8,r9,r0,r8
    smlatt r8,r9,r0,r8
    smlabb r8,r10,r2,r8
    smlatt r8,r10,r2,r8
    smlabb r8,r11,r3,r8
    cmp r8,#0
    blt .Lfront_reject
    subs lr,lr,#1
    bne .Lfront_test
    mov r3,r11,lsr #16
    ldr r8,=front_data
.Lfront_side:
    bic ip,r3,#1
    ldrsh r2,[r1,ip]
    ldr r0,[r8,ip,lsl #1]
    tst r3,#1
    add r2,r0,r2,lsl #12
    moveq lr,r2
    rsbne lr,r2,#0
    cmp lr,#96
    ble .Lfront_advance
.Lfront_draw:
#ifdef FRONT_KEY
    mov ip,r10,lsl #16
.Lfront_offset:
    @ r9 = (y,x), r10 = (w,z), both coordinates signed halfwords.
    @ Compute x + 256*y + 65536*z in the full word. A patch boundary
    @ can be exactly 256, so ORing masked coordinate bytes is wrong.
    mov r0,r9,lsl #16
    mov lr,r9,asr #16
    add ip,ip,r0,asr #16
#if FRONT_KEY==2
    orr r0,r4,r3
    add r3,ip,lr,lsl #8
#else
    add ip,ip,lr,lsl #8
    mov r0,r4
    @ r3 is caller-saved. Its push slot supplies argument five.
    str ip,[sp]
#endif
#else
    mov r0,r4
#endif
    bl front_submit
.Lfront_advance:
    cmp r6,r7
    blo .Lfront_next
    pop {r3-r11,pc}
.Lfront_reject:
    ldr r8,=front_data
    b .Lfront_advance
.Lfront_plant:
    @ Compare absolute distances before centering the selected axis.
    ldr ip,[r8]
    ldr lr,[r8,#8]
    mov r3,#4096
    smlabb ip,r9,r3,ip
    smlabb lr,r10,r3,lr
    eor r0,ip,ip,asr #31
    eor r2,lr,lr,asr #31
    sub r0,r0,ip,asr #31
    sub r2,r2,lr,asr #31
    cmp r0,r2
    movgt r3,#0
    movle r3,#4
    movgt lr,ip
#ifdef FRONT_KEY
    mov ip,r10,lsl #16
    addgt ip,ip,#8
    addle ip,ip,#0x80000
#endif
    adds r2,lr,#32768
    addmi r3,r3,#1
    rsbmi lr,r2,#0
    movpl lr,r2
    cmp lr,#96
#ifdef FRONT_KEY
    bgt .Lfront_offset
#else
    bgt .Lfront_draw
#endif
    b .Lfront_advance
.ltorg
.size project_front,.-project_front
#endif

#ifdef ARM_ORDER
/* Stable near-to-far buckets on the three local axes. Process a
 * patch backwards so head insertion keeps input order on ties.
 * r0 faces, r1 output, r2 next, r3 count (1..16384).
 * Never overwrite an old order or link outside this patch. */
.section .text.order_faces,"ax",%progbits
.p2align 2
.global order_faces
.type order_faces,%function
order_faces:
    push {r1,r4-r11,lr}
    sub sp,sp,#56
#ifdef FRONT_FACE
    ldr r9,=front_data
#else
    ldr r9,=order_base
#endif
    mov r10,#3
    mvn ip,#0
    mov r7,#0
    @ Ceil(-(eye-origin)/4096) is the negative of the original floor.
.Lord_axis:
    ldr r8,[r9],#4
    mov r4,r5
    mov r5,r6
    add r8,r8,ip,lsr #20
    movs r6,r8,asr #12
    mov r8,r6
    rsbmi r8,r6,#0
    subsmi r8,r8,#128
    addpl r7,r7,r8
    subs r10,r10,#1
    bne .Lord_axis
    mov ip,#52
.Lord_clear:
    subs ip,ip,#4
    str r10,[sp,ip]
    bne .Lord_clear
    add r0,r0,r3,lsl #4
    sub r0,r0,#4           @ skip the final tile and kind before LDMDB
    sub r2,r2,#2
.Lord_face:
    ldmdb r0!,{r8-r10}
    mov r11,#1
    smlatb ip,r8,r11,r5    @ Y
    smlabb lr,r9,r11,r6    @ Z
    smlabb r1,r8,r11,r4    @ X
    sub r0,r0,#4
    mov r11,r10,lsr #16
    mov r9,r9,lsr #16     @ width
    cmp r11,#6
    bhs .Lord_leaf
.Lord_rotate:
    cmp r11,#2
    blo .Lord_side
    mov r8,r1
    mov r1,ip
    mov ip,lr
    mov lr,r8
    sub r11,r11,#2
    b .Lord_rotate
.Lord_side:
    tst r11,#1
    rsbne r1,r1,#0
    cmp r1,#0
    blt .Lord_skip
    mov r10,r10,lsl #16   @ height
    b .Lord_dist
.Lord_leaf:
    @ Crossed vegetation sorts by its origin with zero extent.
    cmp r1,#0
    rsbmi r1,r1,#0
    mov r9,#0
    mov r10,#0
.Lord_dist:
    cmp ip,#0
    rsbmi ip,ip,#0
    subsmi ip,ip,r9
    addpl r1,r1,ip
    cmp lr,#0
    rsbmi lr,lr,#0
    subsmi lr,lr,r10,lsr #16
    addpl r1,r1,lr
    subs r1,r1,r7
    movmi r1,#0
    cmp r1,#384
    movhi r1,#384
    mov r1,r1,lsr #4
    add r1,sp,r1,lsl #1
    ldrh r8,[r1]
    mov r9,r3,lsl #1
    strh r3,[r1]
    strh r8,[r2,r9]
.Lord_skip:
    subs r3,r3,#1
    bne .Lord_face
    ldr r0,[sp,#56]
    mov r1,r0
    mov r4,sp
    add r5,r4,#50
.Lord_bin:
    ldrh ip,[r4],#2
.Lord_emit:
    cmp ip,#0
    beq .Lord_next
    mov r8,ip,lsl #1
    sub ip,ip,#1
    strh ip,[r1],#2
    ldrh ip,[r2,r8]
    b .Lord_emit
.Lord_next:
    cmp r4,r5
    blo .Lord_bin
    sub r0,r1,r0
    mov r0,r0,lsr #1
    add sp,sp,#56
    pop {r1,r4-r11,pc}
.ltorg
.size order_faces,.-order_faces
#endif
