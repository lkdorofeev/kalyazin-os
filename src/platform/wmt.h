#ifndef WM8505_VIDEO_H
#define WM8505_VIDEO_H
#include "panel.h"
#include <linux/fb.h>
#include <drm/drm.h>
typedef struct {
    uint32_t handle,fb,pitch,size;
    int dma;
    uint32_t *ptr;
} Page;
typedef struct {
    int drm,scl,fb,active,front,inflight,flips,errors,pan,log;
    uint32_t crtc,connector,old_fb,seq;
    struct drm_mode_crtc saved;
    struct fb_var_screeninfo v;
    Page scan[2],source;
    int hw,sw,phase;
    int64_t when;
} Wmt;
int wmt_init(Wmt *w,int fb,int test);
int wmt_pages(Wmt *w);
int wmt_feed(Wmt *w);
int wmt_pair(Wmt *w);
int wmt_scaler(Wmt *w);
int wmt_scale_start(Wmt *w,int idx);
int wmt_scale_wait(Wmt *w);
int wmt_flip(Wmt *w,int idx);
int wmt_wait(Wmt *w);
int wmt_pan(Wmt *w,int idx);
int wmt_spare(Wmt *w,Page *extra);
void wmt_close_extra(Wmt *w,Page *extra);
void wmt_close(Wmt *w);
#endif
