/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "code_layout.h"
/* A complete ARM Linux process. No dynamic linker, libc, threads or float.
 * Parent passes sealed descriptor numbers before exec. No path lookup.
 * 3 shared scene, 4 commands, 5 results, 8 optional paired GE input.
 * The game already maps the DRM pages for patching and fallback. */
.syntax unified
.arch armv5te
.arm
.text
.p2align AUX_ALIGN
.global _start
.type _start,%function
_start:
    bic sp,sp,#7
    sub sp,sp,#16
    mov r0,#3
    ldr r1,=engine_bytes
    ldr r1,[r1]
    bl mapmem
    mov r8,r0
    ldr r0,[r8,#52]
    tst r0,#1024
    beq 2f
    mov r0,#8
    ldr r1,=768000
    bl mapmem
    ldr r1,=feed_mem
    str r0,[r1]
2:  mov r0,r8
    bl core_init
#ifdef PC_LOG_US
    bl pc_log
#endif
    mov r10,#5
    str r10,[sp]
    b reply
.p2align AUX_LOOP
next:
    mov r0,#4
    mov r1,sp
    mov r2,#1
    mov r7,#3                 @ read
    svc 0
    cmn r0,#4                 @ EINTR
    beq next
    cmp r0,#1
    bne done
    ldrb r10,[sp]
    cmp r10,#6
    beq done
    cmp r10,#1
    beq draw
    cmp r10,#3
    beq ray
    cmp r10,#7
    moveq r0,r8
    beq test_clear
    b failed
draw:
    mov r0,r8
    bl core_draw
    b reply
test_clear:
    bl core_test
    b reply
ray:
    mov r0,r8
    bl core_ray
reply:
    mov r0,#5
    mov r1,sp
    mov r2,#1
    mov r7,#4                 @ write
    svc 0
    cmn r0,#4
    beq reply
    cmp r0,#1
    beq next
done:
    mov r0,#0
    b quit
failed:
    mov r0,#3
quit:
    mov r7,#1
    svc 0
mapmem:
    mov r4,r0
    mov r0,#0
    mov r2,#3                 @ PROT_READ|PROT_WRITE
    mov r3,#1                 @ MAP_SHARED
    mov r5,#0
    mov r7,#192               @ mmap2
    svc 0
    cmn r0,#4096
    bcs failed
    bx lr
.ltorg
.size _start,.-_start
.section .note.GNU-stack,"",%progbits
.text
.global memset
.type memset,%function
memset:
    mov ip,r0
    cmp r2,#0
    bxeq lr
1:  strb r1,[ip],#1
    subs r2,r2,#1
    bne 1b
    bx lr
.size memset,.-memset
