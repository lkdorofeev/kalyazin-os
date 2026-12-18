#include "panel.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/fb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

int64_t ns(void){
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (int64_t)t.tv_sec*1000000000LL+t.tv_nsec;
}
void wait_until(int64_t target){
    struct timespec t={.tv_sec=target/1000000000,.tv_nsec=target%1000000000};
    clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&t,NULL);
}
int read_line(const char *path,char *s,size_t cap){
    if(cap<2)return -1;
    s[0]=0;
    int fd=open(path,O_RDONLY|O_CLOEXEC);
    if(fd<0)return -1;
    ssize_t r=read(fd,s,cap-1);close(fd);
    if(r<=0)return -1;
    s[r]=0;s[strcspn(s,"\r\n")]=0;return 0;
}
int number(const char *path,int missing){
    char b[40],*end;
    if(read_line(path,b,sizeof b))return missing;
    long t=strtol(b,&end,10);
    return end==b||t>INT_MAX||t<INT_MIN?missing:(int)t;
}
int write_number(const char *path,int value){
    char b[32];int len=snprintf(b,sizeof b,"%d\n",value);
    int fd=open(path,O_WRONLY|O_CLOEXEC);
    if(fd<0)return -1;
    int ok=write(fd,b,len)==len;close(fd);return ok?0:-1;
}
int dump_bytes(const char *path,const void *p,size_t n){
    int fd=open(path,O_WRONLY|O_CLOEXEC|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);
    if(fd<0)return -1;
    const uint8_t *s=p;
    while(n){
        ssize_t w=write(fd,s,n);
        if(w<0&&errno==EINTR)continue;
        if(w<=0){close(fd);return -1;}
        n-=w;s+=w;
    }
    return close(fd);
}
int dump_panel(Panel *d,const char *path){
    if(d->pitch!=WIDTH*d->bpp/8)return -1;
    return dump_bytes(path,d->base,(size_t)d->pitch*HEIGHT);
}
/* One immutable 256 KiB RGB565 expansion table for the desktop and its
 * editors. Only the descriptor to a sealed anonymous file crosses exec.
 * Each panel still has its own validated geometry and framebuffer mapping.
 * No reliance on a writable filename, persistent file, or daemon. */
