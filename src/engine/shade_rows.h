/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SB_SHADE_ROWS_H
#define SB_SHADE_ROWS_H
/* 512 aligned packed rows in the shared diagnostic area. A zero word
 * requests original arithmetic. High bit means valid, even in darkness.
 * SHADE_ROWS keeps the original controller usable. SHADE_STEP uses a
 * matching pair with one pointer between the shade and UV tables. */
#if defined(FOG_BIN) || defined(FOG_SPANS) || (defined(LEAF_GATE) && !defined(GATE_ROOM)) || defined(RECIP_RUN) || defined(WALL_TRIAL)
#error Shared shades need the unused fog area and regular raster path
#endif
typedef struct {
    uint32_t packed[512];
#ifdef SHADE_STEP
    uint16_t step[401];
#endif
    uint32_t ticket;
    uint8_t dist[513];
} ShadeRows;
_Static_assert(sizeof(ShadeRows)<=sizeof(((Shared*)0)->fog_index)&&FOCAL==214,"shared shades");
static inline ShadeRows *shade_rows(Shared *s){return (ShadeRows*)(void*)s->fog_index;}
static inline uint32_t shade_ticket(const Shared *s){
    return 0x80000000u+((unsigned)s->range<<8)+(unsigned)s->light;
}
#ifdef SHADE_CONTROLLER
/* The normalized two-round reciprocal used by recip_pos. Fold the
 * endpoints once when the controller first loads this map. Monotonicity
 * of the final integer distance, including every bin interior, is checked
 * exhaustively by the host test. We never assume the reciprocal itself
 * is monotonic. */
static unsigned shade_distance(unsigned x,unsigned focal){
    static const uint16_t seeds[]={
#include "seeds.inc"
    };
    unsigned k=__builtin_clz(x),m=(x<<k)>>15,r=seeds[(m>>10)&63];
    r=times(r,131072-times(m,r));
    r=times(r,131072-times(m,r));
    return (focal*(r>>(15-k)))>>16;
}
#ifdef SHADE_STEP
_Static_assert(offsetof(ShadeRows,step)==2048,"wall anchor");
static void shade_init(Shared *s){
#ifdef PHASE_TABLE
    static const uint32_t affine[]={
#include "phase.inc"
    };
    _Static_assert(sizeof affine==sizeof s->phase,"complete affine table");
    for(unsigned k=0;k<1024;k++)s->phase[k]=affine[k];
#endif
    ShadeRows *p=shade_rows(s);
    for(int i=0;i<512;i++)p->packed[i]=0;
    for(int i=32;i<=512;i++)p->dist[i]=shade_distance(i<<13,s->focal?s->focal:FOCAL);
    p->step[0]=p->step[1]=0; /* Bin zero selects exact arithmetic. */
    for(int n=1;n<400;n++)p->step[n+1]=(uint16_t)inv_z(&s->inv,n);
    p->ticket=0;
}
#endif
static void shade_prepare(Shared *s){
    ShadeRows *p=shade_rows(s);
    uint32_t ticket=shade_ticket(s);
    if(p->ticket==ticket)return;
    if(s->range<16||s->range>46||(unsigned)s->light>15){
#ifdef SHADE_STEP
        if(p->ticket)for(int i=32;i<512;i++)p->packed[512-i]=0;
#endif
        p->ticket=0;return;
    }
#ifndef SHADE_STEP
    if(!p->ticket){
        for(int i=0;i<32;i++)p->packed[i]=0;
        for(int i=32;i<=512;i++)p->dist[i]=shade_distance(i<<13,s->focal?s->focal:FOCAL);
    }
#endif
    uint32_t levels[54];
    int base=6-(((15-s->light)*86)>>8),bias=s->range-13;
    for(int d=0;d<54;d++){
        int fog=d>bias?((d-bias)*3)>>2:0;
        unsigned word=0x80000000u;
        for(int k=0;k<5;k++){
            int level=(k==4?6:base-k)+fog;
#if defined(LENS_FRAME) && defined(START_TABLES)
            if((s->detail&1)&&k<4&&level>base)level+=6-base;
#endif
            word|=(unsigned)limit(level,0,15)<<(4*k);
        }
        levels[d]=word;
    }
    int near=(s->focal?s->focal:FOCAL)*(inv_z(&s->inv,s->range-12)+4);
    for(int i=32;i<512;i++){
        uint32_t a=levels[(i<<13)>near?0:p->dist[i]];
        uint32_t b=levels[((i+1)<<13)>near?0:p->dist[i+1]];
#ifdef SHADE_STEP
        p->packed[512-i]=a==b?a:0;
#else
        p->packed[i]=a==b?a:0;
#endif
    }
    p->ticket=ticket;
}
#endif
#endif
