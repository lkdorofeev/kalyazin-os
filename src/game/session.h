/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MINECLONIA_SESSION_H
#define MINECLONIA_SESSION_H
#include "mine.h"
#include <sys/types.h>
typedef struct {Vec pos;int yaw,pitch,range,light,region,submerged;unsigned rev;int focal;uint32_t sky;} Camera;
typedef struct {
    int x,y,z;
    uint32_t seed,stamp;
    uint8_t generator,cover,light,biome,submerged;
} CaveLight;
typedef struct {
    Camera last;
    unsigned revision,cached,reused,disabled,layer;
    int mem,command,result,opened,async;
    int feed,bank;
    unsigned prepared_feed;
    /* Optional lazy 400-wide surface. Only active on an explicitly
     * requested, double-banked DMA page for an uncached camera. */
    const uint32_t *direct_source,*mirror;
    uint32_t missing[240];
    pid_t pid;
    int bx,by,bz,radius,subcell;
    uint32_t stamp;
    int blocked,overflow,prepared;
    unsigned rebuilds,cold,patched,sorted,full,kept,packed;
    int repack;
    int used,folded;
    int64_t load_us,mesh_us,render_us,present_us,wait_us;
    CaveLight cave;
    unsigned ramp_top,ramp_base;
    int ramp_span;
    unsigned borrowed; /* high-water mark in shared block elements */
} Session;
extern Session worker;
void need_skin(unsigned tile);
void fold_actors(Game *g);
int outfit_depth(const Game *g);
void outfit_finish(const Game *g,unsigned haze);
int session_open(int style);
int session_start(int fd0,int fd1,int bits,int stride,int size,int start);
void narrow_span(int y,unsigned mask);
void narrow_all(void);
#ifdef FEED_ROWS
void feed_reset(void);
void feed_record(unsigned bank,int y,unsigned need);
#endif
static inline void narrow_needed(int y,unsigned mask){
    if(worker.mirror&&(worker.missing[y]&mask))narrow_span(y,mask);
}
void session_close(void);
int session_prepare(Game *g);
int session_command(int op);
int session_render(Game *g);
void blend_windows(const unsigned *damage);
void reset_water_light(void);
int session_report(const char *path);
void session_drop(void);
#endif
