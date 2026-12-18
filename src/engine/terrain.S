/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "code_layout.h"
/* ARM926EJ-S / EABI. Same Q16.16 rounding and texel phase as the scalar
 * path in core.c. Tail-call the scan loops with their operands already
 * loaded. Skip leading occlusion before evaluating any perspective data.
 * sp: z pointer, x0, tile/light, skip, U origin. Callee saves match scan8. */
#if defined(QUICK_UV) && !defined(INLINE_UV)
#error QUICK_UV needs the two inline reciprocal sites
#endif
#ifdef INLINE_UV
#ifndef FLOW_UV
#error INLINE_UV needs FLOW_UV
#endif
#else
#define recip recip_pos
#endif
#if defined(FLOW_UV) && (!defined(DSP_UV) || !defined(SHADE_STEP))
#error FLOW_UV needs the direct shared step and regular DSP paths
#endif
#ifdef PAIR_TOP
#if defined(LEAF_GATE) && (!defined(LEAF_SLIM) || !defined(TOP_LATE))
#error Paired gate needs the retained first word and late peak check
#endif
#if !defined(FLAT_ROW) || !defined(DOUBLE_LUT) || defined(PRELIT) || defined(ROW_BITS) || defined(FOG_SPANS) || defined(ISSUE_Z) || defined(PASS_AT) || defined(Z4_POST) || defined(WALL_TRIAL)
#error PAIR_TOP requires regular indexed terrain depth checks
#endif
#endif
#if defined(DEFER_GATE) && (!defined(LEAF_FIRST) || !defined(LEAF_SLIM) || !defined(SKIP_R4) || !defined(SINGLE_FETCH))
#error DEFER_GATE needs retained row state, first sample and full edge fetch
#endif
#if defined(LEAF_SLIM) && !defined(LEAF_GATE)
#error LEAF_SLIM needs LEAF_GATE
#endif
#ifdef PRELIT
#define ZKEY 16
#else
#define ZKEY 12
#endif
.syntax unified
.arch armv5te
.arm
.section .text.terrain_span,"ax",%progbits
.p2align PIX_ALIGN
.global terrain_span
.type terrain_span,%function
.macro qmul out,x,scale
    smull r1,r2,\scale,\x
    mov \out,r1,lsr #16
    orr \out,\out,r2,lsl #16
