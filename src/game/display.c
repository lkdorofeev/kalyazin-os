/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "display.h"
#include "ge.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* VDMA treats a pair of physical display lines as one 1600-pixel
 * destination. The conversion source is one row of 800 RGB565 pixels.
 * Verify the hardware result with a moving, mixed-channel ramp before
 * using it. No DRM private ioctl is issued to a different driver. */
static int verify_dma(Wmt *w){
    if(!ge_supported(w)||wmt_feed(w)||w->scan[0].pitch!=3200||w->scan[1].pitch!=3200)return 0;
    uint16_t line[400] __attribute__((aligned(32)));
    uint32_t seq;
    for(int bank=0;bank<=!!(worker.feed>=0);bank++){
        for(int y=0;y<4;y++){
            for(int x=0;x<400;x++)line[x]=(uint16_t)((400*y+x+bank*73)*599u);
            sb_wide16(line,(uint16_t*)w->source.ptr+800*(y+bank*240),400);
        }
        if(ge_from(w,1,&w->source,0,4,bank,&seq)||ge_wait(w,seq))return 0;
        for(int y=0;y<8;y++)for(int x=0;x<800;x++){
            unsigned v=(uint16_t)((400*(y/2)+x/2+bank*73)*599u);
            unsigned want=((v&0xf800)<<8)|((v&0x07e0)<<5)|((v&31)<<3);
            if(w->scan[1].ptr[y*800+x]!=want){
                if(!bank)return 0;
                worker.feed=-1;return 1;
            }
        }
    }
    return 1;
}
static int direct(Display *d){
    Panel *p=&d->panel;
    worker.async=0;worker.feed=-1;worker.prepared_feed=0;
    int ok=session_start(p->fd,-1,p->bpp,p->pitch,p->memlen,(int)(p->base-p->map));
    d->flip=0;
    return ok;
}
/* The level can point directly into scene->blocks. A parked game must
 * retain that mapping even if a later display or worker open fails. */
static void release_screen(Display *d,int final){
    if(d->dma&&d->ge_seq)ge_wait(&d->w,d->ge_seq);
    if(final)session_close();
    else{
        session_drop();
        worker.feed=-1;worker.async=worker.prepared_feed=worker.bank=0;
        worker.layer=0;
    }
    if(d->hw)wmt_close(&d->w);
    panel_close(&d->panel);
    d->hw=d->flip=d->dma=d->ge_seq=0;
}
static int attach(Display *d,int bits,int diagnostics,int resume){
    if(resume&&(!scene||worker.opened))return -1;
    memset(d,0,sizeof *d);
    int headless=bits<0;
    d->sim=bits;d->panel.fd=-1;
    if(!headless&&panel_open(&d->panel,bits))return -1;
    if(!resume&&session_open(!getenv("MCL_PROCEDURAL"))){panel_close(&d->panel);return -1;}
    if(d->sim){
        if(session_start(-1,-1,0,0,0,0))goto fail;
        return 0;
    }
    Wmt *w=&d->w;Panel *p=&d->panel;
    if(!getenv("MCL_NO_FLIP")){
        d->hw=1;
        int kms=wmt_init(w,p->fd,diagnostics);
        if(w->pan&&p->memlen>=p->pitch*960&&p->base==p->map){
            if(!session_start(p->fd,p->fd,p->bpp,p->pitch,p->memlen,0)){
                d->flip=1;w->front=0;return 0;
            }
        }
        if(!kms&&!wmt_pages(w)){
            Page *page=w->scan;
            if(!getenv("MCL_NO_DMA")&&ge_supported(w)){
                if(!getenv("MCL_PLAIN")&&!wmt_pair(w))worker.feed=w->source.dma;
                worker.async=verify_dma(w);
                if(!worker.async)worker.feed=-1;
            }
            if(page[0].dma>=0&&page[1].dma>=0&&page[0].pitch==page[1].pitch&&page[0].size==page[1].size&&
               !session_start(page[0].dma,page[1].dma,32,page[0].pitch,page[0].size,0)){
                d->flip=2;
                if(worker.async){
                    d->dma=1;
                    /* Direct rows require the private double-buffered feed.
                     * Keep a runtime full-copy path for diagnosis. */
#ifdef FEED_DIRECT
                    if(worker.feed>=0&&!getenv("MCL_FULL_ROWS"))
#else
                    if(worker.feed>=0&&getenv("MCL_DIRECT_ROWS"))
#endif
                        worker.direct_source=w->source.ptr;
                    const char *v=getenv("MCL_BAND");
                    int rows=v?atoi(v):240;
                    d->band=rows>=30&&rows<=240&&240%rows==0?rows:240;
                }
                return 0;
            }
        }
        wmt_close(w);d->hw=0;
    }
    if(!direct(d))return 0;
fail:
    release_screen(d,!resume);return -1;
}
int open_display(Display *d,int bits,int diagnostics){
    return attach(d,bits,diagnostics,0);
}
int resume_display(Display *d){return attach(d,d->sim,0,1);}
int park_display(Display *d){
    if(wait_present(d))return -1;
    /* Finish lazy rows while their private DMA mapping still exists. */
    narrow_all();release_screen(d,0);return 0;
}
void close_display(Display *d){release_screen(d,1);}
static int recover(Display *d){
    if(!d->flip)return -1;
    fprintf(stderr,"Page flip failed. Returning to the original scanout.\n");
    narrow_all();
    d->failed++;d->dma=0;d->ge_seq=0;session_drop();wmt_close(&d->w);d->hw=0;return direct(d);
}
int wait_present(Display *d){
    Wmt *w=&d->w;
    if(d->flip!=2||!w->inflight)return 0;
    int64_t t=ns();
    if(wmt_wait(w))return recover(d);
    if(d->ge_seq){
        int64_t a=ns();
        if(ge_wait(w,d->ge_seq))return recover(d);
        d->ge_seq=0;d->dma_wait_ns+=ns()-a;
    }
    d->blocked_ns+=ns()-t;
    if(d->sequence&&w->seq>d->sequence+1)d->skipped+=w->seq-d->sequence-1;
    d->sequence=w->seq;
    d->flips++;return 0;
}
/* The controller owns both mapped pages. On driver fallback there is
 * no reason to map those pages again in the freestanding CPU worker.
 * Keep both hand-written burst loops and the original pixel formats. */
