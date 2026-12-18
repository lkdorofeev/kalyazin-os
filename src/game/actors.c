/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Oriented, articulated 3D boxes. Emit the same affine spans and inverse Z
 * as the terrain. Only the small inventory portrait draws locally. */
#include "play.h"
#include <stdlib.h>
#include <string.h>
enum { FRONT,SIDE,CROWN,BACK,TORSO,RIB,SPINE,LEG,ARM,NOSE,DETAIL,REAR };
typedef struct {Vec p;Fx u,v;} Vertex;
typedef struct {Fx x,u,v,iz;} Attr;
typedef struct {Attr a;int y;} End;
static Game *active;
static Vec origin,ex,ey,ez;
static Fx sy,cy,sp,cp;
static int bank,light,extra,lens,flashing;
static const Animal *costume;
enum { PORTRAIT_W=54,PORTRAIT_H=80,LEFT_EDGE=200-PORTRAIT_W/2,TOP_EDGE=120-PORTRAIT_H/2 };
typedef struct {int x,y;uint16_t depth[PORTRAIT_H][PORTRAIT_W];} Portrait;
static Portrait *portrait;
static void scan(End *end,int n,int top,int bottom,int tile,int color,Portrait *p);
/* The looking-down silhouette can extend above the projected head. Keep
 * the actual upper scanline without walking the model a second time. */
static int named_ceiling;
static uint8_t named_top[MAX_MOBS];
int creature_top(int i){return named_top[i];}
static void portrait_row(Portrait *p,int y,Attr a,Attr b,int tile,int level);
static int impact_tile(int tile,int art);
int seasonal_climate(const Game *,int,int,int);
static int climate_coat(const Game *,const Mob *);
static int coat_tile(int,int *);
static int collar_tile(int,int *);
#define COLLAR_TAG 0x10000000
#define COLLAR_KEY 0xc7000000u
#include "actor_math.h"
#include "player_skin.inc"
static inline Vec plus(Vec a,Vec b){return (Vec){a.x+b.x,a.y+b.y,a.z+b.z};}
static inline Vec minus(Vec a,Vec b){return (Vec){a.x-b.x,a.y-b.y,a.z-b.z};}
static inline Vec scale(Vec v,Fx s){return (Vec){times(v.x,s),times(v.y,s),times(v.z,s)};}
static inline Fx dot(Vec a,Vec b){return times(a.x,b.x)+times(a.y,b.y)+times(a.z,b.z);}
static inline Vec camera(Vec p){
    Fx z=times(p.x,sy)+times(p.z,cy);
    return (Vec){times(p.x,cy)-times(p.z,sy),times(p.y,cp)-times(z,sp),times(z,cp)+times(p.y,sp)};
}
static inline int edge_pix(Fx x){return (x+32767)>>16;}
#if defined(__arm__) && !defined(C_RIG)
#define ARM_RIG
typedef struct {ActorSpan *pool;uint16_t *heads;uint32_t *dirty;int *written;} Brush;
static Brush brush;
_Static_assert(sizeof(End)==20&&offsetof(End,y)==16&&sizeof(Brush)==16&&sizeof(ActorSpan)==32&&MAX_ACTOR==16384,"ARM pose offsets");
extern void actor_poly(const End *end,int n,unsigned top_bottom,unsigned tags,const Brush *brush);
#endif
static inline Attr interp(Attr a,Attr b,Fx f){
    return (Attr){a.x+times(b.x-a.x,f),a.u+times(b.u-a.u,f),
                  a.v+times(b.v-a.v,f),a.iz+times(b.iz-a.iz,f)};
}

#ifndef ARM_RIG
static inline void emit(int y,Attr a,Attr b,int tile,int level){
    int x0=limit(edge_pix(a.x),0,400),x1=limit(edge_pix(b.x),0,400);
    if((unsigned)y>=240||x1<=x0||active->actor_spans+1>=MAX_ACTOR)return;
    int i=++active->actor_spans;
    ActorSpan *s=&scene->spans[i];
    Fx inv=inv_pos(b.x-a.x);
    Fx off=times(UNIT(x0)+HALF-a.x,inv);
    *s=(ActorSpan){a.u+times(b.u-a.u,off),a.v+times(b.v-a.v,off),
        times(b.u-a.u,inv),times(b.v-a.v,inv),
        a.iz+times(b.iz-a.iz,off),x1-x0>1?times(b.iz-a.iz,inv):0,
        x0,(x1-x0)|((tile>>8)<<12),scene->actor_row[y],tile,level};
    scene->actor_row[y]=(uint16_t)i;
    scene->actor_mask[y]|=cover16(x0,x1);
}
#endif
static inline Vertex at_near(Vertex a,Vertex b){
    Fx t=times(ZNEAR-a.p.z,inv_pos(b.p.z-a.p.z));
    Vec p=plus(a.p,scale(minus(b.p,a.p),t));
    p.z=ZNEAR;
    return (Vertex){p,a.u+times(b.u-a.u,t),a.v+times(b.v-a.v,t)};
}
/* Long beams and broad wings can intersect the near plane well outside
 * the screen. Clip in camera space before converting to Q16 screen X and
 * Y. A guard band keeps both coordinates and edge differences in range. */
static Fx limit_plane(Vec p,int side){
    Fx v=side&2?p.y:p.x;return p.z*32+((side&1)?-v:v);
}
static int guard_clip(Vertex *pts,int n){
    Vertex buf[12];
    for(int side=0;side<4;side++){
        int count=0;
        for(int i=0,j=n-1;i<n;j=i++){
            Vertex a=pts[j],b=pts[i];
            Fx da=limit_plane(a.p,side),db=limit_plane(b.p,side);
            if((da<0)!=(db<0)){
                Fx t=ratio(da,da-db);
                Vec pos=plus(a.p,scale(minus(b.p,a.p),t));
                if(count>=12)return 0;
                buf[count++]=(Vertex){pos,a.u+times(b.u-a.u,t),a.v+times(b.v-a.v,t)};
            }
            if(db>=0){if(count>=12)return 0;buf[count++]=b;}
        }
        if(count<3)return 0;
        n=count;memcpy(pts,buf,sizeof(Vertex)*n);
    }
    return n;
}
static void polygon(End *end,int n,int tile,int shade);
/* A few meshes entirely filling the lens can produce more spans than
 * fit in the fixed queue. Fold a complete batch into the existing static
 * view buffer. Never allocate another framebuffer or truncate a face.
 * Newer spans win ties among actors, terrain wins ties against actors. */
