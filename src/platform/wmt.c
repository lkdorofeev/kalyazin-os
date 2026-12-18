/* No window system or graphics library. Use the original driver's published
 * fbdev, kernel mode setting, dma-buf and memory-to-memory V4L2 interfaces. */
#include "wmt.h"
#include <drm/drm_fourcc.h>
#include <linux/videodev2.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
static int call(int fd,unsigned long request,void *p){
    int v;do v=ioctl(fd,request,p);while(v<0&&errno==EINTR);return v;
}
static int fault(Wmt *w,const char *label){
    if(w->log)perror(label);
    w->errors++;return -1;
}
static int get_crtc(Wmt *w){
    uint32_t ids[8]={0},cs[8]={0};
    struct drm_mode_card_res res={.crtc_id_ptr=(uintptr_t)ids,.count_crtcs=8,
        .connector_id_ptr=(uintptr_t)cs,.count_connectors=8};
    if(call(w->drm,DRM_IOCTL_MODE_GETRESOURCES,&res)||res.count_crtcs!=1||res.count_connectors!=1)return fault(w,"DRM resources");
    w->connector=cs[0];w->crtc=w->saved.crtc_id=ids[0];
    if(call(w->drm,DRM_IOCTL_MODE_GETCRTC,&w->saved))return fault(w,"get CRTC");
    w->old_fb=w->saved.fb_id;
    if(!w->saved.mode_valid||!w->old_fb||w->saved.mode.hdisplay!=800||w->saved.mode.vdisplay!=480)return -1;
    if(w->log)printf("CRTC %u connector %u stock FB %u %u x %u clock=%u kHz total=%u x %u\n",
        w->crtc,w->connector,w->old_fb,w->saved.mode.hdisplay,w->saved.mode.vdisplay,w->saved.mode.clock,
        w->saved.mode.htotal,w->saved.mode.vtotal);
    return 0;
}
int wmt_init(Wmt *w,int fb,int test){
    memset(w,0,sizeof *w);w->drm=w->scl=-1;w->front=-1;w->fb=fb;w->log=test;
    w->source.dma=w->scan[0].dma=w->scan[1].dma=-1;
    if(fb>=0){
        struct fb_fix_screeninfo f;
        if(call(fb,FBIOGET_FSCREENINFO,&f)||call(fb,FBIOGET_VSCREENINFO,&w->v))return fault(w,"fbdev");
        struct fb_var_screeninfo q=w->v;
        q.yres_virtual=2*q.yres;q.yoffset=0;q.activate=FB_ACTIVATE_TEST;
        int result=call(fb,FBIOPUT_VSCREENINFO,&q),e=errno;
        if(test)printf("FBIOGET %ux%u virtual=%ux%u bits=%u stride=%u bytes=%u ypan=%u. TEST yvirt=960 returned %d (%s), got %u\n",
            w->v.xres,w->v.yres,w->v.xres_virtual,w->v.yres_virtual,w->v.bits_per_pixel,f.line_length,f.smem_len,
            f.ypanstep,result,result?strerror(e):"ok",q.yres_virtual);
        if(!result&&q.yres_virtual>=960&&f.ypanstep&&f.smem_len>=960u*f.line_length&&
                q.bits_per_pixel==w->v.bits_per_pixel&&q.xres==800&&q.yres==480&&!w->v.yoffset){
            q.activate=FB_ACTIVATE_NOW;
            if(!call(fb,FBIOPUT_VSCREENINFO,&q))w->pan=1;
        }
        if(test){
            struct fb_var_screeninfo noop=w->v;
            int r=call(fb,FBIOPAN_DISPLAY,&noop);
            printf("FBIOPAN_DISPLAY current page=%d; second page usable=%d\n",r,w->pan);
        }
    }
    w->drm=open("/dev/dri/card0",O_RDWR|O_CLOEXEC);
    if(w->drm<0)return fault(w,"DRM device");
    return get_crtc(w);
}
int wmt_pan(Wmt *w,int idx){
    if(!w->pan||(unsigned)idx>1)return -1;
    struct fb_var_screeninfo q=w->v;q.yres_virtual=960;q.yoffset=480*idx;q.activate=FB_ACTIVATE_VBL;
    if(call(w->fb,FBIOPAN_DISPLAY,&q))return fault(w,"fb pan");
    w->front=idx;w->flips++;return 0;
}
static int make_page(Wmt *w,Page *b,unsigned width,unsigned height,int scanout){
    struct drm_mode_create_dumb c={.width=width,.height=height,.bpp=32};
    if(call(w->drm,DRM_IOCTL_MODE_CREATE_DUMB,&c))return fault(w,"create dumb");
    b->handle=c.handle;b->size=c.size;b->pitch=c.pitch;
    if(c.pitch<width*4||c.size>8u<<20||c.size<c.pitch*height)return -1;
    if(scanout){
        struct drm_mode_fb_cmd2 f={.width=width,.height=height,.pixel_format=DRM_FORMAT_XRGB8888};
        f.handles[0]=b->handle;f.pitches[0]=b->pitch;
        if(call(w->drm,DRM_IOCTL_MODE_ADDFB2,&f))return fault(w,"DRM add fb");
        b->fb=f.fb_id;
    }
    struct drm_mode_map_dumb map={.handle=b->handle};
    if(call(w->drm,DRM_IOCTL_MODE_MAP_DUMB,&map))return fault(w,"map dumb");
    b->ptr=mmap(NULL,b->size,PROT_READ|PROT_WRITE,MAP_SHARED,w->drm,map.offset);
    if(b->ptr==MAP_FAILED)return fault(w,"mmap dumb");
    struct drm_prime_handle ph={.handle=b->handle,.flags=DRM_CLOEXEC|DRM_RDWR,.fd=-1};
    if(!call(w->drm,DRM_IOCTL_PRIME_HANDLE_TO_FD,&ph))b->dma=ph.fd;
    else if(w->log)perror("export to DMA-BUF");
    if(w->log)printf("page %ux%u: stride=%u size=%u handle=%u fb=%u dma=%d\n",width,height,b->pitch,b->size,b->handle,b->fb,b->dma);
    return 0;
}
int wmt_pages(Wmt *w){
    if(!w->crtc||!w->old_fb)return -1;
    return make_page(w,w->scan,800,480,1)||make_page(w,w->scan+1,800,480,1)?-1:0;
}
static int configure(Wmt *w,unsigned type,unsigned x,unsigned y){
    struct v4l2_format f={.type=type};
    f.fmt.pix=(struct v4l2_pix_format){.width=x,.height=y,.pixelformat=DRM_FORMAT_XRGB8888,.field=V4L2_FIELD_NONE};
    if(call(w->scl,VIDIOC_S_FMT,&f))return fault(w,"scaler format");
    if(w->log)printf("SCL %u: %ux%u pitch=%u size=%u\n",type,f.fmt.pix.width,f.fmt.pix.height,
        f.fmt.pix.bytesperline,f.fmt.pix.sizeimage);
    if(f.fmt.pix.pixelformat!=DRM_FORMAT_XRGB8888||f.fmt.pix.width!=x||f.fmt.pix.height!=y||f.fmt.pix.bytesperline!=4*x)return -1;
    struct v4l2_requestbuffers r={.count=2,.type=type,.memory=V4L2_MEMORY_DMABUF};
    if(call(w->scl,VIDIOC_REQBUFS,&r))return fault(w,"scaler DMA-BUF");
    return r.count>=1?0:-1;
}
int wmt_pair(Wmt *w){
    if(!w->source.handle&&make_page(w,&w->source,400,480,0))return -1;
    return wmt_feed(w)||w->source.size<768000||w->source.dma<0?-1:0;
}
int wmt_feed(Wmt *w){
    if(!w->source.handle&&make_page(w,&w->source,400,240,0))return -1;
    return w->source.ptr&&w->source.ptr!=MAP_FAILED&&w->source.pitch==1600?0:-1;
}
int wmt_scaler(Wmt *w){
    if(w->scan[0].dma<0||w->scan[1].dma<0||w->scan[0].pitch!=3200||w->scan[1].pitch!=3200)return -1;
    w->scl=open("/dev/video0",O_RDWR|O_NONBLOCK|O_CLOEXEC);
    if(w->scl<0)return fault(w,"scaler open");
    struct v4l2_capability c={0};
    if(call(w->scl,VIDIOC_QUERYCAP,&c)||!strstr((char*)c.driver,"wmt"))return -1;
    if(wmt_feed(w)||w->source.dma<0)return -1;
    if(configure(w,V4L2_BUF_TYPE_VIDEO_OUTPUT,400,240)||configure(w,V4L2_BUF_TYPE_VIDEO_CAPTURE,800,480))return -1;
    w->hw=1;return 0;
}
static int queue(Wmt *w,int type,Page *b){
    struct v4l2_buffer q={.type=type,.memory=V4L2_MEMORY_DMABUF,.index=0,
        .field=V4L2_FIELD_NONE,.length=b->size,.bytesused=type==V4L2_BUF_TYPE_VIDEO_OUTPUT?1600*240:0};
    q.m.fd=b->dma;
    return call(w->scl,VIDIOC_QBUF,&q)?fault(w,"scaler enqueue"):0;
}
int wmt_scale_start(Wmt *w,int idx){
    if(!w->hw||(unsigned)idx>1||w->phase||w->front==idx)return -1;
    if(queue(w,V4L2_BUF_TYPE_VIDEO_OUTPUT,&w->source)||queue(w,V4L2_BUF_TYPE_VIDEO_CAPTURE,w->scan+idx))return -1;
    if(w->hw==1){
        int type=V4L2_BUF_TYPE_VIDEO_OUTPUT;
        if(call(w->scl,VIDIOC_STREAMON,&type))return fault(w,"scaler output");
        type=V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if(call(w->scl,VIDIOC_STREAMON,&type))return fault(w,"scaler capture");
        w->hw=2;
    }
    w->phase=1;return 0;
}
int wmt_scale_wait(Wmt *w){
    if(!w->phase)return -1;
    struct pollfd p={.fd=w->scl,.events=POLLIN};
    if(poll(&p,1,400)!=1||!(p.revents&POLLIN))return fault(w,"scaler poll");
    for(int i=0;i<2;i++){
        struct v4l2_buffer q={.type=i?V4L2_BUF_TYPE_VIDEO_OUTPUT:V4L2_BUF_TYPE_VIDEO_CAPTURE,.memory=V4L2_MEMORY_DMABUF};
        if(call(w->scl,VIDIOC_DQBUF,&q)||q.flags&V4L2_BUF_FLAG_ERROR)return fault(w,"scaler dequeue");
    }
    w->phase=0;return 0;
}
static int flip_to(Wmt *w,uint32_t id){
    if(w->inflight&&wmt_wait(w))return -1;
    struct drm_mode_crtc_page_flip f={.crtc_id=w->crtc,.fb_id=id,
        .flags=DRM_MODE_PAGE_FLIP_EVENT,.user_data=0x56464c50};
    if(call(w->drm,DRM_IOCTL_MODE_PAGE_FLIP,&f))return fault(w,"DRM page flip");
    w->inflight=1;return 0;
}
int wmt_flip(Wmt *w,int idx){
    if((unsigned)idx>1||!w->scan[idx].fb||w->phase||idx==w->front)return -1;
    if(flip_to(w,w->scan[idx].fb))return -1;
    w->front=idx;w->active=1;return 0;
}
int wmt_wait(Wmt *w){
    if(!w->inflight)return 0;
    struct pollfd p={.fd=w->drm,.events=POLLIN};
    struct drm_event_vblank ev;
    if(poll(&p,1,400)!=1||read(w->drm,&ev,sizeof ev)!=sizeof ev||
       ev.base.type!=DRM_EVENT_FLIP_COMPLETE||ev.user_data!=0x56464c50)return fault(w,"DRM vblank");
    w->seq=ev.sequence;w->flips++;w->inflight=0;
    w->when=(int64_t)ev.tv_sec*1000000+ev.tv_usec;
    return 0;
}
static void release_page(Wmt *w,Page *b){
    if(b->dma>=0)close(b->dma);
    if(b->ptr&&b->ptr!=MAP_FAILED)munmap(b->ptr,b->size);
    if(b->fb)call(w->drm,DRM_IOCTL_MODE_RMFB,&b->fb);
    if(b->handle){
        struct drm_mode_destroy_dumb d={.handle=b->handle};
        call(w->drm,DRM_IOCTL_MODE_DESTROY_DUMB,&d);
    }
    *b=(Page){.dma=-1};
}
/* Opt in to a third scanout page. A missing allocation never prevents
 * playback on the ordinary two pages. Callers retain the extra page
 * until the original desktop has been restored by wmt_close_extra. */
