/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Specification for project4 and walk_edges in arm.S. Only compiled by
 * the portable reference renderer and the direct assembly tests. */
#ifndef EDGE_MATH_H
#define EDGE_MATH_H
static inline uint64_t slope_reciprocal(uint32_t d){
    /* d is positive. Keep the exponent separate to preserve precision
     * across long floor seams and very short edges near the horizon. */
    unsigned k=__builtin_clz(d),m=d<<k;
    int r=seedtab[(m>>25)&63];
    int error=(int16_t)(((m>>15)*(unsigned)r)>>16);
    r-=(r*error+65535)>>16;
    r<<=14;
    unsigned p=((uint64_t)m*(unsigned)r)>>32;
    int correction=(int)((0x20000000u-p)<<3);
    r+=((int64_t)r*correction)>>32;
    return ((uint64_t)k<<32)|(unsigned)r;
}
static inline Fx edge_step(Fx delta,unsigned height){
    uint64_t e=slope_reciprocal(height);
    int64_t v=((int64_t)delta*(uint32_t)e)>>(45-(e>>32));
    return v>UNIT(31600)?UNIT(31600):v< -UNIT(31600)?-UNIT(31600):(Fx)v;
}
static inline void edge_pair(Trap *t,Fx *xs,Fx *sl,int middle){
    int k=(xs[0]+middle*sl[0])>(xs[1]+middle*sl[1]);
    t->dl=sl[k];t->dr=sl[!k];
    t->l=xs[k]-64+(sl[k]<0?(sl[k]>>10):-(sl[k]>>10));
    t->r=xs[!k]+64+(sl[!k]<0?-(sl[!k]>>10):(sl[!k]>>10));
}
#endif