void fold_actors(Game *g){
    unsigned shift=(scene->detail&1)?8:6;
    for(int y=0;y<240;y++){
        unsigned index=scene->actor_row[y];if(!index)continue;
        uint32_t *row=scene->ground[y];
        if(!(scene->actor_mask[y]&1)){
            memset(row,0,sizeof scene->ground[y]);scene->actor_mask[y]|=1;
        }
        unsigned next=0;
        do{
            ActorSpan *a=scene->spans+index;unsigned old=a->next;
            a->next=next;next=index;index=old;
        }while(index);
        for(;next;){
            const ActorSpan *a=scene->spans+next;
            unsigned handle=a->tex|((a->n>>12)<<8);
            const uint8_t *tex=a->light&128?scene->textures[handle]:scene->skins[handle];
            uint32_t u=a->u,v=a->v,iz=a->iz;
            uint32_t shade=(a->light&15)<<shift;
            uint32_t *dst=row+a->x;
            for(int n=a->n&4095;n;n--,u+=a->du,v+=a->dv,iz+=a->diz,dst++){
                unsigned key=iz>>10;
                if(key<(*dst>>12))continue;
                unsigned sample=tex[((v>>8)&240)|((u>>12)&15)];
                if(sample)*dst=(key<<12)|shade|sample;
            }
            next=a->next;
        }
        scene->actor_row[y]=0;
    }
    worker.folded+=g->actor_spans;g->actor_spans=0;
}
static void face(Vec a,Vec b,Vec c,Vec d,int tile,int shade){
    Vertex corners[4]={{a,0,0},{b,65535,0},{c,65535,65535},{d,0,65535}};
    Vertex points[12];int n=0;
    for(int i=0,j=3;i<4;j=i++){
        Vertex l=corners[j],r=corners[i];
        if((l.p.z<ZNEAR)!=(r.p.z<ZNEAR))points[n++]=l.p.z<ZNEAR?at_near(l,r):at_near(r,l);
        if(r.p.z>=ZNEAR)points[n++]=r;
    }
    if(n<3)return;
    for(int i=0;i<n;i++){
        Vec p=points[i].p;
        if(abs(p.x)>32*p.z||abs(p.y)>32*p.z){
            n=guard_clip(points,n);
            if(n<3)return;
            break;
        }
    }
    End end[12];
    for(int i=0;i<n;i++){
        Vertex v=points[i];
        Fx iz=lens*inv_pos(v.p.z);
        Attr p={UNIT(200)+times(v.p.x,iz),v.u,v.v,iz};
        Fx q=UNIT(120)-times(v.p.y,iz);
        end[i]=(End){p,q};
    }
    polygon(end,n,tile,shade);
}
static void polygon(End *end,int n,int tile,int shade){
    /* Q16.16 rounding is monotone. Round four bounds once instead of
     * rounding both coordinates of every vertex, including clipped ones. */
    int top=UNIT(240),bottom=0,left=UNIT(400),right=0;
    for(int i=0;i<n;i++){
        int x=end[i].a.x,y=end[i].y;
        if(x<left)left=x;
        if(x>right)right=x;
        if(y<top)top=y;
        if(y>bottom)bottom=y;
    }
    top=limit(edge_pix(top),0,240);
    bottom=limit(edge_pix(bottom),0,240);
    left=edge_pix(left);right=edge_pix(right);
    if(left>=400||right<=0||left>=right||top>=bottom)return;
    if(top<named_ceiling)named_ceiling=top;
    if(bank==(FRIEND-1)*12&&extra<0&&!portrait){
        /* The world player still occupies twelve ordinary indexed tiles.
         * Transform into the packed face before handing it to the normal
         * rasterizer. A 1/64-texel inset keeps rounded UV off a seam. */
        unsigned face=tile;
        if(face>=36)return;
        int u=player_world[face].u<<12,v=player_world[face].v<<12;
        int w=player_uv[face].w,h=player_uv[face].h;
        for(int i=0;i<n;i++){
            Attr *a=&end[i].a;
            int x=face%6>=4?65535-a->u:a->u;
            a->u=u+limit((x*w)>>4,64,(w<<12)-64);
            a->v=v+limit((a->v*h)>>4,64,(h<<12)-64);
        }
        if(scene->detail&1)shade+=player_world[face].shade;
        tile=player_world[face].tile;
    }
    int color=limit(light-shade,0,15);
    if(extra>=0){tile=extra;color|=128;}else tile+=bank;
    if(portrait){
        scan(end,n,top,bottom,tile,(color&128)|limit(6-shade,0,15),portrait);
        return;
    }
    if(active->actor_spans+bottom-top>=MAX_ACTOR)fold_actors(active);
    if(tile>=4096)tile=tile&COLLAR_TAG?collar_tile(tile,&color):coat_tile(tile,&color);
    if(tile>=240&&!(color&128))need_skin(tile);
    if(flashing&&(scene->detail&1)){
        int red=impact_tile(tile,color&128);
        if(red>=0){tile=red;color|=128;}
    }
#ifdef ARM_RIG
    unsigned tag=((tile>>8)<<12)|((tile&255)<<16)|((unsigned)color<<24);
    actor_poly(end,n,top|(bottom<<16),tag,&brush);
#else
    scan(end,n,top,bottom,tile,color,NULL);
#endif
}
static void scan(End *end,int n,int top,int bottom,int tile,int color,Portrait *p){
    while(top<bottom){
        int stop=bottom,found=0;
        Attr row[2],step[2];
        for(int i=0,j=n-1;i<n;j=i++){
            End l=end[j],r=end[i];
            if(l.y>r.y){End sw=l;l=r;r=sw;}
            int y1=edge_pix(r.y);
            if(edge_pix(l.y)>top||y1<=top)continue;
            if(y1<stop)stop=y1;
            Fx inv=inv_pos(r.y-l.y);
            row[found]=interp(l.a,r.a,times(UNIT(top)+HALF-l.y,inv));
            step[found]=(Attr){times(r.a.x-l.a.x,inv),times(r.a.u-l.a.u,inv),
                times(r.a.v-l.a.v,inv),times(r.a.iz-l.a.iz,inv)};
            if(++found==2)break;
        }
        if(found!=2)return;
        int rev=row[0].x>row[1].x;
        for(;top<stop;top++){
#ifndef ARM_RIG
            if(!p)emit(top,row[rev],row[!rev],tile,color);
            else
#endif
            portrait_row(p,top,row[rev],row[!rev],tile,color);
            if(top+1>=stop){top++;break;}
            for(int j=0;j<2;j++){
                row[j].x+=step[j].x;row[j].u+=step[j].u;row[j].v+=step[j].v;
                row[j].iz+=step[j].iz;
            }
        }
    }
}
typedef struct {Fx x,y,iz;} ScreenCorner;
static void box_face(const ScreenCorner *corners,int a,int b,int c,int d,int tile,int shade){
    const ScreenCorner p=corners[a],q=corners[b],r=corners[c],s=corners[d];
    End end[4]={{{p.x,0,0,p.iz},p.y},{{q.x,65535,0,q.iz},q.y},
                {{r.x,65535,65535,r.iz},r.y},{{s.x,0,65535,s.iz},s.y}};
    polygon(end,4,tile,shade);
}
/* Box dimensions and offsets are signed counts of 1/64 block steps.
 * All counts are smaller than 1024, even the dragon tail. The axes
 * and joint correction are below four Q16 units, so each product fits
 * in 32 bits. Retain the per-component floor before adding any terms. */
static inline Vec steps(Vec v,int n){
    return (Vec){(v.x*n)>>6,(v.y*n)>>6,(v.z*n)>>6};
}
static Vec local(int x,int y,int z){
    Vec a=steps(ex,x*2),b=steps(ey,y*2),c=steps(ez,z*2);
    return plus(origin,plus(a,plus(b,c)));
}
/* Centre and dimensions are in 1/32 block units. Joint rotations pivot at
 * the top of the limb. A negative bend swings the foot forward. */
static void box(int x,int y,int z,int w,int h,int l,int texture,int bend){
    Vec mid=local(x,y,z);
    Vec up=ey,forward=ez;
    if(bend){
        Fx sn=sinq(bend),cs=cosq(bend);
        up=plus(scale(ey,cs),scale(ez,sn));
        forward=minus(scale(ez,cs),scale(ey,sn));
        mid=plus(mid,steps(minus(ey,up),h));
    }
    Vec u=steps(ex,w),v=steps(up,h),n=steps(forward,l);
    Fx rz=abs(u.z)+abs(v.z)+abs(n.z);
    Fx far=mid.z+rz;
    if(far<ZNEAR)return;
    Fx rx=abs(u.x)+abs(v.x)+abs(n.x),ry=abs(u.y)+abs(v.y)+abs(n.y);
    if(((abs(mid.x)-rx-8192)>>8)*lens>((far+255)>>8)*201||
       ((abs(mid.y)-ry-8192)>>8)*lens>((far+255)>>8)*121)return;
    int side=texture==FRONT?SIDE:texture==TORSO?RIB:texture;
    int cap=texture==FRONT?CROWN:texture==TORSO?SPINE:texture;
    int rear=texture==FRONT?BACK:texture==TORSO?REAR:texture;
    Vec p=plus(mid,plus(v,n)),q=plus(mid,minus(v,n));
    Vec a=minus(p,u),b=plus(p,u),c=plus(q,u),d=minus(q,u);
    p=plus(mid,minus(n,v));q=minus(mid,plus(n,v));
    Vec e=minus(p,u),f=plus(p,u),h0=plus(q,u),j=minus(q,u);
    Fx zc=dot(mid,forward),xc=dot(mid,ex),yc=dot(mid,up);
    if(bank==(FRIEND-1)*12&&extra<0){
        /* Front, rear, right, left, crown and underside, in order. */
        int part=texture==FRONT?0:texture==TORSO?1:(texture==LEG?2:4)+(x<0);
        texture=part*6;rear=texture+1;
        side=texture+(xc<0?2:3);cap=texture+(yc<0?4:5);
    }
    /* Only the near-plane and large guard-band cases need the general
     * polygon clipper. Reuse the same eight corners on all visible sides.
     * The face winding and the texel origin are identical to face(). */
    Fx near=mid.z-rz;
    if(near>=ZNEAR&&abs(mid.x)+rx<=32*near&&abs(mid.y)+ry<=32*near){
        Vec vertex[8]={a,b,c,d,e,f,h0,j};
        ScreenCorner out[8];
        /* A box has one to three visible sides. Build their vertex union
         * before projecting, preserving the original face and UV order. */
        unsigned visible=zc< -l*1024?0x33:zc>l*1024?0xcc:0;
        visible|=xc< -w*1024?0x66:xc>w*1024?0x99:0;
        visible|=yc< -h*1024?0x0f:yc>h*1024?0xf0:0;
        for(int i=0;i<8;i++)if(visible&(1u<<i)){
            Fx iz=lens*inv_pos(vertex[i].z);
            out[i]=(ScreenCorner){UNIT(200)+times(vertex[i].x,iz),UNIT(120)-times(vertex[i].y,iz),iz};
        }
        if(zc< -l*1024)box_face(out,1,0,4,5,texture,1);
        else if(zc>l*1024)box_face(out,3,2,6,7,rear,1);
        if(xc< -w*1024)box_face(out,2,1,5,6,side,2);
        else if(xc>w*1024)box_face(out,0,3,7,4,side,2);
        if(yc< -h*1024)box_face(out,3,2,1,0,cap,0);
        else if(yc>h*1024)box_face(out,4,5,6,7,cap,3);
        return;
    }
    if(zc< -l*1024)face(b,a,e,f,texture,1);
    else if(zc>l*1024)face(d,c,h0,j,rear,1);
    if(xc< -w*1024)face(c,b,f,h0,side,2);
    else if(xc>w*1024)face(a,d,j,e,side,2);
    if(yc< -h*1024)face(d,c,b,a,cap,0);
    else if(yc>h*1024)face(e,f,h0,j,cap,3);
}
static int begin(Vec at,int yaw,int type){
    origin=camera(minus(at,eye_at(active)));
    Fx pad=type?UNIT(2):UNIT(9);
    if(!portrait&&(origin.z< -pad||origin.z>UNIT(active->range+(type?2:7))))return 0;
    Fx far=(origin.z+pad+255)>>8;
    if(((abs(origin.x)-pad)>>8)*lens>far*201||
       ((abs(origin.y)-pad)>>8)*lens>far*121)return 0;
    Fx s=sinq(yaw),c=cosq(yaw);
    ex=camera((Vec){c,0,-s});ey=(Vec){0,cp,sp};ez=camera((Vec){s,0,c});
    bank=type>=PIGLIN?180+12*(type-PIGLIN):(type-1+(type>=VILLAGER))*12;
    light=6-(15-(portrait||!worker.cave.cover?active->light:scene->light))/3;
    int fog=(origin.z>>16)-active->range+13;
    if(fog>0){
        int haze=(fog*3)>>2;
#if defined(LENS_FRAME) && defined(START_TABLES)
        if(haze&&(scene->detail&1))light=6;
#endif
        light+=haze;
    }
    extra=-1;
    return 1;
}

