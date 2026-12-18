/* Overlapping RGB565 scanlines on the ARM926. The caller supplies a
 * word-aligned pointer pair and an integral count of 64-byte blocks.
 * Neither direction reads beyond the source nor modifies the header. */
.syntax unified
.arm
.arch armv5te
.section .text.web_move_rows,"ax",%progbits
.p2align 5
.global web_move_rows
.type web_move_rows,%function
web_move_rows:
    cmp r2,#0
    bxeq lr
    push {r4-r10,lr}
    cmp r0,r1
    bhi 2f
1:  pld [r1,#64]
    ldmia r1!,{r3-r10}
    stmia r0!,{r3-r10}
    ldmia r1!,{r3-r10}
    subs r2,r2,#64
    stmia r0!,{r3-r10}
    bne 1b
    pop {r4-r10,pc}
2:  add r1,r1,r2
    add r0,r0,r2
3:  pld [r1,#-96]
    ldmdb r1!,{r3-r10}
    stmdb r0!,{r3-r10}
    ldmdb r1!,{r3-r10}
    subs r2,r2,#64
    stmdb r0!,{r3-r10}
    bne 3b
    pop {r4-r10,pc}
.size web_move_rows,.-web_move_rows
.section .note.GNU-stack,"",%progbits