#define LUT_ENV "SMART_COLOR_FD"
enum { LUT_BYTES=65536*sizeof(uint32_t) };
static uint32_t *shared_colors;
static int color_fd=-1;
#if defined(__linux__) && defined(MFD_ALLOW_SEALING) && defined(F_ADD_SEALS)
#define COLOR_SEALS (F_SEAL_SHRINK|F_SEAL_GROW|F_SEAL_WRITE|F_SEAL_SEAL)
static uint32_t *map_colors(int fd){
    int seals;
    struct stat sb;
    if(fd<3||fstat(fd,&sb)||!S_ISREG(sb.st_mode)||sb.st_uid!=getuid()||
       sb.st_nlink||sb.st_size!=LUT_BYTES||(seals=fcntl(fd,F_GET_SEALS))<0||
       (seals&COLOR_SEALS)!=COLOR_SEALS)return NULL;
    uint32_t *p=mmap(NULL,LUT_BYTES,PROT_READ,MAP_SHARED,fd,0);
    return p==MAP_FAILED?NULL:p;
}
void panel_share(Panel *d){
    unsetenv(LUT_ENV);
    if(d->bpp!=32||d->simulated||!d->expand||shared_colors)return;
    int fd=memfd_create("smartbook-rgb",MFD_CLOEXEC|MFD_ALLOW_SEALING);
    if(fd<0)return;
    uint32_t *p=NULL;
    if(fd>=3&&write(fd,d->expand,LUT_BYTES)==LUT_BYTES&&
       !fcntl(fd,F_ADD_SEALS,COLOR_SEALS))p=map_colors(fd);
    if(!p){close(fd);return;}
    free(d->expand);d->expand=shared_colors=p;color_fd=fd;
}
void panel_offer(void){
    /* Called in the shell's child immediately before exec. */
    if(color_fd<3)return;
    char b[24];
    snprintf(b,sizeof b,"%d",color_fd);
    if(!setenv(LUT_ENV,b,1)&&fcntl(color_fd,F_SETFD,0))unsetenv(LUT_ENV);
}
static uint32_t *client_colors(void){
    if(shared_colors)return shared_colors;
    const char *s=getenv(LUT_ENV);
    if(!s||!*s)return NULL;
    char *end;
    long fd=strtol(s,&end,10);
    if(*end||fd<3||fd>INT_MAX)return NULL;
    unsetenv(LUT_ENV);
    uint32_t *p=map_colors((int)fd);
    if(!p)return NULL;
    close((int)fd);shared_colors=p;return p;
}
#else
void panel_share(Panel *d){(void)d;}
void panel_offer(void){}
static uint32_t *client_colors(void){return NULL;}
#endif
void panel_unshare(void){
    if(color_fd>=0)close(color_fd);
    color_fd=-1;
    if(shared_colors)munmap(shared_colors,LUT_BYTES);
    shared_colors=NULL;
}
void panel_close(Panel *d){
    if(d->map && d->map!=MAP_FAILED){
        if(d->simulated)free(d->map);else munmap(d->map,d->memlen);
    }
    if(d->fd>=0)close(d->fd);
    if(d->expand!=shared_colors)free(d->expand);
    memset(d,0,sizeof *d);d->fd=-1;
}
int panel_color_file(char *name,size_t capacity,const char *home){
    if(!home||home[0]!='/')return -1;
    int n=snprintf(name,capacity,"%s/.smart-colors",home);
    return n<0||(size_t)n>=capacity?-1:0;
}
static int load_colors(void){
    char path[PATH_MAX],bytes[9];struct stat st;
    if(panel_color_file(path,sizeof path,getenv("HOME")))return 0;
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return 0;
    ssize_t n=-1;
    if(!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_uid==geteuid()&&st.st_size==8)
        do{n=read(fd,bytes,sizeof bytes);}while(n<0&&errno==EINTR);
    close(fd);
    return n==8&&!memcmp(bytes,"stable6\n",8);
}
int panel_steady(const Panel *d){
    return d->bpp==32&&d->expand&&d->expand[65535]==0xfffcfcfcu;
}
int panel_colors(Panel *d,int steady){
    if(d->bpp!=32)return -1;
    if(d->expand&&panel_steady(d)==!!steady)return 0;
    /* Never write a shared mapping. Reserve the replacement before
     * releasing the previous, sealed table. Parked readers stay valid. */
    uint32_t *fresh=malloc(LUT_BYTES);
    if(!fresh)return -1;
    int owner=color_fd>=0;
    if(d->expand&&d->expand==shared_colors)panel_unshare();
    else free(d->expand);
    d->expand=fresh;
    /* The bottom five bits advance in groups of four, with
     * exact blue values 33*group + 8*index. Keep the grouped stores
     * and avoid rebuilding red and green 32 times for every row. */
    uint32_t *to=d->expand;
    for(unsigned n=0;n<2048;n++){
        unsigned r=n>>6,g=n&63;
        uint32_t c=0xff000000u|((r<<3|r>>2)<<16)|((g<<2|g>>4)<<8);
        for(int i=0;i<4;i++,c+=66,to+=8){
            to[0]=c;to[1]=c+8;to[2]=c+16;to[3]=c+24;
            to[4]=c+33;to[5]=c+41;to[6]=c+49;to[7]=c+57;
        }
    }
    /* Avoid LSB interpolation on controllers driven by 6-bit steps.
     * This cannot disable a panel's own inversion or internal dithering.
     * Top six bits of every component and all 65536 colours survive.
     * The hot blitter is unchanged. */
    if(steady)for(unsigned i=0;i<65536;i++)fresh[i]&=0xfffcfcfcu;
    if(owner)panel_share(d);
    return 0;
}
int panel_open(Panel *d,int simulated_bits){
    memset(d,0,sizeof *d);d->fd=-1;
    if(simulated_bits){
        if(simulated_bits!=16&&simulated_bits!=32)return -1;
        d->pitch=WIDTH*simulated_bits/8;
        d->bpp=simulated_bits;d->simulated=true;
        d->memlen=HEIGHT*d->pitch;
        d->map=d->base=calloc(1,(size_t)d->memlen);
        if(!d->map)return -1;
    }else{
        struct fb_var_screeninfo v={0};struct fb_fix_screeninfo f={0};
        d->fd=open("/dev/fb0",O_RDWR|O_CLOEXEC);
        if(d->fd<0||ioctl(d->fd,FBIOGET_FSCREENINFO,&f)||ioctl(d->fd,FBIOGET_VSCREENINFO,&v))goto fail;
        d->bpp=(int)v.bits_per_pixel;
        unsigned bytes=v.bits_per_pixel/8;
        if(v.xres!=WIDTH||v.yres!=HEIGHT||f.type!=FB_TYPE_PACKED_PIXELS||
           f.visual!=FB_VISUAL_TRUECOLOR||v.blue.offset||v.red.msb_right||v.green.msb_right||v.blue.msb_right||
           !( (d->bpp==16&&v.red.offset==11&&v.green.offset==5&&v.green.length==6&&v.red.length==5&&v.blue.length==5) ||
              (d->bpp==32&&v.red.offset==16&&v.green.offset==8&&v.red.length==8&&v.green.length==8&&v.blue.length==8) )||
           f.line_length>(1u<<20)||f.line_length<((uint64_t)v.xoffset+WIDTH)*bytes||
           (f.line_length&3)||v.xoffset%2||
           ((uint64_t)v.yoffset+HEIGHT)*f.line_length>f.smem_len||f.smem_len>INT_MAX){
            errno=ENOTSUP;goto fail;
        }
        d->pitch=(int)f.line_length;d->memlen=(int)f.smem_len;
        d->map=mmap(NULL,f.smem_len,PROT_READ|PROT_WRITE,MAP_SHARED,d->fd,0);
        if(d->map==MAP_FAILED)goto fail;
        d->base=d->map+v.yoffset*f.line_length+v.xoffset*bytes;
    }
    if(d->bpp==32){
        int steady=0;
        if(!d->simulated){
            /* Newly launched apps inherit the desktop's sealed table.
             * A parked client rechecks the setting when reacquiring fb0. */
            int first=!shared_colors;
            d->expand=client_colors();
            if(first&&d->expand)return 0;
            steady=load_colors();
        }
        if(panel_colors(d,steady))goto fail;
    }
    return 0;
fail:
    {int saved=errno;panel_close(d);errno=saved;perror("framebuffer");return -1;}
}

