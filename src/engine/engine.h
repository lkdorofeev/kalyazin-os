/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SMARTBOOK_ENGINE_H
#define SMARTBOOK_ENGINE_H
#include <stdint.h>
#include "skin_size.h"
#include <stddef.h>
typedef int32_t Fx;
enum { ONE=65536, HALF=32768, TURN=4096, FOCAL=214, ZNEAR=ONE/4, PICK=6,
       MAX_BATCH=4096, MAX_FACES=196608, MAX_TRAPS=16384, MAX_ACTOR=16384, MAX_WORLD=256 };
#define UNIT(x) ((Fx)((int32_t)(x)*ONE))
static inline Fx times(Fx a,Fx b){return (Fx)(((int64_t)a*b)>>16);}
static inline int limit(int n,int a,int b){return n<a?a:n>b?b:n;}
typedef struct {Fx x,y,z;} Vec;
/* Sixteenths of a block. A 16-block edge is exactly 256, not 0. */
typedef struct {int16_t p[3];uint16_t w,h,n,tile,kind;} Face;
typedef struct {int x,y,z,px,py,pz,valid,kind;Fx distance;} Aim;
typedef struct {int visible,culled,faces,spans,hidden,pixels,pruned,loaded,hiz_face,hiz_batch,clears;} Stats;
typedef struct {
    uint16_t near[256];
    uint8_t mid[3328],far[256];
} InvZ;
_Static_assert(sizeof(InvZ)==4096,"4 KiB compressed inv_z table");
static inline Fx inv_z(const InvZ *t,unsigned n){
    --n;
    if(n>=4096)return 0;
    if(n<256)return 1+(Fx)t->near[n];
    if(n<3584)return t->mid[n-256];
    return 15+((t->far[(n-3584)>>1]>>((n&1)*4))&15);
}
typedef struct {
    int16_t x,y,z;uint16_t n;
    uint32_t first;
    uint16_t end[7],parent;
    uint8_t directions,pad;
    uint16_t sorted;
    int16_t mid[3],half[3];
} Batch;
typedef struct {
    int16_t x,y,z;uint8_t radius,directions;
    uint8_t allowed,pad[3];
} Group;
/* One 32-byte line per active trapezoid. Before link, next holds the
 * first raster row. Once linked, that row is represented by starts[]. */
