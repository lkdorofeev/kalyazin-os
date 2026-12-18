/* Window animation has one owner and is advanced by the normal input
 * loop. The final scene is computed once, so a growing window does not
 * rebuild the text, controls or menu targets on every animation frame. */
#include "shell.h"
#include "arrival.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static struct {
    int active,started,closing,x,y,duration,overlay,blended,keep,reuse,direct;
    int64_t first;
    Rect full,before,corner;
    Pixel *snapshot,*patch;
} travel;
static int test_motion;
enum { FIRST_MS=12, BLEND_MS=30 };
/* The frosted backdrop reaches behind the dock. Both endpoints include
 * the panel, disk icon, dock, and any previous menu or focus indicator. */
static const Rect screen={0,0,WIDTH,HEIGHT};
static int publish_canvas;
static Rect closed,uncovered;
/* Keep the old desktop only for the lifetime of an open launcher. This
 * borrows the fade source, never allocating another full-size surface.
 * An overlay can leave marks anywhere, even if its key handler has
 * already dismissed it and the next repaint is still pending. */
static Pixel *parked;
static int clean_rev;
void motion_release(void){
    free(parked);parked=NULL;
    clean_rev=0;
}
void motion_scene(void){
    if(parked)return;
    if(!glass_mode||ui.app!=DESK||ui.tasks||ui.confirm||glass_menu_active()||ui.toast[0])
        clean_rev=0;
    else if(clip.w==WIDTH&&clip.h==HEIGHT)clean_rev=artwork_revision();
}
int motion_reuse(void){return travel.reuse&&!travel.started;}

int motion_origin(void){
    int x=WIDTH/2,y=HEIGHT-38;
    if(!ui.cursor_hidden){
        x=ui.mx;y=ui.my;
    }else if(ui.keyboard){
        for(int i=0;i<ui.nhit;i++)if(ui.hit[i].id==ui.focus){
            Rect r=ui.hit[i].r;
            x=r.x+r.w/2;y=r.y+r.h/2;break;
        }
    }
    return bound(y,0,HEIGHT-1)*WIDTH+bound(x,0,WIDTH-1);
}
int motion_active(void){return travel.active;}
int motion_waiting(void){return travel.active&&!travel.started;}
/* A 25 ms fade draw can finish just before the next 30 ms blend. A
 * repeated frame must not postpone that blend by another 16.67 ms. */