int wmt_spare(Wmt *w,Page *b){
    *b=(Page){.dma=-1};
    if(!w->crtc||!w->old_fb)return -1;
    if(make_page(w,b,800,480,1)||b->pitch!=3200||b->dma<0){
        release_page(w,b);
        return -1;
    }
    return 0;
}
void wmt_close_extra(Wmt *w,Page *spare){
    if(w->scl>=0){
        int type=V4L2_BUF_TYPE_VIDEO_CAPTURE;call(w->scl,VIDIOC_STREAMOFF,&type);
        type=V4L2_BUF_TYPE_VIDEO_OUTPUT;call(w->scl,VIDIOC_STREAMOFF,&type);
        close(w->scl);w->scl=-1;
    }
    if(w->active&&w->old_fb){
        if(flip_to(w,w->old_fb)||wmt_wait(w)){
            w->saved.set_connectors_ptr=(uintptr_t)&w->connector;
            w->saved.count_connectors=1;
            if(call(w->drm,DRM_IOCTL_MODE_SETCRTC,&w->saved))fault(w,"restore stock FB");
        }
        w->active=0;
    }
    if(w->pan&&w->fb>=0){
        call(w->fb,FBIOPAN_DISPLAY,&w->v);call(w->fb,FBIOPUT_VSCREENINFO,&w->v);
        w->pan=0;
    }
    for(int i=0;i<2;i++)release_page(w,w->scan+i);
    release_page(w,&w->source);
    if(spare)release_page(w,spare);
    if(w->drm>=0)close(w->drm);
    w->drm=-1;
}
void wmt_close(Wmt *w){wmt_close_extra(w,NULL);}
