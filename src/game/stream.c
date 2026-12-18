/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Geometry selection is independent of camera rotation. A translated
 * colour/depth image would shift the wrong pixels under perspective.
 * Keep the sorted geometry for the entire turn, then frustum-test and
 * project with the true camera angles in the ARM worker. */
#include "session.h"
#ifdef SECTION_COST
#include "../../tests/section_metrics.h"
#endif
#include <string.h>
#include <stdlib.h>
#ifdef ACTIVE_DIRECT
#if !defined(CROSS_TAIL) || !defined(PACK_FACES) || !defined(SPECIAL_RUN)
#error "ACTIVE_DIRECT requires CROSS_TAIL, PACK_FACES and SPECIAL_RUN"
#endif
/* The controller fills one batch at a time. Only an in-place trial
 * needs a tighter limit than the normal maximum. */
static unsigned slot_limit=16384;
#endif
/* All callers use word-aligned storage, even though Face itself
 * requires only two-byte alignment. The source is a realloc array.
 * The destination is in the page-aligned shared map. Keep the ABI. */
static inline __attribute__((always_inline)) void send_record(Face *to,const Face *from){
#ifdef CROSS_WORDS
    typedef struct __attribute__((__may_alias__)) {uint32_t w[4];} FaceWords;
    _Static_assert(sizeof(Face)==sizeof(FaceWords)&&offsetof(Shared,mesh)%4==0,"word copies");
    *(FaceWords *)to=*(const FaceWords *)from;
#else
    *to=*from;
#endif
}
static int send_face(const Face *src,Batch *b,int *lo,int *hi,const int *pos){
    unsigned a=src->n>>1;
    if(a!=3&&((src->n&1)?src->p[a]>=pos[a]+16:src->p[a]<=pos[a]))return 0;
    unsigned u=a==2?0:a+1;
    int end[3];
    for(unsigned t=0;t<3;t++){
        int p=src->p[t],dx=a==3?16:a==t?0:u==t?src->w:src->h;
        end[t]=p+dx;
    }
    if(b->n>=16384||b->first+b->n>=MAX_FACES)return -1;
    for(int t=0;t<3;t++){
        if(src->p[t]<lo[t])lo[t]=src->p[t];
        if(end[t]>hi[t])hi[t]=end[t];
    }
    send_record(scene->mesh+b->first+b->n++,src);
    return 0;
}
/* The worker knows exactly which patches pass frustum, direction and
 * Hi-Z checks. Leave a pending sort attached to the geometry until the
 * first frame that actually projects it. Repeated movement while hidden
 * replaces the request without touching the faces in SDRAM. */
static void request_order(Batch *b){
    b->sorted=UINT16_MAX;
    worker.sorted++;
}

/* Each active patch owns a little spare space in the stream. A block edit
 * can replace its patch in place, without re-sending the rest of the map. */
static uint16_t reserve[MAX_BATCH],old_faces[MAX_BATCH],source_faces[MAX_BATCH];
static unsigned last_rebuild;
/* Only dead geometry holds a next link. Size classes are 8, 16, 32...
 * and growth is bounded by MAX_FACES including every obsolete patch.
 * The first compact packing can yield an odd-sized gap, in which case
 * only its largest power-of-two prefix goes back to the free list. */
static uint32_t vacant[17];
static void vacate(unsigned first,unsigned capacity){
    if(capacity<8)return;
    int k=31-__builtin_clz(capacity);
    memcpy(scene->mesh+first,&vacant[k],sizeof(uint32_t));
    vacant[k]=first+1;
}
static int acquire_space(Batch *b,int *offset,unsigned need){
    unsigned k=32-__builtin_clz(need+7),room=1u<<k;
    if(vacant[k]){
        b->first=vacant[k]-1;
        memcpy(&vacant[k],scene->mesh+b->first,sizeof(uint32_t));
    }else{
        if(*offset+room>MAX_FACES)return -1;
        b->first=*offset;*offset+=room;
    }
    return room;
}
static int take_dirty(Level *w){
    if(!w->pending_count)return -1;
    unsigned start=w->cursor;
    for(unsigned step=0;step<=128;step++){
        unsigned word=((start>>5)+step)&127;
        uint32_t bits=w->pending[word];
        if(!step)bits&=~0u<<(start&31);
        if(!bits)continue;
        unsigned bit=__builtin_ctz(bits);
        w->pending[word]&=~(1u<<bit);w->pending_count--;
        unsigned ix=word*32+bit;w->cursor=(ix+1)&4095;
        return (int)ix;
    }
    return -1;
}
/* Rebuild at most one previously displayed subchunk per frame. Multiple
 * edits to it coalesce, and the old mesh stays visible until replacement.
 * Cold chunks on first load have no old content and are built separately. */
static int next_mesh(Level *w,int bx,int by,int bz,int pad){
    if(!w->pending_count||last_rebuild==scene->seq+1)return -1;
    int ix;
    while((ix=take_dirty(w))>=0){
        Chunk *c=w->chunks+ix;
        if(!c->state||!c->dirty)continue;
        int x=ix%w->nx,y=ix/(w->nx*w->nz),z=(ix/w->nx)%w->nz;
        if(w->land){
            const LandCell *fc=w->land->cell+mesh_owner(w,ix);
            x=fc->cx-(w->land->ox>>4);z=fc->cz-(w->land->oz>>4);y=ix-mesh_owner(w,ix)*w->ny;
        }
        int dx=x*16+8-bx,dy=y*16+8-by,dz=z*16+8-bz;
        if(abs(dx)>pad+8||abs(dz)>pad+8||dx*dx+dy*dy+dz*dz>(pad+8)*(pad+8)){
            release_chunk(w,c);continue;
        }
        if(update_patches(w,ix,x,y,z))return -2;
        last_rebuild=scene->seq+1;worker.rebuilds++;
        return ix;
    }
    return -1;
}
#ifdef PACK_FACES
#ifdef SPECIAL_RUN
#ifdef CROSS_SNOW
#ifdef CROSS_SKIRT_BITS
/* Each snow side hits a point on one ground axis, and the two
 * endpoints of one block along the other. Keep the exact nine-bit
 * endpoint sets until the reduction at the end of the prefix.
 * This path only sees n=0,1,4,5 from an eight-block snow patch. */
