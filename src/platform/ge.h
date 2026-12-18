#ifndef SMARTBOOK_GE_H
#define SMARTBOOK_GE_H
#include "wmt.h"
/* Only buffers allocated by this DRM file can be addressed. Never pass a
 * physical address to the device, or submit a write to the active page. */
int ge_supported(Wmt *);
int ge_repeat(Wmt *,int page,int first,int rows,uint32_t *seq);
int ge_from(Wmt *,int,const Page *,int,int,int,uint32_t *);
int ge_convert(Wmt *,int page,const Page *packed,int first,int rows,uint32_t *seq);
int ge_sky(Wmt *,int page,int lines,uint32_t rgb,uint32_t *seq);
int ge_wait(Wmt *,uint32_t seq);
int ge_strips(Wmt *w,int page,unsigned first,unsigned top,unsigned bottom,uint32_t *seq);
void sb_wide32(const uint16_t *,uint32_t *,int);
/* Count is a positive multiple of 16 source pixels. */
void sb_wide16(const uint16_t *,uint16_t *,int);
/* Each dirty bit names 16 source pixels. Both pointers start at x=0. */
void sb_wide_tiles(const uint16_t *,uint16_t *,const uint32_t *,int rows);
#endif
