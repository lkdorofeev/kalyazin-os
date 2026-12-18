/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SB_FOG_DEPTH_H
#define SB_FOG_DEPTH_H
/* Index by a Q16.16 inverse depth, not linear camera distance.
 * Identical integer results at the extremes give a candidate constant
 * bin. tests/fog_depth.c exhaustively checks all interior points against
 * the actual two Newton rounds. Keep mixed cases on the original path. */
#ifndef FOG_BIN
#define FOG_BIN 12
#endif
#if FOG_BIN < 10 || FOG_BIN > 14
#error "only exhaustively verified bin widths"
#endif
enum { FOG_KEYS=1<<(21-FOG_BIN) };
static inline void fill_fog_depth(uint8_t *out){
    for(int i=0;i<FOG_KEYS;i++){
        int left=i<<FOG_BIN,right=((i+1)<<FOG_BIN)-1;
        int v=i>=32?(FOCAL*recip(left))>>16:0;
        out[i]=v>0&&v<256&&v==((FOCAL*recip(right))>>16)?v:0;
    }
}
#endif
