/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MINECLONIA_DISPLAY_H
#define MINECLONIA_DISPLAY_H
#include "hud.h"
#include "wmt.h"
typedef struct {
    Panel panel;
    Wmt w;
    int flip,hw,sim,failed;
    int64_t blocked_ns;
    int flips,skipped;
    uint32_t sequence,ge_seq;
    int dma,band,jobs,sparse,paired;
    uint32_t seen,layer[2],dirty[2][240];
    int64_t dma_wait_ns,dma_queue_ns;
} Display;
int open_display(Display *d,int bits,int diagnostics);
int park_display(Display *d);
int resume_display(Display *d);
int present(Display *d);
int wait_present(Display *d);
int verify_page(Display *,int frame);
int capture(Display *d,const char *path);
void close_display(Display *d);
int field_test(int scenario,int count,const char *dir);
#ifdef GENERATED_JOURNEY
int run_generated_journey(void);
#endif
int replay(int bits,int n,int selection,int live,const char *output);
#endif
