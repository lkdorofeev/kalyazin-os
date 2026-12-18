/* Fixed-point app transitions for the desktop and external clients.
 * Opening scales the real scene straight into each expanding rectangle. */
#ifndef SB_ARRIVAL_H
#define SB_ARRIVAL_H
#include "panel.h"
#include <stdlib.h>
static inline int32_t arrival_progress(int elapsed,int duration){
    int32_t t=(bound(elapsed,0,duration)*65536)/duration;
    int32_t t2=(int32_t)(((int64_t)t*t+32768)>>16);
    return (int32_t)(((int64_t)t2*(196608-2*t)+32768)>>16);
}
static inline Rect arrival_rect(Rect box,int x,int y,int32_t t){
    int w=bound(48,1,box.w),h=bound(30,1,box.h);
    int a=bound(x-w/2,box.x,box.x+box.w-w);
    int b=bound(y-h/2,box.y,box.y+box.h-h);
    int k=65536-t;
    int left=((a-box.x)*k+32768)>>16;
    int top=((b-box.y)*k+32768)>>16;
    int right=((box.x+box.w-a-w)*k+32768)>>16;
    int bottom=((box.y+box.h-b-h)*k+32768)>>16;
    return (Rect){box.x+left,box.y+top,box.w-left-right,box.h-top-bottom};
}
static inline void arrival_strips(Panel *p,const Pixel *src,Rect big,Rect hole){
    if(hole.w<=0||hole.h<=0){panel_rect(p,src,big);return;}
    int r=hole.x+hole.w,b=hole.y+hole.h;
    panel_rect(p,src,(Rect){big.x,big.y,big.w,hole.y-big.y});
    panel_rect(p,src,(Rect){big.x,hole.y,hole.x-big.x,hole.h});
    panel_rect(p,src,(Rect){r,hole.y,big.x+big.w-r,hole.h});
    panel_rect(p,src,(Rect){big.x,b,big.w,big.y+big.h-b});
}
/* A client has drawn its first complete frame. Its desktop remains visible
 * on the same VT. Stop immediately on any input and let the normal present
 * path publish the final frame. No event is consumed here. */
static inline void arrival_app(Panel *p,const Pixel *pixels,Seat *seat,int enable){
    if(!seat||seat->entered||p->simulated)return;
    seat->entered=1;
    const char *origin=enable?getenv("SMART_LAUNCH_ORIGIN"):NULL;
    if(!origin||!*origin)return;
    char *end=NULL;
    long v=strtol(origin,&end,10);
    if(*end||v<0||v>=WIDTH*HEIGHT)return;
    int x=(int)v%WIDTH,y=(int)v/WIDTH;
    Rect full={0,0,WIDTH,HEIGHT};
    int64_t first=ns();
    /* The application has finished its first paint. Keep the brief
     * expansion inside three refresh periods. Input ends the wait and
     * the client immediately publishes the full, actionable frame. */
    for(int i=0;i<3;i++){
        if(poll(seat->fds,seat->num,0)!=0)break;
        int elapsed=(int)((ns()-first)/1000000);
        if(elapsed>=47)break;
        Rect r=arrival_rect(full,x,y,arrival_progress(elapsed+15,65));
        panel_zoom(p,pixels,WIDTH,WIDTH,HEIGHT,r);
        int64_t next=first+(i+1)*16666667LL;
        int64_t left=next-ns();
        if(left>0&&poll(seat->fds,seat->num,(int)((left+999999)/1000000))!=0)break;
    }
}
#endif