typedef struct {Fx l,r,dl,dr,inv,diz;uint16_t next,tex,far_z;uint8_t stop,axis;} Trap;
_Static_assert(sizeof(Trap)==32,"one ARM926 data-cache line per trap");
typedef struct {
    Fx u,v,du,dv,iz,diz;
    /* Length in low 12 bits of n, upper tile index in the high nibble. */
    uint16_t x,n,next;uint8_t tex,light;
} ActorSpan;
typedef union {
    struct {uint8_t tiles[32][128];uint16_t light[16][64];} small;
    uint16_t light[16][256];
} Tables;
typedef struct {int16_t n[3],up[3];int off;} Plane;
typedef struct {
    Vec pos;int yaw,pitch,range,light;
    int w,h,l,layer,nbatch,nfaces;
    int bits,pitch_bytes,memlen,start;
    int detail,region,underwater,selected;
    uint32_t seq,overflow,commands,alive;
    Aim aim;
    Stats stats;
    uint8_t material[4096]; /* one-time descriptor per node, stays in SDRAM */
    uint16_t surface[400*240] __attribute__((aligned(32)));
    /* Low-detail HUD icons and the high-detail two-pixel palette
     * have disjoint lifetimes. Both occupy exactly 16 KiB of the map. */
    union {uint16_t icons[128][64],recip_runs[8192];uint32_t pairs[4096];};
    uint16_t hiz[30][50] __attribute__((aligned(32)));
    uint32_t mask[240][13] __attribute__((aligned(32)));
    Tables ready __attribute__((aligned(32)));
    uint16_t palette[256];
    /* The last two immutable atlas slots sit between reserved mesh
     * tokens and dynamic signs. They are never addressed by materials. */
    union {
        uint8_t textures[4096][256];
        struct {uint8_t fixed_tiles[3582][256];uint16_t sky_ramp[256];};
    } __attribute__((aligned(32)));
    InvZ inv __attribute__((aligned(32)));
    int ngroups,static_quads,in_range;
    Group group[MAX_BATCH];
    uint16_t next_batch[MAX_BATCH];
    Plane planes[4];
    uint16_t order[MAX_FACES]; /* cached front-to-back order for each selected patch */
    Batch batches[MAX_BATCH];
    Face mesh[MAX_FACES];
    Trap edges[MAX_TRAPS] __attribute__((aligned(32)));
    uint16_t actor_row[240];
    uint8_t skins[SKIN_TILES][256] __attribute__((aligned(32)));
    ActorSpan spans[MAX_ACTOR];
    /* Optional single-view terrain layer in SDRAM. This stores no actors
     * or UI. The per-row keys make old empty areas unambiguous. */
    unsigned roaming;
    uint8_t window[100];
    uint8_t glaze[240];
    unsigned panes,retain,epochs[240],actor_mask[240],dirty[240];
    uint32_t ground[240][400] __attribute__((aligned(32)));
    /* Spare pages are only faulted for scanlines that actually see
     * glass. Keep the reusable opaque layer free of foreground actors. */
    /* Sorting finishes during projection, before the first glass scanline.
     * A retained frame skips projection and keeps the complete layer. */
    union {
        uint32_t through[240][400];
        /* CMD_INIT consumes this before the first sort or glass pass.
         * No change to the map size or the canonical controller palette. */
        struct {Tables table;uint16_t seeds[64];} startup;
        uint16_t bucket_link[16384];
        struct {uint16_t reserved[16384],grid[30][64];} padded;
    } __attribute__((aligned(32)));
    /* Shared fixed-point camera. The only quarter-wave table lives with
     * the controller, which also needs it for creatures and animation. */
    Fx sine_yaw,cosine_yaw,sine_pitch,cosine_pitch;
    /* Inside the page alignment gap, before the world. */
    uint8_t face_lookup[8] __attribute__((aligned(32)));
    uint8_t wall_layout;
    uint8_t focal; /* vertical camera focal length in internal pixels */
    uint16_t spread; /* ceil(214 / focal) in Q8 */
    uint16_t horizon[16] __attribute__((aligned(32))); /* controller RGB565 sky, from zenith to horizon */
    /* Benchmark-only shaded tile indices. A zero entry means that
     * at least one texel is transparent. Use the pre-existing pad. */
    uint8_t fog_index[3456] __attribute__((aligned(32)));
    uint16_t blocks[MAX_WORLD*MAX_WORLD*MAX_WORLD] __attribute__((aligned(4096)));
#if defined(PHASE_TABLE) || defined(PHASE_REFERENCE)
    /* Immutable affine reciprocal rows, populated by the controller.
     * One extra page after the world. sizeof(Shared) changes ENGINE_ABI.
     * PHASE_REFERENCE reserves that page for a control worker in duel. */
    uint32_t phase[1024] __attribute__((aligned(32)));
#endif
} Shared;
_Static_assert(offsetof(Shared,inv)%32==0&&offsetof(Shared,hiz)%32==0&&offsetof(Shared,mask)%32==0,"cache-line starts");
_Static_assert(offsetof(Shared,blocks)==7872512,"public controller and renderer must agree on the world offset");
/* Both processes agree on the wire version, and on alignment of each large
 * SDRAM region. Fail the handshake before touching mismatched structures. */
#if defined(SHADE_STEP) || defined(STEP_REFERENCE)
/* Both sides must agree on the flat wall step table. STEP_REFERENCE is
 * for an independent control in tests/duel.c, where a single step-aware
 * controller also drives an unchanged rasterizer ignoring the extra data. */