static int present_cpu(Display *d,int dst){
    narrow_all();
    Panel *p=&d->panel;
    uint8_t *base=p->base;int pitch=p->pitch,bpp=p->bpp;
    if(d->flip==2){
        Page *page=d->w.scan+dst;
        base=(uint8_t*)page->ptr;pitch=page->pitch;bpp=32;
    }else if(d->flip==1)base+=480*pitch*dst;
    if(!base||pitch<(bpp==32?3200:1600)||(bpp!=16&&bpp!=32))return -1;
    int64_t t0=ns();
    for(int y=0;y<240;y++,base+=2*pitch){
        const uint16_t *src=view+y*400;
        if(bpp==32)sb_dbl32(src,(uint32_t*)base,(uint32_t*)(base+pitch),400);
        else vx_burst565(src,(uint16_t*)base,(uint16_t*)(base+pitch),400);
    }
    worker.present_us+=(ns()-t0)/1000;
    return 0;
}
static int send_page(Display *d,int dst,int early){
    Wmt *w=&d->w;int64_t a=ns();
    if(!early)narrow_all();
#ifdef FEED_ROWS
    if(!early)feed_reset();
#endif
    for(int y=0;y<240;y+=d->band){
        unsigned bank=early&&!!(scene->bits&WIDE_UPPER);
        uint16_t *start=(uint16_t*)w->source.ptr+192000*bank;
        if(early){
#if defined(FEED_SCAN) && defined(__arm__)
#ifdef FEED_ROWS
            for(int j=y;j<y+d->band;j++)
                if(scene->dirty[j])feed_record(bank,j,scene->dirty[j]);
#endif
            sb_wide_tiles(view+y*400,start+y*800,scene->dirty+y,d->band);
#else
            for(int j=y;j<y+d->band;j++){
                unsigned need=scene->dirty[j];
#ifdef FEED_ROWS
                if(need)feed_record(bank,j,need);
#endif
                while(need){
                    int x,n=take16(&need,&x);
                    sb_wide16(view+j*400+x,start+j*800+x*2,n);
                }
            }
#endif
        }else sb_wide16(view+y*400,start+y*800,d->band*400);
        uint32_t seq;
        if(ge_from(w,dst,&w->source,y,d->band,bank,&seq)){
            if(d->ge_seq&&ge_wait(w,d->ge_seq))return -1;
            d->ge_seq=0;d->dma=0;scene->bits&=~WIDE_PAIR;
            return present_cpu(d,dst);
        }
        worker.bank=bank;d->jobs++;d->ge_seq=seq;
    }
    worker.present_us+=(ns()-a)/1000;
    return 0;
}
/* A DRM page holds the complete output from its own last flip. If that
 * page still contains the same static scene, its damage is the union of
 * its previous foreground and the current foreground, even over two flips. */
