/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Mineclonia native framebuffer renderer. Signed Q16.16 throughout, with
 * 64-bit products only for narrowing. No floating-point ABI or kernel library. */
#include "engine.h"
#if defined(SHADE_ROWS) || defined(SHADE_STEP)
#include "shade_rows.h"
#endif
#if defined(PAIR_TOP) && (!defined(__arm__) || !defined(DOUBLE_LUT) || defined(C_SPANS) || defined(ENGINE_PROFILE) || defined(ENGINE_SUB16) || defined(C_ACTORS) || defined(ENGINE_COUNTERS) || defined(RECIP_RUN))
#error PAIR_TOP requires the ARM release raster and paired palette
#endif
#ifdef __arm__
_Static_assert(offsetof(Shared,memlen)==60&&offsetof(Shared,start)==64&&offsetof(Shared,selected)==80,"loop ABI");
_Static_assert(offsetof(Ray,blocks)==72&&offsetof(Ray,aim)==80&&offsetof(Aim,distance)==32,"ray ABI");
_Static_assert(offsetof(Span,n)==40&&offsetof(Span,diz)==36,"raster ABI");
#endif
#ifdef __arm__
uint32_t *feed_mem;
extern void finish_pair(uint32_t *,uint16_t *,uint16_t *,unsigned,uint32_t *);
#endif
Tables tables __attribute__((aligned(32)));
#if defined(ENGINE_REFERENCE) || defined(LOCAL_TRIG)
const uint16_t quarter[512] __attribute__((aligned(32)))={
#include "wave.inc"
};
#endif
#ifdef PRELIT
const unsigned engine_bytes=sizeof(Shared)+4096+8192*PRELIT;
#define PIXEL_KEY 16
#else
#define PIXEL_KEY 12
#ifdef WALL_TRIAL
const unsigned engine_bytes=sizeof(Shared)+sizeof(((Shared*)0)->textures);
#else
const unsigned engine_bytes=sizeof(Shared);
#endif
#endif
#ifdef ENGINE_PROFILE
#define DIAG(s,n) ((s)->commands==(n))
#else
#define DIAG(s,n) 0
#endif
enum {W=400,H=240,MAX_ACTIVE=254,CUT=4096,GLOW=8192};
typedef struct {Fx x,y;} Point;
/* Projection and shading are separate phases. Reuse the line buffer
 * for the direct-mapped corner cache. Each tag includes a batch serial
 * and all three local coordinates, in 1/16ths including snow and plants. */
typedef struct {uint32_t tag;Point xy;Fx z;} Corner;
#ifdef GRID_COLUMN
/* 32 column records immediately follow the ordinary corner cache.
 * The same frame-start and serial-wrap clear covers both tables. */
union {uint32_t row[W];Corner grid[160];} scratch __attribute__((aligned(32)));
#else
union {uint32_t row[W];Corner grid[128];} scratch __attribute__((aligned(32)));
#endif
#define depth scratch.row
static unsigned serial;
#ifdef ENGINE_COUNTERS
extern unsigned long visibility_counts[32];
static Fx last_floor,terms[64];
unsigned long new_area[6][4];
static void probed(Fx p){
    unsigned h=((unsigned)p*0x9e3779b9)>>26;
    visibility_counts[21]++;if(terms[h]==p)visibility_counts[22]++;
    terms[h]=p;
}
#define INC(k) (visibility_counts[(k)]++)
#else
#define INC(k) ((void)0)
#endif
#ifdef FRONT_FACE
#if !defined(__arm__) || !defined(FACE_LUT) || defined(REJECT_MERGED) || defined(ENGINE_COUNTERS)
#error FRONT_FACE needs the ARM direction tables and regular support test
#endif
typedef struct {int16_t n[3],u,v,pad;int off;} Support;
typedef struct {Fx origin[3];int count;Support planes[3][4];} Front;
Front front_data __attribute__((aligned(32)));
_Static_assert(sizeof(Support)==16&&offsetof(Front,count)==12&&offsetof(Front,planes)==16&&
               sizeof(Face)==16&&offsetof(Face,n)==10&&offsetof(Shared,mesh)%4==0,
               "ARM patch queue layout");
#define base3 front_data.origin
#define plane_count front_data.count
#define by_axis front_data.planes
#else
#ifdef ARM_ORDER
Fx order_base[3];
#define base3 order_base
#else
static Fx base3[3];
#endif
#endif
/* Partial products are shifted by 12 before the local coordinate
 * multiply. 4 fractional bits remain until the final rounding point. */
typedef struct {Fx cy,sy,cp,sp,xc,xs,zc,zs,yc,ys;unsigned lens_half;} Basis;
Basis basis __attribute__((aligned(8)));
_Static_assert(sizeof(Corner)==16&&offsetof(Corner,xy)==4&&offsetof(Corner,z)==12&&
               offsetof(Basis,lens_half)==40&&offsetof(Basis,xc)==16&&offsetof(Basis,yc)==32,"quad assembly ABI");
static inline int origin_term(Fx off,Fx unit){return (int)(((int64_t)off*unit)>>12);}

#ifdef LEAF_GATE
static Fx dx[3];
#if !defined(FIFO_LINK) || !defined(MERGE_TAIL) || !defined(FLAT_ROW) || defined(FOG_SPANS) || defined(FOG_BIN)
#error LEAF_GATE requires the indexed FIFO row path and the unused fog workspace
#endif
typedef Fx GateRow[3];
/* Populate the rays before projecting any face. */
#ifdef GATE_ROOM
#ifndef SHADE_STEP
#error GATE_ROOM requires the controller-prepared wall step table
#endif
/* Reuse only the inactive compressed denominators from 577 onward.
 * The glass pass uses at most 399. The near cutoff uses at most 34.
 * Keep the complete 1..576 region intact and use no extra pages. */
enum { RAY_OFFSET=320 };
_Static_assert(256+RAY_OFFSET>=W && H*sizeof(GateRow)+RAY_OFFSET<=sizeof(((InvZ*)0)->mid)
    && (offsetof(Shared,inv)+offsetof(InvZ,mid)+RAY_OFFSET)%32==0,"shared ray area");
#define GATE_ROW(s,y) (((GateRow*)(void*)((s)->inv.mid+RAY_OFFSET))[y])
#else
_Static_assert(H*sizeof(GateRow)<=sizeof(((Shared*)0)->fog_index),"gate ray scratch");
#define GATE_ROW(s,y) (((GateRow*)(void*)(s)->fog_index)[y])
#endif
extern unsigned gate_key(const Trap*,Fx,const Fx*,int);
#endif
#ifdef FIFO_LINK
/* Link as nodes are submitted. The mask brush still needs the original
 * row of each opaque edge, so recycle far_z only after its Hi-Z proof.
 * Glass keeps its actual top in next, and uses a separate ordered chain. */