static int send_skirts(Batch *b,const Chunk *c,int lo[3],int hi[3],const int pos[3]){
    Face *out=scene->mesh+b->first;
    unsigned at=0,xs=0,zs=0;
#if CROSS_SKIRT_BITS>=2 && defined(__ARMEL__) && !defined(__thumb__)
    _Static_assert(sizeof(Face)==16&&offsetof(Face,p)==0&&offsetof(Face,n)==10&&
                   offsetof(Shared,mesh)%4==0,"little endian, four-word faces");
    const Face *src=c->faces,*end=src+c->special;
    Face *dest=out;
    /* The view radius keeps both signed differences within 16 bits.
     * Shift the point to the top halfword to discard the Y or W part.
     * XOR with the normal parity admits precisely p>eye for negatives
     * and p<=eye for positives. Register shifts use the low byte only.
     * Each endpoint is a multiple of 16 in 0..128. */
    unsigned px=(unsigned)pos[0]<<16,pz=(unsigned)pos[2]<<16;
    __asm__ volatile(
        "1:\n\t"
        "ldmia %[src]!, {r0-r3}\n\t"
        "tst r2, #0x40000\n\t"
        "subeq r12, %[px], r0, lsl #16\n\t"
        "subne r12, %[pz], r1, lsl #16\n\t"
        "eors r12, r12, r2, lsl #15\n\t"
        "bpl 2f\n\t"
        "stmia %[dest]!, {r0-r3}\n\t"
        "mov r0, r0, lsr #4\n\t"
        "mov r1, r1, lsr #4\n\t"
        "mov r12, #1\n\t"
        "orr r12, r12, r2, lsr #17\n\t"
        "orr %[xs], %[xs], r12, lsl r0\n\t"
        "eor r12, r12, #2\n\t"
        "orr %[zs], %[zs], r12, lsl r1\n\t"
        "2:\n\t"
        "cmp %[src], %[end]\n\t"
        "blo 1b"
        : [src]"+&r"(src),[dest]"+&r"(dest),[xs]"+&r"(xs),[zs]"+&r"(zs)
        : [end]"r"(end),[px]"r"(px),[pz]"r"(pz)
        : "r0","r1","r2","r3","r12","cc","memory");
    at=dest-out;
#else
    for(unsigned i=0;i<c->special;i++){
        const Face *f=c->faces+i;
        unsigned a=f->n>>1;
        if((f->n&1)==(unsigned)(f->p[a]>pos[a]))continue;
        xs|=(1u|a)<<(f->p[0]>>4);
        zs|=(3u^a)<<(f->p[2]>>4);
        send_record(out+at++,f);
    }
#endif
    if(at){
        lo[0]=__builtin_ctz(xs)*16;lo[1]=out[0].p[1];lo[2]=__builtin_ctz(zs)*16;
        hi[0]=(31-__builtin_clz(xs))*16;hi[1]=out[at-1].p[1]+2;hi[2]=(31-__builtin_clz(zs))*16;
    }
    b->n=at;
    return c->special;
}
#else
/* Snow sides arrive in Y/Z/X order and all lie on integer planes. For
 * a positive normal p<eye+16 is equivalent to p<=eye. Only the X and
 * Z bounds need a reduction. Y comes from the first and last result. */
static int send_skirts(Batch *b,const Chunk *c,int lo[3],int hi[3],const int pos[3]){
    int x0=512,z0=512,x1=0,z1=0;
    Face *out=scene->mesh+b->first;
    unsigned at=0;
    for(int i=0;i<c->special;i++){
        const Face *f=c->faces+i;
        unsigned n=f->n,a=n>>1;
        if((n&1)==(unsigned)(f->p[a]>pos[a]))continue;
        int x=f->p[0],z=f->p[2],width=(n&4)<<2;
        if(x<x0)x0=x;
        if(z<z0)z0=z;
        x+=width;z+=16-width;
        if(x>x1)x1=x;
        if(z>z1)z1=z;
        send_record(out+at++,f);
    }
    if(at){
        lo[0]=x0;lo[1]=out[0].p[1];lo[2]=z0;
        hi[0]=x1;hi[1]=out[at-1].p[1]+2;hi[2]=z1;
    }
    b->n=at;
    return c->special;
}
#endif
#endif
/* Capacity is already checked for the whole patch. Keep all six bounds
 * in locals for the leading unsorted models (especially snow skirts).
 * The 16-wide sprite and all three possible face axes use the same
 * integer extents as send_face. */
static int send_models(Batch *b,const Chunk *c,int lo[3],int hi[3],const int pos[3]){
    int x0=512,y0=512,z0=512,x1=0,y1=0,z1=0;
    unsigned at=0;
    Face *out=scene->mesh+b->first;
    for(int i=0;i<c->special;i++){
        const Face *f=c->faces+i;
        unsigned a=f->n>>1;
        if(a!=3&&((f->n&1)?f->p[a]>=pos[a]+16:f->p[a]<=pos[a]))continue;
        int x=f->p[0],y=f->p[1],z=f->p[2];
        if(x<x0)x0=x;
        if(y<y0)y0=y;
        if(z<z0)z0=z;
        if(!a){y+=f->w;z+=f->h;}
        else if(a==2){x+=f->w;y+=f->h;}
        else if(a==1){z+=f->w;x+=f->h;}
        else {x+=16;y+=16;z+=16;}
        if(x>x1)x1=x;
        if(y>y1)y1=y;
        if(z>z1)z1=z;
        send_record(out+at++,f);
    }
    b->n=at;
    lo[0]=x0;lo[1]=y0;lo[2]=z0;
    hi[0]=x1;hi[1]=y1;hi[2]=z1;
    return c->special;
}
#endif
#ifdef CROSS_CACHE
/* For a negative normal, admission is a suffix of the sorted faces.
 * The opposite positive normal admits a prefix. Both together can be
 * copied as one source run. Mixed-height snow tops may leave holes,
 * which are detected and fall back to filtering. Bounds are per axis
 * pair and include only admitted faces. */