/* The dragon has a rigid torso, independent wing joints, linked vertebrae
 * and a separate jaw. All axes below are in view space. Wings are two
 * alpha-cut membrane quads per side plus a load-bearing leading spar. */
static void wings(const Dragon *d,int side){
    int resting=d->phase==D_PERCH;
    int t=d->clock*(resting?64:116);
    int a=resting?526:145+(sinq(t)>>8),b=resting?-820:-100+(sinq(t-525)>>7);
    Vec root=origin,u=ex,v=ey;
    Vec shoulder=local(30*side,17,34);
    Vec ul=plus(scale(u,cosq(a)*side),scale(v,sinq(a)));
    Vec elbow=plus(shoulder,scale(ul,UNIT(3)));
    Vec ur=plus(scale(u,cosq(b)*side),scale(v,sinq(b)));
    Vec tip=plus(elbow,scale(ur,resting?UNIT(2):UNIT(3)+HALF));
    Vec trailing=minus(shoulder,scale(ez,UNIT(3)));
    Vec fold=minus(elbow,scale(ez,UNIT(resting?3:4)));
    Vec end=minus(tip,scale(ez,UNIT(4)+HALF));
    bank=0;
    face(trailing,fold,elbow,shoulder,side<0?229:231,1);
    face(fold,end,tip,elbow,side<0?228:230,1);
    bank=216;
    origin=shoulder;ex=ul;ey=minus(scale(v,cosq(a)),scale(u,sinq(a)*side));
    box(48,0,0,96,9,10,ARM,0);
    origin=elbow;ex=ur;ey=minus(scale(v,cosq(b)),scale(u,sinq(b)*side));
    int len=resting?64:112;
    box(len/2,0,0,len,6,8,ARM,0);
    box(len-3,0,3,6,6,14,DETAIL,0);
    origin=root;ex=u;ey=v;
}
static void dragon_body(Dragon *d){
    if(!begin(d->pos,d->yaw,0))return;
    int first=active->actor_spans+worker.folded;
    int t=d->clock*64;
    bank=216;light=d->hit?12:7;
    /* Face normal on the head matches the gameplay hit box. */
    int lift=d->phase==D_PERCH?-16:8;
    int jaw=4+(sinq(t)>>14)+(d->phase==D_STRAFE?7:0);
    box(0,lift,128,42,40,42,FRONT,0);
    box(0,lift-2,158,32,13,28,NOSE,0);
    box(0,lift-10-jaw,157,32,7,30,NOSE,jaw*10);
    for(int j=-1;j<=1;j+=2){
        box(12*j,lift+24,118,5,16,6,DETAIL,110);
        box(10*j,lift+6,168,5,6,5,DETAIL,0);
        int l=light;light=13;bank=176-NOSE;
        box(j*14,lift+9,150,11,5,3,NOSE,0);
        bank=216;light=l;
    }
    for(int j=0;j<4;j++){
        int dy=(lift*(j+1))>>2,z=60+15*j;
        box(0,dy,z,24,24,17,LEG,0);box(0,dy+14,z,5,9,7,DETAIL,-254);
    }
    box(0,0,0,72,62,114,TORSO,0);
    for(int j=-1;j<=1;j+=2){
        wings(d,j);
        int bend=d->phase==D_PERCH?76:537+(sinq(t+j*411)>>10);
        box(30*j,-34,31,13,40,14,LEG,bend);
        box(31*j,-37,-36,20,44,20,LEG,bend);
        box(32*j,-51,-47,15,14,28,ARM,bend/2);
    }
    for(int i=0;i<4;i++)box(0,36,-44+i*28,8,17,12,DETAIL,-273);
    int dx=0,dy=0;
    for(int i=0;i<10;i++){
        int w=25-i*2,z=-63-17*i;
        dx+=sinq(t-i*250)>>13;dy+=(cosq(t-i*215)>>14)+1;
        box(dx,dy,z,w,w,20,LEG,0);box(dx,dy+(w>>1)+3,z,4,9,7,DETAIL,-373);
    }
    if(active->actor_spans+worker.folded>first)active->drawn++;
}
static void beam(Vec a,Vec b,int width,int tex){
    Vec u=camera(minus(a,eye_at(active))),v=camera(minus(b,eye_at(active)));
    if(u.z<ZNEAR&&v.z<ZNEAR)return;
    /* Use screen direction, which can differ from the world direction
     * when a crystal is much further away than the dragon. */
    int64_t dx=(int64_t)v.x*u.z-(int64_t)u.x*v.z,dy=(int64_t)v.y*u.z-(int64_t)u.y*v.z;
    Vec offset=llabs(dx)>llabs(dy)?(Vec){0,width,0}:(Vec){width,0,0};
    bank=0;light=12;extra=-1;
    face(plus(u,offset),minus(u,offset),minus(v,offset),plus(v,offset),tex,0);
}
static void crystal(Vec c,int t){
    c.y+=sinq(t*2)>>3;
    if(!begin(c,t,1))return;
    light=12;bank=234-NOSE;
    Vec u=ey,v=ez;
    for(int j=0;j<3;j++){
        int angle=!j?t:j==1?-t:t/2;
        ey=plus(scale(u,cosq(angle)),scale(v,sinq(angle)));
        ez=minus(scale(v,cosq(angle)),scale(u,sinq(angle)));
        int size=!j?19:j==1?27:33;
        box(0,0,0,size,size,size,NOSE,0);bank=235-NOSE;
    }
}
static void end_actors(Game *g){
    if(!g->extra.dragon.phase||!end_arena(g))return;
    Dragon shown=g->extra.dragon,*d=&shown;
    shown.pos=end_local(g,shown.pos);
    if(d->phase!=D_CLEAR)dragon_body(d);
    for(int i=0;i<SPIRES;i++){
        if(!(d->crystals&(1<<i)))continue;
        Vec c=end_local(g,crystal_pos(i));
        crystal(c,(g->ticks*43+i*340)&4095);
        if(d->beam==i+1&&d->hp)beam(c,d->pos,3850,176);
    }
    for(int j=0;j<4;j++)if(d->summon&(1<<j)){
        Vec a={UNIT(96)+HALF,UNIT(74),UNIT(96)+HALF};
        if(j<2)a.x+=j?UNIT(3):-UNIT(3);else a.z+=j==3?UNIT(3):-UNIT(3);
        crystal(end_local(g,a),(g->ticks*43)&4095);
    }
}
/* Offline converted bind-space vertices. Keep a single scratch model
 * and project each distinct articulated vertex once. Faces still use
 * the same alpha, fog, inverse Z and clipping as the built-in roster. */
