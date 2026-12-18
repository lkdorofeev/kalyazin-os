#ifndef BATTERY_RAIL_H
#define BATTERY_RAIL_H
#include <stdint.h>
/* GPIO recovery model used by wm8505-battery. x=t/tau in Q20. The
 * full-reference variant never writes an inferred low-alarm calibration. */
static inline int rail_curve_uv(int threshold,uint64_t x){
    const uint64_t q=1u<<20;
    if(x<q/4)x=q/4;
    if(x>4*q)x=4*q;
    uint64_t x2=x*x>>20,x3=x*x2>>20;
    return (int)((uint64_t)threshold*(120*q+60*x+12*x2+x3)/(120*x+2*x3));
}
static inline int rail_estimate_uv(int threshold,int high,int full,int rise){
    if(threshold<1000000||threshold>6000000||high<=threshold||high>12000000||
       full<1000||full>=1000000||rise<1000||rise>=1000000||
       rise*4<full*3||rise>2*full)return -1;
    uint32_t a=1u<<18,b=1u<<22;
    while(a+1<b){
        uint32_t x=(a+b)>>1;
        if(rail_curve_uv(threshold,x)>high)a=x;else b=x;
    }
    return rail_curve_uv(threshold,(uint64_t)rise*b/full);
}
#endif
