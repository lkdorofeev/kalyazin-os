/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A small fixed descriptor ABI separates cache-sensitive rendering from
 * the Mineclonia game. Only dirty chunks and camera parameters change. */
#include "session.h"
#if defined(SHADE_ROWS) || defined(SHADE_STEP)
#define SHADE_CONTROLLER
#include "shade_rows.h"
#endif
#include "classic.inc"
#include "actors.inc"
#include "animals.inc"
#include "items.inc"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sched.h>
#include <sys/wait.h>
#include <unistd.h>
Session worker={.mem=-1,.feed=-1,.command=-1,.result=-1};
Shared *scene;
static unsigned current_haze;
#ifdef FEED_ROWS
/* A full mask returned by the paired worker means that the ordinary
 * surface owns this row and the worker did not touch its feed bytes.
 * Keep a certificate only for a complete, uniform bank row last written
 * by the controller. Zero is an uncached color. */
static uint16_t feed_color[2][240];
static unsigned char feed_limit[2];
static uint16_t constant_row(const uint16_t *row){
    typedef uint32_t Word __attribute__((__may_alias__));
    _Static_assert(offsetof(Shared,surface)%32==0,"aligned paired surface");
    const Word *p=(const Word *)row;
    uint32_t c=*p;
    if(!c||(c>>16)!=(uint16_t)c||p[199]!=c)return 0;
#if FEED_ROWS>=2 && defined(__arm__) && !defined(__thumb__)
    const Word *end=p+200;
    /* Compare one cache line at a time. The first mismatch keeps Z
     * clear through all the remaining conditional comparisons. */
    __asm__ volatile(
        "1:\n\t"
        "ldmia %[p]!,{r2-r8,r10}\n\t"
        "cmp r2,%[c]\n\t"
        "cmpeq r3,%[c]\n\t"
        "cmpeq r4,%[c]\n\t"
        "cmpeq r5,%[c]\n\t"
        "cmpeq r6,%[c]\n\t"
        "cmpeq r7,%[c]\n\t"
        "cmpeq r8,%[c]\n\t"
        "cmpeq r10,%[c]\n\t"
        "bne 2f\n\t"
        "cmp %[p],%[end]\n\t"
        "blo 1b\n\t"
        "2: movne %[c],#0"
        : [p]"+&r"(p),[c]"+&r"(c)
        : [end]"r"(end)
        : "r2","r3","r4","r5","r6","r7","r8","r10","cc","memory");
#else
    for(int i=0;i<200;i+=8){
        uint32_t v=(p[i]^c)|(p[i+1]^c)|(p[i+2]^c)|(p[i+3]^c);
        v|=(p[i+4]^c)|(p[i+5]^c)|(p[i+6]^c)|(p[i+7]^c);
        if(v)return 0;
    }
#endif
    return (uint16_t)c;
}
void feed_reset(void){
    if(feed_limit[0]|feed_limit[1]){
        memset(feed_color,0,sizeof feed_color);
        feed_limit[0]=feed_limit[1]=0;
    }
}
static void kept_rows(unsigned bank){
    int end=feed_limit[bank],top=0;
    uint16_t *color=feed_color[bank];
    for(int y=0;y<end;y++)if(color[y]){
        if(scene->dirty[y]==0xffffff80u&&!scene->glaze[y]&&
           view[400*y]==color[y]&&
#ifdef SKY_MARK
           !scene->retain&&scene->epochs[y]==UINT32_MAX){
#else
           constant_row(view+400*y)==color[y]){
#endif
            scene->dirty[y]=0;
            top=y+1;
        }else color[y]=0;
    }
    feed_limit[bank]=top;
}
/* Called on actual writes only. Overlay damage cancels the earlier
 * match, including a single touched tile in an otherwise solid row. */