static void patch_page(Display *d,int dst){
    int64_t start=ns();
    Page *page=&d->w.scan[dst];
    for(int y=0;y<240;y++){
        unsigned update=d->dirty[dst][y]|scene->dirty[y];
        while(update){
            int x,n=take16(&update,&x);
            uint32_t *base=page->ptr+2*y*(page->pitch/4)+x*2;
            sb_dbl32(view+y*400+x,base,base+page->pitch/4,n);
        }
    }
    d->sparse++;
    worker.present_us+=(ns()-start)/1000;
}
int present(Display *d){
    if(d->sim){
        if(d->panel.base)panel_2x(&d->panel,view,0,240);
        return 0;
    }
    if(wait_present(d))return -1;
    int dst=d->flip&&d->w.front==0;
    uint32_t layer=d->flip==2&&scene->retain&&d->seen!=scene->seq?worker.layer:0;
    int early=worker.prepared_feed&&worker.prepared_feed==scene->seq&&d->seen!=scene->seq;
    d->seen=scene->seq;worker.prepared_feed=0;d->paired+=early;
    if(layer&&d->layer[dst]==layer)patch_page(d,dst);
    else if(d->dma){
        if(send_page(d,dst,early))return recover(d)||present_cpu(d,0)?-1:0;
    }else if(present_cpu(d,dst))return -1;
    if(!d->flip)return 0;
    d->layer[dst]=layer;
    if(layer)memcpy(d->dirty[dst],scene->dirty,sizeof d->dirty[dst]);
    /* wmt_pipe_update drains outstanding jobs for the target GEM before
     * latching the new base. The flip is queued immediately. Do not write
     * the feed again until that page's event and GE sequence have retired. */
    int64_t a=ns();
    int e=d->flip==1?wmt_pan(&d->w,dst):wmt_flip(&d->w,dst);
    d->dma_queue_ns+=ns()-a;
    if(!e){if(d->flip==1)d->flips++;return 0;}
    return recover(d)||present_cpu(d,0)?-1:0;
}
/* Diagnostic pass only. Wait for the physical DRM event, then compare the
 * active scanout against the entire RGB565 image before changing the scene.
 * Checked runs have their own label and are never used as FPS results. */
int verify_page(Display *d,int frame){
    if(d->flip!=2||wait_present(d))return -1;
    narrow_all();
    const Page *p=&d->w.scan[d->w.front];
    for(int y=0;y<480;y++){
        const uint32_t *line=p->ptr+y*(p->pitch/4);
        for(int x=0;x<800;x++){
            unsigned value=view[(y>>1)*400+(x>>1)];
            unsigned want=((value&0xf800)<<8)|((value&0x07e0)<<5)|((value&31)<<3);
            if(line[x]!=want){
                fprintf(stderr,"page mismatch frame %d page %d x %d y %d got %08x want %08x\n",
                    frame,d->w.front,x,y,line[x],want);
                return -1;
            }
        }
    }
    return 0;
}
int capture(Display *d,const char *path){
    if(wait_present(d))return -1;
    Panel *p=&d->panel;
    if(!p->base)return dump_bytes(path,view,sizeof scene->surface);
    if(d->flip==2){
        Page *a=&d->w.scan[d->w.front];
        if(p->pitch!=3200||a->pitch!=3200)return -1;
        if(verify_page(d,-1))return -1;
        /* A diagnostic readback only, never touched by the measured loop.
         * The stock fbdev object stays mapped while DRM scans out its pages. */
        memcpy(p->base,a->ptr,1536000);
        if(memcmp(p->base,a->ptr,1536000))return -1;
    }else if(d->flip==1&&d->w.front)
        memcpy(p->base,p->base+480*p->pitch,480*p->pitch);
    return dump_panel(p,path);
}