#define ENGINE_WIRE 0xa9050903u
#else
#define ENGINE_WIRE 0xa9050901u
#endif
#ifdef START_TABLES
#if START_TABLES < 0 || START_TABLES > 15
#error Invalid palette phase
#endif
/* An old worker must refuse the table layout even at phase zero. */
#define ENGINE_INIT (0x5081a600u | (unsigned)(START_TABLES))
#else
#define ENGINE_INIT 0u
#endif
#ifdef LENS_FRAME
#define ENGINE_LENS 0x1464a1c3u
#else
#define ENGINE_LENS 0u
#endif
/* Translucent traps carry the full material byte for water and glass. */
#define ENGINE_ABI ((uint32_t)(0x00010000u ^ ENGINE_WIRE ^ ENGINE_LENS ^ ENGINE_INIT ^ sizeof(Shared) ^ (offsetof(Shared,blocks)*43u) ^ \
     (offsetof(Shared,spans)*67u) ^ (sizeof(Trap)*853u) ^ (sizeof(ActorSpan)*1627u) ^ \
     (offsetof(Shared,surface)*11u) ^ (offsetof(Shared,ready)*13u) ^ (offsetof(Shared,mesh)*71u)))
#define ENGINE_READY ((uint32_t)(ENGINE_ABI ^ 0x8505926eu))
/* One optional descriptor for two 800 x 240 RGB565 sources. Only
 * CMD_DRAW under WIDE_DRAW may write one. The controller owns the
 * second source until its GE completion event has been reaped. */
enum { WIDE_PAIR=1024,WIDE_DRAW=2048,WIDE_UPPER=4096,
    TRIAL_ROWS=8192,TRIAL_FOG=16384,WIDE_THIN=32768, NEW_LIGHT=65536 };
enum { CMD_DRAW=1,CMD_SHOW,CMD_RAY,CMD_FRAME,CMD_INIT,CMD_STOP,CMD_TEST };
typedef struct {
    Fx next[3],delta[3];int dir[3],cell[3],dim[3];const uint8_t *grid;int stride[2];
    const uint16_t *blocks;const uint8_t *material;Aim *aim;
} Ray;
typedef struct {
    uint32_t *buf;unsigned pal;const uint8_t *tex;unsigned reserved;
    Fx u,v,du,dv,iz,diz;int n,cut;
} Span;
/* One bit per 16-pixel, 32-byte output span, MSB first. The bottom 7
 * bits are always zero, including for a completely covered scanline. */
static inline unsigned cover16(unsigned x,unsigned end){
    return (~0u>>(x>>4))&(~0u<<(31-((end-1)>>4)));
}
static inline int take16(unsigned *bits,int *x){
    int start=__builtin_clz(*bits);
    int n=__builtin_clz(~(*bits<<start));
    *bits&=~0u>>(start+n);
    *x=start*16;return n*16;
}
extern const uint16_t quarter[512];
static inline Fx sinq(int a){
    unsigned i=(unsigned)a&1023;
    if(a&1024)i=1024-i;
    unsigned j=i>>1;
    Fx v=j==512?ONE:(Fx)quarter[j];
    if(i&1)v=(v+(j==511?ONE:(Fx)quarter[j+1]))>>1;
    return (a&2048)?-v:v;
}
static inline Fx cosq(int a){return sinq(a+1024);}
void core_init(Shared *);
void core_draw(Shared *);
void core_ray(Shared *);
int ray_steps(Ray *);
extern Tables tables;
void make_atlas(Shared *);
uint16_t material_light(unsigned color,unsigned level,unsigned haze);
void tint_atlas(Shared *s,unsigned sky,int ambient,unsigned medium,unsigned previous);
int hidden_run(const uint32_t *p,unsigned iz,int diz,int n);
void scan16(const Span *);
void scan8(const Span *);
void finish_row(uint32_t *buf,uint16_t *dst,uint16_t *pal,uint32_t epoch,unsigned count);
void copy_depth(uint32_t *out,const uint32_t *in,unsigned count);
void clear_row(uint16_t *dst,unsigned color,int count);
void vx_burst565(const uint16_t*,uint16_t*,uint16_t*,int);
void sb_dbl32(const uint16_t*,uint32_t*,uint32_t*,int);
void sb_line32(const uint16_t*,uint32_t*,int);
#endif