#if !defined(__arm__) || defined(TRAP_TRIM) || defined(C_SPANS) || defined(ENGINE_PROFILE) || defined(MOTION_ROWS)
#error "use the full-resolution ARM row path with FIFO_LINK"
#endif
static unsigned last_glass;
#if FIFO_LINK == 2
static uint32_t starts[H] __attribute__((aligned(32)));
#define START(y) ((uint16_t)starts[y])
#else
static uint16_t starts[H] __attribute__((aligned(32)));
static uint16_t tails[H] __attribute__((aligned(32)));
#define START(y) starts[y]
#endif
static inline void link_edge(Shared *s,Trap *t,unsigned i){
    unsigned top=t->next;
    if(t->tex&0x4000){
        if(last_glass)s->edges[last_glass].far_z=i;
        else s->panes=i;
        last_glass=i;t->far_z=0;
        for(unsigned j=top;j<t->stop;j++)s->glaze[j]=1;
        return;
    }
#ifdef LEAF_GATE
    /* Keep the brush top in the low byte. Panes took their separate
     * chain above and never receive a depth certificate. */
    int a=t->axis&3;
    t->far_z=top|(gate_key(t,dx[a],GATE_ROW(s,top)+a,t->stop-1-top)<<8);t->next=0;
#else
    t->far_z=top;t->next=0;
#endif
#ifdef NEG_LINK
    /* Smaller positive trap identifiers take priority. Negating the
     * 16-bit identifier makes the unsigned maximum the earlier trap,
     * with zero already last. The builder still indexes positive tails. */
    _Static_assert(MAX_TRAPS<32768,"negative trap identifiers need a sign bit");
    unsigned ticket=(uint16_t)(0u-i);
#else
    unsigned ticket=i;
#endif
#if FIFO_LINK == 2
    unsigned chain=starts[top],prev=chain>>16;
    if(prev)s->edges[prev].next=ticket;
    else chain=ticket;
    starts[top]=(chain&65535u)|(i<<16);
#else
    unsigned prev=tails[top];
    if(prev)s->edges[prev].next=ticket;
    else starts[top]=ticket;
    tails[top]=i;
#endif
}
#else
static uint16_t starts[H];
#define START(y) starts[y]
#endif
#if defined(START_TABLES) && defined(TOP_CARRY)
#if !defined(__arm__) || TOP_PHASE!=START_TABLES || !defined(SHADE_STEP)
#error Startup phase or architecture mismatch
#endif
uint16_t seedtab[64] __attribute__((aligned(32)));
#else
#ifdef ALIGN_SEEDS
const uint16_t seedtab[64] __attribute__((aligned(32)))={
#else
const uint16_t seedtab[64]={
#endif
#include "seeds.inc"
};
#endif
#ifdef LEAF_GATE
static Fx sy,cy,sp,cp,eye[3];
#if !defined(LEAF_SLIM) || !defined(__arm__)
static Fx dir[3];
#endif
#else
static Fx sy,cy,sp,cp,eye[3],dx[3],dir[3];
#endif
static unsigned nt;
static Fx fog_near;
#ifdef LENS_FRAME
static int lens;
#else
enum { lens=FOCAL };
#endif
static inline int mag(int n){return n<0?-n:n;}
#ifdef __arm__
extern Fx recip(Fx d) __attribute__((const));
#else
static inline Fx recip(Fx d){
    unsigned x=d<0?0u-(uint32_t)d:(uint32_t)d;
    if(x<4)return d<0?-2147483647:2147483647;
    unsigned k=__builtin_clz(x),m=(x<<k)>>15;
    unsigned r=seedtab[(m>>10)&63];
    r=(unsigned)times(r,131072-times(m,r));
    r=(unsigned)times(r,131072-times(m,r));
    r=k>=15?r<<(k-15):r>>(15-k);
    return d<0?-(Fx)r:(Fx)r;
}
#endif
#ifdef RECIP_RUN
#if defined(DOUBLE_LUT) || defined(WALL_TRIAL) || defined(PRELIT)
#error "reciprocal and paired palette storage must not alias"
#endif
#include "recip_runs.h"
_Static_assert(RUN_COUNT*2<=sizeof(((Shared*)0)->recip_runs),"normalized runs");
#endif
#ifdef FOG_BIN
#if defined(FOG_SPANS) || defined(WALL_TRIAL)
#error "depth bins need the spare map area and a free raster slot"
#endif
#include "fog_depth.h"
_Static_assert(FOG_KEYS<=sizeof(((Shared *)0)->fog_index),"depth slots");
#endif
static inline int mul16(int a,int b){
#ifdef __arm__
    int r;__asm__("smulbb %0, %1, %2":"=r"(r):"r"(a),"r"(b));return r;
#else
    return (int16_t)a*(int16_t)b;
#endif
}
static inline int pixel(Fx v){return (v+32767)>>16;}
static inline Vec camera(Fx x,Fx y,Fx z){
    Fx d=times(x,sy)+times(z,cy);
    return (Vec){times(x,cy)-times(z,sy),times(y,cp)-times(d,sp),times(d,cp)+times(y,sp)};
}
static inline int planes(Vec v){
    int h=(v.z>>1)+(v.z>>4);
    return (v.z<ZNEAR)|((v.x< -v.z)<<1)|((v.x>v.z)<<2)|((v.y< -h)<<3)|((v.y>h)<<4);
}
void core_init(Shared *s){
    if(s->commands!=ENGINE_ABI)return;
#ifdef PRELIT
    if(s->wall_layout!=128+PRELIT||!(s->detail&1))return;
#endif
#ifdef WALL_TRIAL
    if(s->wall_layout!=WALL_TRIAL)return;
#endif
    s->commands=0;
#if defined(START_TABLES) && defined(TOP_CARRY)
    _Static_assert(sizeof tables==8192 && sizeof seedtab==128 &&
        offsetof(Shared,startup)%32==0 && offsetof(Shared,startup.seeds)%32==0,
        "aligned, complete initializer bursts");
    /* Reuse the fixed-width load/store loop. Both counts are in words. */
    copy_depth((uint32_t*)(void*)&tables,(uint32_t*)(void*)&s->startup.table,sizeof tables/4);
    copy_depth((uint32_t*)(void*)seedtab,(uint32_t*)(void*)s->startup.seeds,sizeof seedtab/4);
#else
    for(unsigned i=0;i<sizeof tables/4;i++)
        ((uint32_t*)&tables)[i]=((uint32_t*)&s->ready)[i];
#ifdef TOP_CARRY
#ifndef TOP_PHASE
#define TOP_PHASE 0
#endif
    /* Only 255 opaque source bytes exist. In the final group of 16
     * entries only its first member (sky) is live. Align its neighbors
     * so common daylight shades can share one 32-byte line. */
    _Static_assert(TOP_PHASE>=0&&TOP_PHASE<16,"palette alignment");
    /* Carry selects every nonzero texel. Interleave shades within
     * each color in our private LUT. The CPU's atlas stays canonical. */
    unsigned full=s->detail&1,shift=full?8:6,colors=1u<<shift;
    const uint16_t *src=full?s->ready.light[0]:s->ready.small.light[0];
    uint16_t *dst=full?tables.light[0]:tables.small.light[0];
    for(unsigned i=0;i<16*colors;i++){
        unsigned slot=(((i-1)&(colors-1))<<4)|(i>>shift),p=src[i];
        dst[slot]=p;
        if(full&&(s->bits&WIDE_PAIR)&&(!TOP_PHASE||slot<4080))
            s->pairs[slot+TOP_PHASE]=p|(p<<16);
    }
#elif defined(DOUBLE_LUT)
    /* The full-detail HUD reads the original indexed textures. These
     * words replace the unused small-mode icons in the existing mmap. */
    if((s->detail&1)&&(s->bits&WIDE_PAIR))
        for(int k=0;k<16;k++)for(int i=0;i<256;i++){
            uint32_t p=tables.light[k][i];
            s->pairs[256*k+i]=p|(p<<16);
        }
#endif
#endif
#ifdef FOG_BIN
    fill_fog_depth(s->fog_index);
#endif
#ifdef RECIP_RUN
    if(s->detail&1)fill_recip_runs(s->recip_runs);
#endif
    s->alive=ENGINE_READY;
}
void core_ray(Shared *s){
#ifdef LOCAL_TRIG
    Fx pitch=cosq(s->pitch);
    Fx d[3]={times(sinq(s->yaw),pitch),sinq(s->pitch),times(cosq(s->yaw),pitch)};
#else
    Fx d[3]={times(s->sine_yaw,s->cosine_pitch),s->sine_pitch,times(s->cosine_yaw,s->cosine_pitch)};
#endif
    Fx o[3]={s->pos.x,s->pos.y,s->pos.z};
    Ray r;
    r.blocks=s->blocks;r.material=s->material;r.aim=&s->aim;
    r.grid=s->roaming?s->window:0;
    r.dim[0]=s->w;r.dim[1]=s->h;r.dim[2]=s->l;
    s->aim=(Aim){0};
    for(int i=0;i<3;i++){
        int c=r.cell[i]=o[i]>>16;
        if((unsigned)c>=(unsigned)r.dim[i])return;
        r.dir[i]=d[i]>0?1:-1;
        int step=mag(d[i]);
        if(step<10)r.delta[i]=r.next[i]=0x40000000;
        else{
            r.delta[i]=recip(step);
            r.next[i]=times(mag(UNIT(c+(d[i]>0))-o[i]),r.delta[i]);
        }
    }
    ray_steps(&r);
}
static int clip(const Vec *src,Vec *dst){
    int count=0;
    Vec a=src[3];
    for(int j=0;j<4;j++){
        Vec b=src[j];
        if((a.z>=ZNEAR)!=(b.z>=ZNEAR)){
            Fx f=times(ZNEAR-a.z,recip(b.z-a.z));
            dst[count++]=(Vec){a.x+times(b.x-a.x,f),a.y+times(b.y-a.y,f),ZNEAR};
        }
        if(b.z>=ZNEAR)dst[count++]=b;
        a=b;
    }
    return count;
}
/* A chunk strictly precedes every chunk behind it on the same view ray in
 * Manhattan order. Commit only fully opaque coverage, after the whole chunk. */
#ifdef PAD_HIZ
/* During projection the first 32768 bytes of the glass scratch hold
 * sort links. The next 3840 bytes are free until rasterization. */
typedef uint16_t TileRows[30][64];
#define HIZ(s) ((s)->padded.grid)
#else
#define HIZ(s) ((s)->hiz)
#endif
/* Camera-space Z rounded outwards in Q8.8. 0xffff means at least one
 * background pixel could remain. Only fully covered tiles can occlude. */
static inline int behind(const Shared *s,int l,int r,int top,int bot,unsigned z){
    int a=l>>3,b=(r-1)>>3;
    for(int y=top>>3;y<=((bot-1)>>3);y++){
        const uint16_t *line=HIZ(s)[y];
        for(int i=a;i<=b;i++)if(line[i]>=z)return 0;
    }
    return 1;
}
static void reduce_tiles(Shared *s,const Trap *t){
    int top=t->next;
    int start=(top+7)&~7;
    if(start+8>t->stop)return;
    /* Both edges are linear. The largest left and smallest right edges
     * over the first and last pixel centres enclose an opaque rectangle. */
    Fx l=t->l+(start-top+(t->dl>0?7:0))*t->dl;
    Fx r=t->r+(start-top+(t->dr<0?7:0))*t->dr;
    for(int y=start;y+8<=t->stop;y+=8){
        int a=(limit(pixel(l),0,W)+7)>>3,b=limit(pixel(r),0,W)>>3;
        uint16_t *q=HIZ(s)[y>>3];
        for(int i=a;i<b;i++)if(t->far_z<q[i])q[i]=t->far_z;
        if(y+16<=t->stop){l+=8*t->dl;r+=8*t->dr;}
    }
}
/* One horizontal mask per row, 400 active bits + 16 pad bits. Bits
 * describe opaque coverage in completed front-to-back cells only.
 * The inner single-word case covers most village windows and shaped blocks. */
static inline int masked(const uint32_t *p,unsigned a,unsigned b,uint32_t head,uint32_t tail){
    if(a==b){uint32_t mask=head&tail;return (p[a]&mask)==mask;}
    if((p[a]&head)!=head||(p[b]&tail)!=tail)return 0;
    while(++a<b)if(~p[a])return 0;
    return 1;
}
/* Trim complete leading and trailing scanlines against the previous
 * cells' coverage. Keep exact endpoints on every partially covered row.
 * A masked cutout can be rejected but can never contribute opaque bits. */
static __attribute__((unused)) int clip_rows(const Shared *s,int x0,int x1,int *top,int *bottom){
    int y0=*top,y1=*bottom;
    unsigned a=x0>>5,b=(x1-1)>>5;
    uint32_t head=~0u<<(x0&31),tail=~0u>>((-x1)&31);
    if(a==b){
        uint32_t mask=head&tail;
        while(y0<y1&&(s->mask[y0][a]&mask)==mask)y0++;
#ifndef SKIP_ROW_TRIM
        while(y0+1<y1&&(s->mask[y1-1][a]&mask)==mask)y1--;
#endif
    }else{
        while(y0<y1&&masked(s->mask[y0],a,b,head,tail))y0++;
#ifndef SKIP_ROW_TRIM
        while(y0+1<y1&&masked(s->mask[y1-1],a,b,head,tail))y1--;
#endif
    }
#ifndef SKIP_ROW_TRIM
    *top=y0;*bottom=y1;
#endif
    return y0>=y1;
}
#ifdef TRAP_TRIM
/* Test the actual rounded samples at the two ends of a trapezoid.
 * Projected silhouettes from earlier cells alone are not a proof of
 * depth. A whole 8x8 tile must also have a strictly nearer far edge.
 * Empty runs are always free to drop. Preserve surviving UV endpoints. */
static int trim_edge(const Shared *s,Trap *t,unsigned near_z){
    int top=t->next,bottom=t->stop;
    for(int pass=0;pass<TRAP_TRIM;pass++){
        int y=pass?bottom-1:top,sign=pass?-1:1;
        Fx l=(Fx)(t->l+(unsigned)(y-t->next)*t->dl);
        Fx r=(Fx)(t->r+(unsigned)(y-t->next)*t->dr);
        while(top<bottom){
            int a=pixel(l),b=pixel(r);
            if(a<0)a=0;
            if(b>W)b=W;
#ifdef ONLY_EMPTY
            (void)s;(void)near_z;
            if(a<b)break;
#else
            if(a<b&&!behind(s,a,b,y,y+1,near_z))break;
#endif
            if(pass)bottom--;else top++;
            y+=sign;l=(Fx)(l+(unsigned)sign*t->dl);r=(Fx)(r+(unsigned)sign*t->dr);
        }
        if(top>=bottom)return 0;
        if(!pass){t->l=l;t->r=r;t->next=top;}
    }
    t->stop=bottom;
    return 1;
}
#endif
#ifdef __arm__
extern void brush_opaque(uint32_t *mask,const Trap *t,const Trap *end);
#endif
static void cover(Shared *s,int first){
#ifdef __arm__
    brush_opaque(&s->mask[0][0],s->edges+first,s->edges+nt+1);
#else
    for(unsigned k=first;k<=nt;k++){
        Trap *t=&s->edges[k];
        if(t->tex&CUT)continue;
        Fx l=t->l,r=t->r;
        uint32_t *p=s->mask[t->next];
        for(int y=t->next;y<t->stop;y++,l+=t->dl,r+=t->dr,p+=13){
            int x0=pixel(l),x1=pixel(r);
            if(x0<0)x0=0;
            if(x1>W)x1=W;
            if(x0>=x1)continue;
            unsigned a=x0>>5,b=(x1-1)>>5;
            uint32_t head=~0u<<(x0&31),tail=~0u>>((-x1)&31);
            if(a==b)p[a]|=head&tail;
            else{
                p[a]|=head;p[b]|=tail;
                while(++a<b)p[a]=~0u;
            }
        }
    }
#endif
}
static inline Fx projected(Fx x,Fx f){
    int64_t v=((int64_t)x*f)>>16;
    return (Fx)(v>UNIT(7900)?UNIT(7900):v< -UNIT(7900)?-UNIT(7900):v);
}
#if defined(WINDOW_ROWS) && (!defined(RECT_ROWS) || !defined(__arm__) || defined(PAD_HIZ) || defined(REJECT_MERGED))
#error WINDOW_ROWS uses the packed ARM mask walker for complete patches
#endif
#ifdef WINDOW_TIGHT
#ifndef WINDOW_ROWS
#error WINDOW_TIGHT needs the trimmed row interval
#endif
static union {int16_t axis[4];uint32_t packed;} column_clip;
#define side_cut column_clip.axis
#endif
#ifdef PATCH_COLUMNS
/* Narrow only against coverage committed by complete, nearer cells.
 * Every returned column must have at least one gap in the whole
 * projected height. The all-masked case prunes the entire patch. */
#ifndef WINDOW_TIGHT
static union {int16_t axis[2];uint32_t packed;} column_clip;
#define side_cut column_clip.axis
#endif
static int narrow_columns(const Shared *s,int l,int r,int top,int bot){
#if defined(COLUMN_WALK) && defined(__arm__)
    extern unsigned patch_columns(const uint32_t *,unsigned,unsigned,unsigned) __attribute__((pure));
    _Static_assert(sizeof s->mask[0]==52,"patch_columns stride");
    column_clip.packed=patch_columns(s->mask[top],bot-top,l,r);
    return column_clip.packed==~0u;
#else
    int a=l>>5,b=(r-1)>>5,first=W,last=0;
    for(int i=a;i<=b;i++){
        unsigned m=~0u;
        if(i==a)m&=~0u<<(l&31);
        if(i==b)m&=~0u>>((-r)&31);
        unsigned covered=m;
        for(int y=top;y<bot&&covered;y++)covered&=s->mask[y][i];
        unsigned open=covered^m;
        if(!open)continue;
        if(first==W)first=32*i+__builtin_ctz(open);
        last=32*i+32-__builtin_clz(open);
    }
    if(!last)return 1;
#ifdef COLUMN_WALK
    side_cut[0]=(first+12)*19;
    side_cut[1]=(W-last+12)*19;
#else
    if(first>l+2)side_cut[0]=(first+12)*19;
    if(last<r-2)side_cut[1]=(W-last+12)*19;
#endif
    return 0;
#endif
}
#endif
/* Project the support interval of the tight object-space box. This is
 * equivalent to evaluating the extrema at the eight AABB corners, rounded
 * out before the division. The 2-pixel guard absorbs Q16.16 rounding. */
static int reject_bounds(const Shared *s,Vec p,int x,int y,int z){
    Fx hx=(mag(cy)*x+mag(sy)*z+31)>>5;
    Fx hz=(mag(sy)*x+mag(cy)*z+31)>>5;
    Fx hy=y*2048;
    Fx rx=hx+12,ry=times(hy,cp)+times(hz,mag(sp))+12,rz=times(hz,cp)+times(hy,mag(sp))+12;
    int far_z=p.z+rz,near_z=p.z-rz;
    #ifdef LENS_FRAME
    int limit_z=((far_z+255)>>8)*s->spread;
#else
    int limit_z=far_z;
#endif
    if(far_z<ZNEAR||mag(p.x)>limit_z+rx||mag(p.y)>(limit_z>>1)+(limit_z>>4)+ry)return 1;
    if(near_z<ZNEAR)return 0;
    Fx near_scale=lens*recip(near_z),far_scale=lens*recip(far_z);
    int x0=p.x-rx,x1=p.x+rx,y0=p.y-ry,y1=p.y+ry;
    int l=limit(198+(projected(x0,x0<0?near_scale:far_scale)>>16),0,W);
    int r=limit(203+(projected(x1,x1>0?near_scale:far_scale)>>16),0,W);
    int top=limit(118-(projected(y1,y1>0?near_scale:far_scale)>>16),0,H);
    int bot=limit(123-(projected(y0,y0<0?near_scale:far_scale)>>16),0,H);
    if(l>=r||top>=bot)return 1;
#ifdef WINDOW_ROWS
    extern unsigned window_rows(int,int,int,int,const void *,unsigned) __attribute__((pure));
    unsigned rows=window_rows(l,top,r,bot,s->hiz,near_z>>8);
    if(rows==1)return 2;
    if(near_z<UNIT(2))return 0;
    if(rows<65536u)return 2;
    top=(uint16_t)rows;bot=rows>>16;
#ifdef WINDOW_TIGHT
    /* Vertical plane sum is 2*(9/16)*forward in Q13, with positive
     * view-space Y pointing up. 34*214*9/8 < 8192. Keep two full
     * pixels of slack and the existing 1/16 block support guard. */
    if(bot<H-2)side_cut[2]=(H-bot-2)*34;
    if(top>2)side_cut[3]=(top-2)*34;
#endif
#else
    if(behind(s,l,r,top,bot,near_z>>8))return 2;
#endif
#ifdef PATCH_COLUMNS
    /* Keep the original near path. The support and rectangle guards are
     * conservative only while every point is beyond the near plane. */
    if(near_z>=UNIT(2)&&narrow_columns(s,l,r,top,bot))return 2;
#endif
#ifdef PATCH_HORIZON
    /* Fill holes only with the exact previous cells' opacity. This tests
     * the whole projected cell, including its two-pixel guard band. */
    if(clip_rows(s,l,r,&top,&bot))return 2;
#endif
    return 0;
}
static int reject_box(const Shared *s,const Batch *b){
#ifdef WINDOW_TIGHT
    __builtin_memset(side_cut,0,sizeof side_cut);
#elif defined(PATCH_COLUMNS)
    side_cut[0]=side_cut[1]=0;
#endif
    Vec p=camera(UNIT(b->x)-eye[0]+b->mid[0]*2048,UNIT(b->y)-eye[1]+b->mid[1]*2048,
        UNIT(b->z)-eye[2]+b->mid[2]*2048);
    return reject_bounds(s,p,b->half[0],b->half[1],b->half[2]);
}
static inline Vec locate(uint32_t key){
    int x=key&255,y=(key>>8)&255,z=(key>>16)&255;
    Fx xc=(basis.xc+x*basis.cy)>>4,xs=(basis.xs+x*basis.sy)>>4;
    Fx zc=(basis.zc+z*basis.cy)>>4,zs=(basis.zs+z*basis.sy)>>4;
    Fx yc=(basis.yc+y*basis.cp)>>4,ys=(basis.ys+y*basis.sp)>>4;
    Fx d=xs+zc;
    return (Vec){xc-zs,yc-times(d,basis.sp),ys+times(d,basis.cp)};
}
#if !defined(__arm__) || defined(C_QUADS)
#include "edge_math.h"
static inline Point project_corner(Vec p){
    uint64_t e=slope_reciprocal(p.z);
    Fx scale=(lens/2)*((unsigned)e>>(23-(e>>32)));
    int64_t x=((int64_t)p.x*scale)>>21,y=((int64_t)p.y*scale)>>21;
    return (Point){UNIT(200)+(x>UNIT(7900)?UNIT(7900):x< -UNIT(7900)?-UNIT(7900):x),
        UNIT(120)-(y>UNIT(7900)?UNIT(7900):y< -UNIT(7900)?-UNIT(7900):y)};
}
#endif
static inline Point screen(Vec p){
    Fx scale=lens*recip(p.z);
    return (Point){UNIT(200)+projected(p.x,scale),UNIT(120)-projected(p.y,scale)};
}
#if defined(__arm__) && !defined(C_QUADS)
#define QUAD4
#ifndef SKIP_SUPPORT
#define DIRECT_SUPPORT
#endif
extern int project4(Point *xy,unsigned key,unsigned u,unsigned v);
#endif
static __attribute__((noinline)) int projected_quad(Point *xy,Fx *lo,Fx *hi,unsigned k,unsigned u,unsigned v){
    unsigned keys[]={k,k+u,k+u+v,k+v};
#ifdef QUAD4
    (void)hi;
#else
    Fx z0=INT32_MAX,z1=0;
    for(int i=0;i<4;i++){
        uint32_t key=keys[i];
        Corner *c=&scratch.grid[(key*0x9e3779b9u)>>25];
#ifdef ENGINE_COUNTERS
        extern unsigned long visibility_counts[32];
        visibility_counts[0]++;if(c->tag==key)visibility_counts[1]++;
#endif
        if(c->tag!=key){
            Vec q=locate(key);
            c->tag=key;c->z=q.z;
            if(q.z>=ZNEAR)c->xy=project_corner(q);
        }
        if(c->z<z0)z0=c->z;
        if(c->z>z1)z1=c->z;
        xy[i]=c->xy;
    }
    if(z1<ZNEAR)return 0;
    *hi=z1;
    if(z0>=ZNEAR){*lo=z0;return 4;}
#endif
    /* Only the near-plane case needs unprojected positions. */
    Vec p[4],near[6];
    for(int i=0;i<4;i++)p[i]=locate(keys[i]);
    int n=clip(p,near);*lo=ZNEAR;
    for(int i=0;i<n;i++)xy[i]=screen(near[i]);
    return n;
}
#ifdef DIRECT_SUPPORT
#ifdef FRONT_FACE
extern void project_front(Shared *,const Face *,const uint16_t *,const uint16_t *);
#else
typedef struct {int16_t n[3],u,v,pad;int off;} Support;
static Support by_axis[3][4];
extern int supports(const Face *,const Support *,unsigned count);
#endif
#else
static Plane planes_local[4];
#endif
#ifndef FRONT_FACE
static int plane_count;
#endif
/* Activate only planes cutting the tight patch bounds. One sixteenth
 * of a block guards against rounding in the support coefficients. */
static void cull_planes(const Shared *s,const Batch *b){
    int n=0;
    for(int i=0;i<4;i++){
        const Plane *p=s->planes+i;
#if defined(PATCH_COLUMNS) || defined(WINDOW_TIGHT)
        Plane tight;
#ifdef WINDOW_TIGHT
        if(side_cut[i]){
#else
        if(i<2&&side_cut[i]){
#endif
            /* p0+p1 = twice forward, p0-p1 = twice right, in Q13.
             * 19/8192 <= 1/(2*214). With the 14-pixel side overscan
             * this leaves >=2 pixels of slack on the new inner edge. */
            for(int j=0;j<3;j++){
                int d=p->n[j];
                d-=mul16(d+s->planes[i^1].n[j],side_cut[i])>>13;
                tight.n[j]=d;tight.up[j]=d>0?d:0;
            }
            p=&tight;
        }
#endif
        int off=8192,lower=0;
        for(int j=0;j<3;j++){
            int d=p->n[j];
            off+=(int)(((int64_t)d*base3[j])>>12);
            lower+=mul16(d,b->mid[j])-mul16(mag(d),b->half[j]);
        }
        if(lower+off*2<0){
#ifdef DIRECT_SUPPORT
            for(unsigned a=0;a<3;a++){
                int u=a==2?0:a+1,v=a==0?2:a-1;
                by_axis[a][n]=(Support){{p->n[0],p->n[1],p->n[2]},p->up[u],p->up[v],0,off};
            }
#else
            planes_local[n]=*p;planes_local[n].off=off;
#endif
            n++;
        }
    }
    plane_count=n;
}
static inline int madd(int a,int b,int sum){
#if defined(__arm__)
    int r;__asm__("smlabb %0,%1,%2,%3":"=r"(r):"r"(a),"r"(b),"r"(sum));return r;
#else
    return sum+(int16_t)a*(int16_t)b;
#endif
}
#ifdef FRONT_FACE
#ifndef DIRECT_SUPPORT
#error FRONT_FACE requires the packed plane support vectors
#endif
#if FRONT_KEY==2
/* Shared is cache-line aligned. Carry the resolved normal in its otherwise
 * zero low bits, so all inputs fit in the four argument registers. */
_Static_assert(_Alignof(Shared)>=8,"normal bits in aligned page address");
void front_submit(uintptr_t page_axis,const Face *f,Fx depth_plane,unsigned offset){
    Shared *s=(Shared *)(page_axis&~(uintptr_t)7);
    unsigned n=page_axis&7;
#elif FRONT_KEY==1
void front_submit(Shared *s,const Face *f,Fx depth_plane,unsigned n,unsigned offset){
#else
void front_submit(Shared *s,const Face *f,Fx depth_plane,unsigned n){
#endif
    unsigned face_info=s->face_lookup[n],a=n>>1,u=face_info&3,v=(face_info>>2)&3;
#else
static __attribute__((noinline)) void project_face(Shared *s,const Batch *b,const Face *f,int dist){
    INC(25);
    unsigned n=f->n;
#if !defined(DIRECT_SUPPORT) || defined(REJECT_MERGED)
    Fx p[3]={base3[0]+f->p[0]*4096,base3[1]+f->p[1]*4096,base3[2]+f->p[2]*4096};
#endif
#ifdef DIRECT_SUPPORT
    if(n==6){
        Fx px=base3[0]+f->p[0]*4096,pz=base3[2]+f->p[2]*4096;
        n=mag(px)>mag(pz)?0:4;
        if((n==0?px:pz)+HALF<0)n++;
    }
#ifdef FACE_LUT
    unsigned face_info=s->face_lookup[n],a=n>>1,u=face_info&3,v=(face_info>>2)&3;
#else
    unsigned a=n>>1,u=a==2?0:a+1,v=a==0?2:a-1;
#endif
    Fx depth_plane=base3[a]+f->p[a]*4096+(f->n==6?HALF:0);
    if((n&1)?depth_plane>=-96:depth_plane<=96)return;
#else
    if(n==6){
        /* Camera-facing axis for vegetation. Keep one cutout at low detail. */
        n=mag(p[0])>mag(p[2])?0:4;
        p[n>>1]+=HALF;
        if(p[n>>1]<0)n++;
    }
    int a=n>>1,u=a==2?0:a+1,v=a==0?2:a-1;
    Fx depth_plane=p[a];
    if((n&1)?depth_plane>=-96:depth_plane<=96)return;
#ifndef SKIP_SUPPORT
    if(f->n!=6)for(int i=0;i<plane_count;i++){
        const Plane *q=planes_local+i;
        int dot=madd(q->n[0],f->p[0],q->off);
        dot=madd(q->n[1],f->p[1],dot);
        dot=madd(q->n[2],f->p[2],dot);
        dot=madd(q->up[u],f->w,dot);
        if(madd(q->up[v],f->h,dot)<0)return;
    }
#endif
#endif
    /* Merged faces have zero extent along the surface normal. Evaluate
     * the bounding interval before any of the four vertex projections. */
#ifdef REJECT_MERGED
    if(f->w>16||f->h>16){
        int size[3]={0};size[u]=f->w;size[v]=f->h;
        Vec mid=camera(p[0]+size[0]*2048,p[1]+size[1]*2048,p[2]+size[2]*2048);
        int reject=reject_bounds(s,mid,size[0],size[1],size[2]);
        if(reject){
            if(reject==2){s->stats.hiz_face++;s->stats.hidden++;}
            return;
        }
    }
#endif
#endif
#ifdef FRONT_KEY
#if !defined(FRONT_FACE) || (FRONT_KEY!=1 && FRONT_KEY!=2)
#error FRONT_KEY uses the ARM front queue interface
#endif
    unsigned key=serial+offset;
#else
    unsigned key=serial+(unsigned)f->p[0]+((unsigned)f->p[1]<<8)+((unsigned)f->p[2]<<16);
    if(f->n==6)key+=8u<<(8*a);
#endif
    Fx min_z,max_z;
    INC(26);
#if defined(EDGE_SLOPE) && defined(__arm__)
    /* Each reached edge can span several sub-trapezoids. Keep its
     * Q16.16 slope next to the original, unmodified polygon. */
    Point xy[12];
#else
    Point xy[6];
#endif
    unsigned inc_u=(unsigned)f->w<<(8*u),inc_v=(unsigned)f->h<<(8*v);
    int count;
#ifdef QUAD4
    count=project4(xy,key,inc_u,inc_v);
    min_z=xy[4].x;max_z=xy[4].y;
    if(count<0)
#endif
        count=projected_quad(xy,&min_z,&max_z,key,inc_u,inc_v);
    if(count<3)return;
#if defined(RECT_ROWS) && defined(__arm__) && !defined(PAD_HIZ) && !defined(SKIP_FACE_HIZ) && !defined(SKIP_ROW_TRIM)
    /* Preserve rejection counters without returning four coordinates.
     * Empty = 0, HIZ = 1, fully masked = 2. A surviving rectangle has
     * a nonzero exclusive end row in the upper halfword. */
    _Static_assert(offsetof(Shared,mask)-offsetof(Shared,hiz)==3008 &&
        sizeof s->mask[0]==52 && sizeof s->hiz[0]==100,"rect_rows ABI");
    extern unsigned rect_rows(const Point *,unsigned,const void *,unsigned) __attribute__((pure));
    unsigned rows=rect_rows(xy,count,s->hiz,min_z>>8);
    if(rows<65536u){
        if(rows==1)s->stats.hiz_face++;
        if(rows)s->stats.hidden++;
        return;
    }
    int miny=(uint16_t)rows,maxy=rows>>16;
#else
#if defined(RECT_BOUNDS) && defined(__arm__) && !defined(RECT_ROWS)
    /* bounds4 clips the start on the left/top and end on the right/bottom.
     * Entirely off-screen intervals stay empty (including negative ends).
     * All surviving intervals equal the doubly clamped scalar result. */
    extern uint64_t bounds4(const Point *,int) __attribute__((pure));
    uint64_t box=bounds4(xy,count);
    int minx=(uint16_t)box,maxx=(int32_t)box>>16;
    int miny=(uint16_t)(box>>32),maxy=(int32_t)(box>>32)>>16;
#else
    Fx leftmost=xy[0].x,rightmost=leftmost,top=xy[0].y,bottommost=top;
    for(int i=1;i<count;i++){
        Fx x=xy[i].x,y=xy[i].y;
        if(x<leftmost)leftmost=x;
        if(x>rightmost)rightmost=x;
        if(y<top)top=y;
        if(y>bottommost)bottommost=y;
    }
    int minx=limit(pixel(leftmost),0,W),maxx=limit(pixel(rightmost),0,W);
    int miny=limit(pixel(top),0,H),maxy=limit(pixel(bottommost),0,H);
#endif
    if(minx>=maxx||miny>=maxy)return;
#ifndef SKIP_FACE_HIZ
    if(behind(s,minx,maxx,miny,maxy,min_z>>8)){s->stats.hiz_face++;s->stats.hidden++;return;}
#endif
    if(clip_rows(s,minx,maxx,&miny,&maxy)){s->stats.hidden++;return;}
#endif
    int tex=(f->tile-1)&4095;
    uint8_t flags=s->material[f->kind];
    if((flags&2)||f->n==6)tex|=CUT;
    if(flags&4)tex|=GLOW;
    if(flags&8)tex=0x4000|CUT|flags;
#ifdef FACE_LUT
    int light=face_info>>4;
#else
    int light=n==3?0:n==2?3:a==0?2:1;
#endif
    Fx inv=recip(depth_plane);
    Fx diz=(Fx)(((int64_t)dx[a]*inv+32768)>>16);
    s->stats.faces++;
    INC(23);
    int y0=miny;
#if defined(EDGE_SLOPE) && defined(__arm__)
    for(int j=0;j<count;j++)xy[6+j].x=0;
#endif
    while(y0<maxy){
#ifdef __arm__
        extern int walk_edges(const Point *,const Point *,Fx,Trap *);
        if(nt+1>=MAX_TRAPS){s->overflow++;return;}
        Trap *t=s->edges+nt+1;
        int y1=walk_edges(xy,xy+count,UNIT(y0)+HALF,t);
        if(y1>maxy)y1=maxy;
        if(y1<=y0)return;
        nt++;
        t->inv=inv;t->diz=diz;t->next=y0;t->tex=tex;
        t->far_z=(max_z+255+8192)>>8;t->stop=y1;t->axis=(light<<2)|a;
#else
        int bottom_y=16000,nedge=0;
        Fx xs[2],slope[2];
        for(int i=0,j=count-1;i<count;j=i++){
            Point l=xy[j],r=xy[i];
            if(l.y>r.y){Point t=l;l=r;r=t;}
            int bottom=pixel(r.y);
            if(pixel(l.y)>y0||bottom<=y0)continue;
            if(bottom<bottom_y)bottom_y=bottom;
            Fx ds=edge_step(r.x-l.x,r.y-l.y);
            slope[nedge]=ds;
            xs[nedge]=l.x+times(UNIT(y0)+HALF-l.y,(Fx)ds);
            if(++nedge==2)break;
        }
        int y1=bottom_y<maxy?bottom_y:maxy;
        if(nedge<2||y1<=y0)return;
        if(nt+1>=MAX_TRAPS){s->overflow++;return;}
        INC(24);if(y0==miny&&y1==maxy)INC(27);
        Trap *t=s->edges+(++nt);
        *t=(Trap){0,0,0,0,inv,diz,y0,tex,(max_z+255+8192)>>8,y1,(light<<2)|a};
        edge_pair(t,xs,slope,(bottom_y-y0)>>1);
#endif
        /* Near the eye, clipped edges amplify 16.16 camera error. Expand
         * solid boundaries by 1/32 px horizontally and 1/64 vertically.
         * Cutout textures must keep their exact UV silhouettes. */
        if(min_z<=UNIT(4)&&!(tex&CUT)){
            t->l-=2048+(mag(t->dl)>>6);
            t->r+=2048+(mag(t->dr)>>6);
        }
        /* Commit opaque tile bounds immediately. Unlike the one-bit
         * coverage mask, these bounds are safe within the same bucket. */
#ifdef ENGINE_COUNTERS
        extern unsigned long trims[7];
        int start_hidden=0,end_hidden=0,total_hidden=0;
        for(int j=0;j<y1-y0;j++){
            int l=limit(pixel(t->l+j*t->dl),0,W),r=limit(pixel(t->r+j*t->dr),0,W);
            if(r<=l||masked(s->mask[y0+j],l>>5,(r-1)>>5,~0u<<(l&31),~0u>>((-r)&31))){
                if(j==start_hidden)start_hidden++;
                end_hidden++;total_hidden++;
            }else end_hidden=0;
        }
        trims[0]++;trims[1]+=y1-y0;trims[2]+=total_hidden;
        if(total_hidden==y1-y0){trims[3]++;trims[4]+=total_hidden;}
        else {trims[5]+=start_hidden;trims[6]+=end_hidden;}
#endif
        if(!(tex&CUT))reduce_tiles(s,t);
#ifdef TRAP_TRIM
        if(!(tex&0x4000)&&!trim_edge(s,t,(unsigned)min_z>>8))nt--;
#endif
#if defined(MERGE_TAIL) && defined(__arm__) && !defined(C_SPANS)
        /* Both consumers sample pixel centers. Add the edge bias once.
         * Panes keep their unbiassed coordinates for the controller. */
        if(!(tex&0x4000)){t->l+=32767;t->r+=32767;}
#endif
#ifdef FIFO_LINK
        link_edge(s,t,nt);
#endif
        y0=y1;
    }
#ifndef FRONT_FACE
    (void)b;(void)dist;
#endif
}
#ifdef ARM_ORDER
_Static_assert(sizeof(Face)==16&&offsetof(Face,p)==0&&offsetof(Face,w)==6&&
               offsetof(Face,h)==8&&offsetof(Face,n)==10&&offsetof(Shared,mesh)%4==0,"sort ABI");
extern unsigned order_faces(const Face *,uint16_t *,uint16_t *,unsigned);
#else
static inline int gap(int p,int size){return p>0?p:p+size<0?-p-size:0;}
/* Stable Manhattan buckets, in local sixteenths. Keep the exact sort key
 * including sub-block eye motion, back-face ties and the original face
 * index on ties. The order then persists across every in-place turn. */
static __attribute__((noinline)) void arrange(Shared *s,Batch *b){
    int pos[]={(eye[0]>>12)-b->x*16,(eye[1]>>12)-b->y*16,(eye[2]>>12)-b->z*16};
    int base=gap(-pos[0],128)+gap(-pos[1],128)+gap(-pos[2],128);
    uint16_t heads[25]={0},*order=s->order+b->first,*next=s->bucket_link;
    const Face *faces=s->mesh+b->first;
    for(int j=b->n;j--;){
        const Face *f=faces+j;
        int a=f->n>>1,u=a==2?0:a+1,v=a==0?2:a-1;
        int dist;
        if(a<3){
            int k=f->p[a]-pos[a];
            if((f->n&1)?k>0:k<0)continue;
            dist=mag(k)+gap(f->p[u]-pos[u],f->w)+gap(f->p[v]-pos[v],f->h);
        }else dist=mag(f->p[0]-pos[0])+mag(f->p[1]-pos[1])+mag(f->p[2]-pos[2]);
        int r=limit((dist-base)>>4,0,24);
        next[j]=heads[r];heads[r]=(uint16_t)(j+1);
    }
    unsigned n=0;
    for(int r=0;r<25;r++)for(unsigned j=heads[r];j;j=next[j-1])order[n++]=j-1;
    b->sorted=n;
}
#endif
static void project_scene(Shared *s){
#ifndef LENS_FRAME
    /* Parent subchunks are 16 cubed. Six signed frustum distances are
     * compared to conservative sphere extents before any face loads. */
    for(int g=0;g<s->ngroups;g++){
        Group *f=s->group+g;
        int x=UNIT(f->x)-eye[0],y=UNIT(f->y)-eye[1],z=UNIT(f->z)-eye[2];
        Vec p=camera(x,y,z);
        int r=UNIT(f->radius+2);
        int left=p.z+(r+r/2);
        int top=(p.z>>1)+(p.z>>4)+r+(r>>2);
        if(p.z+r<ZNEAR||p.z-r>UNIT(s->range+2)||p.x< -left||p.x>left||p.y< -top||p.y>top){
            f->allowed=0;continue;
        }
        int allow=f->directions;
        if(x>=UNIT(8))allow&=~2;
        if(x<= -UNIT(8))allow&=~1;
        if(y>=UNIT(8))allow&=~8;
        if(y<= -UNIT(8))allow&=~4;
        if(z>=UNIT(8))allow&=~32;
        if(z<= -UNIT(8))allow&=~16;
        f->allowed=allow;
    }
#endif
    uint16_t bins[40]={0};
    for(int i=s->nbatch;i--;){
        Batch *b=&s->batches[i];
        if(!(b->directions&s->group[b->parent].allowed)){s->stats.culled++;continue;}
        int x=b->x+4-(eye[0]>>16),y=b->y+4-(eye[1]>>16),z=b->z+4-(eye[2]>>16);
        int d=mul16(x,x)+mul16(y,y)+mul16(z,z);
#ifdef LENS_FRAME
        /* The next stage checks tighter extents in view space. Do not
         * rotate the same patch twice just to reject its looser cube. */
        if(d>mul16(s->range+6,s->range+6)){
#else
        Vec p=camera(UNIT(x),UNIT(y),UNIT(z));
        if(d>mul16(s->range+6,s->range+6)||p.z+UNIT(8)<ZNEAR||
            mag(p.x)>p.z+UNIT(12)||mag(p.y)>(p.z>>1)+(p.z>>4)+UNIT(10)){
#endif
            s->stats.culled++;continue;
        }
        int r=mag((eye[0]>>19)-(b->x>>3))+mag((eye[1]>>19)-(b->y>>3))+mag((eye[2]>>19)-(b->z>>3));
        if(r>=40)continue;
        s->next_batch[i]=bins[r];bins[r]=(uint16_t)(i+1);
    }
    for(int d=0;d<40;d++)for(unsigned i=bins[d];i;i=s->next_batch[i-1]){
        Batch *b=&s->batches[i-1];
        if(!b->n||b->n>16384||b->first+b->n>MAX_FACES)continue;
        if(DIAG(s,8))continue;
        int reject=reject_box(s,b);
        if(reject){
            if(reject==2){s->stats.hiz_batch++;s->stats.pruned+=b->n;}
            else s->stats.culled++;
            continue;
        }
#ifndef ARM_ORDER
        if(b->sorted==UINT16_MAX)arrange(s,b);
#endif
        int first=nt+1;s->stats.visible++;
        if(!serial){
            clear_row((uint16_t*)&scratch,0,sizeof scratch/2);
            serial=1u<<24;
        }
        base3[0]=UNIT(b->x)-eye[0];base3[1]=UNIT(b->y)-eye[1];base3[2]=UNIT(b->z)-eye[2];
#ifdef ARM_ORDER
        if(b->sorted==UINT16_MAX)
            b->sorted=order_faces(s->mesh+b->first,s->order+b->first,s->bucket_link,b->n);
#endif
        basis=(Basis){cy,sy,cp,sp,origin_term(base3[0],cy),origin_term(base3[0],sy),
            origin_term(base3[2],cy),origin_term(base3[2],sy),origin_term(base3[1],cp),origin_term(base3[1],sp),lens>>1};
#ifndef SKIP_SUPPORT
        cull_planes(s,b);
#endif
        if(DIAG(s,7))continue;
        const Face *faces=&s->mesh[b->first];
        const uint16_t *order=s->order+b->first;
#ifdef FRONT_FACE
        project_front(s,faces,order,order+b->sorted);
#else
        for(unsigned j=0;j<b->sorted;j++){
            const Face *f=faces+order[j];
#ifdef DIRECT_SUPPORT
            if(plane_count&&f->n!=6&&!supports(f,by_axis[f->n>>1],plane_count))continue;
#endif
            project_face(s,b,f,d);
        }
#endif
        if(nt>=(unsigned)first)cover(s,first);
        serial+=1u<<24;
    }
}
#if defined(__arm__) && !defined(ENGINE_PROFILE) && !defined(ENGINE_SUB16) && !defined(C_SPANS)
#define ARM_SPANS
typedef struct {
    Fx ray[3],step[3],eye[3];unsigned epoch;
    uint32_t *buf;const uint8_t *tiles;const void *inv;
    Fx fog;int bias,light,peak,count,indexed;
#ifdef LENS_FRAME
    int focal;
#endif
#ifdef RECIP_RUN
    const uint16_t *runs;
#endif
#ifdef WALL_TRIAL
    const uint8_t *walls;
#elif defined(FOG_BIN)
    const uint8_t *depth_bins;
#elif defined(SHADE_ROWS) && !defined(SHADE_STEP)
    const uint32_t *shades;
#endif
} Raster;
#ifdef PHASE_TABLE
#if !defined(FLAT_ROW) || defined(FREE_EXTENT) || defined(FOG_SPANS)
#error Affine phase uses the retired epoch slot in a fixed row
#endif
_Static_assert(offsetof(Raster,epoch)==36,"affine reciprocal base");
#endif
_Static_assert(offsetof(Raster,peak)==64&&offsetof(Raster,indexed)==72&&
    offsetof(Trap,tex)==26&&offsetof(Trap,axis)==31,"terrain span ABI");
static Raster raster;
extern void terrain_line(Raster *,Trap *,uint16_t *,unsigned);
#else
static inline Fx exact(Fx x,Fx y){return (Fx)(((int64_t)x*y+32768)>>16);}
static void span_uv(const Shared *s,const Trap *t,int l,int r,Fx a1,Span *q){
    int a=t->axis&3,tex=t->tex&4095;
    Fx x=dir[0]+dx[0]*l,z=dir[2]+dx[2]*l;
    int n=r-l-1;
    Fx a0=q->iz;
    Fx f=recip(a0);
    q->u=eye[a?0:2]+times(a?x:z,f);
    q->v=a==1?eye[2]+times(z,f):-eye[1]-times(dir[1],f);
    if(a==1||!n){q->du=times(dx[0],f);q->dv=times(dx[2],f);}
    else{
        Fx back=recip(a1);
        Fx u=eye[a?0:2]+times(a?x+n*dx[0]:z+n*dx[2],back);
        Fx v=-eye[1]-times(dir[1],back);
        Fx step=n<=256?s->inv.near[n-1]+1:s->inv.mid[n-257];
        q->du=times(u-q->u,step);q->dv=times(v-q->v,step);
    }
    int mid=(a0>>1)+(a1>>1);
    int dist=mid>fog_near?0:(lens*(mid==a0?f:recip(mid)))>>16;
    int level=6-((t->axis>>2)&3)-(((15-s->light)*86)>>8);
    if(t->tex&GLOW)level=6;
    if(dist>s->range-13)level+=((dist-s->range+13)*3)>>2;
#if defined(LENS_FRAME) && defined(START_TABLES)
    int base=6-(((15-s->light)*86)>>8);
    if((s->detail&1)&&!(t->tex&GLOW)&&level>base)level+=6-base;
#endif
    level=limit(level,0,15);
    if(s->detail&1){
        q->tex=s->textures[tex];q->pal=level*512;
    }else{
        q->tex=tables.small.tiles[tex&31];q->pal=level*128+((tex>>5)*32);
    }
    q->n=n+1;
}
#endif
#if defined(ARM_SPANS) && !defined(C_ACTORS)
#define ARM_ACTORS
typedef struct {
    uint32_t *row;
    const uint8_t *skins,*art;
    unsigned shift;
    const ActorSpan *spans;
} ActorList;
_Static_assert(sizeof(ActorSpan)==32&&offsetof(ActorSpan,x)==24&&offsetof(ActorSpan,tex)==30,
               "The actor scan consumes a complete aligned cache line");
static ActorList actor_data;
extern int actor_line(const ActorList *data,unsigned first,unsigned bias,int peak);
#endif
static unsigned line(Shared *s,int y,uint16_t *list,unsigned epoch){
    unsigned damage=0xffffff80u;
    if(s->retain){
        if(s->retain==2)damage=s->dirty[y]|s->actor_mask[y];
        s->dirty[y]=s->actor_mask[y];
        if(!damage)return 0;
    }
#ifdef LEAF_GATE
#if defined(LEAF_SLIM) && defined(__arm__)
    const Fx *dir=GATE_ROW(s,y);
#else
    for(int a=0;a<3;a++)dir[a]=GATE_ROW(s,y)[a];
#endif
#else
    Fx d=UNIT(120-y)-HALF;
    dir[1]=sp*lens+times(d,cp);
    Fx row=cp*lens-times(d,sp);
    dir[0]=times(sy,row)-cy*200+cy/2;
    dir[2]=times(cy,row)+sy*200-sy/2;
#endif
    uint32_t *pixels=depth;
    int peak=0;
    if(s->retain==2){
        epoch=s->epochs[y];
        if(s->actor_row[y]){
            unsigned bits=damage;
            do{
                int start,n=take16(&bits,&start);
                copy_depth(depth+start,s->ground[y]+start,n);
            }while(bits);
        }else pixels=s->ground[y];
        peak=1;goto actors;
    }
#ifdef OPEN_SKY
#if !defined(ROW_CLEAR) || !defined(ARM_SPANS) || !defined(TOP_CARRY) || !defined(FIFO_LINK) || defined(ENGINE_COUNTERS)
#error OPEN_SKY requires independently cleared rows with the FIFO span path
#endif
    /* The active edge list can have old and starting edges on this
     * scanline. No depth or actor result is needed when both are empty,
     * there is no glass or folded actor, and this is not a retained view.
     * The next nonempty row unconditionally rebuilds its depth buffer. */
    if(!*list&&!starts[y]){
        if(!s->retain&&!s->actor_row[y]&&!(s->actor_mask[y]&1)&&!s->glaze[y]){
            epoch=1;
            goto sky_only;
        }
    }
#endif
    /* Merge two already ordered lists. Keep near-to-far order even as
     * new trapezoids become active on different rows. */

    /* No skyline assumptions. For each scanline advance the epoch past the
     * largest depth key actually encountered. Reserve one complete 16-bit
     * range before starting each line and clear only on wrap. */
#if defined(ROW_CLEAR)
    /* The current 1600-byte line is usually still hot in the cache.
     * Reset it with burst stores so key zero maps directly to sky.
     * Epoch one preserves the view and the retained glass convention. */
    {
#elif defined(PRELIT)
    if(epoch>0x2800u||!epoch){
#else
    if(epoch>0xf0000u||!epoch){
#endif
#ifdef TOP_CARRY
        /* The ASM ORR places low half into high, so 0xff000000 and
         * a zero low half fill the row with the exact sky sentinel. */
        clear_row((uint16_t*)depth,0xff000000u,W*2);
        epoch=1;s->stats.clears++;
#else
        clear_row((uint16_t*)depth,0,W*2);epoch=1;s->stats.clears++;
#endif
    }
#ifdef ARM_SPANS
    raster.ray[0]=dir[0];raster.ray[1]=dir[1];raster.ray[2]=dir[2];
#ifdef PHASE_TABLE
    raster.peak=raster.count=0;
#elif defined(FREE_EXTENT)
    /* During a fresh row epoch is invariant. Reassign the two retired
     * fields to inclusive min/max destination addresses, initially empty. */
    raster.epoch=UINT32_MAX;raster.peak=raster.count=0;
#else
    raster.epoch=epoch<<10;raster.peak=raster.count=0;
#endif
#ifdef ROW_BITS
    clear_row((uint16_t*)&scratch+800,0,32);
#endif
#ifdef MOTION_ROWS
    terrain_line(&raster,s->edges,list,((y+1+!!(s->bits&TRIAL_ROWS))<<16)|starts[y]);
#else
    terrain_line(&raster,s->edges,list,((y+1)<<16)|START(y));
#endif
#else
#ifdef ENGINE_COUNTERS
    /* Track ranges that might have touched a pixel. A transparent sample
     * conservatively reserves its coordinate until the next row. */
    unsigned entered[3][4]={{0}};int low=W,high=0;
    unsigned char touched[W]={0};
#endif
    uint16_t a=starts[y],b=*list,*tail=list;
    while(a||b){
        int i=!b||(a&&a<b)?a:b;
        Trap *t=&s->edges[i];
        if(i==a)a=t->next;else b=t->next;
        if(t->stop>y+1){*tail=(uint16_t)i;tail=&t->next;}
        int l=limit(pixel(t->l),0,W),r=limit(pixel(t->r),0,W),axis=t->axis&3;
        t->l+=t->dl;t->r+=t->dr;
        if(r<=l)continue;
        if(DIAG(s,3))continue;
        Span q;
        q.buf=depth+l;
        q.iz=exact(dir[axis]+dx[axis]*l,t->inv);q.diz=t->diz;
        int end=q.iz+q.diz*(r-l-1);
        if(q.iz<=0||end<=0)continue;
        if(q.iz>peak)peak=q.iz;
        if(end>peak)peak=end;
        if(DIAG(s,9))continue;
#ifdef ENGINE_COUNTERS
        extern unsigned long visibility_counts[32];
        visibility_counts[2]++;visibility_counts[3]+=r-l;
#endif
        int skip=0;
        if((*q.buf>>12)>=epoch+(unsigned)(q.iz>>10)){
            skip=hidden_run(q.buf,(uint32_t)q.iz+(epoch<<10),q.diz,r-l);
            if(skip==r-l)continue;
        }
#ifdef ENGINE_SUB16
        /* Explicit perspective mode. A floor has constant inverse Z on
         * this row. A wall uses two perspective endpoints per 16 samples. */
        if(axis!=1&&r-l>16){
            Fx iz=q.iz;
            for(int x=l;x<r;x+=16,iz+=16*q.diz){
                int stop=x+16<r?x+16:r;
                if(stop<=l+skip)continue;
                q.buf=depth+x;q.iz=iz;
                span_uv(s,t,x,stop,iz+(stop-x-1)*q.diz,&q);
                q.iz=(Fx)((uint32_t)iz+(epoch<<10));
                if(s->detail&1)scan8(&q);else scan16(&q);
                s->stats.spans++;
            }
            continue;
        }
#endif
#ifdef ENGINE_COUNTERS
        if(axis==1){INC(15);if(last_floor==q.iz)INC(16);last_floor=q.iz;}
        if(skip)INC(17);
        int mid=(q.iz>>1)+(end>>1);
        if(mid<=fog_near){INC(18);probed(mid);}
        if(r-l==1)INC(19);
        if(!q.diz)INC(20);
        probed(q.iz);
        if(axis!=1&&r-l>1)probed(end);
#endif
        span_uv(s,t,l,r,end,&q);
        if(skip){
            q.buf+=skip;q.n-=skip;
            q.u+=q.du*skip;q.v+=q.dv*skip;q.iz+=q.diz*skip;
        }
#ifdef ENGINE_PROFILE
        s->stats.pixels+=r-l;
        if(DIAG(s,4)){
            s->stats.loaded+=q.du+q.dv+q.u+q.v+q.n+q.pal+(uintptr_t)q.tex;
            continue;
        }
#endif
        q.iz=(Fx)((uint32_t)q.iz+(epoch<<10));
#ifdef ENGINE_COUNTERS
        int start=l+skip;
        int empty[6]={0,0,0,start>=high||r<=low,1,1};
        int prefix=0;
        for(int x=start;x<r;x++){
            if(touched[x])empty[4]=0;
            if(empty[4])prefix++;
            if((depth[x]>>12)>=epoch)empty[5]=0;
            touched[x]=1;
        }
        for(int k=0;k<3;k++){
            int shift=k+2;
            int x=start>>shift,finish=(r-1)>>shift;
            empty[k]=1;
            for(int j=x;j<=finish;j++){
                unsigned mask=1u<<(j&31);
                if(entered[k][j>>5]&mask)empty[k]=0;
                entered[k][j>>5]|=mask;
            }
        }
        if(start<low)low=start;
        if(r>high)high=r;
        for(int k=0;k<6;k++){
            if(k==4)new_area[k][3]+=prefix;
            if(!empty[k])continue;
            new_area[k][0]++;new_area[k][1]+=q.n;
            if(axis!=1)new_area[k][2]+=q.n;
            if(!(t->tex&CUT)&&k!=4)new_area[k][3]+=q.n;
        }
        visibility_counts[4]++;visibility_counts[5]+=q.n;visibility_counts[28]=axis!=1;
        if(!(t->tex&CUT)){visibility_counts[6]++;visibility_counts[7]+=q.n;}
        visibility_counts[11]=epoch;
#endif
        if(s->detail&1)scan8(&q);else scan16(&q);
        s->stats.spans++;
    }
    *tail=0;
#endif
#ifdef ARM_SPANS
#ifdef FLAT_ROW
    /* Each scanline starts at epoch one. A rejected span cannot
     * draw, so the submitted count is sufficient for sky detection. */
#ifdef PAIR_TOP
    peak=raster.count|raster.peak;
#else
    peak=raster.count;
#endif
#else
    peak=raster.peak;
#endif
    s->stats.spans+=raster.count;
#endif
    if(s->retain){
        s->epochs[y]=epoch;
        copy_depth(s->ground[y],depth,W);
    }
actors:;
#ifdef ARM_ACTORS
    if(s->actor_row[y])peak=actor_line(&actor_data,s->actor_row[y],epoch<<10,peak);
#else
    unsigned shift=(s->detail&1)?9:7;
    for(int i=DIAG(s,1)||DIAG(s,5)||DIAG(s,3)||DIAG(s,4)||DIAG(s,9)?0:s->actor_row[y];i;){
        const ActorSpan *a=s->spans+i;
        unsigned handle=a->tex|((a->n>>12)<<8);
        Span q={.buf=depth+a->x,.pal=(unsigned)(a->light&15)<<shift,
            .tex=a->light&128?s->textures[handle]:s->skins[handle],
            .u=a->u,.v=a->v,.du=a->du,.dv=a->dv,.iz=a->iz,.diz=a->diz,.n=a->n&4095};
        q.iz=(Fx)((uint32_t)q.iz+(epoch<<10));
        int end=a->iz+a->diz*(q.n-1);
        if(a->iz>peak)peak=a->iz;
        if(end>peak)peak=end;
#ifdef ENGINE_COUNTERS
        extern unsigned long visibility_counts[32];
        visibility_counts[12]++;visibility_counts[13]+=q.n;visibility_counts[28]=0;
        visibility_counts[11]=epoch;
#endif
        scan8(&q);i=a->next;
    }
#endif
    if(s->actor_mask[y]&1){
        /* The controller reused ground for a previous actor batch. It
         * disables terrain retention for the whole frame in this case. */
        for(int i=0;i<W;i++){
            uint32_t v=s->ground[y][i],z=v>>12;
#ifdef PAIR_TOP
            if(((z+epoch)<<12)>(depth[i]<<12)){
                uint32_t key=v+(epoch<<12);
#ifdef TOP_CARRY
                unsigned n=(s->detail&1)?8:6;
                depth[i]=(key>>12)|(((key>>n)&15)<<20)|(((key&((1u<<n)-1))-1)<<24);
#else
                depth[i]=(key>>12)|(key<<20);
#endif
#else
            if(z+epoch>(depth[i]>>PIXEL_KEY)){
#ifdef PRELIT
                depth[i]=((z+epoch)<<16)|tables.light[(v>>8)&15][v&255];
#else
                depth[i]=v+(epoch<<12);
#endif
#endif
                int d=(int)(z<<10);if(d>peak)peak=d;
            }
        }
    }
#ifdef PRELIT
    /* The laboratory row uses 16 depth and 16 RGB bits. Keep the
     * controller's ordinary glass depth convention and fail closed on
     * an out-of-range endpoint rather than accept a timing with wrap. */
    if(epoch+(peak>>10)>65535)s->overflow++;
#endif
    if(s->glaze[y]){
        s->epochs[y]=epoch;
#ifdef PAIR_TOP
        /* Give the CPU glass pass its canonical 20:12 depth and index. */
#ifdef TOP_CARRY
        unsigned n=(s->detail&1)?8:6;
        int start=0,end=W;
        /* Glass uses the full row. Every contact shadow, crack and
         * close material span marks the 16-pixel tiles it can read.
         * These depth-only consumers can patch a paired output row. */
        if(s->glaze[y]==2){
            unsigned mask=s->actor_mask[y]&0xffffff80u;
            if(mask){
                start=__builtin_clz(mask)*16;
                end=(__builtin_clz(mask&-mask)+1)*16;
            }
            s->glaze[y]=0;
        }
        for(int x=start;x<end;x++){
            uint32_t p=pixels[x];
            s->through[y][x]=(p<<12)|(((p>>20)&15)<<n)|(uint8_t)((p>>24)+1);
        }
#else
        for(int x=0;x<W;x++)s->through[y][x]=(pixels[x]<<12)|(pixels[x]>>20);
#endif
#elif defined(PRELIT)
        for(int x=0;x<W;x++)s->through[y][x]=pixels[x]>>4;
#else
        copy_depth(s->through[y],pixels,W);
#endif
    }
#ifdef OPEN_SKY
sky_only:;
#endif
#ifdef LENS_FRAME
    unsigned sky=s->sky_ramp[limit(dir[1]>>15,0,255)];
#else
    int v=15-((limit(dir[1]>>16,0,105)*9363)>>16);
    unsigned sky=s->region==1?0x5963:s->region==2?0x2108:
        s->light<7?0x10e7:((11+v)<<11)|((37+v)<<5)|31;
#endif
    uint16_t *palette=s->detail&1?tables.light[0]:tables.small.light[0];
#ifdef TOP_CARRY
    unsigned sky_slot=(s->detail&1)?4080:1008;
    palette[sky_slot]=(uint16_t)sky;
#else
    palette[0]=(uint16_t)sky;
#endif
#ifdef ENGINE_COUNTERS
    extern unsigned long visibility_counts[32];
    if(peak)for(int i=0;i<W;i++)visibility_counts[14]+=(pixels[i]>>12)>=epoch;
#endif
#ifdef __arm__
    if(s->bits&WIDE_DRAW){
        int to=!!(s->bits&WIDE_UPPER)*96000+y*W;
#if defined(PAIR_MASK) || defined(THIN_HISTORY) || defined(TOP_DIRECT) || ROW_PREFIX
        unsigned prior=s->dirty[y]&0xffffff80u;
#endif
        s->dirty[y]=0;
#ifdef DOUBLE_LUT
#ifdef PAIR_TOP
        /* The terrain guard, actor peak and folded batches share this
         * bound. Fall back before an outlying key can unalign a lookup. */
        if(peak&&(unsigned)peak<0x08000000u&&!s->glaze[y]&&(s->detail&1)){
#else
        if(peak&&!s->glaze[y]&&(s->detail&1)){
#endif
#ifdef TOP_CARRY
            uint16_t *cpu=s->surface+y*W;
#if ROW_PREFIX
            /* The prior damage mask predicts which tiles the CPU will
             * need. With no private readable feed the whole row is kept.
             * Otherwise bit 0 announces lazy reads and the top 25 bits
             * mark the exact suffix already copied to the CPU surface. */
            unsigned skip=0;
            if(s->bits&WIDE_THIN){
                skip=__builtin_clz(prior|64u);
                s->dirty[y]=~0u>>skip;
            }
#elif defined(TOP_DIRECT)
            /* Only the controller can offer a mapped readback bank.
             * Previous HUD damage is a cost hint. A missed prediction
             * takes the existing exact lazy path before the first touch. */
            if((s->bits&WIDE_THIN)&&!prior){
                s->dirty[y]=1;
                cpu=0;
            }
#endif
            s->pairs[4080+TOP_PHASE]=sky|(sky<<16);
#if ROW_PREFIX
            finish_pair(pixels,cpu,(uint16_t*)(s->pairs+TOP_PHASE),skip,feed_mem+to);
#else
            finish_pair(pixels,cpu,(uint16_t*)(s->pairs+TOP_PHASE),epoch<<PIXEL_KEY,feed_mem+to);
#endif
#else
            s->pairs[0]=sky|(sky<<16);
            finish_pair(pixels,s->surface+y*W,(uint16_t*)s->pairs,epoch<<PIXEL_KEY,feed_mem+to);
#endif
#else
        if(peak&&!s->glaze[y]){
#ifdef PAIR_MASK
            unsigned want=0xffffff80u;
            if(s->bits&WIDE_THIN){
                want=prior;
#if PAIR_MASK == 2
                want=(prior|(prior>>1)|(prior<<1))&0xffffff80u;
#elif PAIR_MASK == 3
                if(y>=176)want=0xffffff80u;
#endif
                s->dirty[y]=want|1;
            }
            /* The lowest set bit marks the end. The remaining bits
             * identify exact 16-pixel runs needed on the CPU side. */
            finish_pair(pixels,s->surface+y*W,palette,want|64,feed_mem+to);
#elif defined(THIN_UNTIL)
            /* The controller can reconstruct any missing 16-pixel tile
             * from the private source bank. Bit 0 is outside cover16.
             * Never skip the narrow copy for glass, a retained view,
             * a CPU-only display, or a controller lacking this flag. */
            int skip=(s->bits&WIDE_THIN)&&y<THIN_UNTIL;
#ifdef THIN_HISTORY
            if(prior)skip=0;
#endif
            s->dirty[y]=skip;
            finish_pair(pixels,skip?0:s->surface+y*W,palette,epoch<<PIXEL_KEY,feed_mem+to);
#else
            finish_pair(pixels,s->surface+y*W,palette,epoch<<PIXEL_KEY,feed_mem+to);
#endif
#endif
            return epoch+1+(peak>>10);
        }
#ifdef SKY_MARK
        /* No depth consumer exists in a fresh, unglazed pair fallback.
         * A mark outside the possible depth range certifies that this
         * row is exclusively the uniform sky clear below. A previous
         * controller ignores it. Retained rows keep their real epoch. */
        if(!s->glaze[y]&&!s->retain)s->epochs[y]=~(unsigned)peak;
#endif
        /* Sky clears and tinted glass are completed in ordinary RAM. */
        s->dirty[y]=0xffffff80u;
    }
#endif
    if(peak)do{
        int start,n=take16(&damage,&start);
#ifdef TOP_CARRY
        finish_row(pixels+start,s->surface+y*W+start,palette,(sky_slot+15)*2,n);
#else
        finish_row(pixels+start,s->surface+y*W+start,palette,epoch<<PIXEL_KEY,n);
#endif
    }while(damage);
    else clear_row(s->surface+y*W,sky,W);
    return epoch+1+(peak>>10);
}

static inline void blank_tiles(Shared *s){
#ifdef PAD_HIZ
    clear_row(&HIZ(s)[0][0],65535,1920);
#else
    clear_row(&s->hiz[0][0],65535,1488);
    for(int i=38;i<50;i++)s->hiz[29][i]=65535;
#endif
}
void core_draw(Shared *s){
#if defined(LENS_FRAME) && defined(START_TABLES) && defined(TOP_CARRY)
    if(s->bits&NEW_LIGHT)
        copy_depth((uint32_t*)(void*)&tables,(uint32_t*)(void*)&s->startup.table,sizeof tables/4);
#elif defined(ENGINE_REFERENCE) && defined(LENS_FRAME) && defined(START_TABLES)
    /* The host scan uses canonical shade-major colors. Like init, reload
       from ready, never from the interleaved ARM lookup table. */
    if(s->bits&NEW_LIGHT)
        copy_depth((uint32_t*)(void*)&tables,(uint32_t*)(void*)&s->ready,sizeof tables/4);
#endif
    eye[0]=s->pos.x;eye[1]=s->pos.y;eye[2]=s->pos.z;
#ifdef LENS_FRAME
    lens=s->focal;
#endif
#ifdef LOCAL_TRIG
    sy=sinq(s->yaw);cy=cosq(s->yaw);cp=cosq(s->pitch);sp=sinq(s->pitch);
#else
    sy=s->sine_yaw;cy=s->cosine_yaw;cp=s->cosine_pitch;sp=s->sine_pitch;
#endif
    dx[0]=cy;dx[1]=0;dx[2]=-sy;
#ifdef LEAF_GATE
    for(int y=0;y<H;y++){
        Fx d=UNIT(120-y)-HALF,row=cp*lens-times(d,sp);
        GATE_ROW(s,y)[0]=times(sy,row)-cy*200+cy/2;
        GATE_ROW(s,y)[1]=sp*lens+times(d,cp);
        GATE_ROW(s,y)[2]=times(cy,row)+sy*200-sy/2;
    }
#endif
    fog_near=s->range>13?lens*(inv_z(&s->inv,s->range-12)+4):INT32_MAX;
#ifdef ARM_ACTORS
    actor_data=(ActorList){depth,s->skins[0],s->textures[0],s->detail&1?8:6,s->spans};
#endif
    if(s->retain==2)goto raster_pass;
    s->panes=0;
#ifdef ARM_SPANS
    raster=(Raster){.step={cy,0,-sy},.eye={eye[0],eye[1],eye[2]},
#ifdef LENS_FRAME
        .focal=lens,
#endif
#ifdef RECIP_RUN
        .runs=(s->detail&1)?s->recip_runs:0,
#endif
#ifdef WALL_TRIAL
        .walls=(const uint8_t*)(s+1),
#elif defined(FOG_BIN)
        .depth_bins=s->fog_index,
#elif defined(SHADE_ROWS) && !defined(SHADE_STEP)
        .shades=shade_rows(s)->ticket==shade_ticket(s)?shade_rows(s)->packed:0,
#endif
        .buf=depth,.tiles=s->detail&1?s->textures[0]:tables.small.tiles[0],
#ifdef SHADE_STEP
        .inv=shade_rows(s)->step,
#ifdef PHASE_TABLE
        .epoch=(uintptr_t)s->phase-4096u, /* Reuse the retired epoch slot. */
#endif
#else
        .inv=&s->inv,
#endif
        .fog=fog_near,.bias=s->range-13,.light=6-(((15-s->light)*86)>>8),.indexed=s->detail&1};
#ifdef PRELIT
    raster.indexed=(uintptr_t)(s+1);
#endif
#ifdef FOG_SPANS
    if((s->detail&1)&&(s->bits&TRIAL_FOG))raster.indexed=(uintptr_t)s->fog_index;
#endif
#endif
    s->stats=(Stats){0};nt=0;s->overflow=0;serial=0;
#ifdef FIFO_LINK
    last_glass=0;
#if FIFO_LINK != 2
    clear_row(tails,0,H);
#endif
#endif
    clear_row((uint16_t *)starts,0,sizeof starts/2);clear_row((uint16_t*)s->mask,0,sizeof s->mask/2);
    blank_tiles(s);
    if(!DIAG(s,1))project_scene(s);
    if(DIAG(s,2)||DIAG(s,7)||DIAG(s,8))return;
#ifndef FIFO_LINK
    for(unsigned i=nt;i>0;i--){
        Trap *t=s->edges+i;
        /* Preserve the clipped edge equations for translucent surfaces.
         * far_z is only needed before this point for solid occlusion. */
        if(t->tex&0x4000){
            t->far_z=s->panes;s->panes=i;
            unsigned char *p=s->glaze+t->next;
            unsigned n=t->stop-t->next;
            do{*p++=1;}while(--n);
            continue;
        }
        int y=t->next;
#ifdef MOTION_ROWS
        if(s->bits&TRIAL_ROWS){
            if(y&1){
                if(++y>=t->stop)continue;
                t->l=(Fx)((unsigned)t->l+t->dl);t->r=(Fx)((unsigned)t->r+t->dr);
            }
            t->dl=(Fx)((unsigned)t->dl*2);t->dr=(Fx)((unsigned)t->dr*2);
        }
#endif
        t->next=starts[y];starts[y]=(uint16_t)i;
    }
#endif
raster_pass:;
    uint16_t list=0;
    unsigned epoch=0;
    for(int y=0;y<H;y++){
        epoch=line(s,y,&list,epoch);
#ifdef MOTION_ROWS
        if(s->bits&TRIAL_ROWS)s->dirty[++y]=0xffffff80u;
#endif
    }
#ifndef ENGINE_PROFILE
    s->stats.pixels=W*H;
#endif
    core_ray(s);
    s->seq++;
}
void core_test(Shared *s){
    /* One-eighth of the interval includes pipe roundtrip, conservatively. */
    for(int pass=0;pass<8;pass++){
        clear_row((uint16_t *)starts,0,sizeof starts/2);
#if defined(FIFO_LINK) && FIFO_LINK != 2
        clear_row(tails,0,H);
#endif
        clear_row((uint16_t*)s->mask,0,sizeof s->mask/2);
        blank_tiles(s);
        for(int j=0;j<s->stats.clears;j++)clear_row((uint16_t*)depth,0,W*2);
    }
}
