/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SECTION_METRICS_H
#define SECTION_METRICS_H
#include <stdint.h>
#include "panel.h"
/* Costs are nested. Stream includes refresh, refresh includes fill,
 * edit includes dirty region, region includes masks + greedy. Timings
 * include the cost of the clock reads, only for this diagnostic. */
enum { SC_FIRST,SC_FULL,SC_ROWS,SC_REVISE,SC_UNDO,SC_GREEDY,SC_FILL,
       SC_LAYOUT,SC_DIRTY,SC_REFRESH,SC_SESSION,SC_CANCEL,SC_LEN };
typedef struct {int64_t total;unsigned count,units;} Measure;
extern Measure sc[SC_LEN];
static inline void sc_done(int k,int64_t start,unsigned units){
    sc[k].total+=ns()-start;
    ++sc[k].count;
    sc[k].units+=units;
}
#endif
