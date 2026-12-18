/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SB_RECIP_RUNS_H
#define SB_RECIP_RUNS_H
/* For positive depth D the old result is the normalized Newton
 * mantissa R, shifted right by (15-clz(D)) when D>=65536.
 * R is non-increasing and adjacent values differ by zero or one.
 * If we discard at least S bits, every group of 2^S consecutive R
 * values contains at most one transition. Store the first result
 * with its discarded bits replaced by the last unchanged index.
 * tests/recip_runs.c checks all possible normalized values and scales. */
#if RECIP_RUN < 3 || RECIP_RUN > 7
#error "invalid reciprocal table size"
#endif
enum { RUN_LENGTH=1<<RECIP_RUN, RUN_COUNT=65536/RUN_LENGTH };
static inline void fill_recip_runs(uint16_t *out){
    for(int i=0;i<RUN_COUNT;i++){
        int m=65536+i*RUN_LENGTH;
        unsigned v=(unsigned)recip(m)>>RECIP_RUN;
        int j=1;
        while(j<RUN_LENGTH&&((unsigned)recip(m+j)>>RECIP_RUN)==v)j++;
        out[i]=(uint16_t)((v<<RECIP_RUN)|(j-1));
    }
}
#endif