void feed_record(unsigned bank,int y,unsigned need){
    if(need==0xffffff80u){
        uint16_t c=constant_row(view+y*400);
        feed_color[bank][y]=c;
        if(c&&feed_limit[bank]<=y)feed_limit[bank]=y+1;
    }else if(feed_limit[bank]>y)feed_color[bank][y]=0;
}
#endif
int node_tile(Kind k,int face){
    if(is_sign(k)&&(!(scene->detail&1)||!node_art[k][face]))k=3365+sign_wood(k);
    if((scene->detail&1)&&node_art[k][face])return node_art[k][face];
    return item[k].tex[face];
}
int pot_tile(unsigned id){
    return scene&&(scene->detail&1)?clay_tiles[id<=SHERDS?id:0]:item[DECORATED_POT].tex[4];
}
int plant_tile(Kind k){
    if(!planter(k)||k==FLOWER_POT)return 0;
    int i=k-FLOWER_POT;
    return scene&&(scene->detail&1)?blooms[i]:item[potted[i]].tex[4];
}
int icon_tile(Kind k){return (scene->detail&1)?item_art[k]:0;}
/* One of the unused fixed cells following the 4 by 4 ornament bank. */
enum { CUTTER_CROSS=3582 };
int turn_tile(int tile,int rotation){
    if(!(scene->detail&1)||!(rotation&3))return tile;
    if(tile==node_art[STONECUTTER][3]&&(rotation&1))return CUTTER_CROSS;
    for(unsigned i=0;i<sizeof turned/sizeof *turned;i++)
        if(turned[i][0]==tile)return turned[i][1+(rotation&3)];
    return tile;
}
int reflect_tile(int tile){
    if(!(scene->detail&1))return tile;
    unsigned lo=0,hi=sizeof mirrored/sizeof *mirrored;
    while(lo<hi){
        unsigned m=(lo+hi)>>1;
        if(mirrored[m][0]==tile)return mirrored[m][1];
        if(mirrored[m][0]<tile)lo=m+1;else hi=m;
    }
    return tile;
}
int trace_tile(int links,int power){
    return scene->detail&1?power_trace[power?1+(power>=6)+(power>=12):0][links&15]:node_tile(WIRE,3);
}
static int sky_lerp(int a,int b,int t){return (a*(256-t)+b*t+128)>>8;}
static unsigned sky_rgb(unsigned a,unsigned b,int t){
    int r=sky_lerp(a>>16,b>>16,t);
    int g=sky_lerp((a>>8)&255,(b>>8)&255,t);
    int v=sky_lerp(a&255,b&255,t);
    return (r<<16)|(g<<8)|v;
}
static void color_ramp(unsigned top,unsigned base,int span){
    /* Key on the exact gradient after time, weather, cave and FOV
     * adjustments. This array is in the shared scene, read-only to the
     * renderer. A new session starts with a zero (invalid) span. */
    if(span==worker.ramp_span&&top==worker.ramp_top&&base==worker.ramp_base)return;
    worker.ramp_span=span;worker.ramp_top=top;worker.ramp_base=base;
    for(int i=0;i<256;i++){
        int d=limit(256-i*256/span,0,256);
        unsigned rgb=sky_rgb(top,base,(d*d+128)>>8);
        scene->sky_ramp[i]=(uint16_t)(((rgb>>8)&0xf800)|((rgb>>5)&0x7e0)|((rgb>>3)&31));
    }
    scene->horizon[0]=scene->sky_ramp[255];
    scene->horizon[15]=scene->sky_ramp[0];
}
#include "cave_light.h"
/* Anchor the horizon to the camera just as in air. Only horizon
 * changes rebuild the fog row. The sea floor and distant water share
 * this color, even after the direction of view changes. */