int64_t motion_deadline(int64_t next){
    if(!travel.started||!travel.overlay)return next;
    int ms=travel.blended<3?travel.blended*BLEND_MS:travel.duration-FIRST_MS;
    int64_t due=(travel.first+ms)*1000000;
    return due<next?due:next;
}
Rect motion_source(void){
    return travel.direct&&!travel.started?travel.full:(Rect){0};
}
static void clear_motion(void){
    if(travel.direct){
        Rect r=travel.full;
        for(int j=0;j<r.h;j++){
            int off=(r.y+j)*WIDTH+r.x;
            memcpy(canvas+off,ui.back+off,(size_t)r.w*sizeof(Pixel));
        }
        Rect c=travel.corner;
        for(int j=0;j<c.h;j++)
            memcpy(canvas+(c.y+j)*WIDTH+c.x,travel.patch+j*c.w,(size_t)c.w*sizeof(Pixel));
        free(travel.patch);
    }
    if(travel.started&&travel.keep&&ui.app==PROGRAMS){
        parked=travel.snapshot;
        clean_rev=travel.keep;
    }else if(!glass_apps_reclaim(travel.snapshot))free(travel.snapshot);
    memset(&travel,0,sizeof travel);
}
void motion_stop(void){
    if(!travel.active)return;
    if(travel.started){
        /* scene() already built the destination and current hit targets.
         * On interruption keep subsequent input damage, skip rebuilding it. */
        publish_canvas=1;ui.need_cursor=1;
    }else redraw();
    clear_motion();
}
void motion_arm(int from,int to,int closing){
    if(travel.active){motion_stop();motion_release();return;}
    int enter=to==PROGRAMS||glass_is_window(to);
    int leave=to==DESK&&(glass_is_window(from)||from==PROGRAMS);
    if(!glass_mode||ui.tasks||ui.confirm||ui.log||ui.prefs.v[PREF_REDUCE]||
       (ui.diagnostic&&!test_motion)||from==to||to==GAME||from==WALL||to==WALL||
       (!enter&&!leave)){motion_release();return;}
    int a=motion_origin();
    travel.x=a%WIDTH;travel.y=a/WIDTH;
    travel.closing=leave;travel.duration=leave?105:124;
    travel.overlay=to==PROGRAMS||from==PROGRAMS;
    if(!travel.overlay)motion_release();
    if(travel.overlay){
        travel.duration=108;
        travel.full=screen;
        size_t n=WIDTH*HEIGHT*sizeof(Pixel);
        if(to==PROGRAMS&&from==DESK)travel.keep=clean_rev;
        travel.reuse=parked&&from==PROGRAMS&&to==DESK&&clean_rev==artwork_revision();
        travel.snapshot=parked?parked:malloc(n);
        parked=NULL;clean_rev=0;
        if(!travel.snapshot){clear_motion();return;}
        /* Retire the old cursor first. Then render directly into the
         * spare surface, retaining the original scene as the fade source. */
    }else if(leave){
        Rect r=glass_window();
        if(!r.w||!r.h)return;
        travel.full=r;
        /* A minimize folds toward the task strip. Closing returns to the
         * originating application in the shelf. */
        travel.x=glass_anchor(from);
        travel.y=HEIGHT-36;
        if(!closing){
            travel.y=GL_LINE;
            for(int i=0;i<ui.nhit;i++)if(ui.hit[i].id==GL_RUNNING+from){
                Rect h=ui.hit[i].r;travel.x=h.x+h.w/2;break;
            }
        }
    }else if(ui.cursor_hidden&&(!ui.keyboard||!ui.focus)){
        travel.x=glass_anchor(to);travel.y=HEIGHT-36;
    }
    travel.active=1;
}
static void zoom_pixels(Rect dest){
    Rect r=travel.full;
    const Pixel *src=travel.snapshot?travel.snapshot:canvas+r.y*WIDTH+r.x;
    panel_zoom(&ui.display,src,travel.snapshot?r.w:WIDTH,r.w,r.h,dest);
}
/* Blend two RGB565 pixels per word. Removing the component low bits
 * before shifting prevents carry from crossing the 5:6:5 boundaries.
 * The 1/4 and 3/4 levels are two nested, monotone half steps. */
static inline uint32_t half_pair(uint32_t a,uint32_t b){
    return (a&b)+(((a^b)&0xf7def7deu)>>1);
}
#if defined(__arm__) && !defined(FADE_C)
extern void sb_fade_split(const Pixel *,const Pixel *,uint32_t *,const uint32_t *,int,int);
extern void sb_scene_xrgb(const Pixel *,int,uint32_t *,const uint32_t *);
static void split_colors(uint32_t *colors,const uint32_t *lut){
    /* Each output bit depends on a single input byte. The two halves
     * overlap only in the constant X byte, including replicated green.
     * The two 1 KiB tables live on the stack for one frame. */
    for(unsigned i=0;i<256;i++){
        colors[i]=lut[i];colors[i+256]=lut[i<<8];
    }
}
#endif
void glass_screen(void){
    Panel *p=&ui.display;
#if defined(__arm__) && !defined(FADE_C)
    /* Full photographic scenes churn the 256 KiB expansion table.
     * Keep the ordinary path for text windows and all small damage. */
    _Static_assert(WIDTH*HEIGHT%16==0,"scene expansion block");
    if(p->bpp==32&&p->pitch==WIDTH*4&&((uintptr_t)canvas&3)==0){
        uint32_t colors[512] __attribute__((aligned(32)));
        split_colors(colors,p->expand);
        sb_scene_xrgb(canvas,WIDTH*HEIGHT,(uint32_t *)p->base,colors);
        p->bytes+=(uint64_t)WIDTH*HEIGHT*4;
        return;
    }
#endif
    panel_rect(p,canvas,screen);
}
static void overlay_mix(int step){
    const uint32_t *a=(const uint32_t*)travel.snapshot;
    const uint32_t *b=(const uint32_t*)canvas;
    if(step>2){const uint32_t *s=a;a=b;b=s;step=4-step;}
    Panel *p=&ui.display;
    const uint32_t *lut=p->expand;
    uint8_t *dest=p->base;
    p->bytes+=(uint64_t)WIDTH*HEIGHT*(p->bpp>>3);
#if defined(__arm__) && !defined(FADE_C)
    if(p->bpp==32){
        uint32_t colors[512] __attribute__((aligned(32)));
        split_colors(colors,lut);
        if(p->pitch==WIDTH*4)
            sb_fade_split((const Pixel*)a,(const Pixel*)b,(uint32_t*)dest,colors,WIDTH*HEIGHT,step);
        else for(int j=0;j<HEIGHT;j++,dest+=p->pitch,a+=WIDTH/2,b+=WIDTH/2)
            sb_fade_split((const Pixel*)a,(const Pixel*)b,(uint32_t*)dest,colors,WIDTH,step);
        return;
    }
#endif
    for(int j=0;j<HEIGHT;j++,dest+=p->pitch,a+=WIDTH/2,b+=WIDTH/2){
        uint32_t *out=(uint32_t*)dest;
        if(p->bpp==16){
            for(int i=0;i<WIDTH/2;i++){
                uint32_t c=half_pair(a[i],b[i]);
                out[i]=step==2?c:half_pair(a[i],c);
            }
        }else if(step==2){
            for(int i=0;i<WIDTH/2;i++){
                uint32_t c=half_pair(a[i],b[i]);
                out[2*i]=lut[(uint16_t)c];out[2*i+1]=lut[c>>16];
            }
        }else{
            for(int i=0;i<WIDTH/2;i++){
                uint32_t x=a[i],c=half_pair(x,half_pair(x,b[i]));
                out[2*i]=lut[(uint16_t)c];out[2*i+1]=lut[c>>16];
            }
        }
    }
}
/* A drive can overlap the top right corner of a window by a few
 * columns. Its desktop pixels are packed in patch, the rest of the
 * rectangle is plain wallpaper. Partition each strip into disjoint
 * areas so no frame draws the wallpaper over the drive caption. */
