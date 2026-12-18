/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The ARM worker keeps clipped glass traps in the unused far_z links
 * and, only on frames with glass, exposes final actor + terrain depths.
 * Compositing costs nothing per opaque pixel on the usual village path. */
#include "session.h"
#include "actor_math.h"
#include "glass.inc"
#include <string.h>
#include <stdlib.h>

typedef struct {
    Fx z,dz,u,v,du,dv;
    unsigned tint;
    uint16_t end,next;
} Glaze;
static inline unsigned expand565(unsigned p){return (p|(p<<16))&0x07e0f81fu;}
static inline unsigned tint565(unsigned a,unsigned b,unsigned n){
    unsigned p=((a*(32-n)+b*n+0x02008010u)>>5)&0x07e0f81fu;
    return (p|(p>>16))&65535;
}
/* Only the four liquid kinds use these slots. Leave unused pages cold.
 * Resolve the palette once for a whole UV tile. A different side texture
 * or a daylight change revalidates before use, even on a retained view. */
static unsigned water_colors[64][256] __attribute__((aligned(32)));
static uint16_t water_ids[64];
void reset_water_light(void){memset(water_ids,0,sizeof water_ids);}
static const unsigned *water_tile(unsigned key){
    unsigned index=(key>>16)&4095,slot=((key>>24)&48)|((key>>12)&15);
    if(water_ids[slot]!=index+1){
        water_ids[slot]=index+1;
        const uint8_t *tile=scene->textures[index];
        const uint16_t *pal=scene->ready.light[slot&15];
        for(int i=0;i<256;i++)water_colors[slot][i]=expand565(pal[tile[i]]);
    }
    return water_colors[slot];
}
/* (32-a)*base+a*water, with the original RGB565 rounding, modulo
 * unsigned 32-bit arithmetic. Horizontal surfaces have constant depth. */
#if defined(__arm__) && !defined(C_WATER_SPANS)
_Static_assert(offsetof(Glaze,u)==8&&offsetof(Glaze,dv)==20,"water coordinates");
extern void over_water(Pixel *,const uint32_t *,int,const unsigned *,const Glaze *,unsigned,unsigned);
/* ceil((17 << 12) / (2*d*d)) for distances 1..32. */
static const uint16_t deep_limit[33]={0,34816,8704,3869,2176,1393,968,711,544,430,349,288,242,207,178,155,136,121,108,97,88,79,72,66,61,56,52,48,45,42,39,37,34};
#endif
static inline void submerged(Pixel *out,const uint32_t *depth,int len,const unsigned *tex,
                             const Glaze *s,unsigned epoch,unsigned step){
    unsigned top=s->z+(epoch<<10),dist=s->tint&4095,slope=2*dist*dist;
#if defined(__arm__) && !defined(C_WATER_SPANS)
    if(!step&&len>=6){
        unsigned cutoff=deep_limit[dist],gap=(unsigned)s->z>>10;
        if(gap<cutoff)cutoff=gap;
        if(cutoff<=32768){
            over_water(out,depth,len,tex,s,top>>10,(cutoff<<16)|slope);
            return;
        }
    }
#endif
    unsigned u=s->u,v=s->v,du=s->du,dv=s->dv;
    for(int i=0;i<len;i++){
        unsigned z=top>>10,b=depth[i]>>12;
        if(z>b){
            unsigned c=tex[((u>>12)&15)|((v>>8)&240)];
            unsigned base=expand565(out[i]);
            unsigned density=b<=epoch?17:((z-b)*slope)>>12;
            unsigned a=11+(density<17?density:17);
            unsigned p=(((base<<5)+(c-base)*a+0x02008010u)>>5)&0x07e0f81fu;
            out[i]=(Pixel)(p|(p>>16));
        }
        u+=du;v+=dv;top+=step;
    }
}
static inline int edge_pixel(int p){return limit((p+32767)>>16,0,400);}
/* A row usually has one visible layer and dozens of adjacent samples.
 * Sort at span boundaries and advance by whole runs. Skip old pixels in
 * a retained frame, even when a moving creature exposes part of a pane. */