typedef struct {int16_t x,y,z;uint16_t group;} ModelPoint;
typedef struct {uint8_t a,b,c,d;uint16_t skin,shade;} ModelFace;
typedef struct {int16_t x,y,z;} Pivot;
typedef struct {uint16_t start,count,first,faces,bare,plain;Pivot pivots[9];} Model;
#include "zoo.inc"
#include "collars.inc"
#include "pet_pose.h"
typedef struct {uint16_t start,cols,rows;} CoatSlice;
#include "field_art.inc"
_Static_assert(BEAST_FOX==66&&BEAST_BEE+1==MOB_TYPES,"update field rig selection");
_Static_assert(sizeof model/sizeof *model==BEAST_FOX-SPIDER-1,"preserve original model indices");
_Static_assert(sizeof field_faces/sizeof *field_faces==sizeof field_alt/sizeof *field_alt,"alternate face table");
static int field_index(int t,int young,int state){
    if(t==BEAST_FOX)return ((state&ADMIRE)?RIG_FOX_SLEEP:RIG_FOX)+young;
    if(t==BEAST_GOAT)return young?RIG_GOAT_BABY:RIG_GOAT;
    if(t==BEAST_BEE)return ((state&PURSUE)?RIG_BEE_ANGRY:RIG_BEE)+young;
    return young?RIG_PANDA_BABY:RIG_PANDA;
}
typedef struct {Vec p;Fx x,y,iz;} Corner3;
static Corner3 pose[MAX_POINTS];
/* Prepare only the 24 unique corners of a shell. No basis change,
 * buffer copy or attachment test in the ordinary animal vertex loop.
 * Like the projection scratch array, this lives for a single model. */