#ifdef __arm__
extern void sb_burst565(const Pixel *,Pixel *,Pixel *,int);
extern void sb_burst8888(const Pixel *,uint32_t *,uint32_t *,int,const uint32_t *);
extern void sb_zoom_xrgb(const Pixel *,uint32_t *,const uint16_t *,const uint32_t *,int);
extern void sb_zoom_packed(const Pixel *,uint32_t *,const uint16_t *,const uint32_t *,int);
extern void sb_xrgb(const Pixel *,uint32_t *,int,const uint32_t *);
#else
static void sb_burst565(const Pixel *src,Pixel *a,Pixel *b,int n){
    for(int i=0;i<n;i++)a[i*2]=a[i*2+1]=b[i*2]=b[i*2+1]=src[i];
}
static void sb_burst8888(const Pixel *src,uint32_t *a,uint32_t *b,int n,const uint32_t *lut){
    for(int i=0;i<n;i++)a[i*2]=a[i*2+1]=b[i*2]=b[i*2+1]=lut[src[i]];
}
static void sb_xrgb(const Pixel *src,uint32_t *a,int n,const uint32_t *lut){
    for(int i=0;i<n;i++)a[i]=lut[src[i]];
}
#endif
void panel_rect(Panel *d,const Pixel *s,Rect r){
    int x=bound(r.x,0,WIDTH),y=bound(r.y,0,HEIGHT);
    int x1=bound(r.x+r.w,0,WIDTH),y1=bound(r.y+r.h,0,HEIGHT);
    if(x1<=x||y1<=y)return;
    int w=x1-x;
    s+=y*WIDTH+x;
    uint8_t *dst=d->base+y*d->pitch+x*(d->bpp/8);
    d->bytes+=(uint64_t)(y1-y)*w*(d->bpp/8);
    if(d->bpp==16){
        for(;y<y1;y++,s+=WIDTH,dst+=d->pitch)memcpy(dst,s,(size_t)w*2);
    }else{
        /* Keep STMIA inside one 32-byte line. A misaligned burst is
         * considerably more expensive on the WM8505 than a short prefix.
         * Draw strictly inside the rectangle, including on padded panels. */
        int head=w>=24&&!(d->pitch&31)?(int)((0u-((uintptr_t)dst>>2))&7):0;
        int m=(w-head)&~7;
        for(;y<y1;y++,s+=WIDTH,dst+=d->pitch){
            uint32_t *p=(uint32_t*)dst;
            for(int i=0;i<head;i++)p[i]=d->expand[s[i]];
            if(m)sb_xrgb(s+head,p+head,m,d->expand);
            for(int i=head+m;i<w;i++)p[i]=d->expand[s[i]];
        }
    }
}
/* Center-sampled Q16 scaled blit. The source can be either a packed
 * window or a region of the live canvas. No second frame allocation. */