static inline void band(Glaze *s,Pixel *out,const uint32_t *depth,unsigned epoch,int len,int write){
    Fx u=s->u,v=s->v,z=s->z;
    if(write){
        unsigned key=z+(epoch<<10),d=s->dz;
        if(s->tint&0x80000000u){
            /* Water retains the supplied texels. The inverse-depth gap
             * between the surface and the first opaque sample approximates
             * the optical path. Scale by squared distance once per span. */
            const unsigned *tex=water_tile(s->tint);
            if(!d)submerged(out,depth,len,tex,s,epoch,0);
            else submerged(out,depth,len,tex,s,epoch,d);
            s->z+=s->dz*len;s->u+=s->du*len;s->v+=s->dv*len;
            return;
        }
        for(int i=0;i<len;i++){
            if((key>>10)>(depth[i]>>12)){
                unsigned uv=((u>>12)&15)|((v>>8)&240);
                out[i]=tint565(expand565(out[i]),s->tint,coverage[uv]);
            }
            key+=d;u+=s->du;v+=s->dv;
        }
        s->z=(Fx)(key-(epoch<<10));s->u=u;s->v=v;
    }else{
        s->z+=s->dz*len;s->u+=s->du*len;s->v+=s->dv*len;
    }
}
static void composite(uint16_t *head,uint32_t *starts,Glaze *v,int x,int r,int y,unsigned dirty){
    uint16_t active=0;
    Pixel *out=scene->surface+y*400;
    int event=x;
    while(x<r){
        if(x==event){
            for(int i=head[x];i;){
                int n=v[i].next;
                uint16_t *p=&active;
                while(*p&&v[*p].z<v[i].z)p=&v[*p].next;
                v[i].next=*p;*p=i;i=n;
            }
            /* A sparse start map avoids searching every pixel of a
             * broad lake or pane for the next span. */
            unsigned word=(unsigned)x>>5;
            starts[word]&=~(0x80000000u>>(x&31));
            while(word<13&&!starts[word])word++;
            event=word==13?r:(int)(word*32+__builtin_clz(starts[word]));
        }
        int stop=event;
        if(!active){x=stop;continue;}
        for(int i=active;i;i=v[i].next)if(v[i].end<stop)stop=v[i].end;
        unsigned bit=0x80000000u>>(x>>4);
        if(dirty!=~0u){
            int e=(x+16)&~15;
            if(e<stop)stop=e;
        }
        uint16_t *p=&active;
        while(*p){
            Glaze *s=v+*p;
            band(s,out+x,scene->through[y]+x,scene->epochs[y],stop-x,(dirty&bit)!=0);
            if(s->end==stop)*p=s->next;
            else p=&s->next;
        }
        x=stop;
    }
}
void blend_windows(const unsigned *damage){
    uint16_t rows[240]={0},head[400];
    unsigned top=240,bottom=0,count=1;
    for(unsigned i=scene->panes;i;i=scene->edges[i].far_z)count++;
    /* Borrow no texture or actor storage. Retained frames need to reuse
     * every projected edge, including its starting X and first row. */
    typedef struct {Glaze span;uint16_t next,id;} Entry;
    Entry local[64],*scratch=count<=64?local:malloc(count*sizeof(Entry));
    if(!scratch){scene->overflow++;return;}
    Glaze *spans=(Glaze *)(void *)scratch;
    uint16_t *link=(uint16_t *)(spans+count),*id=link+count;
    unsigned idx=0;
    for(unsigned i=scene->panes;i;i=scene->edges[i].far_z){
        const Trap *t=scene->edges+i;
        unsigned y=t->next;
        if(y<top)top=y;
        if(t->stop>bottom)bottom=t->stop;
        id[++idx]=i;link[idx]=rows[y];rows[y]=idx;
    }
    Fx sy=scene->sine_yaw,cy=scene->cosine_yaw,cp=scene->cosine_pitch,sp=scene->sine_pitch;
    Fx dx[3]={cy,0,-sy};
    Vec eye=scene->pos;
    unsigned active=0;
    for(int y=top;y<(int)bottom;y++){
        int L=400,R=0,m=0;
        Fx d=UNIT(120-y)-HALF,f=cp*scene->focal-times(d,sp);
        Fx dir[3]={times(sy,f)-cy*200+cy/2,sp*scene->focal+times(d,cp),times(cy,f)+sy*200-sy/2};
        for(unsigned i=rows[y];i;){
            unsigned n=link[i];link[i]=active;active=i;i=n;
        }
        if(!active)continue;
        unsigned dirty=damage?damage[y]:~0u;
        uint32_t starts[13]={0};
        unsigned list=active;active=0;
        while(list){
            unsigned i=list;
            const Trap *t=scene->edges+id[i];
            list=link[i];
            if(y+1<t->stop){link[i]=active;active=i;}
            if(!dirty)continue;
            int dy=y-t->next;
            int l=edge_pixel(t->l+t->dl*dy),r=edge_pixel(t->r+t->dr*dy),a=t->axis&3;
            if(l>=r||!(dirty&cover16(l,r)))continue;
            int n=r-l-1;
            Fx z=((int64_t)(dir[a]+dx[a]*l)*t->inv+32768)>>16,last=z+t->diz*n;
            if(z<=0||last<=0)continue;
            Fx iz=inv_pos(z),back=inv_pos(last),x=dir[0]+cy*l,w=dir[2]-sy*l;
            Fx u=times(a?x:w,iz),v=times(a==1?w:-dir[1],iz);
            Fx du=times(cy,iz),dv=times(-sy,iz);
            if(a!=1&&n){
                Fx step=inv_z(&scene->inv,n);
                du=times(times(a?x+n*cy:w-n*sy,back)-u,step);
                dv=times(times(-dir[1],back)-v,step);
            }
            unsigned tint=expand565(filter[(t->tex>>4)&15]);
            int distance=(scene->focal*inv_pos((z+last)>>1))>>16;
            int level=6-((t->axis>>2)&3)-(((15-scene->light)*86)>>8);
            if(distance>scene->range-13)level+=((distance-scene->range+13)*3)>>2;
            level=limit(level,0,15);
            if(level<6)tint=expand565(tint565(tint,expand565(0x0823),24-4*level));
            if(level>6)tint=expand565(tint565(tint,expand565(0xbe7d),((level-6)*228)>>6));
            if(t->tex&4){
                static const Kind kinds[4]={WATER,FLOW_WATER,RIVER,RIVER_FLOW};
                int tile=node_tile(kinds[(t->tex>>4)&3],a==1?3:a*2);
                if(!tile)tile=node_tile(WATER,3);
                if(!tile)continue;
                unsigned dist=limit(distance+1,1,32);
                tint=0x80000000u|(((t->tex>>4)&3u)<<28)|((unsigned)(tile-1)<<16)|((unsigned)level<<12)|dist;
            }
            uint32_t bit=0x80000000u>>(l&31);
            if(!(starts[l>>5]&bit))head[l]=0;
            starts[l>>5]|=bit;
            spans[++m]=(Glaze){z,t->diz,u+(a?eye.x:eye.z),v+(a==1?eye.z:-eye.y),
                               du,dv,tint,r,head[l]};
            head[l]=m;
            if(l<L)L=l;
            if(r>R)R=r;
        }
        if(m)composite(head,starts,spans,L,R,y,dirty);
    }
    if(scratch!=local)free(scratch);
}