typedef struct {uint16_t first,next;uint8_t low[3],high[3];} Admitted;
typedef struct {uint16_t key;Admitted spans[3];} Memo;
_Static_assert(sizeof(Memo)==32,"one line per immutable section");
static Memo memo[128] __attribute__((aligned(32)));
static inline unsigned planes_to(int relative);
static inline int forward_axis(Batch *b,const Chunk *c,Admitted *m,const Batch *old,
                               int j,int a,int lo[3],int hi[3]){
    int side=a*2;
    unsigned first=old->end[a?side-1:6],count=old->end[side+1]-first;
    if(m->first<j||m->first+count>m->next||m->next>c->n)return -1;
#ifdef ACTIVE_DIRECT
    if(count>slot_limit-b->n)return -1;
#endif
    if(count){
        if(b->first+b->n!=old->first+first)
            memcpy(scene->mesh+b->first+b->n,c->faces+m->first,count*sizeof(Face));
        for(int k=0;k<3;k++){
            if(lo[k]>m->low[k])lo[k]=m->low[k];
            if(hi[k]<m->high[k])hi[k]=m->high[k];
        }
    }
    b->directions|=old->directions&(3u<<side);
    b->end[side]=b->n+old->end[side]-first;
    b->n+=count;b->end[side+1]=b->n;
    return m->next;
}
#endif
#if defined(CROSS_RUN_BITS) && CROSS_RUN_BITS>=2 && defined(__ARMEL__) && !defined(__thumb__)
/* A source face consists of four aligned little-endian words,
 * (x,y) (z,width) (height,normal) (tile,kind). Only ordinary greedy
 * faces reach this loop. X/Z are whole blocks. Y can also be two
 * sixteenths above a block. Plane (p+6)>>3 gives those snow tops an
 * odd index between ordinary even indices. The widths and heights of
 * ordinary faces are whole blocks, so they use the 9-bit endpoint set.
 * ARM reads the low byte of a register shift count. No halfword's
 * upper neighbour contributes to that byte after a four-bit shift. */
#define ARM_RUN_BITS
static inline __attribute__((always_inline)) void copy_planes(const Face **cursor,const Face *end,
        Face **out,unsigned n,int plane,unsigned *normal,unsigned *wide,unsigned *tall,const Face **after){
    _Static_assert(sizeof(Face)==16&&offsetof(Shared,mesh)%4==0&&offsetof(Face,p)==0&&
        offsetof(Face,w)==6&&offsetof(Face,h)==8&&offsetof(Face,n)==10,"little endian aligned faces");
    const Face *src=*cursor,*last=*after;
    Face *dst=*out;
    unsigned ma=*normal,mu=*wide,mv=*tall,threshold=(unsigned)plane<<(n/2==1?0:16);
#define POINT(reg) \
    "mov r12, " reg ", lsr #4\n\t" \
    "orr %[ma], %[ma], r3, lsl r12\n\t"
#define EDGES(mask,reg,extent) \
    "add r12, " reg ", " extent "\n\t" \
    "mov " reg ", " reg ", lsr #4\n\t" \
    "mov r12, r12, lsr #4\n\t" \
    "orr %[" #mask "], %[" #mask "], r3, lsl " reg "\n\t" \
    "orr %[" #mask "], %[" #mask "], r3, lsl r12\n\t"
#define VIEW_X POINT("r0") \
    "mov r0, r0, lsr #16\n\t" \
    EDGES(mu,"r0","r1, lsr #16") EDGES(mv,"r1","r2")
#define VIEW_Y \
    "mov r12, r0, lsr #16\n\t" \
    "add r12, r12, #6\n\t" \
    "mov r12, r12, lsr #3\n\t" \
    "orr %[ma], %[ma], r3, lsl r12\n\t" \
    EDGES(mu,"r1","r1, lsr #16") EDGES(mv,"r0","r2")
#define VIEW_Z POINT("r1") \
    EDGES(mu,"r0","r1, lsr #16") \
    "mov r0, r0, lsr #12\n\t" \
    EDGES(mv,"r0","r2")
#define COPY_SIDE(id,cmp,skip,fold) \
    __asm__ volatile( \
        "1:\n\t" \
        "cmp %[src], %[end]\n\t" \
        "bhs 2f\n\t" \
        "ldmia %[src], {r0-r3}\n\t" \
        "mov r12, r2, lsr #16\n\t" \
        "cmp r12, #" #id "\n\t" \
        "bne 2f\n\t" \
        "add %[src], %[src], #16\n\t" \
        "cmp %[threshold], " cmp "\n\t" \
        skip " 1b\n\t" \
        "stmia %[dst]!, {r0-r3}\n\t" \
        "mov r3, #1\n\t" \
        "mov %[last], %[src]\n\t" \
        fold \
        "b 1b\n\t" \
        "2:" \
        : [src]"+&r"(src),[dst]"+&r"(dst),[ma]"+&r"(ma),[mu]"+&r"(mu),[mv]"+&r"(mv),[last]"+&r"(last) \
        : [end]"r"(end),[threshold]"r"(threshold) \
        : "r0","r1","r2","r3","r12","cc","memory")
    switch(n){
        case 0:COPY_SIDE(0,"r0, lsl #16","bge",VIEW_X);break;
        case 1:COPY_SIDE(1,"r0, lsl #16","ble",VIEW_X);break;
        case 2:COPY_SIDE(2,"r0, lsr #16","bge",VIEW_Y);break;
        case 3:COPY_SIDE(3,"r0, lsr #16","ble",VIEW_Y);break;
        case 4:COPY_SIDE(4,"r1, lsl #16","bge",VIEW_Z);break;
        case 5:COPY_SIDE(5,"r1, lsl #16","ble",VIEW_Z);break;
    }
#undef COPY_SIDE
#undef VIEW_Z
#undef VIEW_Y
#undef VIEW_X
#undef EDGES
#undef POINT
    *cursor=src;*out=dst;*normal=ma;*wide=mu;*tall=mv;*after=last;
}
#endif
/* Only the leading special run can mix shape and direction. For a
 * plain run the normal and both in-plane axes are constants. Project
 * bounds onto those axes once, with a capacity check per patch rather
 * than per emitted face. No rounding of snow or geometry coordinates. */