.endm
#ifdef PHASE_TABLE
#ifndef QUICK_UV
#error PHASE_TABLE needs the quick, inlined UV endpoints and shared controller page
#endif
    @ m = (D << CLZ) >> 15, e = 15-CLZ. The row stores signed A,
    @ threshold k-2 and unsigned B. For all 64 m values in this row:
    @  (B + ((m-131072)*A >> 16)) >> (k-2) == newton(m) >> k
    @ so the same identity holds for e >= k. Only 2 <= k <= 5.
    .macro uv_inverse input,first
    clz r1,\input
    .if \first
    ldr lr,[r11,#36]
    .endif
    mov r0,\input,lsl r1
    mov ip,r0,lsr #21
    ldr r2,[lr,ip,lsl #2]
    mov r0,r0,asr #15
    rsb r1,r1,#13
    and ip,r2,#0x30000
    cmp r1,ip,lsr #16
    blt .Lphase_slow\first
    .if !\first
    ldr r7,[r3,#24]
    .endif
    mov r3,r2,lsr #18
    smlawb r2,r0,r2,r3
    mov r0,r2,lsr r1
.Lphase_ready\first:
    .endm
#elif defined(INLINE_UV)
    @ Same two integer Newton rounds as recip_pos. Keep the seed pointer
    @ in lr for both endpoints. The sparse shading misses call recip.
    .macro uv_inverse input,first
    clz r1,\input
    .if \first
    ldr lr,=seedtab
    .endif
#ifdef SEED_EARLY
    mov ip,\input,lsl r1
    mov r0,ip,lsr #15
    mov ip,ip,lsr #24
    bic ip,ip,#129
    ldrh r2,[lr,ip]
    .if !\first
    ldr r7,[r3,#24]
    .endif
#else
    mov r0,\input,lsl r1
    .if !\first
    ldr r7,[r3,#24]
    .endif
    mov ip,r0,lsr #24
    bic ip,ip,#129
    ldrh r2,[lr,ip]
    mov r0,r0,lsr #15
#endif
#ifdef QUICK_UV
    @ e = floor(log2(D)) - 16. HI iff e > 0. A right
    @ shift by at least one also guarantees a signed DSP scale.
    rsbs r1,r1,#15
#else
    rsbs r1,r1,#29
#endif
    mul r3,r0,r2
    rsb ip,r2,#0
    smlawt ip,ip,r3,r2
    mul r3,r0,ip
    rsb r2,ip,#0
    smlawt r2,r2,r3,ip
#ifdef QUICK_UV
    movhi r0,r2,lsr r1
    .if \first
    bls .Lslow_left
.Lfirst_ready:
    .endif
#else
    mov r2,r2,lsl #14
    movpl r0,r2,lsr r1
    mvnmi r0,#0x80000000
#endif
    .endm
#endif
terrain_span:
#ifndef KEPT_ROW
    push {r4-r11,lr}
#endif
#ifdef LOCAL_SPAN
#ifndef KEPT_ROW
#error LOCAL_SPAN needs KEPT_ROW
#endif
    @ One scratch reservation at the start of the row. Its first
    @ seven words are consumed by the LDM return, the next five
    @ hold transient span values including the unmodified UV origin.
#define LOCAL_BIAS 28
#else
#define LOCAL_BIAS 0
    sub sp,sp,#20
#endif
#ifdef ISSUE_Z
#if !defined(SINGLE_FETCH) || !defined(FLAT_ROW)
#error ISSUE_Z requires the single fetch and the fixed depth origin
#endif
    @ Keep the plane multiplier in r10. Start the first depth read while
    @ the MLA and the two endpoint checks are still in flight.
    mov r9,r11
    ldr r11,[sp]
    mov r5,lr,lsr #24
    and r0,r5,#3
    add r0,r11,r0,lsl #2
    ldr r1,[r0,#12]
    ldr r0,[r0]
    mov r6,ip,lsr #16
    mov r4,r2
    mla r0,r4,r1,r0
    mov ip,#32768
    mov r2,#0
    smlal ip,r2,r0,r10
    sub r10,r3,#1
    ldr r0,[r11,#40]
    mov r8,ip,lsr #16
    orr r8,r8,r2,lsl #16
    add r0,r0,r4,lsl #2
    mla r7,r10,r9,r8
    ldr ip,[r0]
    add r1,r8,#1024
    cmp r8,#0
    cmpgt r7,#0
    ble .Ldrop
#else
#ifdef SINGLE_FETCH
#if !defined(LOCAL_SPAN) || !defined(KEPT_ROW)
#error SINGLE_FETCH uses the row-local spill area
#endif
    @ Trap already fetched in full. r10 inv, r11 diz, ip tex|link,
    @ lr axis|stop|far_z, r2 clipped left, r3 length.
    mov r9,r11
    ldr r11,[sp]
#ifdef LEAF_SLIM
    @ r5 already contains the first unproven depth word.
    mov r1,r10
    sub r10,r3,#1
    mov r3,r5
    mov r5,lr,lsr #24
    mov lr,r0
    mov r4,r2
#elif defined(LEAF_GATE)
    mov r5,lr,lsr #24
    mov lr,r1
    mov r1,r10
    mov r4,r2
#else
    mov r1,r10
    mov r4,r2
    mov r5,lr,lsr #24
#endif
    mov r6,ip,lsr #16
    and r2,r5,#3
    add r2,r11,r2,lsl #2
    ldr ip,[r2,#12]
    ldr r0,[r2]
#ifndef LEAF_SLIM
    sub r10,r3,#1
#endif
    mov r2,#0
#elif defined(PACK_TRAP)
    @ Read the metadata halfwords together. The current trap was
    @ already touched by the merge and fits exactly one cache line.
    add ip,r1,#16
    mov r11,r0
    ldmia ip,{r1,r9,ip,lr}
    mov r4,r2
    mov r5,lr,lsr #24
    mov r6,ip,lsr #16
    and r2,r5,#3
    add r2,r11,r2,lsl #2
    ldr ip,[r2,#12]
    ldr r0,[r2]
    sub r10,r3,#1
    mov r2,#0
#elif defined(PIPE_SPAN)
    ldrb r5,[r1,#31]
    mov r11,r0
    ldr r9,[r1,#20]
    mov r4,r2
    and r2,r5,#3
    add r2,r11,r2,lsl #2
    ldrh r6,[r1,#26]
    ldr ip,[r2,#12]
    ldr r0,[r2]
    ldr r1,[r1,#16]
    sub r10,r3,#1
    mov r2,#0
#else
    mov r11,r0
    mov r4,r2
    sub r10,r3,#1
    ldrb r5,[r1,#31]           @ axis and face shade
    ldr r9,[r1,#20]            @ diz
    ldrh r6,[r1,#26]           @ tile and flags
    ldr r1,[r1,#16]            @ inverse plane distance
    and r2,r5,#3
    add r3,r11,r2,lsl #2
    ldr r0,[r3]
    ldr ip,[r3,#12]
    mov r2,#0
#endif
    mla r0,r4,ip,r0
.Lplane_depth:
    mov ip,#32768
    smlal ip,r2,r0,r1
    mov r8,ip,lsr #16
    orr r8,r8,r2,lsl #16
    mla r7,r10,r9,r8
    cmp r8,#0
    cmpgt r7,#0
    ble .Ldrop
    ldr r0,[r11,#40]
#if defined(FLAT_ROW)
#ifndef ROW_CLEAR
#error FLAT_ROW requires deterministic row reset
#endif
    add r0,r0,r4,lsl #2
#ifdef PAIR_TOP
    @ Rows whose endpoints can reach the upper two key bits must use
    @ the fully masked finish_row. Inside an affine span Z cannot exceed
    @ the larger endpoint. Leave an extra bit for the epoch bias.
    mov r1,r8
#ifndef TOP_LATE
    orr r3,r8,r7
    tst r3,#0xf8000000
    strne r3,[r11,#64]
#endif
#else
    add r1,r8,#1024          @ every row now starts at epoch 1
#endif
#ifndef LEAF_GATE
    ldr ip,[r0]
#endif
#else
    ldr r2,[r11,#64]
    add r0,r0,r4,lsl #2
    ldr r1,[r11,#36]
    ldr ip,[r0]
    cmp r2,r8
    movlt r2,r8
    cmp r2,r7
    movlt r2,r7
    str r2,[r11,#64]           @ depth high-water mark, also for hidden spans
    add r1,r1,r8
#endif
#endif
#ifdef LEAF_GATE
    @ Preserve the left and right depths until UV and shade are complete.
#ifdef PASS_LEAF
#if !defined(LEAF_SLIM) || !defined(PAIR_TOP) || !defined(FLOW_UV) || !defined(KEPT_ROW) || defined(WALL_TRIAL) || defined(FREE_BUCKET) || defined(PASS_AT) || defined(FOG_SPANS)
#error PASS_LEAF requires the late paired-depth path and a free local spill
#endif
#else
    str r0,[sp,#(LOCAL_BIAS+0)]
#endif
#ifdef FAST_NO_PREFIX
    @ First unmasked texel wins without any biased-depth conversion
    @ if the previous word is the sky sentinel. An untouched pixel
    @ contributes no depth, even when its top byte is a palette index.
    orrs r2,lr,r3,lsl #12
    beq .Lleaf_open
#endif
#ifdef LEAF_ZERO
    cmp lr,#0
    addne r0,r0,lr,lsl #2
    mlane r1,r9,lr,r1
#else
    add r0,r0,lr,lsl #2
    mla r1,r9,lr,r1
#endif
.Lleaf_exact:
#ifdef PAIR_TOP
    @ Compare the unbiased 16.16 value with the biased low 20 bits.
    @ Equality passes exactly when floor(z / 1024) + 1 beats the key.
    mov r2,r1,lsl #2
    cmp r2,r3,lsl #12
    bhs .Lleaf_open
#else
#ifdef LEAF_SLIM
    mov r2,r1,lsr #10
    cmp r2,r3,lsr #12
#else
    ldr r2,[r0],#4
    mov r3,r1,lsr #10
    cmp r3,r2,lsr #12
#endif
    bhi .Lleaf_open
#endif
    cmp lr,r10
    add r1,r1,r9
    add lr,lr,#1
#ifdef LEAF_SLIM
    ldrlo r3,[r0,#4]!
#endif
    blo .Lleaf_exact
    b .Ldrop
.Lleaf_open:
#if PASS_LEAF >= 2
    @ r0 now names the first depth winner and r1 is its exact, unrounded
    @ inverse Z. Save them once, with the skip count. No changes to
    @ endpoint calculations or to the original depth-tie rule.
    add ip,sp,#LOCAL_BIAS
    stmia ip,{r0,r1,lr}
#elif PASS_LEAF == 1
    str r0,[sp,#(LOCAL_BIAS+0)]
    str lr,[sp,#(LOCAL_BIAS+12)]
#else
    str lr,[sp,#(LOCAL_BIAS+12)]
#endif
#else
#ifndef PASS_AT
    str r0,[sp,#(LOCAL_BIAS+0)]
    str r4,[sp,#(LOCAL_BIAS+4)]
#endif
#ifdef ROW_BITS
    @ Only stamp uninterrupted opaque runs whose FAR endpoint passes the
    @ split. A new run must not beat it even at its NEAREST endpoint.
    @ MSB is the left pixel, CLZ on inverted bits counts hidden pixels.
#ifndef SPLIT_Z
#define SPLIT_Z 0x180000
#endif
    tst r6,#4096
    bne .Ltry_mask
    cmp r7,#SPLIT_Z
    cmpge r8,#SPLIT_Z
    blt .Ltry_mask
    add ip,r4,r10
    mov lr,r4,lsr #5
    str r0,[sp,#(LOCAL_BIAS+0)]
    sub r3,r0,r4,lsl #2
    add r3,r3,#1600
    add r3,r3,lr,lsl #2
    and r2,r4,#31
    mvn r0,#0
    mov r2,r0,lsr r2
    cmp lr,ip,lsr #5
    bhs .Llast_word
    ldr lr,[r3]
    orr lr,lr,r2
    str lr,[r3],#4
    mov r2,r0
    mov lr,ip,lsr #5
    sub lr,lr,r4,lsr #5
.Lmiddle:
    subs lr,lr,#1
    strgt r2,[r3],#4
    bgt .Lmiddle
.Llast_word:
    and ip,ip,#31
    rsb ip,ip,#31
    and r2,r2,r0,lsl ip
    ldr lr,[r3]
    ldr r0,[sp,#(LOCAL_BIAS+0)]
    orr lr,lr,r2
    str lr,[r3]
    ldr ip,[r0]
    b .Lfirst
.Ltry_mask:
    mov r2,r1,lsr #10
    cmp r2,ip,lsr #ZKEY
    movhi r0,#0
    bhi .Lvisible
    cmp r8,#SPLIT_Z
    cmple r7,#SPLIT_Z
    bgt .Lexact_test
    ldr r2,[r11,#40]
    mov r3,r4,lsr #5
    add r2,r2,#1600
    add r2,r2,r3,lsl #2
    ldr ip,[r2],#4
    and lr,r4,#31
    mov ip,ip,lsl lr
    mvn ip,ip
    clz r3,ip
    cmp r3,r10
    bhi .Ldrop
    rsb lr,lr,#32
    cmp r3,lr
    bne .Ltail_test
.Lwhole_word:
    ldr ip,[r2],#4
    mvn ip,ip
    clz ip,ip
    add r3,r3,ip
    cmp r3,r10
    bhi .Ldrop
    cmp ip,#32
    beq .Lwhole_word
.Ltail_test:
    cmp r3,#1
    bls .Lexact_test
    sub ip,r10,r3
    add ip,ip,#1
    @ Ldepth_step advances depth before its comparison, while the
    @ address already names the first unproven pixel.
    sub r1,r1,r9
    mla r1,r9,r3,r1
    add r0,r0,r3,lsl #2
    b .Llast_few
.Lfirst:
#endif
#ifdef PAIR_TOP
    mov r2,r1,lsl #2
    cmp r2,ip,lsl #12
    movhs r0,#0
    bhs .Lvisible
#else
    mov r2,r1,lsr #10
    cmp r2,ip,lsr #ZKEY
#ifdef PASS_AT
#if !defined(LOCAL_SPAN) || defined(ROW_BITS) || defined(FOG_SPANS) || defined(WALL_TRIAL) || defined(PRELIT)
#error PASS_AT expects row-local indexed spans
#endif
    movhi r3,#0
    bhi .Lvisible
    str r4,[sp,#(LOCAL_BIAS+4)]
#else
    movhi r0,#0
    bhi .Lvisible
#endif
#endif
.Lexact_test:
    /* r0 points at the one sample already known to be hidden. Keep
     * the 16.16 UV endpoints untouched. No prologue, no UV setup and no
     * reciprocal if the depth keys reject the entire span. */
#ifdef Z4_POST
#if !defined(FLAT_ROW) || defined(ROW_BITS) || defined(PRELIT)
#error Z4_POST requires a constant epoch-one depth row
#endif
    @ ip is remaining candidates minus four. r7 is already the exact
    @ endpoint. Compare un-biased maxima strictly instead of adding one.
    subs ip,r10,#4
    add r0,r0,#4
    blo .Lshort_z
    cmp r9,#0
    movle lr,r8,lsr #10
    movgt lr,r7,lsr #10
.Lprefix:
    ldmia r0!,{r2-r4,r7}
    cmp lr,r2,lsr #ZKEY
    cmplo lr,r3,lsr #ZKEY
    cmplo lr,r4,lsr #ZKEY
    cmplo lr,r7,lsr #ZKEY
    bhs .Lmixed_z
    subs ip,ip,#4
    add r1,r1,r9,lsl #2
    bhs .Lprefix
.Lshort_z:
    adds ip,ip,#4
    beq .Ldrop
#else
    movs ip,r10
    beq .Ldrop
    add r0,r0,#4
    cmp ip,#4
    blo .Llast_few
    cmp r9,#0
#ifdef PAIR_TOP
    movle lr,r8,lsl #2
    movgt lr,r7,lsl #2
.Lprefix:
    ldmia r0,{r2-r4,r7}
    cmp lr,r2,lsl #12
    cmplo lr,r3,lsl #12
    cmplo lr,r4,lsl #12
    cmplo lr,r7,lsl #12
    bhs .Llast_few
#else
    movle lr,r1,lsr #10
    mlagt lr,r10,r9,r1
    movgt lr,lr,lsr #10
.Lprefix:
    ldmia r0,{r2-r4,r7}
    cmp lr,r2,lsr #ZKEY
    cmpls lr,r3,lsr #ZKEY
    cmpls lr,r4,lsr #ZKEY
    cmpls lr,r7,lsr #ZKEY
    bhi .Llast_few
#endif
    sub ip,ip,#4
    add r0,r0,#16
    cmp ip,#4
    add r1,r1,r9,lsl #2
    bhs .Lprefix
    cmp ip,#0
    beq .Ldrop
#endif
.Llast_few:
.Ldepth_step:
    ldr r2,[r0],#4
    add r1,r1,r9
#ifdef PAIR_TOP
    mov r3,r1,lsl #2
    cmp r3,r2,lsl #12
    bhs .Lprefix_open
#else
    mov r3,r1,lsr #10
    cmp r3,r2,lsr #ZKEY
    bhi .Lprefix_open
#endif
    subs ip,ip,#1
    bne .Ldepth_step
    b .Ldrop
#ifdef Z4_POST
.Lmixed_z:
    @ Restore the first uncertain group before comparing individually.
    sub r0,r0,#16
    add ip,ip,#4
    b .Ldepth_step
#endif
.Lprefix_open:
#ifdef PASS_AT
    @ The last depth read used post-indexed addressing. Keep its real
    @ position for the write while UVs retain the original end points.
    sub r3,r10,ip
    ldr r4,[sp,#(LOCAL_BIAS+4)]
    sub r0,r0,#4
    mla r7,r10,r9,r8
    add r3,r3,#1
.Lvisible:
    str r0,[sp,#(LOCAL_BIAS+0)]
    str r3,[sp,#(LOCAL_BIAS+4)]
#else
    sub r0,r10,ip
    ldr r4,[sp,#(LOCAL_BIAS+4)]
    mla r7,r10,r9,r8
    add r0,r0,#1
.Lvisible:
    str r0,[sp,#(LOCAL_BIAS+12)]
#endif
#endif
#if defined(PAIR_TOP) && defined(TOP_LATE)
    @ A dropped run cannot affect output. A partly hidden run has its
    @ exact last Z restored above after the LDM borrowed r7 for depth.
    orr r3,r8,r7
    tst r3,#0xf8000000
    strne r3,[r11,#64]
#endif
#if defined(SHADE_ROWS) || defined(SHADE_STEP)
    @ The controller folds distance, daylight and all four face classes
    @ into each certified row, with a fifth nibble for emissive tiles.
#ifdef SHADE_STEP
    @ Negative word indices use shades. Positive halfword indices use UV steps.
    ldr r1,[r11,#48]
#else
    @ A missing or stale controller map also takes the exact slow path.
    ldr r1,[r11,#76]
#endif
    mov r0,r8,asr #1
    add r0,r0,r7,asr #1
    mov r3,r0,lsr #13
    cmp r3,#512
    movhs r3,#480
#ifdef SHADE_STEP
    ldr r1,[r1,-r3,lsl #2]
#else
    cmp r1,#0
    ldrne r1,[r1,r3,lsl #2]
#endif
    bic r2,r5,#3
    tst r6,#8192
    movne r2,#16
    cmp r1,#0
    movne r2,r1,lsr r2
    andne r2,r2,#15
#ifdef FLOW_UV
    beq .Lmiss_level
    .macro miss_level
.Lmiss_level:
#else
    bne .Lpack_shade
#endif
    ldr r2,[r11,#52]
#else
    ldr r2,[r11,#52]
    mov r0,r8,asr #1
    add r0,r0,r7,asr #1
#endif
    cmp r0,r2
    movgt r3,#0
    bgt .Lshade
#ifdef FOG_BIN
    @ Slots represent only exact distance plateaux. A mixed slot or
    @ an out-of-range depth takes the identical Newton calculation.
#ifdef RECIP_RUN
    ldr r2,[r11,#80]
#else
    ldr r2,[r11,#76]
#endif
    cmp r0,#0x200000
    ldrblo r3,[r2,r0,lsr #FOG_BIN]
    movhs r3,#0
    cmp r3,#0
    bne .Lshade
#endif
    bl recip
#ifdef LENS_FRAME
    ldr r1,[r11,#76]             @ Raster.focal
#else
    mov r1,#214
#endif
    mul r3,r0,r1
    mov r3,r3,asr #16
.Lshade:
    ldr r1,[r11,#56]
    ldr r2,[r11,#60]
    subs r3,r3,r1
    movlt r3,#0
    add r3,r3,r3,lsl #1
#if defined(LENS_FRAME) && defined(START_TABLES)
    @ Above the ambient shade use the time-of-day haze bank (7..15).
    ldr r1,[r11,#72]
    cmp r1,#0
    movne r1,r2
    moveq r1,#6
#endif
    sub r2,r2,r5,lsr #2
    tst r6,#8192
    movne r2,#6
#if defined(LENS_FRAME) && defined(START_TABLES)
    movne r1,#6
#endif
    adds r2,r2,r3,asr #2
    movmi r2,#0
#if defined(LENS_FRAME) && defined(START_TABLES)
    cmp r2,r1
    subgt r2,r2,r1
    addgt r2,r2,#6
#endif
    cmp r2,#15
    movgt r2,#15
#ifdef FLOW_UV
    b .Lpack_shade
    .endm
#endif
#if defined(SHADE_ROWS) || defined(SHADE_STEP)
.Lpack_shade:
#endif
#ifdef FOG_SPANS
    @ Fully opaque spans only. Keep every depth comparison and the same
    @ lighting. Shade 15 is the single RGB565 value 0xbe7d in the full LUT.
#if FOG_SPANS == 1
    blt .Ltexture
#else
    ldr r0,=1168725        @ 214 / 12 in Q16.16
    cmp r8,r0
    cmple r7,r0
    bgt .Ltexture
#endif
    tst r6,#4096
    bne .Ltexture
    bic r0,r6,#0xf000
    cmp r0,#3456
    bhs .Ltexture
    ldr r3,[r11,#72]
    cmp r3,#1
    bls .Ltexture
    ldrb r0,[r3,r0]
    cmp r0,#0
    bne .Lhaze
.Ltexture:
#endif
    bic r6,r6,#0xf000
    orr r6,r6,r2,lsl #12
#if PASS_LEAF >= 2
    str r6,[sp,#(LOCAL_BIAS+12)]
#else
    str r6,[sp,#(LOCAL_BIAS+8)]
#endif
#ifndef FLOW_UV
    and r5,r5,#3
#endif
#ifdef INLINE_UV
    uv_inverse r8,1
#else
    mov r0,r8
    bl recip
#endif
#ifdef FLOW_UV
    @ Only axis 1 is horizontal. Leave the common wall path linear.
    tst r5,#1
    bne .Lfloor
    .macro floor_uv
.Lfloor:
#else
    cmp r5,#1
    bne .Lwall
#endif

    @ Horizontal faces have constant inverse Z all along a row.
    ldr r6,[r11,#12]
    ldr r7,[r11,#20]
    ldr ip,[r11]
    ldr r5,[r11,#8]
    mla ip,r4,r6,ip
    mla r5,r4,r7,r5
#ifdef DSP_UV
    @ SMULWB is the exact signed high result when scale is a positive
    @ fractional Q16 number below 1/2. Preserve the very distant case.
#ifdef QUICK_UV
    @ Neither TST with an unrotated immediate changes carry.
    bcc .Lwide_floor
#else
    cmp r0,#32768
    bhs .Lwide_floor
#endif
    ldr r1,[r11,#24]
    ldr r2,[r11,#32]
    smlawb r4,ip,r0,r1
    smlawb r5,r5,r0,r2
    smulwb r6,r6,r0
    smulwb r7,r7,r0
    b .Lscan
.Lwide_floor:
#endif
    qmul r4,ip,r0
    qmul r5,r5,r0
    qmul r6,r6,r0
    qmul r7,r7,r0
    ldr r1,[r11,#24]
    ldr r2,[r11,#32]
    add r4,r4,r1
    add r5,r5,r2
    b .Lscan
#ifdef FLOW_UV
    .endm
#endif

.Lwall:
    @ +Z/-Z walls use X for U. +X/-X walls use Z.
#ifdef FLOW_UV
    tst r5,#2
#else
    cmp r5,#0
#endif
    addeq r3,r11,#8
    movne r3,r11
    ldr r6,[r3,#12]
    ldr ip,[r3]
#ifndef FLOW_UV
    ldr r2,[r3,#24]
#endif
    ldr r5,[r11,#4]
    mla r4,r6,r4,ip
#ifndef FLOW_UV
    str r2,[sp,#(LOCAL_BIAS+16)]
#endif
    mla r6,r10,r6,r4
#ifdef DSP_UV
#ifdef QUICK_UV
    bcc .Lwide_left
#else
    cmp r0,#32768
    bhs .Lwide_left
#endif
    smulwb r4,r4,r0
    smulwb r5,r5,r0
.Lloaded_left:
#else
    qmul r4,r4,r0
    qmul r5,r5,r0
#endif
    cmp r10,#0
#ifdef FLOW_UV
#ifdef INLINE_UV
    beq .Lone
    uv_inverse r7,0
#else
    @ The right endpoint moves into r0. Carry the U origin in the
    @ released r7 through recip_pos instead of spilling and reloading it.
    mov r0,r7
    ldr r7,[r3,#24]
    beq .Lone
    bl recip
#endif
    ldr lr,[r11,#48]
    ldr r3,[r11,#4]
#ifdef QUICK_UV
    add lr,lr,r10,lsl #1
#ifdef PHASE_TABLE
    blo .Lwide_right
#else
    bls .Lwide_right
#endif
#else
    cmp r0,#32768
    add lr,lr,r10,lsl #1
    bhs .Lwide_right
#endif
    smulwb r6,r6,r0
    smulwb r3,r3,r0
.Lloaded_right:
    ldrh r0,[lr,#2]
    sub r6,r6,r4
    sub r3,r5,r3
    add r4,r4,r7
    cmp r0,#32768
#ifdef SHORT_UV
    @ The 16-bit step is unsigned. A negative low half lost exactly
    @ one copy of the delta, including the n=1 step of 65535.
    smulwblo r6,r6,r0
    smulwblo r7,r3,r0
    smlawbhs r6,r6,r0,r6
    smlawbhs r7,r3,r0,r3
#else
    bhs .Lwide_slope
    smulwb r6,r6,r0
    smulwb r7,r3,r0
#endif
.Lorigin:
    ldr r2,[r11,#28]
#else
    beq .Lorigin
    mov r0,r7
    bl recip
    ldr r3,[r11,#4]
#ifdef DSP_UV
    cmp r0,#32768
    bhs .Lwide_right
    smulwb r6,r6,r0
    smulwb r7,r3,r0
.Lloaded_right:
#else
    qmul r6,r6,r0
    qmul r7,r3,r0
#endif
    ldr r0,[r11,#48]
#ifdef SHADE_STEP
    add r2,r0,r10,lsl #1
    sub r6,r6,r4
    ldrh r0,[r2,#2]
    sub r7,r5,r7
#else
    sub r6,r6,r4
    sub r7,r5,r7
    sub r2,r10,#1
    cmp r2,#256
    movlo r2,r2,lsl #1
    ldrhlo r0,[r0,r2]
    addlo r0,r0,#1
    addhs r2,r2,#256
    ldrbhs r0,[r0,r2]
#endif
#ifdef SHORT_UV
    @ near[n-1]+1 and mid[n-257] are in 0..65536. If bit 15
    @ is set, signed SMULWB lost exactly one copy of the delta.
    @ SMLAWB puts it back before the next texel. For n=1 the
    @ original two-step Newton table stores 65535, not 65536.
    cmp r0,#32768
    smulwblo r6,r6,r0
    smulwblo r7,r7,r0
    smlawbhs r6,r6,r0,r6
    smlawbhs r7,r7,r0,r7
#elif defined(DSP_UV)
    cmp r0,#32768
    bhs .Lwide_slope
    smulwb r6,r6,r0
    smulwb r7,r7,r0
#else
    qmul r6,r6,r0
    qmul r7,r7,r0
#endif
.Lorigin:
    ldr r1,[sp,#(LOCAL_BIAS+16)]
    ldr r2,[r11,#28]
    add r4,r4,r1
#endif
    add r5,r5,r2
    rsb r5,r5,#0
#ifdef WALL_TRIAL
    @ Wall-only index experiment. Same loads and shifts both ways.
    @ Moving signs and player models stay in the original texture bank.
    ldr r0,[sp,#(LOCAL_BIAS+8)]
    bic r0,r0,#0xf000
    cmp r0,#3584
    bhs .Lscan
    ldr r2,[r11,#76]
    mov r0,r4
    mov r1,r6
#if WALL_TRIAL == 2
    mov r4,r5
    mov r5,r0
    mov r6,r7
    mov r7,r1
#else
    mov r4,r0
    mov r5,r5
    mov r6,r1
    mov r7,r7
#endif
    b .Lemit
.Lscan:
    ldr r2,[r11,#44]
.Lemit:
#else
.Lscan:
#endif
#ifndef FLAT_ROW
    ldr r3,[r11,#36]
#endif
#if PASS_LEAF >= 2
    add ip,sp,#LOCAL_BIAS
    ldr r2,[r11,#44]
    ldmia ip,{r0,r8,ip,lr}
    ldr r3,[r11,#68]
    cmp ip,#0
    sub r10,r10,ip
    mlane r4,r6,ip,r4
    mlane r5,r7,ip,r5
    ldr ip,[r11,#72]
    add r3,r3,#1
    str r3,[r11,#68]
    mov r3,lr
#elif defined(PASS_AT)
    add ip,sp,#LOCAL_BIAS
    ldmia ip,{r0,r1,lr}       @ advanced color address, skipped pixels, tile+shade
    ldr r2,[r11,#44]
    add r8,r8,#1024
    ldr r3,[r11,#68]
    cmp r1,#0
#ifndef FREE_BUCKET
    ldr ip,[r11,#72]
#endif
    mlane r4,r6,r1,r4
    mlane r5,r7,r1,r5
    mlane r8,r9,r1,r8
    add r3,r3,#1
    sub r10,r10,r1
    str r3,[r11,#68]
    mov r3,lr
#else
    ldr r0,[sp,#(LOCAL_BIAS+0)]
    ldr ip,[sp,#(LOCAL_BIAS+12)]
#ifndef WALL_TRIAL
    ldr r2,[r11,#44]
#endif
#ifdef FLAT_ROW
#ifndef PAIR_TOP
    add r8,r8,#1024
#endif
#else
    add r8,r8,r3
#endif
    ldr r3,[r11,#68]
    cmp ip,#0
#if !PASS_LEAF
    addne r0,r0,ip,lsl #2
#endif
    mlane r4,r6,ip,r4
    mlane r5,r7,ip,r5
    mlane r8,r9,ip,r8
    add r3,r3,#1
    sub r10,r10,ip
    str r3,[r11,#68]
#ifdef PIPE_SPAN
#ifndef FREE_BUCKET
    ldr ip,[r11,#72]
#endif
    ldr r3,[sp,#(LOCAL_BIAS+8)]
#else
    ldr r3,[sp,#(LOCAL_BIAS+8)]
#ifndef FREE_BUCKET
    ldr ip,[r11,#72]
#endif
#endif
#endif
#ifdef FREE_BUCKET
#if !defined(FLAT_ROW) || !defined(ROW_CLEAR) || defined(PRELIT) || defined(FOG_SPANS) || defined(FREE_EXTENT)
#error FREE_BUCKET needs the indexed row and the retired depth peak
#endif
    @ Mark every touched group of 16 pixels. Start at the negated
    @ index of the final group and rotate a contiguous run of ones.
    @ ROR takes its low five bits, even across the end of the word.
    @ Any 400-pixel row occupies <=26 groups regardless of alignment.
    @ A hole in a leaf still reserves the group, so this test can miss
    @ a shortcut but cannot hide a previous nearer fragment.
    add r1,r0,r10,lsl #2
    mov r1,r1,lsr #6
    sub lr,r1,r0,lsr #6
    mvn ip,#1
    mov ip,ip,lsl lr
    mvn lr,ip,ror r1
    ldr r1,[r11,#64]
    ldr ip,[r11,#72]
    tst r1,lr
    orr r1,r1,lr
    orreq ip,ip,ip,lsl #1
    str r1,[r11,#64]
#endif
#ifdef FREE_EXTENT
#if !defined(FLAT_ROW) || defined(PRELIT) || defined(FOG_SPANS)
#error FREE_EXTENT requires the ordinary indexed renderer and constant epoch
#endif
    @ r0 is the first potential write after leading occlusion; r10 is n-1.
    @ Bounds include every previous write, even noncontiguous cutouts.
    ldr lr,[r11,#36]
    add r1,r0,r10,lsl #2
    cmp r0,lr
    strlo r0,[r11,#36]
    cmp r1,lr
    ldr lr,[r11,#64]
    cmphs lr,r0
    orrlo ip,ip,ip,lsl #1   @ 0=4-bit, 1=ordinary, 3=first touch
    cmp lr,r1
    strlo r1,[r11,#64]
#endif
    add r10,r10,#1
#ifndef LOCAL_SPAN
    add sp,sp,#20
#endif
#ifdef PRELIT
    bic r1,r3,#0xf000
    ldrb r11,[ip,r1]
    add r2,r2,r1,lsl #8
    mov r3,r3,lsr #12
    subs r11,r11,#1
    blo .Lunbaked
    add r2,ip,#4096
    add r2,r2,r11,lsl #13
    add r2,r2,r3,lsl #9
    b baked
.Lunbaked:
    ldr r1,=tables
    add r1,r1,r3,lsl #9
    b scan8_ready
#else
#ifdef TOP_TOKEN
    @ Zero leaves Z set, C clear. Only an exact handle match sets both.
    movs r11,ip,lsl #1
#else
    cmp ip,#0
#endif
    bic r1,r3,#0xf000
    addne r2,r2,r1,lsl #8
#ifdef TOP_TOKEN
    cmpne r1,#105
#endif
    movne r1,r3,lsr #12
    movne r1,r1,lsl #9
#if defined(FREE_EXTENT) || defined(FREE_BUCKET)
    cmp ip,#1
    bhi scan8_fresh
    beq scan8_ready
#else
#ifdef PEEL_FIRST
#ifndef KEPT_ROW
#error PEEL_FIRST requires KEPT_ROW
#endif
    bne scan8_first
#else
    bne scan8_ready
#ifdef TOP_TOKEN
    bhs .Ltoken_entry
#endif
#endif
#endif
    and ip,r1,#31
    add r2,r2,ip,lsl #7
    mov r1,r1,lsr #5
    mov r1,r1,lsl #5
    mov r3,r3,lsr #12
    add r1,r1,r3,lsl #7
    b scan16_ready
#endif
#ifdef TOP_TOKEN
#if !defined(TOP_CARRY) || !defined(TOP_SCALE) || !defined(PAIR_TOP) || !defined(LOCAL_SPAN) || !defined(SKIP_R4) || !defined(FLAT_ROW) || !defined(KEPT_ROW) || defined(PRELIT) || defined(PEEL_FIRST) || defined(FREE_EXTENT) || defined(FREE_BUCKET) || defined(FOG_SPANS) || defined(WALL_TRIAL) || defined(PASS_AT)
#error TOP_TOKEN requires retained, ordinary paired indexed terrain
#endif
    @ Only for classic handle 105. Its 4x4 signed slope buckets are in
    @ spare, otherwise unused atlas slots 3561..3576. The first byte
    @ must be nonzero. A stock zeroed bank uses ordinary sampling.
    @ A full draw and the skip-ahead share the retained row return.
    @ An unsupported slope falls through the ordinary scan8_ready ABI.
.Ltoken_entry:
    add lr,r2,#(3456 << 8)
    bic r1,r3,#0xff
    ldrb r3,[lr]
    add r11,r7,#2048
    cmp r3,#0
    add r3,r6,#2048
    cmpne r11,#4096
    cmplo r3,#4096
    movhs r1,r1,lsr #3
    bhs scan8_ready
    mov r3,r3,lsr #10
    mov r11,r11,lsr #10
    add r2,lr,r3,lsl #8
    add r2,r2,r11,lsl #10
    orr r1,ip,r1,lsl #8
    sub r1,r1,#0x1000000
    mov r8,r8,lsl #2
    mov r9,r9,lsl #2
#if TOP_TOKEN == 2
    mov r4,r4,lsl #16
    mov r6,r6,lsl #16
1:  and ip,r5,#0xf000
    orr ip,ip,r4,lsr #20
    ldrb ip,[r2,ip,lsr #8]
    add r3,r1,r8,lsr #12
    cmp ip,#64
    blo 2f
    ldr r11,[r0],#4
    add r4,r4,r6
    add r5,r5,r7
    cmp r8,r11,lsl #12
    addhs r3,r3,ip,lsl #24
    add r8,r8,r9
    strhs r3,[r0,#-4]
    subs r10,r10,#1
    bgt 1b
    ldmib sp,{r5-r9,pc}
2:  mla r4,r6,ip,r4
    smlabb r5,r7,ip,r5
    mla r8,r9,ip,r8
    add r0,r0,ip,lsl #2
    subs r10,r10,ip
    bgt 1b
    ldmib sp,{r5-r9,pc}
#else

1:  and ip,r5,#0xf000
    and r3,r4,#0xf000
    orr ip,ip,r3,lsr #4
    ldrb ip,[r2,ip,lsr #8]
    add r3,r1,r8,lsr #12
    mov lr,#1
    cmp ip,#64
    ldrhs r11,[r0]
    movlo lr,ip
    cmphs r8,r11,lsl #12
    addhs r3,r3,ip,lsl #24
    strhs r3,[r0]
    smlabb r4,r6,lr,r4
    smlabb r5,r7,lr,r5
    mla r8,r9,lr,r8
    add r0,r0,lr,lsl #2
    subs r10,r10,lr
    bgt 1b
    ldmib sp,{r5-r9,pc}
#endif
    @ Both paths return through the saved continuation.
#endif

.Ldrop:
#ifndef LOCAL_SPAN
    add sp,sp,#20
#endif
#ifdef KEPT_ROW
#ifdef SKIP_R4
#if !defined(SINGLE_FETCH) || !defined(KEPT_ROW) || !defined(LOCAL_SPAN)
#error SKIP_R4 requires retained rows with a full trap load
#endif
    @ The following trap load always replaces r4. r5 contains the table.
    ldmib sp,{r5-r9,pc}
#else
    ldmia sp,{r4-r9,pc}
#endif
#else
    pop {r4-r11,pc}
#endif
#ifdef FLOW_UV
    miss_level
    floor_uv
.Lone:
#ifdef INLINE_UV
    ldr r1,[r3,#24]
    add r4,r4,r1
#else
    add r4,r4,r7
    mov r7,r0
#endif
    b .Lorigin
#endif
#ifdef DSP_UV
#ifdef PHASE_TABLE
    @ Below a row's proof threshold use the original two rounds.
    @ Return C=1 for a scale <32768, as on every table hit.
.Lphase_slow1:
    mov r0,r8
    bl recip
    ldr lr,[r11,#36]
    mov ip,#0
    cmp ip,r0,lsr #15
    b .Lphase_ready1
.Lphase_slow0:
    mov r0,r7
    ldr r7,[r3,#24]
    bl recip
    mov ip,#0
    cmp ip,r0,lsr #15
    b .Lphase_ready0
#elif defined(QUICK_UV)
    .macro scale_wide
    adds r1,r1,#14
    mov r2,r2,lsl #14
    movpl r0,r2,lsr r1
    mvnmi r0,#0x80000000
    .endm
.Lslow_left:
    scale_wide
    cmp r0,#0x80000000       @ Force C=0, including D=1..3 saturation.
    b .Lfirst_ready
#endif
.Lwide_left:
    qmul r4,r4,r0
    qmul r5,r5,r0
    b .Lloaded_left
.Lwide_right:
#if defined(QUICK_UV) && !defined(PHASE_TABLE)
    scale_wide
#endif
    qmul r6,r6,r0
#ifdef FLOW_UV
    qmul r3,r3,r0
#else
    qmul r7,r3,r0
#endif
    b .Lloaded_right
#ifndef SHORT_UV
.Lwide_slope:
    qmul r6,r6,r0
#ifdef FLOW_UV
    qmul r7,r3,r0
#else
    qmul r7,r7,r0
#endif
    b .Lorigin
#endif
#endif
#ifdef FOG_SPANS
.Lhaze:
    ldr r3,[sp,#(LOCAL_BIAS+12)]
    ldr r4,[r11,#36]
    orr r2,r0,r2,lsl #8
    ldr r0,[sp,#(LOCAL_BIAS+0)]
    add r8,r8,r4
    sub r10,r10,r3
    mla r8,r9,r3,r8
    ldr r5,[r11,#68]
    add r0,r0,r3,lsl #2
    add r5,r5,#1
    str r5,[r11,#68]
.Lpaint_haze:
    ldr ip,[r0]
    mov r3,r8,lsr #10
    add r8,r8,r9
    cmp r3,ip,lsr #12
    orrhi r3,r2,r3,lsl #12
    strhi r3,[r0]
    add r0,r0,#4
    subs r10,r10,#1
    bpl .Lpaint_haze
    b .Ldrop
.ltorg
#endif
#ifdef INLINE_UV
.ltorg
#endif
.size terrain_span,.-terrain_span
/* Interleave active spans and the new arrivals. Both chains have a
 * zero sentinel. Comparing (unsigned)(index - 1) places it last.
 * r0 Raster, r1 traps, r2 head pointer, r3 y+1 in bits 16..31 and
 * first newcomer in bits 0..15. The rasterizer leaves r4..r11 intact. */
.p2align DRAW_ALIGN
.global terrain_line
.type terrain_line,%function
terrain_line:
    push {r4-r11,lr}
#ifdef KEPT_ROW
#ifndef MERGE_TAIL
#error KEPT_ROW requires MERGE_TAIL
#endif
    @ Three persistent row values, three moving links, one continuation.
    @ Allocate once per row. r10 and r11 are disposable between traps.
#ifdef LOCAL_SPAN
#ifdef WALK_PLANE
    sub sp,sp,#84
#elif defined(SPAN_LIMIT)
    sub sp,sp,#72
#else
    sub sp,sp,#48
#endif
#else
    sub sp,sp,#32
#endif
#else
    sub sp,sp,#4
#endif
    mov r4,r0
    mov r5,r1
    mov r6,r2
    mov r9,r3,lsr #16
    bic r7,r3,r9,lsl #16
    ldrh r8,[r2]
#ifdef SINGLE_FETCH
    @ Left-justify chain links for a free narrowing shift. Compare
    @ stop with y+2 in the top byte, independent of the lower 24 bits.
    add r9,r9,#1
    mov r7,r7,lsl #16
    mov r8,r8,lsl #16
    mov r9,r9,lsl #24
#endif
#ifdef KEPT_ROW
    stmia sp,{r4,r5}
    adr ip,.Lmerge
    str r9,[sp,#20]
    str ip,[sp,#24]
#endif
#ifndef MERGE_TAIL
    mov r10,#32768
    sub r10,r10,#1
#endif
.Lmerge:
#ifdef SINGLE_FETCH
#ifdef NEG_LINK
#if !defined(FIFO_LINK) || !defined(DENSE_MERGE) || defined(NEXT_TRAP)
#error NEG_LINK needs the FIFO links and dense merge, without a positive-index prefetch.
#endif
    @ Negative 16-bit tickets are left justified. The unsigned maximum
    @ picks the next item, with the existing zero sentinel behind both.
    @ Neither unshifted MOVS changes C, including when both links are 0.
    cmp r7,r8
    movshs r0,r7
    movslo r0,r8
    beq .Lend_zero
    sub r1,r5,r0,asr #11
#ifdef TICKET_EARLY
    mov r0,r0,lsr #16
#endif
    ldmia r1,{r2-r5,r10,r11,ip,lr}
#ifndef TICKET_EARLY
    mov r0,r0,lsr #16
#endif
    movhs r7,ip,lsl #16
    movlo r8,ip,lsl #16
#else
    sub ip,r7,#1
    sub r0,r8,#1
    cmp ip,r0
#ifdef DENSE_MERGE
    @ Unshifted MOVS preserves C for the second conditional transfer.
    movslo r0,r7
    movshs r0,r8
    beq .Lend_zero
    add r1,r5,r0,lsr #11
    mov r0,r0,lsr #16
#else
    movlo ip,r7
    movhs ip,r8
    @ Non-S shifts preserve C. Zero terminator is handled below.
    mov r0,ip,lsr #16
    teq r0,#0
    beq .Lend
    add r1,r5,r0,lsl #5
#endif
    ldmia r1,{r2-r5,r10,r11,ip,lr}
    movlo r7,ip,lsl #16
    movhs r8,ip,lsl #16
#endif
    cmp r9,lr,lsl #8
    strhls r0,[r6]
    addls r6,r1,#24
#ifdef DENSE_MERGE
    @ The last row of a finished opaque edge has no later consumer.
    addls r4,r4,r2
    addls r5,r5,r3
    stmials r1,{r4,r5}
#else
    add r4,r4,r2
    add r5,r5,r3
    stmia r1,{r4,r5}
#endif
#ifdef TICKET_LOOK
#if !defined(NEG_LINK) || !defined(SKIP_R4) || !defined(KEPT_ROW)
#error TICKET_LOOK needs the retained negative-index edge loop
#endif
    @ The clear sentinel and both possible successors are valid elements.
    @ Work only after the next pointers have been saved. Do not alter r1
    @ (the slow gate still needs the active trap) or r7/r8.
#if TICKET_LOOK == 1
    ldr r0,[sp,#4]
    mov r4,ip,lsl #16
    pld [r0,-r4,asr #11]
#elif TICKET_LOOK == 2
    ldr r0,[sp,#4]
    cmp r7,r8
    movhs r4,r7
    movlo r4,r8
    pld [r0,-r4,asr #11]
#elif TICKET_LOOK == 3
    ldr r0,[sp,#4]
    pld [r0,-r7,asr #11]
    pld [r0,-r8,asr #11]
#elif TICKET_LOOK == 4
    @ Negative indices, all stored 16 bits are significant.
    mov r0,r0,lsl #16
    add r0,r1,r0,asr #11
    mov r4,ip,lsl #16
    pld [r0,-r4,asr #11]
#endif
#endif
#ifdef NEXT_TRAP
    @ Derive the array base from the current address and index.
    @ Link zero is the allocated sentinel in this array.
    sub r0,r1,r0,lsl #5
    mov r4,ip,lsl #16
    pld [r0,r4,lsr #11]
#endif
#else
#ifdef MERGE_TAIL
    @ MOVS without a shifter preserves C. Let the selected index
    @ set Z and keep the SUBS comparison for selecting its successor.
    sub ip,r7,#1
    sub r0,r8,#1
    cmp ip,r0
    movslo ip,r7
    movshs ip,r8
    beq .Lend
#else
    orrs ip,r7,r8
    beq .Lend
    sub ip,r7,#1
    sub r0,r8,#1
    cmp ip,r0
    movlo ip,r7
    movhs ip,r8
#endif
    add r1,r5,ip,lsl #5
#ifdef MERGE_LOAD
    @ Chain addresses occupy one data line with the four edge values.
    @ Preserve C from the index comparison until both links are picked.
    ldrh lr,[r1,#24]
    ldrb r0,[r1,#30]
    ldmia r1,{r2,r3,r10,r11}
    movlo r7,lr
    movhs r8,lr
    cmp r0,r9
    strhgt ip,[r6]
    addgt r6,r1,#24
    add r10,r10,r2
    add r11,r11,r3
    stmia r1,{r10,r11}
#else
    ldrh lr,[r1,#24]
    ldrb r0,[r1,#30]
    movlo r7,lr
    movhs r8,lr
    cmp r0,r9
    strhgt ip,[r6]
#ifdef PIPE_SPAN
    @ ip is the outgoing link until the halfword store above.
    ldmia r1,{r2,r3,r11,ip}
    addgt r6,r1,#24
#else
    addgt r6,r1,#24
    ldmia r1,{r2,r3,r11,ip}
#endif
    add r11,r11,r2
    add ip,ip,r3
    stmia r1,{r11,ip}
#endif
#endif
#ifndef MERGE_TAIL
#ifdef MERGE_LOAD
#error MERGE_LOAD needs MERGE_TAIL
#endif
    add r2,r2,r10
    add r3,r3,r10
#endif
    mov r2,r2,asr #16
    mov r3,r3,asr #16
    bic r2,r2,r2,asr #31
    cmp r3,#400
    movgt r3,#400
    subs r3,r3,r2
#ifdef SINGLE_FETCH
#ifdef SKIP_R4
    ldrle r5,[sp,#4]
#else
    ldmiale sp,{r4,r5}
#endif
    ble .Lmerge
#ifndef DEFER_GATE
    add r0,sp,#8
    stmia r0,{r6-r8}
#endif
#ifdef LEAF_GATE
#if !defined(FLAT_ROW) || !defined(LOCAL_SPAN) || defined(ISSUE_Z) || defined(PASS_AT) || defined(ROW_BITS)
#error LEAF_GATE requires the normal row path
#endif
    @ Upper byte of far_z encodes a conservative maximum key in
    @ 64-key intervals. Code zero underflows, disabling the shortcut.
    ldr r0,=scratch
    and r4,lr,#0xff00
    add r0,r0,r2,lsl #2
#ifdef LEAF_FIRST
#ifndef LEAF_SLIM
#error LEAF_FIRST requires the retained first word
#endif
    @ Give the first depth read independent shift and subtraction work.
    ldr r5,[r0],#4
#endif
#ifdef PAIR_TOP
    @ A gate byte stands for 64 key units, each shifted left 12.
    @ Zero still underflows to UINT32_MAX and disables suppression.
    mov r4,r4,lsl #10
#endif
    sub r4,r4,#1
    .macro leaf_probe amount,w1,w2,w3
#ifdef LEAF_FIRST
#ifdef PAIR_TOP
    cmp r4,r5,lsl #12
#else
    cmp r4,r5,lsr #10
#endif
    movhs r0,#0
    bhs .Lleaf_now
#if GATE_WIDE
#if !defined(DEFER_GATE) || !defined(PAIR_TOP) || !defined(SKIP_R4) || (GATE_WIDE!=5 && GATE_WIDE!=8)
#error Long gate probes require the deferred 20-bit row path
#endif
    @ cmp arguments always retain the original endpoints. On the normal
    @ setup return r9 is reloaded from sp+20. For longer probes the other
    @ three links can occupy the slots that the span would use anyway.
    @ The partial tail is scalar. No read can cross the row boundary.
#if GATE_WIDE == 8
    @ Use r9 to address the persistent link slots. The first hidden
    @ texel has already been consumed and r1 still points at this trap.
    add r9,sp,#8
    stmia r9,{r6-r8}
#endif
    subs \amount,r3,#(1+GATE_WIDE)
#else
    subs \amount,r3,#5
#endif
#else
    subs \amount,r3,#4
#endif
    blo .Lleaf_few
.Lleaf_quad:
#if GATE_WIDE
#if GATE_WIDE == 8
    ldmia r0!,{r5-r9,\w1,\w2,\w3}
#else
    ldmia r0!,{r5,r9,\w1,\w2,\w3}
#endif
    cmp r4,r5,lsl #12
#if GATE_WIDE == 8
    cmplo r4,r6,lsl #12
    cmplo r4,r7,lsl #12
    cmplo r4,r8,lsl #12
#endif
    cmplo r4,r9,lsl #12
    cmplo r4,\w1,lsl #12
    cmplo r4,\w2,lsl #12
    cmplo r4,\w3,lsl #12
    bhs .Lleaf_mixed
    subs \amount,\amount,#GATE_WIDE
    bhs .Lleaf_quad
.Lleaf_few:
    adds \amount,\amount,#GATE_WIDE
#else
    ldmia r0!,{r5,\w1,\w2,\w3}
#ifdef PAIR_TOP
    cmp r4,r5,lsl #12
    cmplo r4,\w1,lsl #12
    cmplo r4,\w2,lsl #12
    cmplo r4,\w3,lsl #12
#else
    cmp r4,r5,lsr #10
    cmplo r4,\w1,lsr #10
    cmplo r4,\w2,lsr #10
    cmplo r4,\w3,lsr #10
#endif
    bhs .Lleaf_mixed
    subs \amount,\amount,#4
    bhs .Lleaf_quad
.Lleaf_few:
    adds \amount,\amount,#4
#endif
#ifdef DEFER_GATE
    beq .Lleaf_closed
#else
    ldmiaeq sp,{r4-r9,pc}
#endif
.Lleaf_scalar:
    ldr r5,[r0],#4
#ifdef PAIR_TOP
    cmp r4,r5,lsl #12
#else
    cmp r4,r5,lsr #10
#endif
    bhs .Lleaf_setup
    subs \amount,\amount,#1
    bne .Lleaf_scalar
#ifdef DEFER_GATE
.Lleaf_closed:
#if GATE_WIDE == 8
    ldmib sp,{r5-r9,pc}
#else
#if GATE_WIDE == 5
    ldr r9,[sp,#20]
#endif
    @ r6-r9 still hold the active row, so recover only the edge base.
    ldr r5,[sp,#4]
    b .Lmerge
#endif
#else
    ldmia sp,{r4-r9,pc}
#endif
.Lleaf_mixed:
#if GATE_WIDE
    add \amount,\amount,#GATE_WIDE
#else
    add \amount,\amount,#4
#endif
.Lleaf_setup:
#ifdef LEAF_SLIM
    sub r0,r3,\amount
#ifdef DEFER_GATE
    @ Partial prefix. The first half of the trap advanced already,
    @ but its final four words still contain the unmodified metadata.
    add r1,r1,#16
    ldmia r1,{r10,r11,ip,lr}
#if GATE_WIDE == 8
    b terrain_span
#endif
#endif
.Lleaf_now:
#ifdef DEFER_GATE
    add r1,sp,#8
    stmia r1,{r6-r8}
#endif
#else
    sub \amount,r3,\amount
#endif
    .endm
#ifdef DEFER_GATE
    @ Borrow the metadata registers after the first blocked sample.
    @ r1 remains the edge pointer. Only survivors need the link spill.
    leaf_probe r10,r11,ip,lr
#else
    leaf_probe r1,r6,r7,r8
#endif
#endif
#else
    ble .Lmerge
    mov r0,r4
#ifdef KEPT_ROW
    add ip,sp,#8
    stmia ip,{r6-r8}
#else
    adr lr,.Lmerge
#endif
#endif
#ifdef SPAN_LIMIT
#if !defined(LOCAL_SPAN) || !defined(DEFER_GATE) || !defined(FLAT_ROW) || !defined(PAIR_TOP)
#error "Wall subdivision requires the release row and leaf gate ABI"
#endif
    @ A merged wall may recede by many blocks in one original span.
    @ Keep the exact constant-depth floor fast path. Split walls after
    @ coverage rejection. Each piece recomputes both ray intersections
    @ from the original plane, never from a rounded previous slope.
#ifdef GRAZE_SHIFT
#if !defined(WALK_PLANE) || SPAN_LIMIT!=16
#error "Adaptive wall spans need the plane walker and a 16-pixel maximum"
#endif
#ifdef GRAZE_MIN
#define SHORT_WALL GRAZE_MIN
#else
#define SHORT_WALL 2
#endif
#else
#define SHORT_WALL SPAN_LIMIT
#endif
    cmp r3,#SHORT_WALL
    bls terrain_span
    cmp r11,#0
    beq terrain_span
    add r2,r2,r0
    sub r3,r3,r0
    mov r0,#0
    cmp r3,#SHORT_WALL
    bls terrain_span
#undef SHORT_WALL
#ifdef WALK_PLANE
    @ Keep the plane inputs, material and depth gradient for the entire
    @ clipped wall. Only the two start/length words change per piece.
    @ Do not advance by a rounded depth. MLA with the original step
    @ and ray at X=0 must give exactly the unsplit plane intersection.
    mov r9,r11
    ldr r11,[sp]
    mov r5,lr,lsr #24
    mov r6,ip,lsr #16
    and r1,r5,#3
    add r1,r11,r1,lsl #2
    ldr r4,[r1,#12]
    ldr r7,[r1]
    adr lr,.Lcontinue_wall
    str lr,[sp,#24]
    add ip,sp,#56
    stmia ip,{r4-r7,r9-r11}
    b .Lpiece
.Lcontinue_wall:
    add ip,sp,#48
    ldmia ip,{r2-r7,r9-r11}
.Lpiece:
    mov r1,r10
    mov r10,r3
    mla r0,r2,r4,r7
#if defined(GRAZE_SHIFT)
    @ |ray(x)| / |d_ray| is the distance in pixels to the plane's
    @ vanishing line. Re-evaluate it at the start of each run. Compare
    @ the magnitudes by shifting, without a divide or another table.
    cmp r4,#0
    rsblt r4,r4,#0
    ldr lr,[r11,#40]
    cmp r0,#0
    movge r8,r0
    rsblt r8,r0,#0
#ifdef GRAZE_PLUS
    add r4,r4,r4,lsl #1
#endif
    mov ip,#SPAN_LIMIT
    cmp r8,r4,lsl #(GRAZE_SHIFT+2)
    movlo ip,#8
    cmp r8,r4,lsl #(GRAZE_SHIFT+1)
    movlo ip,#4
    cmp r8,r4,lsl #GRAZE_SHIFT
    movlo ip,#2
    mov r4,r2
    subs r3,r3,ip
    addhi r2,r2,ip
    movhi r10,ip
    addhi ip,sp,#48
    stmiahi ip,{r2,r3}
#else
    mov r4,r2
    ldr lr,[r11,#40]
    subs r3,r3,#SPAN_LIMIT
    addhi r2,r2,#SPAN_LIMIT
    addhi ip,sp,#48
    stmiahi ip,{r2,r3}
    movhi r10,#SPAN_LIMIT
#endif
    adrls ip,.Lmerge
    strls ip,[sp,#24]
    ldr r3,[lr,r4,lsl #2]
    mov r2,#0
    sub r10,r10,#1
    mov lr,#0
    b .Lplane_depth
#else
    adr r1,.Lcontinue_wall
    str r1,[sp,#24]
.Lsave_wall:
    add r2,r2,#SPAN_LIMIT
    sub r3,r3,#SPAN_LIMIT
    add r1,sp,#48
    stmia r1,{r2,r3,r10,r11,ip,lr}
    sub r2,r2,#SPAN_LIMIT
    mov r3,#SPAN_LIMIT
    b terrain_span
.Lcontinue_wall:
    add r1,sp,#48
    ldmia r1,{r2,r3,r10,r11,ip,lr}
    ldr r1,=scratch
    mov r0,#0
    cmp r3,#SPAN_LIMIT
    ldr r5,[r1,r2,lsl #2]
    bhi .Lsave_wall
    adr r1,.Lmerge
    str r1,[sp,#24]
#endif
#endif
    b terrain_span
#ifdef DENSE_MERGE
.Lend_zero:
    mov ip,#0
#endif
.Lend:
    strh ip,[r6]
#ifdef KEPT_ROW
#ifdef LOCAL_SPAN
#ifdef WALK_PLANE
    add sp,sp,#84
#elif defined(SPAN_LIMIT)
    add sp,sp,#72
#else
    add sp,sp,#48
#endif
#else
    add sp,sp,#32
#endif
#else
    add sp,sp,#4
#endif
    pop {r4-r11,pc}
.size terrain_line,.-terrain_line
#ifdef LEAF_GATE
.ltorg
.global gate_key
.type gate_key,%function
gate_key:
    @ r0 trap, r1 dx, r2 component at top, r3 bottom-top.
    @ Each camera component is monotone in Y. Bound X and Y separately.
    @ The integer inverse depth rounds once at the start and then adds
    @ up to 399 rounded slopes, an upper error of 0.5+399*0.5=200.
    @ The high word of (product + 200*65536) plus one bounds the
    @ epoch-one key in units of 64. A zero code disables this proof.
    push {r4-r7,lr}
#ifdef LEAF_SLIM
    ldmia r0,{r4-r7,lr}
#else
    ldmia r0,{r4-r7}
    ldr lr,[r0,#16]
#endif
    add ip,r3,r3,lsl #1
    ldr ip,[r2,ip,lsl #2]
    ldr r2,[r2]
    eors r0,lr,r1
    movpl r4,r5
    movpl r6,r7
    teq r0,r6
    movmi r6,#0
    @ Select the extreme affine edge. Signed wrap disables the proof.
    mov r7,r4,asr #31
    smlal r4,r7,r6,r3
    cmp r7,r4,asr #31
    bne .Lleaf_wide
    mov r4,r4,asr #16
    bic r4,r4,r4,asr #31
    cmp r4,#400
    movgt r4,#400
    sub ip,ip,r2
    teq ip,lr
    addpl r2,r2,ip
    mla r3,r4,r1,r2
    mov r0,#0xc80000
    mov r1,#0
    smlal r0,r1,r3,lr
    add r0,r1,#1
    cmp r0,#255
    popls {r4-r7,pc}
.Lleaf_wide:
    mov r0,#0
    pop {r4-r7,pc}
.size gate_key,.-gate_key
#endif
.section .note.GNU-stack,"",%progbits

/* R0 is the 13-word mask, r1 and r2 delimit a run of 32-byte traps.
 * Skip alpha entirely. Clamp before converting an X coordinate to a
 * small word offset. The right end of a span is exclusive. */
.section .text.brush,"ax",%progbits
.p2align DRAW_ALIGN
.global brush_opaque
.type brush_opaque,%function
brush_opaque:
    push {r4-r11,lr}
.Lgettrap:
    cmp r1,r2
    pophs {r4-r11,pc}
    ldrh r7,[r1,#26]
    tst r7,#4096
    addne r1,r1,#32
    bne .Lgettrap
#ifdef FIFO_LINK
#ifdef LEAF_GATE
    ldrb r7,[r1,#28]
#else
    ldrh r7,[r1,#28]         @ top saved after tile depth update
#endif
#else
    ldrh r7,[r1,#24]
#endif
    ldrb r8,[r1,#30]
    mov r9,#52
    ldmia r1,{r3-r6}
    mla r7,r9,r7,r0
    mla r8,r9,r8,r0
    add r1,r1,#32
#ifndef MERGE_TAIL
    mov r9,#32768
    sub r9,r9,#1
    add r3,r3,r9
    add r4,r4,r9
#endif
.Lpaint:
    mov r9,r3,asr #16
    mov r10,r4,asr #16
    bic r9,r9,r9,asr #31
    cmp r10,#400
    movgt r10,#400
    cmp r10,r9
    ble .Lother
    mov r11,r9,lsr #5
    mvn ip,#0
    and r9,r9,#31
    mov lr,ip,lsl r9
    rsb r9,r10,#0
    and r9,r9,#31
    sub r10,r10,#1
    mov ip,ip,lsr r9
    ldr r9,[r7,r11,lsl #2]
    cmp r11,r10,lsr #5
    bne .Lwords
    and lr,lr,ip
    orr r9,r9,lr
    str r9,[r7,r11,lsl #2]
.Lother:
    add r7,r7,#52
    add r3,r3,r5
    add r4,r4,r6
    cmp r7,r8
    blo .Lpaint
    b .Lgettrap
.Lwords:
    orr r9,r9,lr
    str r9,[r7,r11,lsl #2]
    mov r10,r10,lsr #5
    ldr r9,[r7,r10,lsl #2]
    mvn lr,#0
    orr r9,r9,ip
    str r9,[r7,r10,lsl #2]
.Linterior:
    add r11,r11,#1
    cmp r11,r10
    strlo lr,[r7,r11,lsl #2]
    blo .Linterior
    b .Lother
.size brush_opaque,.-brush_opaque