static __attribute__((noinline)) const ModelPoint *shell_points(const Mob *m,const ModelPoint *src){
    static ModelPoint corner[24];
    int mount=shell_face(m),rise=shell_rise(m);
    if(!mount&&!rise)return src;
    /* Eyes point along local negative Z before the surface rotation. */
    int turn_x=-cosq(m->yaw),turn_z=-sinq(m->yaw);
    for(int i=0;i<24;i++){
        int x=src[i].x,y=src[i].y,z=src[i].z;
        if(rise){
            if(i>=16)y+=rise;
            else if(i<8){
                y+=rise/5;
                int a=(x*turn_x+z*turn_z+HALF)>>16;
                z=(z*turn_x-x*turn_z+HALF)>>16;x=a;
            }
        }
        if(mount){
            /* Rotate about the centre of the base block. These are
             * right-handed quarter turns, preserving UVs and winding. */
            int h=y-128;
            switch(mount){
            case SHELL_DOWN:y=128-h;z=-z;break;
            case SHELL_EAST:y=128-x;x=h;break;
            case SHELL_WEST:y=128+x;x=-h;break;
            case SHELL_SOUTH:y=128-z;z=h;break;
            case SHELL_NORTH:y=128+z;z=-h;break;
            }
        }
        corner[i]=(ModelPoint){x,y,z,src[i].group};
    }
    return corner;
}
static void draw_model(const Mob *m,int t,int walk,int coat){
    int field=t>=BEAST_FOX;
    const Model *model_ptr=field?field_rigs+field_index(t,!!costume->growing,m->state):model+(t-(SPIDER+1));
    const ModelPoint *base_point=(field?field_joints:points)+model_ptr->start;
    const ModelFace *base_face=(field?field_faces:surfaces)+model_ptr->first;
    int alternate=field&&(costume->fleece&1);
    int pet=companion(t)&&(costume->flags&PET);
    int sitting=pet&&(costume->flags&STAY)&&!m->vy&&!(m->state&JUMPING)&&m->hp;
    const uint8_t *collar=pet?collar_index[t==BEAST_WOLF]:NULL;
    int tint=pet?pet_dye(*costume):0;
    int saddle=!field&&(m->state&SHORN);
    int points_n=saddle?model_ptr->count:model_ptr->bare;
    int faces_n=saddle?model_ptr->faces:model_ptr->plain;
    Kind gear=costume->barding;
    int armor=gear==BARDING_LEATHER?0:gear==BARDING_COPPER?1:gear==BARDING_IRON?2:
        gear==BARDING_GOLD?3:gear==BARDING_DIAMOND?4:-1;
    if(t==BEAST_WITHER)armor=m->state&W_SPAWN?0:-1;
    int flap=sinq(m->phase*2+active->ticks*115)>>7;
    int sway=sinq(m->phase+active->ticks*37)>>9;
    int bend[]={0,walk,-walk,-walk,walk,sway,-sway,flap,-flap,sway*2};
    if(field){
        int still=t==BEAST_FOX&&(m->state&ADMIRE);
        bend[5]=still?sway/10:t==BEAST_PANDA&&(m->state&ADMIRE)?200+flap/5:
            t==BEAST_GOAT?((m->state&JUMPING)?-64:170+sway/3):sway/3;
        bend[6]=sway/2-walk/4;
        if(t==BEAST_BEE){
            int beat=382+(sinq(m->phase)>>8);
            bend[7]=(m->state&ADMIRE)?92:beat;
            bend[8]=-bend[7];bend[6]=110+sway/2;
        }
    }
    /* The wolf tail is joint 9. Its actual hinge is the midpoint of the
     * upper face, rather than the center of its already sloping box.
     * Full health raises it by 65 degrees in the supplied model. */
    int lift=pet&&t==BEAST_WOLF&&!sitting&&m->hp;
    Fx up=0,back=0;
    if(lift){
        int pitch=(limit(m->hp,1,40)*7396+200)/400;
        up=sinq(pitch);back=cosq(pitch);
    }
    if(t==BEAST_SHULKER&&points_n==24)base_point=shell_points(m,base_point);
    Fx cs[10],sn[10];unsigned seen=0;
    for(int i=0;i<points_n;i++){
        const ModelPoint *p=base_point+i;
        int x=p->x,y=p->y,z=p->z;
        int joint=p->group;
        if(lift&&joint==9){
            int dy=y-166,dz=z+108;
            y=166+((dy*back-dz*up+HALF)>>16);
            z=-108+((dy*up+dz*back+HALF)>>16);
        }
        if(sitting)seated_point(t,i,joint,&y,&z);
        else if(bend[joint]){
            if(!(seen&(1<<joint))){
                cs[joint]=cosq(bend[joint]);sn[joint]=sinq(bend[joint]);seen|=1<<joint;
            }
            const Pivot *v=model_ptr->pivots+joint-1;
            int a=joint<7?y-v->y:x-v->x;
            int b=joint==7||joint==8?y-v->y:z-v->z;
            int a1=(a*cs[joint]-b*sn[joint]+HALF)>>16;
            int b1=(b*cs[joint]+a*sn[joint]+HALF)>>16;
            if(joint<7)y=v->y+a1;else x=v->x+a1;
            if(joint==7||joint==8)y=v->y+b1;else z=v->z+b1;
        }
        Corner3 *k=pose+i;
#define VIEW(axis) (origin.axis+((x*ex.axis+y*ey.axis+z*ez.axis)>>8))
        Vec q={VIEW(x),VIEW(y),VIEW(z)};
#undef VIEW
        k->p=q;k->iz=0;
        if(q.z<ZNEAR||abs(q.x)>32*q.z||abs(q.y)>32*q.z)continue;
        k->iz=lens*inv_pos(q.z);
        k->x=UNIT(200)+times(q.x,k->iz);
        k->y=UNIT(120)-times(q.y,k->iz);
    }
    bank=0;
    /* The final plane on the bee is its sting. */
    if(t==BEAST_BEE&&(m->state&SHORN))faces_n--;
    for(int i=0;i<faces_n;i++){
        const ModelFace *r=base_face+i;
        const Corner3 *base=pose+((r->shade&8)?model_ptr->bare:0);
        const Corner3 *a=base+r->a,*b=base+r->b,*c=base+r->c,*d=base+r->d;
        unsigned variant=r->shade>>4;
        int tex=alternate?field_alt[model_ptr->first+i]:coat?coat+i:
            variant&&armor>=0?armor_skin[variant-1][armor]:r->skin;
        if(collar&&i<66&&collar[i])tex|=COLLAR_TAG|(collar[i]<<18)|(tint<<14);
        if(!a->iz||!b->iz||!c->iz||!d->iz){
            face(a->p,b->p,c->p,d->p,tex,r->shade&3);continue;
        }
        if(!(r->shade&4)){
            int64_t det=(int64_t)(b->x-a->x)*(c->y-a->y)-(int64_t)(b->y-a->y)*(c->x-a->x);
            if(det<=0)continue;
        }
        End out[]={{{a->x,0,0,a->iz},a->y},{{b->x,65535,0,b->iz},b->y},
                   {{c->x,65535,65535,c->iz},c->y},{{d->x,0,65535,d->iz},d->y}};
        polygon(out,4,tex,r->shade&3);
    }
}
static void wither_skull(const Flying *f){
    const uint16_t *tex=skull_tiles+(f->pad?6:0);
    bank=0;
    Vec u=scale(ex,11469),v=scale(ey,11469),d=scale(ez,11469);
    Vec a=minus(plus(origin,v),u),b=plus(plus(origin,v),u);
    Vec c=minus(minus(origin,v),u),h=plus(minus(origin,v),u);
    if(dot(origin,ez)<0)face(plus(b,d),plus(a,d),plus(c,d),plus(h,d),tex[5],1);
    else face(minus(a,d),minus(b,d),minus(h,d),minus(c,d),tex[4],1);
    if(dot(origin,ex)<0)face(minus(b,d),plus(b,d),plus(h,d),minus(h,d),tex[3],2);
    else face(plus(a,d),minus(a,d),minus(c,d),plus(c,d),tex[2],2);
    if(dot(origin,ey)<0)face(minus(a,d),minus(b,d),plus(b,d),plus(a,d),tex[0],0);
    else face(plus(c,d),plus(h,d),minus(h,d),minus(c,d),tex[1],3);
}
static void render_mob(const Mob *m,const Fallen *f){
    int t=m->type;
    if(!t)return;
    int sleeping=!f&&t==VILLAGER&&(m->state&SLEEPING);
    int yaw=sleeping?0:m->yaw;
    Vec at=sleeping?village_bed(active,m-active->mobs):
        f||t==FRIEND?m->at:body_pose(active,m-active->mobs,&yaw);
    if(!begin(at,t==BEAST_SHULKER?0:yaw,t))return;
    costume=f?&f->coat:t==FRIEND?NULL:&active->animal[m-active->mobs];
    if(costume&&costume->growing){
        ex=scale(ex,YOUNG_SCALE);ey=scale(ey,YOUNG_SCALE);ez=scale(ez,YOUNG_SCALE);
    }
    if(sleeping){Vec keep=ey;ey=ez;ez=keep;}
    int first=active->actor_spans+worker.folded;
    int walk=(m->vx||m->vz)?sinq(m->phase)>>8:0;
    flashing=f?f->age<10:t==FRIEND?0:t==BEAST_WITHER?!!(m->state&W_HIT):active->impacts[m-active->mobs].flash;
    if(flashing)light=11;
    if(f){
        /* Rotate the rigid model on its local Z axis. Raise the pivot
         * by the lateral radius as it falls so the shoulder meets ground. */
        int turn=fall_turn(f,active->subtick);
        Fx sn=sinq(turn),cs=cosq(turn);Vec across=ex,up=ey;
        origin=plus(origin,scale(up,times(mob_width(t),sn)));
        ex=plus(scale(across,cs),scale(up,sn));
        ey=minus(scale(up,cs),scale(across,sn));
    }
    if(t==BEAST_WITHER&&!f){
        if(m->state&W_WINDUP)light=12;
        else if(m->state&W_SPAWN)light=9+((m->timer>>2)&3);
        at.y+=sinq(active->ticks*37)>>4;
        origin=camera(minus(at,eye_at(active)));
    }
    int coat=climate_coat(active,m);
    if(coat&&t<=HEN)bank=coat;
    if(t>SPIDER){draw_model(m,t,walk,coat);}
    else if(t==PIGLIN){
        int gold=m->state&ADMIRE;
        box(0,54,0,20,15,16,FRONT,0);
        box(0,51,9,8,6,4,NOSE,0);
        box(0,35,0,16,24,8,TORSO,0);
        for(int j=-1;j<=1;j+=2){
            box(12*j,55,0,6,10,2,DETAIL,j*95+walk/2);
            box(j*4,12,0,8,24,8,LEG,j*walk);
            box(j*12,35,0,8,24,8,ARM,gold?-1260:-j*walk);
            int b=bank;bank=175-NOSE;box(j*5,52,11,2,4,2,NOSE,0);bank=b;
        }
        if(gold){bank=173-NOSE;light=11;box(0,47,18,14,6,8,NOSE,0);}
    }else if(t==BLAZE){
        light=(m->state&PURSUE)?10:8;
        box(0,44+(sinq(m->phase)>>14),0,16,16,16,FRONT,0);
        for(int j=0;j<3;j++)for(int i=0;i<4;i++){
            int a=m->phase*(j==1?-1:1)+j*437+i*1024,r=j==2?9:j==1?14:17;
            int h=10+j*12+(sinq(m->phase+i*1566+j*307)>>14);
            box((sinq(a)*r)>>16,h,(cosq(a)*r)>>16,4,16,4,TORSO,0);
        }
    }else if(t==SPIDER){
        box(0,13,9,16,16,16,FRONT,0);box(0,13,-10,20,16,24,TORSO,0);
        for(int j=-1;j<=1;j+=2)for(int i=0;i<4;i++){
            int a=walk*((i&1)?-1:1);
            box(j*15,10,6-5*i,17,4,4,LEG,a);
            box(j*22,5,6-5*i,4,12,4,LEG,a);
        }
    }else if(t==VILLAGER){
        int role=f?f->role:village_role(active,m-active->mobs);
        box(0,53,0,16,20,16,FRONT,0);
        box(0,49,10,4,8,5,NOSE,0);
        if(role==FARMER){
            bank=168-NOSE;box(0,63,0,23,2,23,NOSE,0);box(0,67,0,16,6,16,DETAIL,0);
            bank=96;
        }
        if(role==SMITH_WORKER){
            bank=170-NOSE;box(0,29,0,18,32,12,NOSE,0);bank=96;
        }else box(0,29,0,18,32,12,TORSO,0);
        for(int j=-1;j<=1;j+=2){
            box(j*4,8,0,8,16,8,LEG,j*walk);
            box(j*11,34,3,6,16,8,ARM,-290);
        }
        box(0,31,11,23,7,7,DETAIL,0);
    }else if(t==GOLEM){
        box(0,76,-2,19,23,18,FRONT,0);box(0,72,9,5,9,5,NOSE,0);
        box(0,55,0,38,26,22,TORSO,0);box(0,37,0,22,11,15,DETAIL,0);
        for(int j=-1;j<=1;j+=2){
            box(j*7,16,0,12,32,12,LEG,j*walk);
            box(j*23,37,0,9,61,13,ARM,m->timer&&m->timer<23?-m->timer*59:-j*walk/2);
        }
    }else if(t==CREEPER){
        if((m->state&4)&&(m->timer&4))light=11;
        box(0,46,0,16,16,16,FRONT,0);box(0,25,0,16,26,9,TORSO,0);
        for(int j=-1;j<=1;j+=2)for(int k=-1;k<=1;k+=2)
            box(j*4,6,k*6,8,12,8,LEG,j*k*walk);
    }else if(t==ENDERMAN){
        box(0,84,0,16,16,16,FRONT,0);
        box(0,65,0,16,24,8,TORSO,0);
        for(int j=-1;j<=1;j+=2){
            box(j*5,27,0,4,54,4,LEG,j*walk/2);
            box(j*11,50,0,4,54,4,ARM,-j*walk/2);
        }
        light=10;bank=176-NOSE;
        box(-5,82,8,5,2,1,NOSE,0);box(5,82,8,5,2,1,NOSE,0);
    }else if(t==HEN){
        box(0,11,0,12,12,16,TORSO,0);
        box(0,18,8,8,12,6,FRONT,0);
        box(0,17,13,8,4,4,NOSE,0);
        box(0,13,12,4,4,4,DETAIL,0);
        for(int j=-1;j<=1;j+=2){
            box(j*3,3,1,2,6,2,LEG,j*walk);
            box(j*3,1,2,4,2,6,LEG,j*walk);
            box(j*7,11,0,2,8,12,ARM,0);
        }
    }else if(t>=ZOMBIE){
        int thin=t==SKELETON;
        box(0,56,0,16,16,16,FRONT,0);
        box(0,36,0,16,24,8,TORSO,0);
        for(int j=-1;j<=1;j+=2){
            box(j*4,12,0,thin?4:8,24,thin?4:8,LEG,j*walk);
            int angle=t==ZOMBIE?-970+j*walk/6:t==SKELETON?-730+j*walk/4:-j*walk;
            box(j*(thin?10:12),36,0,thin?4:8,24,thin?4:8,ARM,angle);
        }
    }else{
        int pig=t==PIG,cow=t==COW,sheep=t==SHEEP;
        int shorn=sheep&&(m->state&8);
        if(shorn)bank=7*12;
        int hoof=pig?12:24;
        int deep=cow?35:32;
        int mass=pig?16:cow?20:shorn?12:20;
        int wide=pig?20:cow?24:shorn?16:24;
        int belly=hoof+mass/2-(cow?3:sheep?4:0);
        if(sheep&&!shorn&&(scene->detail&1)){
            Kind wool=fleece(*costume);
            if(wool!=WOOL)extra=node_tile(wool,3)-1;
        }
        box(0,belly,0,wide,mass,deep,TORSO,0);extra=-1;
        int h=pig?21:cow?36:35;
        box(0,h,16,sheep?12:16,sheep?12:16,cow?12:16,FRONT,0);
        if(pig)box(0,h-3,25,8,6,2,NOSE,0);
        if(pig&&(m->state&SHORN)){
            int skin=bank;bank=174-NOSE;box(0,27,-2,22,4,18,NOSE,0);
            box(0,20,-3,22,14,5,NOSE,0);bank=175-NOSE;box(0,17,-4,23,4,5,NOSE,0);bank=skin;
        }
        if(cow){
            box(0,h-4,23,12,6,2,NOSE,0);
            box(-9,h+6,17,2,6,2,DETAIL,0);box(9,h+6,17,2,6,2,DETAIL,0);
        }
        for(int j=-1;j<=1;j+=2)for(int k=-1;k<=1;k+=2)
            box(j*(pig?6:7),hoof/2,k*10,8,hoof,8,LEG,j*k*walk);
    }
    if(active->actor_spans+worker.folded>first)active->drawn++;
    flashing=0;
}
static void vehicle(const Ride *r){
    if(r->kind==SADDLE||!begin(r->at,r->yaw,1))return;
    int first=active->actor_spans+worker.folded,boat=is_boat(r->kind);
    if(boat){
        bank=156;
        int bamboo=r->kind==216||r->kind==217;
        box(0,1,0,36,bamboo?6:3,49,SPINE,0);
        int paddle=r->speed?sinq(active->ticks*230)>>7:0;
        for(int s=-1;s<=1;s+=2){
            if(!bamboo){
                box(s*18,7,0,3,12,49,TORSO,0);
                box(0,7,s*23,34,12,3,FRONT,0);
            }
            box(s*22,8,-1,3,3,32,LEG,paddle*s);
            box(s*23,5,-18,6,3,13,ARM,paddle*s);
        }
    }else{
        bank=144;
        box(0,4,0,30,3,32,SPINE,0);
        for(int s=-1;s<=1;s+=2){
            box(s*14,11,0,3,16,32,TORSO,0);
            box(s*14,19,0,4,2,32,ARM,0);
            for(int end=-1;end<=1;end+=2)box(s*11,2,end*10,5,5,7,LEG,0);
            box(0,11,s*15,26,16,3,FRONT,0);
            box(0,19,s*15,26,2,4,ARM,0);
        }
    }
    if(r->kind==CART_CHEST||(boat&&cargo_slots(r->kind))){
        int z=boat?-10:0,y=boat?14:20;
        bank=179-NOSE;box(0,y,z,22,20,20,NOSE,0);
        bank=177-NOSE;box(0,y+3,z,23,2,21,NOSE,0);
        bank=175-NOSE;box(0,y+3,z+11,4,6,2,NOSE,0);
    }
    if(r->kind==CART_HOPPER){
        bank=144;box(0,17,0,16,14,16,FRONT,0);
        box(0,24,0,24,4,24,SPINE,0);bank=177-NOSE;box(0,26,0,19,2,19,NOSE,0);
    }
    if(r->kind==CART_FUEL||r->kind==CART_TNT){
        int tnt=r->kind==CART_TNT;
        bank=(tnt?238:145)-NOSE;
        if(tnt&&r->pad&&(r->pad&4))light=14;
        box(0,18,0,23,26,24,NOSE,0);
        bank=(tnt?175:177)-NOSE;
        box(0,22,0,24,7,25,NOSE,0);
    }
    if(active->actor_spans+worker.folded>first)active->drawn++;
}
#include "exhibit.h"
/* Keep menu trims out of the world cache. A portrait row samples the
 * existing mask and dye at the same texel as the base material. */