static void expose(Rect strip){
    if(strip.h<=0||strip.w<=0)return;
    Rect p=travel.corner,q=cut(strip,p);
    if(!q.w||!q.h){panel_rect(&ui.display,ui.back,strip);return;}
    if(q.x>strip.x)panel_rect(&ui.display,ui.back,(Rect){strip.x,strip.y,q.x-strip.x,q.h});
    if(strip.h>q.h)panel_rect(&ui.display,ui.back,(Rect){strip.x,strip.y+q.h,strip.w,strip.h-q.h});
    const Pixel *src=travel.patch+(q.y-p.y)*p.w+q.x-p.x;
    panel_zoom(&ui.display,src,p.w,q.w,q.h,q);
}
static void reveal(Rect outer,Rect inner){
    if(!travel.patch){
        arrival_strips(&ui.display,travel.direct?ui.back:canvas,outer,inner);
        return;
    }
    int r=inner.x+inner.w,b=inner.y+inner.h;
    expose((Rect){outer.x,outer.y,outer.w,inner.y-outer.y});
    expose((Rect){outer.x,inner.y,inner.x-outer.x,inner.h});
    expose((Rect){r,inner.y,outer.x+outer.w-r,inner.h});
    expose((Rect){outer.x,b,outer.w,outer.y+outer.h-b});
}
static void animate_frame(int elapsed){
    if(travel.overlay){
        int k=bound(1+(elapsed-FIRST_MS)/BLEND_MS,1,3);
        if(k==travel.blended)return;
        overlay_mix(k);
        if(!ui.cursor_hidden)frame_cursor(&ui.display,ui.mx,ui.my);
        travel.blended=k;ui.display.frames++;
        return;
    }
    int32_t t=arrival_progress(elapsed,travel.duration);
    if(travel.closing)t=65536-t;
    Rect r=arrival_rect(travel.full,travel.x,travel.y,t);
    if(travel.closing)reveal(travel.before,r);
    zoom_pixels(r);
    if(!ui.cursor_hidden)frame_cursor(&ui.display,ui.mx,ui.my);
    travel.before=r;ui.display.frames++;
}
void motion_target(void){
    if(travel.overlay){
        Pixel *old=canvas;canvas=travel.snapshot;travel.snapshot=old;
        if(ui.app==PROGRAMS)glass_apps_target();
    }else if(travel.closing){
        /* Leave the window in place for zoom. Protect only the part
         * that drawing drive captions would overwrite. */
        Rect r=travel.full;
        if(glass_plain(r)){
            Rect c=glass_drive_overlap(r);
            if(!c.w||!c.h){travel.direct=1;return;}
            travel.patch=malloc((size_t)c.w*c.h*sizeof(Pixel));
            if(travel.patch){
                travel.direct=1;travel.corner=c;
                for(int j=0;j<c.h;j++){
                    int off=(c.y+j)*WIDTH+c.x;
                    memcpy(travel.patch+j*c.w,canvas+off,(size_t)c.w*sizeof(Pixel));
                    memcpy(canvas+off,ui.back+off,(size_t)c.w*sizeof(Pixel));
                }
                return;
            }
        }
        travel.snapshot=malloc((size_t)r.w*r.h*sizeof(Pixel));
        if(!travel.snapshot){motion_stop();return;}
        for(int j=0;j<r.h;j++)
            memcpy(travel.snapshot+j*r.w,canvas+(r.y+j)*WIDTH+r.x,(size_t)r.w*sizeof(Pixel));
    }
}
void motion_begin(void){
    if(!travel.active)return;
    if(travel.patch){
        /* The desktop has just been painted. Swap its small corner for
         * the window so the unmodified zoom loop sees a contiguous image. */
        Pixel row[WIDTH];
        Rect c=travel.corner;
        for(int j=0;j<c.h;j++){
            Pixel *desk=canvas+(c.y+j)*WIDTH+c.x,*win=travel.patch+j*c.w;
            size_t size=(size_t)c.w*sizeof(Pixel);
            memcpy(row,desk,size);memcpy(desk,win,size);memcpy(win,row,size);
        }
    }
    if(!travel.closing&&!travel.overlay){
        travel.full=glass_window();
    }
    if(!travel.full.w||!travel.full.h){motion_stop();return;}
    travel.started=1;travel.first=test_motion?ui.now:msec();
    travel.before=travel.closing?travel.full:(Rect){0};
    ui.full=ui.need_cursor=ui.count=0;
    publish_canvas=0;
    animate_frame(FIRST_MS);
}
int motion_step(void){
    if(publish_canvas){publish_canvas=0;return 2;}
    if(!travel.started)return 0;
    int64_t elapsed=(test_motion?ui.now:msec())-travel.first+FIRST_MS;
    if(elapsed>=travel.duration||elapsed<0){
        int sparse=travel.closing&&!travel.overlay&&!ui.count&&!ui.full&&!ui.need_cursor&&
            travel.before.w&&travel.before.h;
        if(sparse){closed=travel.full;uncovered=travel.before;}
        clear_motion();
        /* Publish the exact unscaled final scene. Let present() incorporate
         * any new status or other dirty regions and composite the pointer. */
        ui.need_cursor=1;return sparse?3:2;
    }
    animate_frame((int)elapsed);return 1;
}
/* During the shrink, reveal() has already published every pixel of
 * the original window except the final small image. The other desk
 * regions, including shadows, menu, lights and dock, still need paint.
 * Any input, interrupted animation or new damage takes the full path. */