void panel_zoom(Panel *d,const Pixel *src,int stride,int w,int h,Rect box){
    if(!src||box.w<1||box.h<1||box.w>WIDTH||box.h>HEIGHT||
       box.x<0||box.y<0||box.x>WIDTH-box.w||box.y>HEIGHT-box.h||
       w<1||h<1||w>WIDTH||h>HEIGHT||stride<w||stride>WIDTH)return;
    int32_t du=(w<<16)/box.w,dv=(h<<16)/box.h;
    uint8_t *out=d->base+box.y*d->pitch+box.x*(d->bpp>>3);
    int head=box.w>=24&&!(d->pitch&31)&&d->bpp==32?(int)((0u-((uintptr_t)out>>2))&7):0;
    /* Pad the left so the first bulk load of halfword offsets and
     * the corresponding eight-pixel write are both aligned. */
    uint16_t table[WIDTH+15] __attribute__((aligned(32)));
    uint16_t *offset=table+((16-head)&15);
    for(int i=0,u=du/2;i<box.w;i++,u+=du)offset[i]=(uint16_t)((u>>16)*2);
    for(int j=0,v=dv/2;j<box.h;j++,v+=dv,out+=d->pitch){
        const Pixel *row=src+(v>>16)*stride;
        if(d->bpp==16){
            Pixel *p=(Pixel*)out;
            for(int i=0;i<box.w;i++)p[i]=row[offset[i]>>1];
        }else{
            uint32_t *p=(uint32_t*)out;
            const uint32_t *lut=d->expand;
            int i=0;
#ifdef __arm__
            for(;i<head;i++)p[i]=lut[row[offset[i]>>1]];
            int count=(box.w-head)&~7;
            if(count){
#ifndef __ARMEB__
                if(4*box.w<3*w)sb_zoom_packed(row,p+head,offset+head,lut,count);
                else
#endif
                    sb_zoom_xrgb(row,p+head,offset+head,lut,count);
                i+=count;
            }
#endif
            for(;i<box.w;i++)p[i]=lut[row[offset[i]>>1]];
        }
    }
    d->bytes+=(uint64_t)box.w*box.h*(d->bpp>>3);
}
void panel_2x(Panel *d,const Pixel *s,int y0,int y1){
    if(y0<0||y0>=y1||y1>LOW_H)return;
    d->bytes+=(uint64_t)(y1-y0)*WIDTH*2*(d->bpp/8);
    s+=LOW_W*y0;
    uint8_t *p=d->base+d->pitch*y0*2;
    if(d->bpp==32){
        for(int y=y0;y<y1;y++,p+=d->pitch*2,s+=LOW_W)
            sb_burst8888(s,(uint32_t*)p,(uint32_t*)(p+d->pitch),LOW_W,d->expand);
    }else{
        for(int y=y0;y<y1;y++,p+=d->pitch*2,s+=LOW_W)
            sb_burst565(s,(Pixel*)p,(Pixel*)(p+d->pitch),LOW_W);
    }
}
/* Highly detailed artwork is cheaper as native RGB565. Mark it with a zero
 * run (invalid in the earlier stream) and map the files read-only so the
 * desktop shares its pixels with the file cache. Keep legacy RLE readable. */
static const unsigned char literal[8]={0,0,'K','Z','5','6','5',1};
#define FRAME_BYTES ((size_t)WIDTH*HEIGHT*sizeof(Pixel))
static int wall_read(Wallpaper *view,Pixel *out,const char *path){
    int fd=open(path,O_CLOEXEC|O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return -1;
    struct stat st;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<=0||
       st.st_size>WIDTH*HEIGHT*4||(st.st_size&3)){close(fd);return -1;}
    size_t bytes=(size_t)st.st_size;
    void *map=mmap(NULL,bytes,PROT_READ,MAP_PRIVATE,fd,0);
    close(fd);
    if(map==MAP_FAILED)return -1;
    if(bytes==sizeof literal+FRAME_BYTES&&!memcmp(map,literal,sizeof literal)){
        const Pixel *raw=(const Pixel *)((const unsigned char *)map+sizeof literal);
        if(view){
            view->pixels=raw;
            view->mapping=map;
        }else{
            memcpy(out,raw,FRAME_BYTES);
            munmap(map,bytes);
        }
        return 0;
    }
    const Pixel *a=map;
    if(view&&!(out=malloc(FRAME_BYTES))){munmap(map,bytes);return -1;}
    int filled=0;
    for(size_t i=0;i<bytes/sizeof(Pixel);i+=2){
        int n=a[i];Pixel c=a[i+1];
        if(!n||n>WIDTH*HEIGHT-filled){filled=-1;break;}
        for(int j=0;j<n;j++)out[filled++]=c;
    }
    munmap(map,bytes);
    if(filled!=WIDTH*HEIGHT){if(view)free(out);return -1;}
    if(view){view->pixels=out;view->mapping=NULL;}
    return 0;
}
int wallpaper(Pixel *out,const char *path){
    return out?wall_read(NULL,out,path):-1;
}
int wallpaper_open(Wallpaper *view,const char *path){
    return view?wall_read(view,NULL,path):-1;
}
void wallpaper_close(Wallpaper *view){
    if(!view)return;
    if(view->mapping)munmap(view->mapping,sizeof literal+FRAME_BYTES);
    else free((void*)view->pixels);
    *view=(Wallpaper){0};
}