static int avatar_inlay(int material,int mask,int pigment){
    if(portrait)return (material-1)|(mask<<12)|(pigment<<22);
    return inlay(material,mask,pigment);
}
#define inlay avatar_inlay
static Vec rod_end;
#include "avatar.h"
#include "fishing.h"
#undef inlay
static void portrait_row(Portrait *p,int y,Attr a,Attr b,int tile,int level){
    y-=TOP_EDGE;
    if((unsigned)y>=PORTRAIT_H)return;
    int x0=limit(edge_pix(a.x)-LEFT_EDGE,0,PORTRAIT_W);
    int x1=limit(edge_pix(b.x)-LEFT_EDGE,0,PORTRAIT_W);
    if(x0>=x1)return;
    Fx inv=inv_pos(b.x-a.x);
    Fx off=times(UNIT(x0+LEFT_EDGE)+HALF-a.x,inv);
    Attr start=interp(a,b,off);
    uint32_t u=start.u,v=start.v,iz=start.iz;
    uint32_t du=times(b.u-a.u,inv),dv=times(b.v-a.v,inv),diz=times(b.iz-a.iz,inv);
    unsigned mask=(tile>>12)&1023,dye=(unsigned)tile>>22;
    const uint8_t *tex=level&128?scene->textures[tile&4095]:scene->skins[tile];
    int shade=level&15;
    uint16_t *depth=p->depth[y];
    Pixel *dst=view+(p->y+y)*400+p->x;
    if(tile&SUIT_TILE){
        Garment suit=garment((unsigned)tile);
        unsigned shadow=shade>=6?0:shade==5?6:shade==4?13:16;
        for(int x=x0;x<x1;x++,u+=du,v+=dv,iz+=diz){
            unsigned key=iz>>10;
            if(key<depth[x])continue;
            unsigned at=((limit((int)v,0,65535)>>8)&240)|(limit((int)u,0,65535)>>12);
            unsigned ink=plate_ink(suit,at);
            if(!ink)continue;
            unsigned m=suit.mask?plate_trim(suit,at):0;
            Pixel c=m?scene->palette[rack_paint[suit.dye][m]]:kit_wear_rgb[ink];
            if(suit.glint)c=kit_glow(c,4*(at&15),4*(at>>4),active->ticks);
            depth[x]=key;
            dst[x]=shadow?mix565(c,0,shadow):c;
        }
        return;
    }
    if(!(level&128)){
        unsigned face=tile-(FRIEND-1)*12;
        if(face>=36)return;
        const Pixel *pixels=player_texel+player_uv[face].offset;
        int w=player_uv[face].w,h=player_uv[face].h,cap=face%6>=4;
        unsigned shadow=shade<5?4*(5-shade):0;
        for(int x=x0;x<x1;x++,u+=du,v+=dv,iz+=diz){
            unsigned key=iz>>10;
            if(key<depth[x])continue;
            int tx=(limit((int)u,0,65535)*w)>>16;
            int ty=(limit((int)v,0,65535)*h)>>16;
            Pixel c=pixels[ty*w+(cap?w-1-tx:tx)];
            depth[x]=key;
            dst[x]=shadow?mix565(c,0x0823,shadow):c;
        }
        return;
    }
    for(int x=x0;x<x1;x++,u+=du,v+=dv,iz+=diz){
        unsigned key=iz>>10;
        if(key<depth[x])continue;
        unsigned at=((v>>8)&240)|((u>>12)&15);
        unsigned m=mask?rack_mask[mask][at]:0;
        unsigned c=m?rack_paint[dye][m]:tex[at];
        if(c){
            depth[x]=key;
            dst[x]=scene->detail&1?scene->ready.light[shade][c]:scene->ready.small.light[shade][c&63];
        }
    }
}
/* Use the real player pose and equipment. The local depth rectangle
 * expires on return, leaving even an in-flight actor queue untouched. */
void inventory_portrait(Game *g,int x,int y){
    if(!scene||!g||(unsigned)x>400-PORTRAIT_W||(unsigned)y>240-PORTRAIT_H)return;
    Portrait panel={.x=x,.y=y};
    for(int i=0;i<PORTRAIT_H;i++)memset(view+(y+i)*400+x,0,PORTRAIT_W*sizeof(Pixel));
    Game *old=active;
    Vec at=origin,u=ex,v=ey,w=ez,eye=g->avatar_eye;
    Fx sn=sy,cs=cy,pitch_s=sp,pitch_c=cp;
    int skin=bank,shade=light,art=extra,focal=lens;
    int yaw=g->avatar_yaw,pitch=g->avatar_pitch,stride=g->avatar_stride;
    active=g;portrait=&panel;
    /* A longer lens keeps boots and helmet at the same scale. The
     * preview camera is independent of terrain range and field of view. */
    sy=0;cy=ONE;sp=sinq(-342);cp=cosq(-342);lens=493;
    g->avatar_eye=eye_at(g);g->avatar_eye.y+=EYE-15*ONE/16+14*sp;g->avatar_eye.z+=14*cp;
    g->avatar_stride=0;
    g->avatar_yaw=2048+(g->pointer?limit((x+27-g->mouse_x)*4,-468,468):452);
    g->avatar_pitch=g->pointer?limit(135+(y+18-g->mouse_y)*4,-46,370):0;
    g->avatar_eye.x+=(g->avatar_yaw-2048)*16;
    avatar(g);
    g->avatar_eye=eye;g->avatar_yaw=yaw;g->avatar_pitch=pitch;g->avatar_stride=stride;
    sy=sn;cy=cs;sp=pitch_s;cp=pitch_c;
    bank=skin;light=shade;extra=art;lens=focal;
    origin=at;ex=u;ey=v;ez=w;
    portrait=NULL;active=old;
}
#include "sky.h"
#include "climate_coats.h"