void motion_finish_close(void){
    arrival_strips(&ui.display,canvas,screen,closed);
    panel_rect(&ui.display,canvas,uncovered);
}

/* Scripted clock, genuine rendering and RGB565 / XRGB8888 writes. */
static int motion_proof(const char *dir,int label,int tick){
    if(!strcmp(dir,"-"))return 0;
    char name[PATH_MAX];
    int n=snprintf(name,sizeof name,"%s/%02d-%02d.raw",dir,label,tick);
    return n<0||n>=(int)sizeof name||dump_panel(&ui.display,name);
}
/* Independently check each component throughout a transition. This catches
 * premature final strips and a raw-wallpaper substitution for the desktop. */
static int fade_exact(void){
    Panel *p=&ui.display;
    int k=travel.blended;
    if(!travel.overlay||k<1||k>3||!travel.snapshot)return 0;
    for(int y=0;y<HEIGHT;y++){
        uint8_t *row=p->base+y*p->pitch;
        for(int x=0;x<WIDTH;x++){
            if(!ui.cursor_hidden&&x>=ui.mx&&x<ui.mx+21&&y>=ui.my&&y<ui.my+26)continue;
            int i=y*WIDTH+x;
            unsigned a=travel.snapshot[i],b=canvas[i];
            unsigned r=(((a>>11)*(4-k)+(b>>11)*k)>>2);
            unsigned g=((((a>>5)&63)*(4-k)+((b>>5)&63)*k)>>2);
            unsigned l=(((a&31)*(4-k)+(b&31)*k)>>2);
            unsigned v=(r<<11)|(g<<5)|l;
            if(p->bpp==16?((Pixel*)row)[x]!=v:((uint32_t*)row)[x]!=p->expand[v]){
                fprintf(stderr,"fade mismatch step=%d at %d,%d\n",k,x,y);return 0;
            }
        }
    }
    return 1;
}
static int motion_exact(void){
    size_t bytes=ui.display.pitch*HEIGHT;
    unsigned char *saved=malloc(bytes);
    if(!saved)return 0;
    memcpy(saved,ui.display.base,bytes);redraw();present();
    int equal=!memcmp(saved,ui.display.base,bytes);
    if(!equal){
        size_t index=0;
        while(index<bytes&&saved[index]==ui.display.base[index])index++;
        fprintf(stderr,"different x=%d y=%d app=%d\n",
            (int)(index%ui.display.pitch)*8/ui.display.bpp,(int)(index/ui.display.pitch),ui.app);
    }
    free(saved);return equal;
}
/* Navigation workload with input-to-present time and a clean reference
 * frame after each step. Include both bare wallpaper and the app grid. */