static void water_colors(const Game *g){
    if(g->underwater==2){
        color_ramp(0xffad42,0xb23309,lens_pixels(g)*2);
        return;
    }
    unsigned top=0x53c3e6,base=0x103d76;
    switch(worker.cave.biome){
        case BIO_WARM_OCEAN:top=0x6de3ea;base=0x075886;break;
        case BIO_LUKEWARM_OCEAN:case BIO_DEEP_LUKEWARM_OCEAN:
            top=0x63d5f1;base=0x0b4b82;break;
        case BIO_COLD_OCEAN:case BIO_DEEP_COLD_OCEAN:case BIO_FROZEN_OCEAN:
        case BIO_DEEP_FROZEN_OCEAN:case BIO_FROZEN_RIVER:
            top=0x94c6e6;base=0x142f63;break;
        case BIO_MANGROVE_SWAMP:case BIO_SWAMP:top=0x95be96;base=0x234f4e;break;
    }
    int light=limit(cave_brightness(g)*16+16,32,256);
    color_ramp(sky_rgb(0x061633,top,light),sky_rgb(0x020a24,base,light),lens_pixels(g)*2);
}
static void sky_colors(const Game *g){
    if(g->underwater){water_colors(g);return;}
    if(worker.cave.cover){
        cave_colors(g);
        return;
    }
    if(g->region==END&&(g->visuals&SHOW_SKY)){
        /* A pale amethyst horizon keeps the wings readable against the
         * void. Anchor the atmosphere to elevation through all lenses. */
        color_ramp(0x2c213f,0x806189,lens_pixels(g)*2);
        return;
    }
    if(g->region||!(g->visuals&SHOW_SKY)){
        worker.ramp_span=0;
        for(unsigned v=0;v<16;v++)scene->horizon[v]=g->region==1?0x5963:g->region==2?0x2108:
            g->light<7?0x10e7:((11+v)<<11)|((37+v)<<5)|31;
        for(int i=0;i<256;i++)scene->sky_ramp[i]=scene->horizon[15-limit(i/14,0,15)];
        return;
    }
    int sun=g->clock<12000?(int)g->clock:24000-(int)g->clock;
    /* Change at discrete intervals. A motionless, clear daytime view
     * keeps its existing terrain cache and exact palette. */
    int day=limit((sun-4100)/10,0,256)&~7;
    int warm=limit(256-abs(sun-5590)/6,0,256)&~7;
    unsigned top=sky_rgb(0x0b1430,0x649bfb,day);
    unsigned base=sky_rgb(0x233659,0xcfd8ff,day);
    top=sky_rgb(top,0x50558d,warm/2);
    base=sky_rgb(base,0xffac77,warm);
    if(local_weather(g)!=SKY_DRY){
        top=sky_rgb(top,0x62788d,day/2);base=sky_rgb(base,0x9faeba,day*3/4);
    }
    if(g->flash&&(g->visuals&WEATHER_FX)){
        int strength=limit(g->flash*24,0,128);
        top=sky_rgb(top,0xe9f6ff,strength);base=sky_rgb(base,0xe9f6ff,strength);
    }
    /* Map a half-pixel elevation index to RGB565. The display color
     * space limits smoothness naturally, without a 16-band staircase. */
    color_ramp(top,base,lens_pixels(g));
}
static void parameters(const Game *g,int draw){
    if(draw){
        sample_cave(g);
        sky_colors(g);
    }
    int focal=lens_pixels(g);
    if(scene->focal!=focal){
        scene->focal=focal;scene->spread=(FOCAL*256+focal-1)/focal;
#ifdef SHADE_STEP
        shade_init(scene);
#endif
    }
    scene->pos=eye_at(g);scene->pitch=g->player.pitch;scene->yaw=g->player.yaw;
    scene->sine_yaw=sinq(scene->yaw);scene->cosine_yaw=cosq(scene->yaw);
    scene->sine_pitch=sinq(scene->pitch);scene->cosine_pitch=cosq(scene->pitch);
    if(draw)scene->light=cave_brightness(g);
    scene->range=g->range;scene->underwater=g->underwater;
    const Level *w=g->world;scene->w=w->w;scene->h=w->h;scene->l=w->l;scene->layer=w->layer;
    scene->region=w->region;scene->roaming=w->land!=NULL;
    _Static_assert(sizeof scene->window==LAND_CELLS&&LAND_WIDTH==10,"ARM picking window");
    _Static_assert(LAND_CELLS*LAND_TALL*256<=MAX_WORLD*MAX_WORLD*MAX_WORLD,"tall world arena");
    if(w->land)memcpy(scene->window,w->land->slot,LAND_CELLS);
}
/* Additional creature tiles are cold until a visible face submits
 * a scanline. A bitmap avoids repeated copies across epochs. */
static uint8_t skin_pages[(SKIN_TILES-240+15)/16];
void need_skin(unsigned tile){
    if(tile<240||tile>=SKIN_TILES)return;
    unsigned page=(tile-240)>>4;
    if(skin_pages[page])return;
    unsigned first=page<<4,count=SKIN_TILES-240-first;
    if(count>16)count=16;
    uint8_t *target=scene->skins[first+240];
    memcpy(target,animals[first],count*256);
    if(!(scene->detail&1))for(unsigned j=0;j<count*256;j++)target[j]=actor_low[target[j]];
    skin_pages[page]=1;
}
#ifdef PRELIGHT_LAB
#include "../../tests/prelit.h"
#endif
#ifdef TOP_TOKEN
/* Slot 105 is an immutable classic tile. In its 14x14 transparent center,
 * each step stays transparent until a coordinate can hit an outer texel.
 * Outside the center, draw palette values >=64 or skip one zero.
 * An incompatible or replaced tile leaves the zero-bank fallback active. */