/* Bind a visible face only after clipping. Cache by the original skin
 * identity, dye, mask and palette mode, including regional variants. */
static int collar_tile(int tag,int *color){
    unsigned mask=(tag>>18)&31,tint=(tag>>14)&15;
    int tile=tag&16383;
    unsigned key=COLLAR_KEY|((scene->detail&1)<<23)|(tag&0x7fffff);
    unsigned h=(key*2654435761u)>>23;
    for(int i=0;i<INLAYS;i++,h=(h+1)&511){
        if(inlays[h].key==key){
            inlays[h].frame=paint_frame;*color|=128;return FIRST_INLAY+h;
        }
        if(!inlays[h].key)break;
    }
    if(tile>=4096)tile=coat_tile(tile,color);
    if(tile>=240&&!(*color&128))need_skin(tile);
    int wool=node_tile(BLACK_WOOL+tint*2,3);
    if(!wool)return tile;
    int slot=pick_cell(key);
    if(!slot)return tile;
    uint8_t *dst=scene->textures[FIRST_INLAY+slot-1];
    const uint8_t *dye=scene->textures[wool-1];
    memcpy(dst,(*color&128)?scene->textures[tile]:scene->skins[tile],256);
    for(int v=0;v<16;v++){
        unsigned bits=collar_rows[mask-1][v];
        while(bits){
            int at=v*16+__builtin_ctz(bits);
            if(dst[at]&&dye[at])dst[at]=dye[at];
            bits&=bits-1;
        }
    }
    *color|=128;return FIRST_INLAY+slot-1;
}

/* Temporary recolors share the same mapped tile cache as signs and
 * armor decoration. No copies of the whole atlas, no renderer branches. */
static int impact_tile(int tile,int art){
    unsigned key=0xb0000000u|(art?4096:0)|tile;
    /* Climate slots can be reassigned. Cache the red flash by source
     * tile identity, never by its transient physical overlay slot. */
    if(art&&tile>=FIRST_INLAY){
        unsigned source=inlays[tile-FIRST_INLAY].key;
        if((source&0xffff0000u)==COAT_KEY)key=source|0x10000u;
        if((source&0xff000000u)==COLLAR_KEY)key=source^0x01000000u;
    }
    unsigned h=(key*2654435761u)>>23;
    for(unsigned i=0;i<INLAYS;i++,h=(h+1)&511){
        if(inlays[h].key==key){inlays[h].frame=paint_frame;return FIRST_INLAY+h;}
        if(!inlays[h].key)break;
    }
    int n=pick_cell(key);
    if(!n)return -1; /* every overlay this frame is visible */
    const uint8_t *src=art?scene->textures[tile]:scene->skins[tile];
    uint8_t *dst=scene->textures[FIRST_INLAY+n-1];
    static uint8_t red[256];
    for(int i=0;i<256;i++){
        unsigned index=src[i];
        if(index&&!red[index]){
            unsigned p=scene->palette[index];
            int r=13+((p>>11)*3)/5,g=(((p>>5)&63)*3)/5,b=((p&31)*3)/5;
            int best=10000;
            for(int j=1;j<256;j++){
                int q=scene->palette[j],x=r-(q>>11),y=g-((q>>5)&63),z=b-(q&31);
                int score=3*x*x+y*y+2*z*z;
                if(score<best){best=score;red[index]=j;}
            }
        }
        dst[i]=red[index]; /* index zero remains transparent */
    }
    return FIRST_INLAY+n-1;
}
/* A shallow swing keeps the item recognizable even when viewed edge-on.
 * The same clipped and depth-tested quads as a limb are used here. */
static void pickup(const Drop *drop,int returning){
    Kind k=drop->stack.kind;
    int tile=icon_tile(k);
    int flat=(scene->detail&1)&&(tile||!(item[k].flags&NODE)||(item[k].flags&PLANT));
    if(!tile&&flat)tile=node_tile(k,4);
    int turn=drop->age*32;
    Vec at=drop->at;
    at.y+=(flat?12288:8192)+(sinq(drop->age*56)>>4);
    if(!begin(at,flat?active->player.yaw+(sinq(turn)>>7):turn,1))return;
    if(returning&&!active->view_active){
        /* A short cast can end inside the camera. Keep the catch within
         * the hand's apparent size as it approaches the hotbar. */
        if(origin.z<ZNEAR)return;
        Fx shrink=limit(origin.z*98/lens,0,ONE);
        if(shrink<ONE){ex=scale(ex,shrink);ey=scale(ey,shrink);ez=scale(ez,shrink);}
    }
    if(flat&&tile){
        extra=tile-1;
        Vec u=scale(ex,ONE/4),v=scale(ey,ONE/4);
        Vec a=plus(origin,v),b=minus(origin,v);
        face(minus(a,u),plus(a,u),plus(b,u),minus(b,u),0,0);
    }else{
        if(scene->detail&1)extra=node_tile(k,3)-1;
        box(0,0,0,9,9,9,TORSO,0);
    }
    extra=-1;
}
/* Camera-facing particle quads in view space. Limit the apparent
 * angle when a spiral passes through the eye, before raster setup. */
static void fleck(Vec p,int tile,int radius){
    if(p.z<ONE/4||((abs(p.x)-radius)>>8)*lens>(p.z>>8)*201||
        ((abs(p.y)-radius)>>8)*lens>(p.z>>8)*121)return;
    if(radius>(p.z>>5))radius=p.z>>5;
    extra=tile-1;
    Vec a=p,b=p,c=p,d=p;
    a.x=d.x=p.x-radius;b.x=c.x=p.x+radius;
    a.y=b.y=p.y+radius;c.y=d.y=p.y-radius;
    face(a,b,c,d,0,0);extra=-1;
}
#include "currents.h"
/* These camera-facing fragments have one inverse depth each. Project
 * just the centre, then rotate the four UV corners in screen space.
 * A near fragment never fills the lens or overflows the fixed queue. */