static inline __attribute__((always_inline)) int send_axis(Batch *b,const Chunk *c,
        int j,int a,int u,int v,int eye,int lo[3],int hi[3]
#ifdef CROSS_CACHE
        ,Admitted *run,const Batch *old,int previous_eye
#endif
        ){
#ifdef ACTIVE_DIRECT
    if(j<0)return -1;
#endif
#ifdef CROSS_CACHE
    if(old&&run->first!=UINT16_MAX&&
       !((planes_to(eye>>4)^planes_to(previous_eye))&(c->cut_planes>>(9*a)))){
        int next=forward_axis(b,c,run,old,j,a,lo,hi);
        if(next>=0)return next;
    }
    unsigned first=0,last=0,origin=b->n;
    int la=512,lu=512,lv=512,ha=0,hu=0,hv=0;
#else
    int la=lo[a],lu=lo[u],lv=lo[v],ha=hi[a],hu=hi[u],hv=hi[v];
#endif
#ifdef CROSS_RUN_BITS
    unsigned ma=0,mu=0,mv=0;
#ifdef ARM_RUN_BITS
    const Face *after=c->faces;
#endif
#endif
    unsigned at=b->n;
    Face *out=scene->mesh+b->first;
    for(int side=a*2;side<=a*2+1;side++){
        int begin=at;
#ifdef SKIP_AXES
        /* Greedy runs are monotone in the direction number. A whole
         * back-facing run can be skipped eight records at a time. The
         * 2/16 snow top can cross the ordinary plane at eye == 0. */
        if((side&1)?eye<0:eye>=112){
            while(j+7<c->n&&c->faces[j+7].n==side)j+=8;
            while(j<c->n&&c->faces[j].n==side)j++;
#ifdef CROSS_CACHE
            if(!(side&1))first=j;
#endif
            b->end[side]=at;
            continue;
        }
#endif
#ifdef ARM_RUN_BITS
        const Face *src=c->faces+j;
        Face *dst=out+at;
#ifdef ACTIVE_DIRECT
        /* A source record emits at most one result. Cap each burst
         * before entering assembly. Rejected records make room for a
         * continuation without changing the order or endpoints. */
        const Face *end=c->faces+c->n;
        for(;;){
            unsigned free_count=slot_limit-(unsigned)(dst-out);
            const Face *stop=(unsigned)(end-src)>free_count?src+free_count:end;
            copy_planes(&src,stop,&dst,side,eye+16*(side&1),&ma,&mu,&mv,&after);
            if(src!=stop||stop==end||src->n!=side)break;
            if((unsigned)(dst-out)==slot_limit)return -1;
        }
#else
        copy_planes(&src,c->faces+c->n,&dst,side,eye+16*(side&1),&ma,&mu,&mv,&after);
#endif
        j=src-c->faces;at=dst-out;
#ifdef CROSS_CACHE
        if(a==1)last=after-c->faces;
#endif
#else
        while(j<c->n&&c->faces[j].n==side){
            const Face *f=c->faces+j++;
            int p=f->p[a];
            if((side&1)?p>=eye+16:p<=eye)continue;
            int q=f->p[u],r=f->p[v];
#ifdef CROSS_RUN_BITS
            ma|=1u<<(a==1?(p+6)>>3:p>>4);
            mu|=(1u<<(q>>4))|(1u<<((q+f->w)>>4));
            mv|=(1u<<(r>>4))|(1u<<((r+f->h)>>4));
#else
            if(la>p)la=p;
            if(lu>q)lu=q;
            if(lv>r)lv=r;
            q+=f->w;r+=f->h;
            if(ha<p)ha=p;
            if(hu<q)hu=q;
            if(hv<r)hv=r;
#endif
#ifdef ACTIVE_DIRECT
            if(at==slot_limit)return -1;
#endif
            send_record(out+at++,f);
#ifdef CROSS_CACHE
            if(a==1)last=j;
#endif
        }
#endif
#ifdef CROSS_CACHE
        if(!(side&1))first=j-(at-origin);
#endif
        if(at!=(unsigned)begin)b->directions|=1u<<side;
        b->end[side]=at;
    }
    b->n=at;
#ifdef CROSS_RUN_BITS
    if(ma){
        int p=__builtin_ctz(ma),q=31-__builtin_clz(ma);
        int l=a==1?(p&~1)*8+(p&1)*2:p*16;
        int h=a==1?(q&~1)*8+(q&1)*2:q*16;
        int u0=__builtin_ctz(mu)*16,u1=(31-__builtin_clz(mu))*16;
        int v0=__builtin_ctz(mv)*16,v1=(31-__builtin_clz(mv))*16;
        if(l<la)la=l;
        if(h>ha)ha=h;
        if(u0<lu)lu=u0;
        if(v0<lv)lv=v0;
        if(u1>hu)hu=u1;
        if(v1>hv)hv=v1;
    }
#endif
#ifdef CROSS_CACHE
    run->first=first;run->next=j;
    if(at!=origin){
        if(a==1&&last!=first+(at-origin))run->first=UINT16_MAX;
        run->low[a]=la;run->low[u]=lu;run->low[v]=lv;
        run->high[a]=ha;run->high[u]=hu;run->high[v]=hv;
        for(int k=0;k<3;k++){
            if(lo[k]>run->low[k])lo[k]=run->low[k];
            if(hi[k]<run->high[k])hi[k]=run->high[k];
        }
    }
#else
    lo[a]=la;lo[u]=lu;lo[v]=lv;
    hi[a]=ha;hi[u]=hu;hi[v]=hv;
#endif
    return j;
}
#endif
static int fill_patch(Batch *b,const Chunk *c,int bx,int by,int bz,const Batch *old){
#if defined(CROSS_CACHE) && defined(PACK_FACES)
    /* Only an immediately previous, same-key, unchanged source can
     * reuse a span. A miss or hot rebuild invalidates stale entries. */
    unsigned key=1+(b->x>>3)+((b->y>>3)<<5)+((b->z>>3)<<10);
    Memo *use=memo+((key*2654435761u)>>25);
    if(use->key!=key)old=NULL;
    use->key=0;
#else
    (void)old;
#endif
    b->n=0;b->directions=0;b->sorted=0;
    if(!c||!c->n)return 0;
#ifdef SECTION_COST
    int64_t fill_start=ns();
#endif
    int lo[3]={512,512,512},hi[3]={0,0,0};
    int pos[3]={(bx-b->x)*16,(by-b->y)*16,(bz-b->z)*16};
    int j=0;
#ifdef PACK_FACES
    if(c->n<=16384&&b->first+c->n<=MAX_FACES){
#ifdef SPECIAL_RUN
#ifdef CROSS_SNOW
        if(c->cut_planes&(1u<<27))j=send_skirts(b,c,lo,hi,pos);
        else
#endif
        if(c->special)j=send_models(b,c,lo,hi,pos);
#else
        for(;j<c->special;j++)
            if(send_face(c->faces+j,b,lo,hi,pos)){worker.overflow++;return -1;}
#endif
        b->directions=b->n?64:0;b->end[6]=b->n;
#ifdef CROSS_CACHE
        j=send_axis(b,c,j,0,1,2,pos[0],lo,hi,use->spans,old,worker.bx-b->x);
        j=send_axis(b,c,j,1,2,0,pos[1],lo,hi,use->spans+1,old,worker.by-b->y);
        j=send_axis(b,c,j,2,0,1,pos[2],lo,hi,use->spans+2,old,worker.bz-b->z);
        use->key=key;
#else
        j=send_axis(b,c,j,0,1,2,pos[0],lo,hi);
        j=send_axis(b,c,j,1,2,0,pos[1],lo,hi);
        j=send_axis(b,c,j,2,0,1,pos[2],lo,hi);
#endif
    }else
#endif
    for(int pass=0;pass<7;pass++){
        int side=pass?pass-1:6;
        int prefix=b->n;
        while(j<c->n&&(pass?c->faces[j].n==side:j<c->special)){
            if(send_face(&c->faces[j],b,lo,hi,pos)){worker.overflow++;return -1;}
            j++;
        }
        if(b->n>prefix)b->directions|=1u<<side;
        b->end[side]=b->n;
    }
#ifdef ACTIVE_DIRECT
    if(j<0)return 1;
#endif
    if(j!=c->n)return -1;
    if(b->n)for(int t=0;t<3;t++){
        b->mid[t]=lo[t]+hi[t];b->half[t]=hi[t]-lo[t];
    }
    scene->group[b->parent].directions|=b->directions;
#ifdef SECTION_COST
    sc_done(SC_FILL,fill_start,c->n);
#endif
    return 0;
}
static const Chunk *patch(const Chunk *m,int x,int y,int z){
    return m->patches?m->patches+((x&1)|((y&1)<<1)|((z&1)<<2)):NULL;
}
static uint16_t previous[4096];
static inline unsigned home_cell(int x,int y,int z){
    return ((x>>3)&15)|((z&120)<<1)|((y&120)<<5);
}
static int refresh(Game *g,int ix,int bx,int by,int bz){
    Level *w=g->world;
    Chunk *m=w->chunks+ix;
    int group=-1;
#ifdef DIRECT_PATCH
    /* The 16^3 lookup is already needed for the next crossing. Its
     * slots refer to the current layout between crossings. Restrict an
     * edit to at most eight lookups. Keep the original y,z,x order so
     * growing patches take the same space from the free lists. */
    int x0,y0,z0;
    if(w->land){
        const LandCell *cell=w->land->cell+mesh_owner(w,ix);
        x0=16*(cell->cx-(w->land->ox>>4));
        z0=16*(cell->cz-(w->land->oz>>4));
        y0=16*(ix-mesh_owner(w,ix)*w->ny);
    }else{
        x0=16*(ix%w->nx);
        y0=16*(ix/(w->nx*w->nz));
        z0=16*((ix/w->nx)%w->nz);
    }
    for(int part_order=0;part_order<8;part_order++){
        int x=x0+((part_order&1)<<3),y=y0+((part_order&4)<<1),z=z0+((part_order&2)<<2);
        int i=(int)previous[home_cell(x,y,z)]-1;
        if((unsigned)i>=(unsigned)scene->nbatch)continue;
        Batch *b=scene->batches+i;
        if(b->x!=x||b->y!=y||b->z!=z)continue;
#else
    for(int i=0;i<scene->nbatch;i++){
        Batch *b=scene->batches+i;
        if(index3(w,b->x>>4,b->y>>4,b->z>>4)!=ix)continue;
#endif
        int parent=b->parent;
        if(group<0){
            group=parent;
            scene->static_quads+=m->n-old_faces[parent];old_faces[parent]=m->n;
        }
        unsigned part=((b->x>>3)&1)|((b->y>>2)&2)|((b->z>>1)&4);
        if(!(m->patched&(1u<<part)))continue;
        const Chunk *c=patch(m,b->x>>3,b->y>>3,b->z>>3);
        int need=c?c->n:0;
#ifdef REUSE_FACES
        /* A cancelled edit or a fully enclosed replacement leaves the
         * same ordered source and the same eye position. Preserve the
         * original growth policy and sort request, even for empty runs. */
        if((m->identical&(1u<<part))&&need==source_faces[i]&&need<=reserve[i]){
            request_order(b);
            continue;
        }
#endif
        if(need>reserve[i]){
            /* Compact on the next block crossing, or if we actually fill
             * the reserved arena. Never overwrite another active patch. */
            unsigned old_first=b->first;
            int room=acquire_space(b,&worker.used,need);
            if(room<0)return 1;
            vacate(old_first,reserve[i]);reserve[i]=room;
        }
        scene->in_range+=need-source_faces[i];source_faces[i]=need;
        int n=b->n;
        if(fill_patch(b,c,bx,by,bz,NULL))return -1;
        scene->nfaces+=b->n-n;
        request_order(b);
    }
    if(group>=0){worker.revision++;worker.patched++;}
    return 0;
}
/* Crossing a block only changes a patch's directional culling or its
 * Manhattan order when the eye crosses a plane inside that patch.
 * Leave all other face lists and index vectors in their current slots.
 * A 16^3 direct map fits the largest view. Always check the full key. */
typedef struct {Batch b;uint16_t room,source;} SavedPatch;
static SavedPatch prior[MAX_BATCH];
static void keep_layout(void){
#ifndef DIRECT_PATCH
    memset(previous,0,sizeof previous);
#endif
    for(int i=0;i<scene->nbatch;i++){
        const Batch *b=scene->batches+i;
        prior[i]=(SavedPatch){*b,reserve[i],source_faces[i]};
#ifndef DIRECT_PATCH
        previous[home_cell(b->x,b->y,b->z)]=i+1;
#endif
    }
}
static inline int invariant(int origin,int a,int b,int change){
    if(!change)return 1;
    return (a<origin&&b<origin)||(a>=origin+8&&b>=origin+8);
}
#if defined(CROSS_STEP) && defined(CUT_RANGE) && defined(DIRECT_PATCH)
#define CROSS_AXES
#endif
#ifndef CROSS_AXES
static int retain_order(const Batch *b,int x,int y,int z,int sub){
    int dx=worker.subcell^sub;
    return invariant(b->x,worker.bx,x,(worker.bx!=x)|(dx&0xf00))&&
           invariant(b->y,worker.by,y,(worker.by!=y)|(dx&0x0f0))&&
           invariant(b->z,worker.bz,z,(worker.bz!=z)|(dx&0x00f));
}
#endif
static inline unsigned planes_to(int relative){
    return (1u<<limit(relative+1,0,9))-1;
}
#ifdef CROSS_AXES
/* Camera-plane transitions repeat across a whole slab. Compute them
 * at most once per axis coordinate, including fractional order changes.
 * Bits 0..26 are the three sets of nine cut planes. Bit 29 is private
 * to this descriptor. Bit 31 preserves the overhang fallback. */
enum { ORDER_CHANGE=1u<<29 };
static inline void slab_masks(unsigned *table,int start,int end,int old,int now,int shift,int axis){
    int changed=old!=now||shift;
    for(int j=start;j<end;j++){
        int base=j*8;
        unsigned cuts=old==now?0:planes_to(old-base)^planes_to(now-base);
        table[j]=(cuts<<(9*axis))|(!invariant(base,old,now,changed)?ORDER_CHANGE:0);
    }
}
#else
/* Backface admission in send_face only depends on the side of an
 * integer plane. Crossing a different plane only changes sort order.
 * Patches with overhanging geometry use the conservative fallback. */
static int same_sides(const Chunk *c,const Batch *b,int x,int y,int z){
    unsigned cuts=c->cut_planes;
    if(cuts&0x80000000u)return 0;
    if(x!=worker.bx&&((planes_to(worker.bx-b->x)^planes_to(x-b->x))&cuts))return 0;
    if(y!=worker.by&&((planes_to(worker.by-b->y)^planes_to(y-b->y))&(cuts>>9)))return 0;
    if(z!=worker.bz&&((planes_to(worker.bz-b->z)^planes_to(z-b->z))&(cuts>>18)))return 0;
    return 1;
}
#endif
int session_prepare(Game *g){
    Level *w=g->world;
    if(w->land&&!g->view_active&&frontier_step(g,0))return -1;
    Vec p=g->player.at;
    int bx=p.x>>16,by=p.y>>16,bz=p.z>>16;
    int range=limit(g->range,8,MAX_RANGE),pad=range+13;
    int sub=((p.x>>4)&0xf00)|((p.y>>8)&0xf0)|((p.z>>12)&15);
    int same=worker.bx==bx&&worker.by==by&&worker.bz==bz&&worker.radius==range&&
        worker.prepared&&!g->dirty;
    /* Dirty subchunks retain their prior geometry until the one scheduled
     * replacement. next_mesh identifies that index and its changed octants. */
    int carry=worker.prepared&&!worker.repack&&!g->dirty&&worker.radius==range;
    if(same&&!w->pending_count&&worker.subcell==sub)return 0;
    int64_t t0=ns();
    if(!worker.prepared)last_rebuild=0;
    int changed=next_mesh(w,bx,by,bz,pad);
#ifdef SECTION_COST
    if(changed>=0)sc_done(SC_DIRTY,t0,1);
#endif
    if(changed< -1)return -1;
    if(same&&changed>=0){
#ifdef SECTION_COST
        int64_t refresh_start=ns();
#endif
        int r=refresh(g,changed,bx,by,bz);
#ifdef SECTION_COST
        sc_done(SC_REFRESH,refresh_start,scene->nbatch);
#endif
        if(r<0)return -1;
        if(r)carry=same=0;
    }
    if(same){
        if(worker.subcell!=sub){
            /* Outside a patch slab the distance to the patch and to
             * every face have the same derivative along that axis. The
             * Manhattan bucket then stays unchanged, including ties. */
            int shift=worker.subcell^sub;
            for(int i=0;i<scene->nbatch;i++){
                Batch *b=&scene->batches[i];
                if(((shift&3840)&&b->x==(bx&~7))||((shift&240)&&b->y==(by&~7))||
                   ((shift&15)&&b->z==(bz&~7)))request_order(b);
            }
        }
        worker.subcell=sub;worker.mesh_us+=(ns()-t0)/1000;
        return 0;
    }
    remesh(w);worker.full++;
#ifdef SECTION_COST
    int64_t layout_start=ns();
#endif
    if(carry)keep_layout();
#ifdef SECTION_COST
    if(carry)sc_done(SC_LAYOUT,layout_start,scene->nbatch);
#endif
restart:;
#ifndef CUT_RANGE
    int r=(pad+7)>>3;
#endif
    int ng=0,nb=0,total=0,offset=carry?worker.used:0;
    if(!carry){memset(vacant,0,sizeof vacant);worker.packed++;}
#ifdef CROSS_AXES
    /* Parents separated by eight 16-block steps have nearest child
     * centres at least 120 blocks apart, outside this entire sphere. */
    _Static_assert(2*(MAX_RANGE+6)<120,"8x8x8 parent lookup");
    int16_t parent[512];
#else
    int16_t parent[1000];
#endif
    memset(parent,-1,sizeof parent);
    scene->static_quads=scene->in_range=0;
#ifdef CUT_RANGE
    /* A patch centre is (8*x+4, 8*y+4, 8*z+4). The second, looser
     * sphere is redundant. The centre-to-grid offset is at most
     * sqrt(3*4^2)<7 and pad=(range+6)+7. Unsigned distances never
     * replace true signed comparisons at an edge of the map. */
    const int rad=range+6;
    const int x0=limit((bx-rad+3)>>3,0,w->w/8),x1=limit((bx+rad+4)>>3,0,w->w/8);
    const int y0=limit((by-rad+3)>>3,0,w->h/8),y1=limit((by+rad+4)>>3,0,w->h/8);
    const int z0=limit((bz-rad+3)>>3,0,w->l/8),z1=limit((bz+rad+4)>>3,0,w->l/8);
#ifdef CROSS_AXES
    unsigned xs[MAX_WORLD/8],ys[LAND_TALL/8],zs[MAX_WORLD/8];
    int shift=worker.subcell^sub;
    slab_masks(xs,x0,x1,worker.bx,bx,shift&0xf00,0);
    slab_masks(ys,y0,y1,worker.by,by,shift&0x0f0,1);
    slab_masks(zs,z0,z1,worker.bz,bz,shift&0x00f,2);
#endif
    for(int y=y0;y<y1;y++)
    for(int z=z0;z<z1;z++){
        int dy=y*8+4-by,dz=z*8+4-bz;
        int width2=rad*rad-dy*dy-dz*dz;
        if(width2<0)continue;
#ifdef CROSS_AXES
        unsigned cross=ys[y]|zs[z]|0x80000000u;
        int row=((y>>1)*w->nz+(z>>1))*w->nx;
        int home=((y&15)<<8)|((z&15)<<4);
        int key=((y&14)<<5)|((z&14)<<2);
        unsigned yz=((y&1)<<1)|((z&1)<<2);
#endif
        for(int x=x0;x<x1;x++){
            int dx=x*8+4-bx;
            if(dx*dx>width2)continue;
#else
    for(int y=limit((by>>3)-r,0,w->h/8);y<=(by>>3)+r&&y<w->h/8;y++)
    for(int z=limit((bz>>3)-r,0,w->l/8);z<=(bz>>3)+r&&z<w->l/8;z++)
    for(int x=limit((bx>>3)-r,0,w->w/8);x<=(bx>>3)+r&&x<w->w/8;x++){
        int dx=x*8+4-bx,dy=y*8+4-by,dz=z*8+4-bz;
        if(dx*dx+dy*dy+dz*dz>(range+6)*(range+6))continue;
        dx=x-(bx>>3);dy=y-(by>>3);dz=z-(bz>>3);
        if(64*(dx*dx+dy*dy+dz*dz)>pad*pad)continue;
#endif
#ifdef CROSS_AXES
        int ix=w->land?index3(w,x>>1,y>>1,z>>1):row+(x>>1);
        unsigned part=yz|(x&1),test=cross|xs[x];
#else
        int ix=index3(w,x>>1,y>>1,z>>1);
#endif
        if((unsigned)ix>=(unsigned)w->chunks_n)return -1;
        Chunk *master=w->chunks+ix;
        int fresh=!master->state;
#ifdef REFERENCE_PATCHES
        if(fresh){
            if(rebuild(w,ix,x>>1,y>>1,z>>1))return -1;
            worker.cold++;
        }
#else
#ifdef CROSS_AXES
        int first=master->patches&&master->patches[part].state?0:first_patch(w,master,x,y,z);
#else
        int first=first_patch(w,master,x,y,z);
#endif
        if(first<0)return -1;
        if(fresh)worker.cold++;
        fresh|=first;
#endif
#ifdef CROSS_AXES
        int cell=key|((x>>1)&7);
#else
        int cell=(((y>>1)%10)*10+((z>>1)%10))*10+((x>>1)%10);
#endif
        int group=parent[cell];
        if(group<0){
            master->last=w->age;
            group=parent[cell]=ng++;
            scene->group[group]=(Group){.x=(x&~1)*8+8,.y=(y&~1)*8+8,.z=(z&~1)*8+8,.radius=14};
            scene->static_quads+=master->n;old_faces[group]=master->n;
        }
#ifdef REFERENCE_PATCHES
        if(build_patches(w,master))return -1;
#else
        if(first){
            scene->static_quads+=(int)master->n-old_faces[group];
            old_faces[group]=master->n;
        }
#endif
        const Chunk *c=patch(master,x,y,z);
        if(nb>=MAX_BATCH)return -1;
        unsigned need=c?c->n:0;
        scene->in_range+=source_faces[nb]=need;
        Batch *b=&scene->batches[nb];
#ifdef CROSS_AXES
        int index=home|(x&15);
        unsigned old=carry&&need?previous[index]:0;
#else
        *b=(Batch){.x=x*8,.y=y*8,.z=z*8,.parent=group};
        unsigned old=carry&&need?previous[home_cell(b->x,b->y,b->z)]:0;
#endif
#ifdef DIRECT_PATCH
        /* The full view is <128 cells wide even at maximum range.
         * This slot cannot alias another patch of the incoming view.
         * A stale slot must also pass the length and full key checks. */
        if(old>(unsigned)scene->nbatch)old=0;
#ifdef CROSS_AXES
        previous[index]=nb+1;
#else
        previous[home_cell(b->x,b->y,b->z)]=nb+1;
#endif
#endif
        SavedPatch *prev=old?prior+old-1:NULL;
        if(prev&&(prev->b.x!=x*8||prev->b.y!=y*8||prev->b.z!=z*8))prev=NULL;
#ifndef CROSS_AXES
        unsigned part=(x&1)|((y&1)<<1)|((z&1)<<2);
#endif
        int hot=ix==changed&&(master->patched&(1u<<part));
        int copy_old=!hot;
#ifdef REUSE_FACES
        /* At a crossing, also require an identical admission mask and
         * sufficient room. An empty prior run may retain stale bounds. */
        if(hot&&(master->identical&(1u<<part))&&prev&&prev->b.n&&need<=prev->room)copy_old=1;
#endif
#ifdef CROSS_AXES
        if(prev&&!fresh&&copy_old&&prev->source==need&&!(test&c->cut_planes&~ORDER_CHANGE)){
#else
        if(prev&&!fresh&&copy_old&&prev->source==need&&same_sides(c,b,bx,by,bz)){
#endif
            *b=prev->b;b->parent=group;
            scene->group[group].directions|=b->directions;
            reserve[nb]=prev->room;prev->room=0;
#ifdef CROSS_AXES
            if(b->n&&(hot||(test&ORDER_CHANGE)))request_order(b);
#else
            if(b->n&&(hot||!retain_order(b,bx,by,bz,sub)))request_order(b);
#endif
            if(!hot)worker.kept++;
        }else{
#ifdef CROSS_AXES
            *b=(Batch){.x=x*8,.y=y*8,.z=z*8,.parent=group};
#endif
            if(!need){reserve[nb++]=0;continue;}
            int reuse=prev&&need<=prev->room;
#ifdef CROSS_TAIL
            /* A compact slot holds only the faces admitted by the previous
             * eye. Giving it space for every possible orientation wastes
             * pages when several planes are crossed together. Filter once
             * into the unused end of this arena. Mode 1 prefers a direct
             * write to a vacant full-size slot if one is available. */
            int staged=carry&&!reuse&&need<=MAX_FACES-(unsigned)offset;
#if CROSS_TAIL==1
            if(staged&&vacant[32-__builtin_clz(need+7)])staged=0;
#endif
            if(staged)b->first=offset;
            else
#endif
            if(reuse){
                b->first=prev->b.first;reserve[nb]=prev->room;prev->room=0;
            }else if(carry){
                int space=acquire_space(b,&offset,need);
                if(space<0){
                    /* The source never depends on a packed slot. Retry
                     * from the cached chunks without a second remesh. */
                    carry=0;goto restart;
                }
                reserve[nb]=space;
            }else b->first=offset;
            const Batch *last=prev&&!fresh&&copy_old&&prev->source==need?&prev->b:NULL;
#ifdef ACTIVE_DIRECT
            /* Most crossing refills fit back in the previous compact
             * slot. The prefix emits at most c->special records. Try
             * the old slot only when it holds the entire prefix, then
             * bound each axis. On overflow, discard this private trial
             * and regenerate in the usual tail from immutable faces. */
            int trial=staged&&prev&&prev->room&&c->special<=prev->room&&
                      need<=16384&&prev->b.first+need<=MAX_FACES;
            if(trial){b->first=prev->b.first;slot_limit=prev->room;}
            int status=fill_patch(b,c,bx,by,bz,last);
            if(trial){
                slot_limit=16384;
                if(status>0){
                    b->first=offset;
                    status=fill_patch(b,c,bx,by,bz,NULL);
                }
            }
            if(status)return -1;
#else
            if(fill_patch(b,c,bx,by,bz,last))return -1;
#endif
#ifdef CROSS_TAIL
            if(staged){
                unsigned from=b->first;
                if(prev&&b->n<=prev->room){
                    b->first=prev->b.first;reserve[nb]=prev->room;prev->room=0;
                }else if(!b->n){
                    b->first=0;reserve[nb]=0;
                }else{
                    int space=acquire_space(b,&offset,b->n);
                    if(space<0){carry=0;goto restart;}
                    reserve[nb]=space;
                }
                /* New growth already starts at 'from'. All live or
                 * reclaimed slots end at or before this position. */
                if(b->n&&b->first!=from)
                    memcpy(scene->mesh+b->first,scene->mesh+from,b->n*sizeof(Face));
            }
#endif
            if(!carry){
                reserve[nb]=b->n+8;
                offset+=reserve[nb];
                if(offset>MAX_FACES)return -1;
            }
            if(b->n)request_order(b);
        }
        total+=b->n;nb++;
    }
#ifdef CUT_RANGE
    }
#endif
    if(carry)for(int i=0;i<scene->nbatch;i++)
        vacate(prior[i].b.first,prior[i].room);
    scene->ngroups=ng;scene->nbatch=nb;scene->nfaces=total;
#if defined(CROSS_PRIME) && CROSS_PRIME>0
    /* Optional load-time page initialization, measured separately from
     * first movement. The first compact layout only reserves filtered
     * faces. Expanded placements can otherwise fault many fresh memfd
     * pages at once. Touch only unused bytes after the compact layout,
     * bounded by both the current view and a caller-specified KiB limit.
     * No scene metadata, order indices or live pixels are modified. */
    if(!worker.prepared&&scene->in_range>offset){
        _Static_assert(CROSS_PRIME<=256,"bound first-view resident growth");
        unsigned extra=(unsigned)(scene->in_range-offset)*3;
        if(extra>CROSS_PRIME*1024/sizeof(Face))extra=CROSS_PRIME*1024/sizeof(Face);
        if(extra>MAX_FACES-(unsigned)offset)extra=MAX_FACES-(unsigned)offset;
        uintptr_t here=(uintptr_t)(scene->mesh+offset),limit=(uintptr_t)(scene->mesh+offset+extra);
        for(uintptr_t page=(here+4095)&~(uintptr_t)4095;page<limit;page+=4096)
            *(volatile unsigned char*)page=0;
    }
#endif
    worker.subcell=sub;worker.used=offset;
    worker.bx=bx;worker.by=by;worker.bz=bz;
    worker.revision++;worker.stamp=w->stamp;worker.radius=range;worker.prepared=1;g->dirty=0;
    worker.mesh_us+=(ns()-t0)/1000;
    return 0;
}