static int menu_proof(void){
    static const int keys[]={0,KEY_RIGHT,KEY_DOWN,KEY_UP,KEY_RIGHT,KEY_ESC};
    ui.keyboard=ui.cursor_hidden=1;
    for(int k=0;k<NITEMS(keys);k++){
        uint64_t bytes=ui.display.bytes;
        int64_t first=ns();
        if(!k)glass_menu_open(0);else glass_menu_key(keys[k]);
        present();
        int elapsed=(int)((ns()-first)/1000);
        unsigned moved=(unsigned)(ui.display.bytes-bytes);
        int match=motion_exact();
        printf("menu app=%d key=%d us=%d bytes=%u exact=%d\n",ui.app,keys[k],elapsed,moved,match);
        if(!match||glass_menu_active()!=(k!=NITEMS(keys)-1))return 0;
    }
    return 1;
}
int motion_test(const char *dir){
#define TEST(c) do{if(!(c)){fprintf(stderr,"motion test failed line %d, %s\n",__LINE__,#c);motion_stop();return 2;}}while(0)
    if(!ui.preview||!ui.diagnostic)return 2;
    test_motion=1;ink_theme(1);cursor_style(1);
    ui.prefs.v[PREF_REDUCE]=0;
    ui.keyboard=ui.cursor_hidden=0;
    pointer(glass_anchor(CALC),432);present();
    int64_t warm=ns();glass_apps_prime();
    printf("warmup_us=%d\n",(int)((ns()-warm)/1000));
    int cases[]={CALC,DESK,SETTINGS,DESK,NOTES,DESK,PROGRAMS,DESK};
    int fcount=0,late=0;
    int64_t us=0;
    for(int i=0;i<NITEMS(cases);i++){
        int target=cases[i],tick=0;
        if(target!=DESK)pointer(glass_anchor(target),430);
        int64_t init=ns();
        if(target==DESK)glass_close(i==1||i==3);
        else go((enum App)target);
        TEST(motion_waiting());
        if(i==7)TEST(motion_reuse());
        present();TEST(motion_active());
        int first=(int)((ns()-init)/1000);
        if(i>=6){TEST(fade_exact());TEST(!motion_proof(dir,i,0));}
        int mean=0,worst=0,final=0,drawn=0;
        while(motion_active()){
            TEST(++tick<16);
            ui.now+=tick%3?17:16;
            unsigned before=ui.display.frames;int64_t t=ns();present();
            int draw=(int)((ns()-t)/1000);
            if(motion_active()){
                if(before==ui.display.frames){if(i==6&&tick==1)TEST(!motion_proof(dir,i,tick));continue;}
                if(i>=6){TEST(fade_exact());TEST(!motion_proof(dir,i,travel.blended));}
                drawn++;
                if(draw>16666)late++;
                if(draw>worst)worst=draw;
                mean+=draw;us+=draw;fcount++;
            }else final=draw;
            if((i==0||i==1)&&(tick==1||tick==3||tick==4))
                TEST(!motion_proof(dir,i,tick));
        }
        TEST(motion_exact());
        printf("transition=%d bpp=%d to=%d steps=%d prepare_us=%d mean_us=%d peak_us=%d finish_us=%d exact=1\n",
            i,ui.display.bpp,target,drawn,first,mean/(drawn?drawn:1),worst,final);
    }
    /* A lifted desk icon must not reappear on exit, and input may
     * interrupt either endpoint. Test menu damage before its erase too. */
    pointer(glass_anchor(PROGRAMS),430);spring();present();
    go(PROGRAMS);present();TEST(motion_active());
    input(NULL,EV_REL,REL_X,4);present();TEST(parked&&motion_exact());
    glass_close(0);TEST(motion_reuse());present();TEST(fade_exact());
    input(NULL,EV_REL,REL_Y,4);present();TEST(!parked&&motion_exact());
    glass_menu_open(0);present();glass_menu_clear();
    go(PROGRAMS);present();TEST(fade_exact());motion_stop();present();
    TEST(!parked);
    /* Time the first key before the proof redraw touches the whole grid. */
    const int search[]={KEY_W,KEY_E,KEY_B,KEY_X,KEY_BACKSPACE,KEY_ESC};
    for(int i=0;i<NITEMS(search);i++){
        uint64_t before=ui.display.bytes;
        int64_t start=ns();
        input(NULL,EV_KEY,search[i],1);input(NULL,EV_KEY,search[i],0);present();
        int spent=(int)((ns()-start)/1000);
        unsigned bytes=(unsigned)(ui.display.bytes-before);
        TEST(ui.app==PROGRAMS&&glass_apps_typing()==(i<NITEMS(search)-1)&&motion_exact());
        printf("search key=%d us=%d bytes=%u exact=1\n",search[i],spent,bytes);
    }
    glass_close(0);TEST(!motion_reuse());present();TEST(fade_exact());
    motion_stop();present();TEST(motion_exact());
    /* Exercise the ordinary idle pass, plus a key while it is halfway
     * through the strip backup. No timer delay is required for typing. */
    for(int pass=0;pass<2;pass++){
        ui.keyboard=ui.cursor_hidden=1;
        go(PROGRAMS);present();TEST(motion_active());motion_stop();present();
        int copies=0,peak=0,cost=0,limit=pass?32:9;
        while(copies<limit&&glass_apps_prepare(0)){
            int64_t before=ns();TEST(glass_apps_prepare(1));
            int us1=(int)((ns()-before)/1000);cost+=us1;
            if(us1>peak)peak=us1;
            copies++;
        }
        TEST(copies>0&&glass_apps_prepare(0)==!pass);
        int64_t start=ns();
        input(NULL,EV_KEY,KEY_W,1);input(NULL,EV_KEY,KEY_W,0);present();
        int first=(int)((ns()-start)/1000);
        TEST(glass_apps_typing()&&motion_exact());
        input(NULL,EV_KEY,KEY_ESC,1);input(NULL,EV_KEY,KEY_ESC,0);present();
        TEST(!glass_apps_typing()&&motion_exact());
        glass_close(0);present();motion_stop();present();
        TEST(ui.app==DESK&&!glass_apps_prepare(0)&&motion_exact());
        printf("idle_search complete=%d strips=%d total_us=%d longest_us=%d first_us=%d exact=1\n",
            pass,copies,cost,peak,first);
    }
    go(CALC);present();TEST(motion_active());
    input(NULL,EV_KEY,KEY_F4,0);TEST(motion_active());
    input(NULL,EV_REL,REL_X,4);TEST(!motion_active());present();TEST(motion_exact());
    glass_close(1);present();TEST(motion_active());
    input(NULL,EV_KEY,KEY_F5,1);input(NULL,EV_KEY,KEY_F5,0);
    motion_stop();present();TEST(ui.app==SETTINGS&&motion_exact());
    ui.prefs.v[PREF_REDUCE]=1;
    glass_close(0);present();TEST(!motion_active()&&ui.app==DESK);
    go(NOTES);present();TEST(!motion_active()&&motion_exact());
    go(DESK);present();TEST(menu_proof());
    go(PROGRAMS);present();TEST(menu_proof());
    test_motion=0;
    printf("PASS motion bpp=%d interior_frames=%d mean_step_us=%lld over_16ms=%d canceled=6 reduced=2\n",
            ui.display.bpp,fcount,(long long)(us/fcount),late);
    return 0;
#undef TEST
}