static void draw_chips(const Game *g){
    Vec eye=eye_at(g);
    light=6-(15-scene->light)/3;
    for(unsigned i=0;i<g->chips;i++){
        const Chip *c=g->chip+i;
        Vec p=camera(plus(minus(c->at,eye),scale(c->step,g->subtick)));
        if(p.z<ZNEAR||p.z>UNIT(g->range)||
           (abs(p.x)>>8)*lens>(p.z>>8)*213||(abs(p.y)>>8)*lens>(p.z>>8)*133)continue;
        Fx iz=lens*inv_pos(p.z);
        Fx x=UNIT(200)+times(p.x,iz),y=UNIT(120)-times(p.y,iz);
        Fx size=limit(iz>>7,0,ONE);
        if(c->life<=3)size=times(size,(UNIT(c->life)-g->subtick)/3);
        Fx w=(c->size&15)*size,h=(c->size>>4)*size;
        int a=c->angle*16+times(c->spin*16,g->subtick);
        Fx cs=cosq(a),sn=sinq(a),wx=times(w,cs),wy=times(w,sn),hx=-times(h,sn),hy=times(h,cs);
        Fx u=(c->uv&15)*4096,v=(c->uv>>4)*4096;
        enum { CHIP_UV=4*4096-1 };
        End out[4]={{{x-wx-hx,u,v,iz},y-wy-hy},{{x+wx-hx,u+CHIP_UV,v,iz},y+wy-hy},
                    {{x+wx+hx,u+CHIP_UV,v+CHIP_UV,iz},y+wy+hy},{{x-wx+hx,u,v+CHIP_UV,iz},y-wy+hy}};
        extra=c->tile;
        polygon(out,4,0,(c->angle>>6)&1);
    }
    extra=-1;
}
static void swirls(const Flying *f){
    int type=potion(f->kind).id;
    int tint=type==POT_OOZING?2:type==POT_STRENGTH?3:
        type==POT_WEAVING||type==POT_SLOW_FALLING?4:type==POT_WIND_CHARGED?5:
        type==POT_SWIFTNESS?1:0;
    for(int j=0;j<18;j++){
        int t=active->ticks*21u+j*1271u,r=24576+(j*18281)%98304;
        Vec p={times(sinq(t),r),(Fx)((active->ticks*1787u+j*20433u)&65535)-8192,times(cosq(t),r)};
        fleck(plus(origin,camera(p)),wisps[tint],4608);
    }
}
static void chamber_effects(Game *g){
    Vec at;
    Kind k=trial_preview(g,&at);
    if(k){
        Drop show={.stack={.kind=k,.n=1},.age=g->ticks&4095,.at=at};
        pickup(&show,0);
    }
    light=12;
    for(int j=0;j<g->trials.count;j++){
        const Trial *t=g->trials.record+j;if(!t->cage||t->cooldown)continue;
        int x=t->x-g->extra.ox,z=t->z-g->extra.oz;
        if(abs(x-(g->player.at.x>>16))>14||abs(z-(g->player.at.z>>16))>14)continue;
        int y=trial_height(t);
        Vec pos={UNIT(x)+HALF,UNIT(y)+ONE,UNIT(z)+HALF};
        Vec p=camera(minus(pos,eye_at(g)));
        for(int i=0;i<6;i++){
            int a=(g->ticks*34u+i*683u)&4095;
            Vec d={times(sinq(a),39400),(Fx)((g->ticks*1737u+10921u*i)&65535)-24576,times(cosq(a),39400)};
            fleck(plus(p,camera(d)),wisps[6+t->ominous*8+(((g->ticks>>1)+i)&7)],6610);
        }
    }
}
void draw_actors(Game *g){
    active=g;lens=lens_pixels(g);g->drawn=g->actor_spans=worker.folded=0;
#ifdef ARM_RIG
    brush=(Brush){scene->spans,scene->actor_row,scene->actor_mask,&g->actor_spans};
#endif
    memset(scene->actor_row,0,sizeof scene->actor_row);
    memset(scene->actor_mask,0,sizeof scene->actor_mask);
    sy=sinq(g->player.yaw);cy=cosq(g->player.yaw);
    sp=sinq(g->player.pitch);cp=cosq(g->player.pitch);
    if(++paint_frame==0)clear_overlays();
    show_displays(g);
    armor_rows.end=0;
    if(g->view_active){rod_end=(Vec){0};avatar(g);}
    if(g->world->land&&g->player.at.y<UNIT(27)&&(scene->detail&1))chamber_effects(g);
    if(g->region==END)end_actors(g);
    for(int i=0;i<MAX_RIDES;i++)if(ride_here(g,g->extra.rides+i))vehicle(g->extra.rides+i);
    for(int i=0;i<MAX_MOBS;i++){
        if(!g->mobs[i].type||mob_status(g,i,EF_INVISIBILITY)){named_top[i]=240;continue;}
        named_ceiling=g->named[i]?240:0;
        render_mob(&g->mobs[i],NULL);
        named_top[i]=named_ceiling;
    }
    named_ceiling=0;
    for(int i=0;i<MAX_FALLEN;i++){
        const Fallen *f=g->fallen+i;if(!f->body.type)continue;
        if(f->age<15){render_mob(&f->body,f);continue;}
        Vec center=fall_center(f,g->subtick);
        Fx radius=mob_width(f->body.type);
        center.y+=f->coat.growing?radius/4:radius/2;
        Vec p=camera(minus(center,eye_at(g)));
        if(p.z<0||p.z>UNIT(g->range))continue;
        light=11;
        Fx age=UNIT(f->age-14)+g->subtick,r=times(age,5860)+radius/3;
        for(int j=0;j<9;j++){
            int a=j*1565;
            Vec d={times(sinq(a),r),times(age,7391)+(j*2173&16383),times(cosq(a),r)};
            fleck(plus(p,camera(d)),wisps[4],11264-times(age,962));
        }
    }
    for(int i=0;i<g->peer_slots;i++)if(g->peers[i].active){
        Peer *p=g->peers+i;
        Mob body={.at=p->at,.type=FRIEND,.yaw=p->yaw,.vx=1,.phase=(g->ticks*142)&4095};
        body.at.y-=EYE;render_mob(&body,NULL);
    }
    for(int i=0;i<MAX_FLYING;i++){
        Flying *f=g->flying+i;if(!f->life)continue;
        int yaw=f->state==FL_EYE?g->gate_bearing+2048:
            f->state==FL_ARROW||f->state==FL_TRIDENT||f->state==FL_SKULL?bearing(f->vel.x,f->vel.z):(int)(g->ticks*47)&4095;
        if(!begin(f->at,yaw,1))continue;
        light=11;
        if(f->state==FL_LIFT){
            bank=FIELD_START+FIELD_TILES-NOSE;
            int turn=sinq(g->ticks*149)>>8;
            light=14;
            box(0,0,0,10,10,2,NOSE,turn);
            box(0,0,0,10,2,10,NOSE,turn);
            box(0,0,0,2,10,10,NOSE,0);
        }else if(f->state==FL_SKULL){
            wither_skull(f);
        }else if(f->state==FL_EYE||f->state==FL_PEARL){
            bank=172-NOSE;
            box(0,0,0,10,10,5,NOSE,0);bank=177-NOSE;box(0,0,3,3,8,2,NOSE,0);
            bank=176-NOSE;
            for(int j=0;j<4;j++)box((sinq(g->ticks*164+j*1619)>>13),j-3,-5-j*8,2,2,2,NOSE,0);
        }else if(f->state==FL_XP){
            bank=172-NOSE+((f->life>>2)&1);
            box(0,4+(sinq(g->ticks*129)>>14),0,6,6,6,NOSE,0);
        }else if(f->state==FL_ARROW||f->state==FL_TRIDENT){
            int trident=f->state==FL_TRIDENT;
            bank=174-NOSE;box(0,0,0,2,2,trident?38:21,NOSE,0);
            bank=175-NOSE;box(0,0,12,3,3,5,NOSE,0);
            if(trident)for(int j=-1;j<=1;j++)box(j*3,0,20,2,2,8,NOSE,0);
            else box(0,0,-9,5,5,3,NOSE,0);
        }else if(f->state==FL_TOSS){
            if(rocket(f->kind)){
                bank=175-NOSE;box(0,0,0,5,14,5,NOSE,0);
                bank=238-NOSE;box(0,8,0,8,5,8,NOSE,0);
                bank=173-NOSE;box(0,-10,0,4,5,4,NOSE,0);
            }else if(f->kind==EXP_BOTTLE){
                bank=175-NOSE;box(0,4,0,5,6,5,NOSE,0);
                bank=172-NOSE;box(0,-1,0,9,10,9,NOSE,0);
            }else{
                bank=175-NOSE;box(0,0,0,9,f->kind==HEN_EGG?12:9,9,NOSE,0);
                if(f->kind==WIND_CHARGE){
                    bank=177-NOSE;
                    for(int j=0;j<3;j++)box(0,j*4-4,0,17-3*j,2,17-3*j,NOSE,0);
                }
            }
        }else if(f->state==FL_POTION){
            bank=175-NOSE;box(0,4,0,5,6,5,NOSE,0);
            bank=(172+potion(f->kind).id%5)-NOSE;box(0,-1,0,9,10,9,NOSE,0);
        }else if(f->state==FL_MIST&&(scene->detail&1))swirls(f);
        else if(f->state==FL_CLOUD||f->state==FL_MIST){
            bank=(f->state==FL_CLOUD?176:172+potion(f->kind).id%5)-NOSE;
            for(int j=0;j<13;j++){
                int r=13+(j*31)%59,angle=j*1505+g->ticks*18;
                box((sinq(angle)*r)>>16,(cosq(angle*2)>>13),(cosq(angle)*r)>>16,8,6,8,NOSE,0);
            }
        }else{
            int size=f->state==FL_SPARK?4:f->state==FL_FIRE?11:20;
            bank=(f->state==FL_FIRE?238:f->state==FL_SPARK?(f->kind==WIND_CHARGE?175:rocket(f->kind)?172+(i%6):173):237)-NOSE;
            box(0,0,0,size,size,size,NOSE,0);
        }
    }
    if(g->casting)draw_float(g);
    if(g->reel_left){
        /* Reuse the item surface, depth and frustum clipping. This is
         * never a second stack a hopper could collect or a save could copy. */
        Fx t=(UNIT(REEL_TIME-g->reel_left)+g->subtick)/REEL_TIME;
        Vec to=g->player.at;to.y-=HALF;
        Vec at=plus(g->reel_at,scale(minus(to,g->reel_at),t));
        at.y+=times(UNIT(3)-times(UNIT(3),t),t);
        Drop reward={at,{.kind=g->reel_kind,.n=1},REEL_TIME-g->reel_left};
        pickup(&reward,1);
    }
    for(int i=0;i<MAX_DROPS;i++){
        Drop *drop=g->drops+i;if(!drop->stack.kind)continue;
        pickup(drop,0);
    }
    if(g->chips)draw_chips(g);
    if(scene->detail&1)draw_currents(g);
    /* Scenery cannot evict an actor or a banner. The depth keys resolve
     * the reversed row lists even when terrain is retained. */
    sky_scene(g);
}
