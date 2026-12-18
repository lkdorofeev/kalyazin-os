/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MCL_ACTOR_MATH_H
#define MCL_ACTOR_MATH_H
#include "engine.h"
#if defined(__arm__) && !defined(REFERENCE_ACTORS)
/* The normalized product is close to 1.0 in Q16.16. Its middle
 * halfword therefore holds the signed error. This is algebraically
 * identical to the three Newton steps in the portable path. */
static inline Fx refine(unsigned m,Fx r){
    Fx out;
    __asm__("smlawt %0,%1,%2,%3":"=r"(out):"r"(-r),"r"(m*(unsigned)r),"r"(r));
    return out;
}
#endif
static inline Fx inv_pos(Fx d){
    if(d<4)return 0x3fffffff;
    unsigned k=__builtin_clz((unsigned)d);
    Fx m=((uint32_t)d<<k)>>15;
#if defined(__arm__) && !defined(REFERENCE_ACTORS)
    Fx r=92521-(Fx)(((unsigned)m*30840u)>>16);
    r=refine(m,r);r=refine(m,r);r=refine(m,r);
    return (Fx)((unsigned)r<<14)>>(29-k);
#else
    Fx r=92521-times(m,30840);
    r=times(r,131072-times(m,r));r=times(r,131072-times(m,r));
    r=times(r,131072-times(m,r));
    return k>=15?(Fx)((unsigned)r<<(k-15)):r>>(15-k);
#endif
}
#endif
