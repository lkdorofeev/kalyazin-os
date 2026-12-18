/* WM8505 DRM render interface. Layout mirrors the WMT GE UAPI.
 * The 2D engine can copy, fill and convert. Model a physical pair of
 * scanlines as one 1600-pixel row. A single rectangular copy does the
 * vertical nearest-neighbour step, without a filtering scaler. */
#include "ge.h"
#include <drm/drm_fourcc.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <string.h>
typedef struct {
    uint32_t type,rop,dst_handle,dst_pitch,dst_x,dst_y,width,height,color;
    uint32_t src_handle,src_pitch,src_x,src_y,dst_format,src_format;
} Op;
typedef struct {uint64_t ops;uint32_t count,flags,seq,pad;} Submit;
typedef struct {uint32_t seq,timeout;} Wait;
_Static_assert(sizeof(Op)==60&&sizeof(Submit)==24&&sizeof(Wait)==8,"WMT GE ABI");
#define SUBMIT DRM_IOWR(DRM_COMMAND_BASE,Submit)
#define WAIT_GE DRM_IOW(DRM_COMMAND_BASE+1,Wait)
static int call_ge(int fd,unsigned which,void *arg){
    int r;do r=ioctl(fd,which,arg);while(r<0&&errno==EINTR);
    return r;
}
int ge_supported(Wmt *w){
    char name[32]={0};
    struct drm_version v={.name=name,.name_len=sizeof name-1};
    return w->drm>=0&&!call_ge(w->drm,DRM_IOCTL_VERSION,&v)&&!strcmp(name,"wmt-drm");
}
static int submit(Wmt *w,int page,Op *op,int count,uint32_t *seq){
    *seq=0;
    if((unsigned)page>1||w->front==page||!op->height||op->dst_y>240||op->height>240-op->dst_y)return -1;
    const Page *b=&w->scan[page];
    if(b->pitch!=3200||b->size<3200*480||!b->handle)return -1;
    for(int i=0;i<count;i++){
        op[i].dst_handle=b->handle;op[i].dst_format=DRM_FORMAT_XRGB8888;
        op[i].dst_pitch=6400;
    }
    Submit s={.ops=(uintptr_t)op,.count=count};
    if(call_ge(w->drm,SUBMIT,&s)||!s.seq)return -1;
    *seq=s.seq;return 0;
}
int ge_wait(Wmt *w,uint32_t seq){
    Wait q={seq,120000};
    return seq?call_ge(w->drm,WAIT_GE,&q):-1;
}
int ge_repeat(Wmt *w,int page,int first,int rows,uint32_t *seq){
    if((unsigned)page>1)return -1;
    Op op={.type=2,.rop=0xcc,.dst_x=800,.dst_y=first,.width=800,.height=rows,
        .src_handle=w->scan[page].handle,.src_pitch=6400,.src_y=first,.src_format=DRM_FORMAT_XRGB8888};
    return submit(w,page,&op,1,seq);
}
int ge_convert(Wmt *w,int page,const Page *packed,int first,int rows,uint32_t *seq){
    return ge_from(w,page,packed,first,rows,0,seq);
}
int ge_from(Wmt *w,int page,const Page *packed,int first,int rows,int bank,uint32_t *seq){
    if((unsigned)bank>1||(unsigned)page>1||!packed->handle||packed->size<1600u*240*(bank+1)||
        packed->handle==w->scan[page].handle)return -1;
    Op ops[2];
    ops[0]=(Op){.type=3,.rop=0xcc,.dst_y=first,.width=800,.height=rows,
        .src_handle=packed->handle,.src_pitch=1600,.src_y=first+240*bank,.src_format=DRM_FORMAT_RGB565};
    ops[1]=ops[0];ops[1].dst_x=800;
    return submit(w,page,ops,2,seq);
}
/* Exact XRGB copies. Units are pairs of adjacent 800-pixel rows.
 * Submit the title and footer as one batch to the inactive page. */
int ge_strips(Wmt *w,int page,unsigned first,unsigned top,unsigned bottom,uint32_t *seq){
    const Page *from=&w->source;
    unsigned pairs=from->size/6400u;
    if((unsigned)page>1||!from->handle||from->handle==w->scan[page].handle||
       top>240||bottom>240-top||(!top&&!bottom)||first>pairs||top+bottom>pairs-first)return -1;
    Op ops[2],copy={.type=2,.rop=0xcc,.width=1600,.src_handle=from->handle,
        .src_pitch=6400,.src_format=DRM_FORMAT_XRGB8888,.src_y=first};
    int n=0;
    if(top){
        copy.height=top;ops[n++]=copy;
    }
    if(bottom){
        copy.src_y=first+top;copy.dst_y=240-bottom;copy.height=bottom;
        ops[n++]=copy;
    }
    return submit(w,page,ops,n,seq);
}
int ge_sky(Wmt *w,int page,int lines,uint32_t rgb,uint32_t *seq){
    Op op={.type=1,.rop=0xf0,.width=1600,.height=lines,.color=rgb};
    return submit(w,page,&op,1,seq);
}