static void token_tile(uint8_t t[][256]){
    const uint8_t *src=t[105];
    t[3561][0]=0;
    for(unsigned k=0;k<256;k++){
        unsigned u=k&15,v=k>>4;
        if(src[k]&&(src[k]<64||(u>0&&u<15&&v>0&&v<15)))return;
    }
    for(unsigned by=0;by<4;by++)for(unsigned bx=0;bx<4;bx++){
        uint8_t *dst=t[3561+by*4+bx];
        unsigned sx=(bx==0||bx==3)?2:4,sy=(by==0||by==3)?2:4;
        for(unsigned k=0;k<256;k++){
            unsigned u=k&15,v=k>>4;
            unsigned count=1;
            if(u&&v&&u<15&&v<15){
                unsigned x=(bx<2?u-1:14-u)*sx;
                unsigned y=(by<2?v-1:14-v)*sy;
                count+=x<y?x:y;
            }
            dst[k]=src[k]?src[k]:count;
        }
    }
}
#endif


int session_open(int style){
    if(scene)return -1;
    /* This resets borrowed only for a new, zero-filled memfd. Parking
     * or restarting a display worker retains the old mapping and mark. */
    worker=(Session){.mem=-1,.feed=-1,.command=-1,.result=-1,.bx=-100,.stamp=-1};
    int wall_mode=getenv("MCL_WALLS")?atoi(getenv("MCL_WALLS")):0;
    if(!(style&1)||wall_mode<1||wall_mode>2)wall_mode=0;
#ifdef PRELIGHT_LAB
    if(set_bank(&wall_mode))return -1;
    size_t size=sizeof(Shared)+extra;
#else
    size_t size=sizeof(Shared)+(wall_mode?sizeof(scene->textures):0);
#endif
    worker.disabled=getenv("MCL_NOCACHE")!=NULL;
    worker.repack=getenv("MCL_REPACK")!=NULL;
    signal(SIGPIPE,SIG_IGN);
    int fd=memfd_create("mineclonia-world",MFD_CLOEXEC|MFD_ALLOW_SEALING);
    if(fd<0)return -1;
    if(ftruncate(fd,size)){close(fd);return -1;}
    fcntl(fd,F_ADD_SEALS,F_SEAL_SHRINK|F_SEAL_GROW|F_SEAL_SEAL);
    void *v=mmap(NULL,size,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    if(v==MAP_FAILED){close(fd);return -1;}
    scene=v;worker.mem=fd;scene->detail=style;clear_overlays();
    for(unsigned n=0;n<6;n++){
        unsigned a=n>>1,u=a==2?0:a+1,b=a==0?2:a-1;
        unsigned light=n==3?0:n==2?3:a==0?2:1;
        scene->face_lookup[n]=u|(b<<2)|(light<<4);
    }
    scene->wall_layout=wall_mode;scene->focal=FOCAL;scene->spread=256;
    static const InvZ inverse=
#include "inverse.inc"
    ;
    memcpy(&scene->inv,&inverse,sizeof inverse);
#ifdef SHADE_STEP
    shade_init(scene);
#endif
    for(unsigned i=0;i<ITEMS;i++){
        int f=item[i].flags;
        scene->material[i]=(i&&!(f&LIQUID)?1:0)|((f&(CUTOUT|PLANT))||on_rail(i)||component[i]==SW_DUST?2:0)|((f&LIGHT)?4:0);
    }
    scene->material[ARMOR_STAND]&=~1;
    _Static_assert(sizeof actors==240*256&&sizeof actors+sizeof animals==sizeof scene->skins&&SKIN_TILES<=4096,"texture banks");
    memset(skin_pages,0,sizeof skin_pages);
    memcpy(scene->skins,actors,sizeof actors);
    if(!(style&1))for(unsigned i=0;i<sizeof actors;i++)
        ((uint8_t*)scene->skins)[i]=actor_low[((uint8_t*)scene->skins)[i]];
    if(style&1){
        memcpy(scene->palette,indexed_palette,sizeof indexed_palette);
        _Static_assert(sizeof game_images<=(3561-128)*256,"leave room for ornament and turn tiles");
        memcpy(&scene->textures[128],game_images,sizeof game_images);
        /* The supplied sliding saw uses the bottom seven rows of its
         * own tile. Move that window to the top of the cell before the
         * wall transpose, so the normal position-based UVs line up. */
        const uint8_t *top=scene->textures[node_art[STONECUTTER][3]-1];
        for(int r=0;r<16;r++)for(int c=0;c<16;c++)
            scene->textures[CUTTER_CROSS-1][16*r+c]=top[16*(15-c)+r];
        unsigned blade=node_art[STONECUTTER][4];
        if(blade>128&&blade<=128+sizeof game_images/256){
            uint8_t *tile=scene->textures[blade-1];
            memcpy(tile,tile+9*16,7*16);memset(tile+7*16,0,9*16);
        }
        for(int i=0;i<128;i++)memcpy(scene->textures[i],indexed_tiles[tile_index[i]],256);
        kit_tiles();
        /* Keep one copy of the held rod without the dangling hook.
         * No per-frame texture changes while the renderer is reading. */
        _Static_assert(sizeof game_images<=(CAST_SHAFT-128)*256,"reserve cast tile");
        int rod=icon_tile(ROD);
        if(rod)for(int i=0;i<256;i++)
            scene->textures[CAST_SHAFT][i]=loose_hook_texel(i&15,i>>4)?0:scene->textures[rod-1][i];
#ifdef TOP_TOKEN
        _Static_assert(sizeof game_images<=(3561-128)*256,"reserve sixteen token tiles");
        token_tile(scene->textures);
#endif
        for(int k=1;k<ITEMS;k++)for(int side=0;side<6;side++){
            int t=node_tile(k,side);
            if(t&&memchr(scene->textures[t-1],0,256)){scene->material[k]|=2;break;}
        }
    }
    if(style&1)for(int i=0;i<16;i++){
        int p=1956+2*i+2*(i>=9);
        unsigned tag=(i<<4)|11;
        scene->material[GLASS+1+i]=scene->material[p]=scene->material[p+1]=tag;
    }
    /* Glass uses the low nibble 11. Water transmits light but remains
     * non-targetable, so keep bit zero clear for the raycaster. */
    if(style&1){
        scene->material[WATER]=12;scene->material[FLOW_WATER]=28;
        scene->material[RIVER]=44;scene->material[RIVER_FLOW]=60;
    }
    make_atlas(scene);reset_water_light();current_haze=0;
    /* Development comparison uses a separate, identically aligned bank.
     * Mirror row order for the control and transpose only for variant 2.
     * The release path reserves and touches zero bytes for this test. */
#ifdef PRELIGHT_LAB
    if(wall_mode>=128)lit_bank(wall_mode-128);
    else
#endif
    if(wall_mode){
        uint8_t (*tiles)[256]=(void*)(scene+1);
        for(int i=0;i<3584;i++)for(int t=0;t<256;t++)
            tiles[i][wall_mode==1?t:(t>>4)|((t&15)<<4)]=scene->textures[i][t];
    }
    return 0;
}
static int result(int op){
    unsigned char ack=0;struct pollfd fd={worker.result,POLLIN,0};
    int status;
    do{status=poll(&fd,1,2500);}while(status<0&&errno==EINTR);
    return status==1&&read(worker.result,&ack,1)==1&&ack==op?0:-1;
}
#ifdef LENS_FRAME
/* The controller is already touching the group descriptors. Resolve the
 * six direction buckets here once per moving frame, leaving the small
 * worker's instruction space for perspective subdivision. */
static void visible_groups(Shared *s){
    int sy=s->sine_yaw,cy=s->cosine_yaw,sp=s->sine_pitch,cp=s->cosine_pitch;
    for(int i=0;i<s->ngroups;i++){
        Group *f=&s->group[i];
        int x=UNIT(f->x)-s->pos.x,y=UNIT(f->y)-s->pos.y,z=UNIT(f->z)-s->pos.z;
        Fx d=times(x,sy)+times(z,cy),pz=times(d,cp)+times(y,sp);
        int r=UNIT(f->radius+2);
        if(pz+r<ZNEAR||pz-r>UNIT(s->range+2)){f->allowed=0;continue;}
        Fx px=times(x,cy)-times(z,sy),py=times(y,cp)-times(d,sp);
        int far=((pz+r+255)>>8)*s->spread;
        int left=far+r,top=(far>>1)+(far>>4)+r;
        if(px< -left||px>left||py< -top||py>top){f->allowed=0;continue;}
        int allow=f->directions;
        if(x>=UNIT(8))allow&=~2;
        if(x<= -UNIT(8))allow&=~1;
        if(y>=UNIT(8))allow&=~8;
        if(y<= -UNIT(8))allow&=~4;
        if(z>=UNIT(8))allow&=~32;
        if(z<= -UNIT(8))allow&=~16;
        f->allowed=allow;
    }
}
#endif
int session_command(int op){
    if(!scene)return -1;
#ifdef LENS_FRAME
    if((op==CMD_DRAW||op==CMD_FRAME)&&scene->retain!=2)visible_groups(scene);
#endif
#if defined(SHADE_ROWS) || defined(SHADE_STEP)
    if(op==CMD_DRAW||op==CMD_FRAME)shade_prepare(scene);
#endif
#ifdef ENGINE_REFERENCE
    if(op==CMD_RAY)core_ray(scene);
    else if(op==CMD_DRAW||op==CMD_FRAME)core_draw(scene);
    return 0;
#else
    unsigned char c=op;ssize_t n;
    do n=write(worker.command,&c,1);while(n<0&&errno==EINTR);
    return n==1?(op==CMD_STOP?0:result(op)):-1;
#endif
}
#ifndef ENGINE_REFERENCE
static void run_child(int mem,int in,int out,int f0,int f1){
    int n=f0<0?3:f1<0?4:5;
    if(n==5&&worker.feed>=0)n++;
    int fd[]={mem,in,out,f0,f1,worker.feed};
    if(prctl(PR_SET_PDEATHSIG,SIGKILL)||getppid()==1)_exit(111);
    for(int i=0;i<n;i++){fd[i]=fcntl(fd[i],F_DUPFD_CLOEXEC,12);if(fd[i]<0)_exit(112);}
    for(int i=0;i<n;i++)if(dup2(fd[i],3+i)<0)_exit(113);
    struct rlimit rt={.rlim_cur=180000,.rlim_max=250000};
    if(setrlimit(RLIMIT_RTTIME,&rt))_exit(114);
    /* Equivalent to chrt -f 99 and nice -n -20 for only the bounded worker.
     * A pipe read blocks after every command. No real-time main/UI process. */
    /* A FIFO client starves the WMT completion thread during overlapped
     * VDMA. Leave it schedulable by default on the GE path. */
    if(f0>=0&&!getenv("MCL_EMULATE")&&!getenv("MCL_NORMAL")&&
        (!worker.async||getenv("MCL_FIFO"))){
        struct sched_param policy={.sched_priority=99};
        if(setpriority(PRIO_PROCESS,0,-20)<0||sched_setscheduler(0,SCHED_FIFO,&policy)<0)
            perror("renderer priority");
    }
    const char *path=getenv("MCL_ENGINE");
    if(!path)path="/usr/bin/voxel_engine";
    if(getenv("MCL_EMULATE"))execlp("qemu-arm","qemu-arm","-cpu","arm926",path,(char*)NULL);
    else execl(path,"voxel_engine",(char*)NULL);
    _exit(115);
}
#endif
#ifdef START_TABLES
/* Build once, before the child is started. through[] is scratch on
 * entry and may be reused as soon as CMD_INIT has been acknowledged.
 * Always refresh on restart, even when a new display uses a different
 * wide-output mode. The small atlas still owns its 128 HUD icons. */
static void startup_tables(Shared *s){
    static const uint16_t seeds[64]={
#include "seeds.inc"
    };
    memcpy(s->startup.seeds,seeds,sizeof seeds);
    int full=s->detail&1;
    if(!full)memcpy(&s->startup.table,&s->ready,sizeof(Tables));
    unsigned colors=full?256u:64u;
    for(unsigned level=0;level<16;level++)for(unsigned i=0;i<colors;i++){
        unsigned idx=(i-1)&(colors-1);
        if(full){
            uint32_t p=s->ready.light[level][i];
            unsigned slot=idx*16+level;
            s->startup.table.light[slot>>8][slot&255]=p;
            if((s->bits&WIDE_PAIR)&&(!START_TABLES||slot<4080))
                s->pairs[slot+START_TABLES]=p|(p<<16);
        }else{
            unsigned slot=idx*16+level;
            s->startup.table.small.light[slot>>6][slot&63]=s->ready.small.light[level][i];
        }
    }
}
#endif
int session_start(int f0,int f1,int bpp,int pitch,int size,int start){
    if(!scene||worker.opened)return -1;
#ifdef FEED_ROWS
    feed_reset();
#endif
    scene->bits=bpp|(f1>=0?256:0)|((f1>=0&&f0==f1)?512:0);
    if(f0>=0&&f1>=0&&worker.feed>=0)scene->bits|=WIDE_PAIR;
    scene->pitch_bytes=pitch;scene->memlen=size;scene->start=start;
    scene->alive=0;scene->commands=ENGINE_ABI;
    if(size&&(f0<0||(bpp!=16&&bpp!=32)||pitch<800*(bpp/8)||pitch%4||start<0||
              (int64_t)pitch*480+start>size))return -1;
#ifdef START_TABLES
    startup_tables(scene);
#endif
#ifdef ENGINE_REFERENCE
    core_init(scene);
#else
    int in[2],out[2];
    if(pipe2(in,O_CLOEXEC))return -1;
    if(pipe2(out,O_CLOEXEC)){close(in[0]);close(in[1]);return -1;}
    pid_t p=fork();
    if(!p)run_child(worker.mem,in[0],out[1],f0,f1);
    close(in[0]);close(out[1]);
    worker.command=in[1];worker.result=out[0];worker.pid=p;
    if(p<0||result(CMD_INIT)||scene->alive!=ENGINE_READY){
        fprintf(stderr,"No valid engine handshake (%ld, %x)\n",(long)p,scene->alive);
        session_drop();return -1;
    }
#endif
    worker.opened=1;return 0;
}
void session_drop(void){
    worker.direct_source=NULL;worker.mirror=NULL;
    if(worker.pid>0){
        if(worker.opened)session_command(CMD_STOP);
        int st=0;
        for(int n=0;n<50;n++){
            pid_t p=waitpid(worker.pid,&st,WNOHANG);
            if(p==worker.pid||p<0){worker.pid=0;break;}
            usleep(2000);
        }
        if(worker.pid>0){kill(worker.pid,SIGKILL);waitpid(worker.pid,&st,0);}
        if(WIFSIGNALED(st))fprintf(stderr,"Engine signal %d\n",WTERMSIG(st));
        else if(WEXITSTATUS(st))fprintf(stderr,"Engine exit %d\n",WEXITSTATUS(st));
        worker.pid=0;
    }
    if(worker.command>=0)close(worker.command);
    if(worker.result>=0)close(worker.result);
    worker.command=worker.result=-1;worker.opened=0;
    worker.cached=0;worker.last.rev=0;
}
void session_close(void){
    session_drop();
#ifdef PRELIGHT_LAB
    if(scene)munmap(scene,sizeof(Shared)+extra);
#else
    if(scene)munmap(scene,sizeof(Shared)+(scene->wall_layout?sizeof(scene->textures):0));
#endif
    if(worker.mem>=0)close(worker.mem);
    worker.mem=-1;worker.borrowed=0;scene=NULL;
}
int session_report(const char *path){
    if(worker.pid<1)return -1;
    char file[100];snprintf(file,sizeof file,"/proc/%ld/maps",(long)worker.pid);
    FILE *in=fopen(file,"r"),*out=path?fopen(path,"w"):stdout;
    if(!in||!out){if(in)fclose(in);if(out&&path)fclose(out);return -1;}
    char line[256];
    while(fgets(line,sizeof line,in))fputs(line,out);
    fclose(in);
    snprintf(file,sizeof file,"/proc/%ld/status",(long)worker.pid);
    in=fopen(file,"r");
    if(in){while(fgets(line,sizeof line,in))if(!strncmp(line,"Vm",2)||!strncmp(line,"Rss",3))fputs(line,out);fclose(in);}
    if(path)fclose(out);
    return 0;
}
/* World-space support planes in Q13, with a guard on both FOV axes.
 * Q13 fits the signed ARM halfword DSP instructions for every pitch. */
static void camera_planes(void){
    Fx sy=scene->sine_yaw,cy=scene->cosine_yaw,sp=scene->sine_pitch,cp=scene->cosine_pitch;
    Fx forward[]={times(sy,cp),sp,times(cy,cp)};
    Fx right[]={cy,0,-sy},up[]={-times(sy,sp),cp,-times(cy,sp)};
    for(int i=0;i<4;i++){
        Plane *p=scene->planes+i;
        for(int j=0;j<3;j++){
            int v=i<2?right[j]:up[j],f=forward[j];
            /* Keep paired plane sums constant so the row and column
             * coverage tightening coefficients stay conservative. */
            v=(v*scene->focal)/FOCAL;
            if(i>=2)f=(f>>1)+(f>>4);
            int n=(f+((i&1)?-v:v)+4)>>3;
            p->n[j]=n;p->up[j]=n>0?n:0;
        }
    }
}
/* A source word has two equal RGB565 halves. Recover only tiles that
 * are actually read or overwritten by the game UI, and never reload
 * pixels that already have a crosshair, glow or text on top of them.
 * Readback and CPU fallback explicitly materialize the whole image. */
void narrow_span(int y,unsigned mask){
    unsigned bits=mask&worker.missing[y];
    worker.missing[y]&=~bits;
    while(bits){
        int x,n=take16(&bits,&x);
        const uint32_t *in=worker.mirror+400*y+x;
        Pixel *out=view+400*y+x;
        for(int j=0;j<n;j++)out[j]=(Pixel)in[j];
    }
}
void narrow_all(void){
    if(!worker.mirror)return;
    for(int y=0;y<240;y++)if(worker.missing[y])narrow_span(y,~0u);
    worker.mirror=NULL;
}
#include "surface.h"
int session_render(Game *g){
    if(session_prepare(g))return -1;
    parameters(g,1);
    Camera now={scene->pos,scene->yaw,scene->pitch,scene->range,scene->light,
        scene->region,scene->underwater,worker.revision,scene->focal,
        scene->horizon[0]|((uint32_t)scene->horizon[15]<<16)};
    int new_haze=0;
#if defined(START_TABLES) && defined(LENS_FRAME)
    if(scene->detail&1){
        int ambient=6-(((15-scene->light)*86)>>8);
        unsigned medium=(unsigned)scene->underwater;
        unsigned haze=ambient<6||worker.cave.cover||medium?
            (medium<<20)|(((unsigned)ambient+1)<<16)|scene->horizon[15]:0;
        if(current_haze!=haze){
            /* The sort and glass stages reuse these bytes after the
             * worker copies its palette. Invalidate retained frames. */
            tint_atlas(scene,haze?scene->horizon[15]:0xbe7d,ambient,medium,current_haze>>20);
            reset_water_light();startup_tables(scene);scene->bits|=NEW_LIGHT;
            new_haze=1;current_haze=haze;
        }
    }
#endif
    int stable=!new_haze&&!worker.folded&&!worker.disabled&&worker.revision&&!memcmp(&worker.last,&now,sizeof now);
    scene->retain=!stable?0:worker.cached?2:1;
    if(scene->retain!=2)camera_planes();
    worker.last=now;
    unsigned damage[240];
    if(scene->retain!=2)memset(scene->glaze,0,sizeof scene->glaze);
    projecting(g);
    int detail=outfit_depth(g);
    if(scene->panes&&scene->retain==2)
        for(int y=0;y<240;y++)damage[y]=scene->dirty[y]|scene->actor_mask[y];
    int64_t t0=ns();
    /* The previous GE job can be reading its bank for this entire
     * render. A menu, a retained view or actor-only flush must never
     * touch that bank. Only hand off after a complete render. */
    worker.mirror=NULL;
    scene->bits&=~(WIDE_DRAW|WIDE_UPPER|WIDE_THIN);
    if(!stable&&(scene->bits&WIDE_PAIR))
        scene->bits|=WIDE_DRAW|(worker.bank?0:WIDE_UPPER);
    if(worker.direct_source&&(scene->bits&WIDE_DRAW))scene->bits|=WIDE_THIN;
    int failed=session_command(CMD_DRAW);
    scene->bits&=~NEW_LIGHT;
    worker.prepared_feed=(scene->bits&WIDE_DRAW)&&!failed?scene->seq:0;
#ifdef FEED_ROWS
    if((scene->bits&WIDE_DRAW)&&!worker.prepared_feed)feed_reset();
#endif
    int thin=scene->bits&WIDE_THIN;
    scene->bits&=~(WIDE_DRAW|WIDE_THIN);
    if(failed)return -1;
    if(thin){
        worker.mirror=worker.direct_source+96000*!!(scene->bits&WIDE_UPPER);
        for(int y=0;y<240;y++){
            unsigned row=scene->dirty[y];
            worker.missing[y]=(row&1)?(~row&0xffffff80u):0;
            scene->dirty[y]=(row&1)?0:row&0xffffff80u;
        }
    }
#ifdef FEED_ROWS
    if(worker.prepared_feed)kept_rows(!!(scene->bits&WIDE_UPPER));
#endif
    if(scene->retain!=2)worker.layer=scene->seq;
    if(detail)outfit_finish(g,current_haze);
    composite_marks();
    if(scene->panes)blend_windows(scene->retain==2?damage:NULL);
    worker.cached=stable&&!scene->overflow;
    worker.reused+=scene->retain==2;
    worker.render_us+=(ns()-t0)/1000;
    g->stats=scene->stats;g->aim=display_aim(g,precise_aim(g,scene->aim));worker.overflow+=scene->overflow;
    return 0;
}
Aim ray(const Game *g){
    if(!scene||!worker.opened)return (Aim){0};
    parameters(g,0);
    if(session_command(CMD_RAY))return (Aim){0};
    return display_aim(g,precise_aim(g,scene->aim));
}
