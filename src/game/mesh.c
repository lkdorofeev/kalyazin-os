/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mine.h"
#ifdef SECTION_COST
#include "../../tests/section_metrics.h"
#endif
#include <stdlib.h>
#include <string.h>
/* Static geometry is cached in 16-cubed subchunks. Each active slice
 * fits in a 512-byte mask. A key is a node kind under one directional
 * light orientation, so dissimilar textures and light never merge. */
enum { CLOSED=1, SPRITE=2, SHAPE=4, SPECIAL=8, WET_PLANT=16 };
static uint8_t path[ITEMS] __attribute__((aligned(32)));
#ifdef REFERENCE_PATCHES
static Kind mask[6*CW*CW*CW] __attribute__((aligned(32)));
#else
static Kind mask[6*8*8*8] __attribute__((aligned(32)));
#endif
static int budget;
#ifdef CANCEL_PATCH
int ordinary_edit(Kind k){
    return budget&&k<ITEMS&&!(path[k]&SPECIAL)&&k!=ARMOR_STAND&&k!=PAINTING&&k!=HANGING_FLAG;
}
#endif
#if defined(CANCEL_PATCH) && defined(SLICE_PATCH)
/* Patch edits and incoming mesh construction are serial. The same
 * reusable buffer can hold the unchanged suffix of an edit or the
 * in-progress output of a new patch. Neither outlives its operation. */
static Face keep[512] __attribute__((aligned(32)));
#ifdef CROSS_DRAFT
#define DRAFT_PATCH
#endif
#endif
static int grow_faces(Level *w,Chunk *c){
    unsigned cap=c->cap?c->cap*2u:24;
    if(cap>16384||w->allocated>12*1024*1024)return -1;
    Face *a;
#ifdef DRAFT_PATCH
    if(c->faces==keep){
        /* Keep the original capacity steps, allocation checks and cache
         * budget. Spill unusually large drafts to private storage once. */
        a=keep;
        if(cap>sizeof keep/sizeof *keep){
            a=malloc(cap*sizeof *a);
            if(a)memcpy(a,keep,c->n*sizeof *a);
        }
    }else
#endif
    a=realloc(c->faces,cap*sizeof *a);
    if(!a)return -1;
    w->allocated+=(cap-c->cap)*sizeof *a;c->faces=a;c->cap=cap;
    return 0;
}
#ifdef CROSS_TILE
/* node_tile depends only on kind, face and the low detail bit. Hash
 * collisions replace entries. Compare the entire key, never just a hash. */
static inline unsigned resolved_tile(Kind k,unsigned n){
    static uint32_t entries[6][32] __attribute__((aligned(32)));
    _Static_assert(ITEMS<32768,"one detail bit in the tile key");
    unsigned tag=k|((scene->detail&1)<<15);
    uint32_t *p=entries[n]+(k&31);
    unsigned pair=*p;
    if((pair>>16)!=tag){
        pair=(tag<<16)|node_tile(k,n);*p=pair;
    }
    return pair&65535;
}
#endif
#if defined(CROSS_EMIT) && __BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__
#define DIRECT_WORD_MESH
/* A freshly allocated dense eight-cell face and every one of its
 * extents fit in halfwords. Store the exact wire words without an
 * intermediate address-taken Face or a 16-byte memcpy per append.
 * Imported models and overhangs keep the general signed path. */
typedef struct __attribute__((__may_alias__)) {uint32_t xy,zw,hn,tk;} WordMesh;
_Static_assert(sizeof(Face)==sizeof(WordMesh)&&offsetof(Face,p)==0&&offsetof(Face,w)==6&&
    offsetof(Face,h)==8&&offsetof(Face,n)==10&&offsetof(Face,tile)==12&&offsetof(Face,kind)==14,
    "little endian face words");
static inline __attribute__((always_inline)) int emit_words(Level *w,Chunk *c,unsigned n,
        unsigned p,unsigned q,unsigned r,unsigned dx,unsigned dy,unsigned raw,Kind k){
    if(c->n==c->cap&&grow_faces(w,c))return -1;
    unsigned a=n>>1,tile=raw;
    if(tile&0x8000)tile&=0x7fff;
#ifdef CROSS_TILE
    else if(scene)tile=resolved_tile(k,n);
#else
    else if(scene)tile=(uint16_t)node_tile(k,n);
#endif
    unsigned xy=a==0?p|(q<<16):a==1?r|(p<<16):q|(r<<16);
    unsigned z=a==0?r:a==1?q:p;
    c->cut_planes|=1u<<(9*a+(p>>4));
    WordMesh *to=(WordMesh *)(c->faces+c->n++);
    *to=(WordMesh){xy,z|(dx<<16),dy|(n<<16),tile|((uint32_t)k<<16)};
    return 0;
}
#endif
#ifdef CROSS_PLANE
/* The eye coordinate e is a whole block. Negative normals are admitted
 * while p > 16*e, so a fractional face leaves at ceil(p/16). Positive
 * normals enter at floor(p/16), since their test is p < 16*(e+1).
 * The high bit bypasses reuse for coordinates outside the nine planes. */
static inline unsigned face_plane(unsigned n,int p){
    unsigned v=(unsigned)p>>4;
    if(!(n&1)&&(p&15))v++;
    return v<=8?1u<<(9*(n>>1)+v):0x80000000u;
}
#endif
static inline int append(Level *w,Chunk *c,Face f){
    if(c->n==c->cap&&grow_faces(w,c))return -1;
    if(f.tile&0x8000)f.tile&=0x7fff;
#ifdef CROSS_TILE
    else if(scene)f.tile=resolved_tile(f.kind,f.n==6?4:f.n);
#else
    else if(scene)f.tile=node_tile(f.kind,f.n==6?4:f.n);
#endif
    /* Within an 8-block patch each face can enter or leave the filtered
     * stream at one integer boundary. Pack the nine planes of each axis. */
    if(f.n<6){
#ifdef CROSS_PLANE
        c->cut_planes|=face_plane(f.n,f.p[f.n>>1]);
#else
        unsigned axis=f.n>>1,v=(unsigned)f.p[axis]>>4;
        c->cut_planes|=v<=8?1u<<(9*axis+v):0x80000000u;
#endif
    }
    c->faces[c->n++]=f;return 0;
}
static inline int visible(Kind k,Kind neighbor){
    /* An aquatic cutout already sits in water. Its neighbouring water
     * cells must not draw a second layer around each blade or fan.
     * Keep the normal faces against air, plants on shore and rock. */
    if(neighbor==k||path[neighbor]&CLOSED)return 0;
    return !water(k)||(!(path[neighbor]&WET_PLANT)&&!water(neighbor));
}
static int track(Level *w,Chunk *c,int x,int y,int z,int bx,int by,int bz,Kind k){
    int X=bx+x,Y=by+y,Z=bz+z;
    int tex=item[k].tex[3];
    if(on_rail(k)){
        int links=rail_edges(w,X,Y,Z);
        /* Corner sprite exits east and south. The tee lacks a west arm. */
        static const uint8_t sprite[16]={3,3,3,3,3,2,2,1,3,2,2,1,3,1,1,0};
        static const uint8_t rotate[16]={0,1,1,1,0,2,3,3,0,1,0,1,0,2,0,0};
        if(scene)tex=turn_tile(node_tile(k,sprite[links]),rotate[links]);
    }else{
        int links=0;
        Device *d=device_at(w,address(w,X,Y,Z));
        for(int i=0;i<4;i++){
            int f=i+(i>=2?2:0);
            Kind n=block(w,X+axis6[f][0],Y,Z+axis6[f][2]);
            if(component[n]||(d&&!w->wiring.topology&&w->wiring.port[d-w->devices][f]))links|=1<<i;
        }
        if(scene)tex=trace_tile(links,d?d->signal:0);
    }
    Face f={{x*16,y*16+1,z*16},16,16,3,tex|0x8000,k};
    return append(w,c,f);
}
static int device_mesh(Level *w,Chunk *c,int x,int y,int z,int bx,int by,int bz,Kind k){
    int dir=machine_face(w,bx+x,by+y,bz+z),p[3]={x,y,z};
    const Item *m=item+k;
    static const uint8_t turn[]={3,1,0,0,0,2};
    static const uint8_t sides[][6]={
        {4,5,2,3,1,0},{5,4,2,3,0,1},{0,1,4,5,3,2},
        {0,1,5,4,2,3},{0,1,2,3,4,5},{1,0,2,3,5,4}
    };
    if((dir==2||dir==3)&&(component[k]==SW_WATCH||component[k]==SW_NOZZLE))dir=4;
    int shaft=k==PISTON_ON||k==STICKY_ON;
    for(int i=0;i<(m->count?m->count:1)+shaft;i++){
        Box b=!m->count?(Box){{0,0,0},{16,16,16}}:i==m->count?(Box){{6,6,0},{10,10,4}}:boxes[m->box+i];
        b=rotate_box(b,dir);
        for(int n=0;n<6;n++){
            int a=n>>1,u=(a+1)%3,v=(a+2)%3,side=sides[dir][n];
            Kind src=k;
            if(i==m->count&&shaft)src=k==STICKY_ON?STICKY_HEAD:PUSHER;
            int tile=scene?node_tile(src,side):m->tex[side];
            if(!tile)continue;
            if(scene&&a==1)tile=turn_tile(tile,turn[dir]);
            Face f={.n=n,.tile=tile|0x8000,.kind=k};
            f.p[a]=p[a]*16+((n&1)?b.hi[a]:b.lo[a]);
            f.p[u]=p[u]*16+b.lo[u];f.p[v]=p[v]*16+b.lo[v];
            f.w=b.hi[u]-b.lo[u];f.h=b.hi[v]-b.lo[v];
            if(append(w,c,f))return -1;
        }
    }
    return 0;
}
/* Use the renderer's normal one-based tile handles. Horizontal litter
 * and petals need only a single upper face. A climbing vine is a pair
 * of coincident opposite faces; backface culling selects just one. */
static int plant_plane(Level *w,Chunk *c,const int p[3],Kind k,Kind art,int n,int offset){
    int side=n==3?3:4,t=scene?node_tile(art,side):item[art].tex[side];
    if(!t)return 0;
    Face f={{p[0]*16,p[1]*16,p[2]*16},16,16,n,t|0x8000,k};
    if(n==6)return append(w,c,f);
    f.p[n>>1]+=offset;
    if(append(w,c,f))return -1;
    if(n==3)return 0;
    f.n^=1;return append(w,c,f);
}
static int shape(Level *w,Chunk *c,const int p[3],Kind k,int x,int y,int z){
    static const uint8_t sides[4][6]={{0,1,2,3,4,5},{4,5,2,3,1,0},{1,0,2,3,5,4},{5,4,2,3,0,1}};
    const Item *m=item+k;
    /* Source box two is a two-sided cutout sheet. Leaving this sheet
     * out of the collision boxes preserves the 9/16 step height. */
    int across=k==STONECUTTER&&heading(w,address(w,x,y,z));
    if(k==STONECUTTER&&scene&&(scene->detail&1)){
        int saw=node_tile(k,4);
        Face f={{p[0]*16+1,p[1]*16+9,p[2]*16+8},14,7,4,saw|0x8000,k};
        if(across){
            f.p[0]+=7;f.p[2]-=7;f.n=0;f.w=7;f.h=14;
        }
        if(append(w,c,f))return -1;
        f.n^=1;if(append(w,c,f))return -1;
    }
    if(litter(k))return plant_plane(w,c,p,k,k,3,k<PETALS_FIRST?1:2);
    if(k==PALE_HANG){
        Kind under=block(w,x,y-1,z);
        return plant_plane(w,c,p,k,under==PALE_HANG||under==PALE_TIP?k:PALE_TIP,6,0);
    }
    if(k==WALL_VINE){
        Shape form;form_at(w,x,y,z,k,&form);
        for(int a=0;a<=2;a+=2){
            const Box *b=&form.box[0];
            if(b->hi[a]-b->lo[a]==1)
                return plant_plane(w,c,p,k,k,2*a,b->lo[a]?15:1);
        }
        return plant_plane(w,c,p,k,k,6,0);
    }
    if(path[k]&SPRITE){
        uint16_t t=m->tex[4]?m->tex[4]:m->icon;
        /* The supplied frond occupies only the highest cell of a stem.
         * Lower cells use the continuous plant art from face four. */
        if(kelp_stem(k)&&scene&&!kelp_stem(block(w,x,y+1,z))){
            t=node_tile(k,3);
            if(t)t|=0x8000;
        }
        if(!t)return 0;
        Face f={{p[0]*16,p[1]*16,p[2]*16},16,16,6,t,k};
        return append(w,c,f);
    }
    Shape form;
    unsigned rot=0;int count=m->count;const Box *all=boxes+m->box;
    if(across)rot=1;
    if(is_vault(k)){
        form.box[0]=(Box){{0,0,0},{16,16,16}};
        count=1;rot=heading(w,address(w,x,y,z));all=form.box;
    }else if(shaped(k)){
        form_at(w,x,y,z,k,&form);count=form.n;rot=form.turn;all=form.box;
    }
    Kind stalk=0;
    if(cane(k)){
        stalk=k>=CANE_SMALL?CANE_SMALL:CANE_BIG;
        /* The source shoot passes through (12,4), not the cell centre.
         * Anchor both foliage sheets to the same collision stem. */
        if(k!=stalk&&(plant_plane(w,c,p,k,k,0,12)||plant_plane(w,c,p,k,k,4,4)))return -1;
    }
    unsigned clay=0;
    if(k==DECORATED_POT){
        int s=store_at(w,address(w,x,y,z),0);
        if(s>=0)clay=w->stores[s].heat|((unsigned)w->stores[s].progress<<16);
    }else if(planter(k)&&k!=FLOWER_POT){
        int t=plant_tile(k);
        Face f={{p[0]*16,p[1]*16,p[2]*16},16,16,6,t|0x8000,k};
        if(t&&append(w,c,f))return -1;
    }
    for(int i=0;i<count;i++){
        const Box *b=all+i;
        for(int n=0;n<6;n++){
            int a=n>>1,u=(a+1)%3,v=(a+2)%3;
            int side=sides[rot&3][n];
            if(a==1&&(rot&FLIPPED))side^=1;
            if(k==STONECUTTER&&side>=4)side=0;
            if(in_frame(k))side=4;
            int tile;
            if(stalk){
                if(a==1&&cane(block(w,x,y+((n&1)?1:-1),z)))continue;
                tile=scene?node_tile(stalk,a==1?3:4):item[stalk].tex[3];
            }else tile=scene?node_tile(k,side):m->tex[side];
            if(!tile)continue;
            if(k==DECORATED_POT&&a!=1&&!i){
                const uint8_t index[6]={1,3,0,0,2,0};
                tile=pot_tile((clay>>(5*index[side]))&31);
            }
            if(k==STANDING_FLAG)tile=scene?node_tile(PLANK,side):item[PLANK].tex[side];
            if(scene&&is_sign(k)&&k<POST_SIGN&&i>(k>=HANG_SIDE&&k!=2406))tile=node_tile(795,side);
            if(scene&&a==1&&(rot&3))tile=turn_tile(tile,(-rot)&3);
            if(scene&&a!=1&&rot&&(shape_id[k]||coffer(k))){
                int type=shape_of(k)->type;
                if(type==JO_BED||type==JO_HATCH||type==JO_DOOR||coffer(k)){
                    int mirror=(rot&3)==2||(rot&3)==(a==0?1u:3u);
                    if(rot&HINGE_RIGHT)mirror^=1;
                    if(mirror)tile=reflect_tile(tile);
                }
            }
            Face f={.n=n,.tile=tile|0x8000,.kind=k};
            f.p[a]=p[a]*16+((n&1)?b->hi[a]:b->lo[a]);
            f.p[u]=p[u]*16+b->lo[u];f.p[v]=p[v]*16+b->lo[v];
            f.w=b->hi[u]-b->lo[u];f.h=b->hi[v]-b->lo[v];
            if(f.tile&&append(w,c,f))return -1;
        }
    }
    return 0;
}
/* Four word loads can discard a completely empty 8-wide row. The
 * full-cube mask is 32-byte aligned. Dense and sparse levels have
 * 8-cell aligned origins and row strides in multiples of eight.
 * The level reader checks the address again before the word loads. */
typedef uint32_t MaskWord __attribute__((__may_alias__));
static inline int vacant8(const Kind *p){
    const MaskWord *v=(const MaskWord *)p;
    return !(v[0]|v[1]|v[2]|v[3]);
}
static inline __attribute__((always_inline)) int greedy(Level *w,Chunk *c,int n,int slice,Kind *m,int side){
    int a=n>>1,u=(a+1)%3,v=(a+2)%3;
    for(int j=0;j<side;j++){
        int start=0,stop=side;
#ifndef SCAN_EMPTY
#ifdef CROSS_GREEDY
        /* Most nonempty masks have just one cell in this row. Reuse
         * the four aligned loads to skip either empty half as well. */
        if(side==8){
            const MaskWord *r=(const MaskWord *)(m+j*8);
            if(!(r[0]|r[1]))start=4;
            if(!(r[2]|r[3]))stop=4;
        }
#else
        if(side==8&&vacant8(m+j*8))continue;
#endif
#endif
        for(int i=start;i<stop;){
            Kind k=m[j*side+i];
            if(!k){i++;continue;}
            int dx=1,dy=1;
            /* Matching partial snow faces are coplanar along their full-width
             * dimension. Their 2/16 height must never bridge an air gap. */
#ifdef CROSS_GREEDY
            /* On 8-cube patches every snow side is in the special
             * prefix already. Only horizontal snow tops reach here. */
            if(side==8||k!=SNOW_DUST||u!=1)
                while(i+dx<stop&&m[j*side+i+dx]==k)dx++;
            if(side==8||k!=SNOW_DUST||v!=1)for(;j+dy<side;dy++){
#else
            if(k!=SNOW_DUST||u!=1)
                while(i+dx<side&&m[j*side+i+dx]==k)dx++;
            if(k!=SNOW_DUST||v!=1)for(;j+dy<side;dy++){
#endif
                int q=0;
                while(q<dx&&m[(j+dy)*side+i+q]==k)q++;
                if(q!=dx)break;
            }
            for(int t=1;t<dy;t++)for(int q=0;q<dx;q++)m[(j+t)*side+i+q]=0;
#ifdef DIRECT_WORD_MESH
            if(side==8){
                unsigned raw=item[k].tex[n];
                unsigned p=(slice+(n&1))*16-(k==SNOW_DUST&&n==3?14:0);
                if(raw&&emit_words(w,c,n,p,i*16,j*16,dx*16,dy*16,raw,k))return -1;
                i+=dx;
                continue;
            }
#endif
            Face f={.n=n,.tile=item[k].tex[n],.kind=k,.w=dx*16,.h=dy*16};
            f.p[a]=(slice+(n&1))*16;
            f.p[u]=i*16;f.p[v]=j*16;
            if(k==SNOW_DUST){
                if(n==3)f.p[1]-=14;
#ifdef CROSS_GREEDY
                if(side!=8){
                    if(u==1)f.w=2;
                    if(v==1)f.h=2;
                }
#else
                if(u==1)f.w=2;
                if(v==1)f.h=2;
#endif
            }
            if(f.tile&&append(w,c,f))return -1;
            i+=dx;
        }
    }
    return 0;
}
/* Offset from a boundary cell to its actual neighbour. Adjacent world
 * columns need not be adjacent in the LRU arena. INT_MIN denotes air. */
static int neighbour(Level *w,int x,int z,int face){
    static const int dx[]={-1,1,0,0},dz[]={0,0,-1,1};
    int i=address(w,x,0,z),nx=x+dx[face],nz=z+dz[face];
    int v=within(w,nx,0,nz)?address(w,nx,0,nz):-1;
    if(v>=0)return v-i;
    w->land->cell[column_owner(w,i)].adjacent|=1u<<face;return INT_MIN;
}
#ifndef FULL_PATCH_SCAN
/* Recover the previous greedy mask in scratch space. It contains
 * exactly the full-cube faces from the old patch. Special faces are
 * regenerated in scan order, including the thin sides of snow. */
static void restore_mask(const Chunk *c,Kind *cells,unsigned planes[6]){
    for(int i=c->special;i<c->n;i++){
        const Face *f=c->faces+i;
        int n=f->n,a=n>>1,u=a==2?0:a+1,v=a==0?2:a-1;
        int b=(f->p[a]-(n&1))>>4;
        int left=f->p[u]>>4,top=f->p[v]>>4;
        int r=left+(f->w>>4),bottom=top+(f->h>>4);
        Kind *m=cells+((n*8+b)<<6);
        planes[n]|=1u<<b;
        for(int j=top;j<bottom;j++)for(int x=left;x<r;x++)m[j*8+x]=f->kind;
    }
}
#ifndef PATCH_ROWS_ONLY
/* The ordinary cube mesher depends on seven cells. In a dense patch
 * with one or two edits there are just twelve potentially changed face
 * slots per edit. Restore the old masks, then replace those slots using
 * the final world state, in both directions. The unchanged greedy pass
 * still sees every coplanar face, including ones across the edit.
 * Returns zero before modifying anything if the general scan is needed. */
static inline int hidden_model(Kind k){
    return k==ARMOR_STAND||k==PAINTING||k==HANGING_FLAG;
}
static int revise_cells(Level *w,Chunk *c,int bx,int by,int bz,Kind *cells,unsigned planes[6]){
    unsigned count=c->changes&3;
    if(!count||count>2||c->special||c->n>192||bx+8>w->w||by+8>w->h||bz+8>w->l)return 0;
    int pos[2][3];
    Kind *changed[2];
    for(unsigned i=0;i<count;i++){
        int p=c->change[i]|(((c->changes>>(2+i))&1)<<8);
        int *at=pos[i];
        at[0]=p&7;at[1]=(p>>3)&7;at[2]=p>>6;
        changed[i]=w->blocks+address(w,bx+at[0],by+at[1],bz+at[2]);
        if((path[*changed[i]]&SPECIAL)||hidden_model(*changed[i]))return 0;
    }
    restore_mask(c,cells,planes);
    unsigned altered=0;
    const int base[]={bx,by,bz},stride[]={1,w->layer,w->w},dim[]={w->w,w->h,w->l};
    for(unsigned i=0;i<count;i++){
        Kind k=*changed[i];
        for(int a=0;a<3;a++){
            int off=pos[i][a],p=base[a]+off;
            int slot=pos[i][a==2?0:a+1]+8*pos[i][a==0?2:a-1];
            for(int t=0;t<2;t++){
                int n=2*a+t,step=2*t-1,b=off+step;
                int inside=(unsigned)(p+step)<(unsigned)dim[a];
                Kind other=inside?changed[i][step*stride[a]]:AIR;
                Kind value=k&&visible(k,other)&&(n!=2||inside)&&(n!=3||other!=SNOW_DUST)?k:AIR;
                Kind *front=cells+(n*8+off)*64+slot;
                altered|=*front^value;
                *front=value;
                if(value)planes[n]|=1u<<off;
                if((unsigned)b<8){
                    Kind opposite=other&&!hidden_model(other)&&visible(other,k)?other:AIR;
                    Kind *back=cells+((n^1)*8+b)*64+slot;
                    altered|=*back^opposite;
                    *back=opposite;
                    if(opposite)planes[n^1]|=1u<<b;
                }
            }
        }
    }
    /* A queued replacement may have been undone. Every slot above
     * has been compared against its actual prior kind. */
    return altered?1:2;
}
#endif
#endif
/* Share one small implementation between new terrain and edit bursts.
 * Let the compiler specialize the sparse and dense row strides. */
static __attribute__((noinline)) int region(Level *w,Chunk *c,int bx,int by,int bz,int side,Kind *cells,int sparse){
#ifdef SECTION_COST
    int64_t stage_start=ns();
    int stage_id=c->state?SC_FULL:SC_FIRST;
    unsigned prior_count=c->n;
#endif
    if(!budget){
        for(int i=0;i<ITEMS;i++){
            /* A solid collision cube can have cutouts in its supplied
             * textures. Keep its neighbours visible through those texels. */
            int drape=i==WALL_VINE||i==PALE_HANG;
            int cutout=sunflower(i)||(i!=ISLAND_GATE&&!drape&&(item[i].flags&PLANT)!=0);
            int has_form=cutout||drape||litter(i)||item[i].count||connects[i]||mounted(i)||coffer(i)||ceramic(i)||is_vault(i);
            int special=has_form||lectern(i)||i==BEACON||i==SNOW_DUST||i==PORTAL||i==END_PORTAL||
                i==RAIL||component[i]||i==PUSHER||i==STICKY_HEAD;
            path[i]=(opaque(i)&&(!scene||!(scene->material[i]&2))?CLOSED:0)|
                (cutout?SPRITE:0)|(has_form?SHAPE:0)|(special?SPECIAL:0);
            if(cutout&&wet_plant(i))
                path[i]|=WET_PLANT;
        }
        path[BEACON]&=~CLOSED;
        path[AIR]=0;
        budget=1;
    }
    int row=sparse?16:w->w,layer=sparse?256:w->layer;
    int west=-1,east=1,north=-row,south=row;
    if(sparse){
        west=neighbour(w,bx,bz,0);east=neighbour(w,bx+side-1,bz,1);
        north=neighbour(w,bx,bz,2);south=neighbour(w,bx,bz+side-1,3);
    }
    unsigned planes[6]={0};
#ifdef CROSS_SNOW
    int skirts=1;
#endif
    memset(cells,0,6*side*side*side*sizeof *cells);
#define CELL(n,a) (cells+((n)*side+(a))*side*side)
#ifndef FULL_PATCH_SCAN
    /* Never infer that the world is unchanged from a digest. Carry
     * only rows provably disjoint from edits and dynamic block models.
     * Sparse LRU neighbours may change outside the edit queue. */
    uint32_t refresh=~0u;
#ifndef PATCH_ROWS_ONLY
    int result=side==8&&!sparse&&c->state?revise_cells(w,c,bx,by,bz,cells,planes):0;
    if(result){
        c->refresh=0;c->changes=0;c->dirty=0;
#ifdef SECTION_COST
        stage_id=SC_REVISE;
        if(result==2)sc_done(SC_UNDO,stage_start,prior_count);
#endif
        if(result==2)return 0;
        c->n=c->special=0;c->cut_planes=0;
        goto emit_faces;
    }
#endif
    if(side==8&&!sparse&&c->state&&c->refresh&&c->n<384&&
       __builtin_popcount(c->refresh)<=12){
        refresh=c->refresh;
#ifdef SECTION_COST
        stage_id=SC_ROWS;
#endif
        restore_mask(c,cells,planes);
    }
    c->refresh=0;
    if(side==8)c->changes=0;
#endif
    c->n=0;c->special=0;c->cut_planes=0;
    Kind *base=w->blocks+address(w,bx,by,bz);
    for(int y=0;y<side&&by+y<w->h;y++)for(int z=0;z<side&&bz+z<w->l;z++){
#ifndef FULL_PATCH_SCAN
        if(refresh!=~0u){
            if(!(refresh&(1u<<(4*y+(z>>1)))))continue;
            /* An old face can disappear when a cell becomes air. */
            for(int x=0;x<8;x++){
                CELL(0,x)[z*8+y]=CELL(1,x)[z*8+y]=0;
                CELL(2,y)[x*8+z]=CELL(3,y)[x*8+z]=0;
                CELL(4,z)[y*8+x]=CELL(5,z)[y*8+x]=0;
            }
        }
#endif
        Kind *r=base+y*layer+z*row;
#ifndef SCAN_EMPTY
        if(side==8&&bx+8<=w->w&&!((uintptr_t)r&3)&&vacant8(r))continue;
#endif
        for(int x=0;x<side&&bx+x<w->w;x++){
            Kind *b=r+x;
            Kind k=*b;if(!k||k==ARMOR_STAND||k==PAINTING||k==HANGING_FLAG)continue;
            /* Modeled lecterns live in the sparse store list. An imported
             * map with no metadata still has a solid fallback. */
            int l=sparse&&!x?west:-1,rgt=sparse&&x+1==side?east:1;
            int back=sparse&&!z?north:-row,fwd=sparse&&z+1==side?south:row;
            if(!(path[k]&SPECIAL))goto box;
#ifdef CROSS_SNOW
            if(k!=SNOW_DUST)skirts=0;
#endif
#ifdef CANCEL_PATCH
            /* Dynamic models can depend on data beyond the affected
             * blocks. Snow and crossed plants are fully local. */
            if(k!=SNOW_DUST&&(!(path[k]&SPRITE)||kelp_stem(k)))c->cut_planes|=1u<<30;
#endif
#ifndef FULL_PATCH_SCAN
            if(side==8)c->refresh|=1u<<(4*y+(z>>1));
#endif
            if((lectern(k)||k==BEACON)&&store_at(w,b-w->blocks,0)>=0)continue;
            if(k==SNOW_DUST){
                if(by+y+1==w->h||visible(k,b[layer])){
                    CELL(3,y)[x*side+z]=k;planes[3]|=1u<<y;
                }
                const int offsets[6]={l,rgt,0,0,back,fwd};
                for(int n=0;n<6;n++){
                    if(n==2||n==3)continue;
                    if((!n&&!bx&&!x)||(n==1&&bx+x+1==w->w)||(n==4&&!bz&&!z)||(n==5&&bz+z+1==w->l))continue;
                    if(offsets[n]!=INT_MIN&&!visible(k,b[offsets[n]]))continue;
                    if(side==8){
#ifdef DIRECT_WORD_MESH
                        unsigned p=((n<2?x:z)+(n&1))*16;
                        if(emit_words(w,c,n,p,(n<2?y:x)*16,(n<2?z:y)*16,n<2?2:16,n<2?16:2,
                                      item[k].tex[n],k))return -1;
#else
                        Face f={{x*16,y*16,z*16},n<2?2:16,n<2?16:2,n,item[k].tex[n],k};
                        f.p[n>>1]+=(n&1)*16;
                        if(append(w,c,f))return -1;
#endif
                    }else if(n<2){CELL(n,x)[z*side+y]=k;planes[n]|=1u<<x;}
                    else {CELL(n,z)[y*side+x]=k;planes[n]|=1u<<z;}
                }
                continue;
            }
            if(k==PORTAL||k==END_PORTAL){
                /* Render a flat sheet in the frame, not a crossed plant. */
                int a=k==END_PORTAL?1:(block(w,bx+x,by+y,bz+z-1)==PORTAL||
                    block(w,bx+x,by+y,bz+z+1)==PORTAL?0:2);
                for(int i=0;i<2;i++){
                    Face f={{x*16,y*16,z*16},16,16,2*a+i,item[k].tex[4],k};
                    f.p[a]+=k==PORTAL?8:12;
                    if(append(w,c,f))return -1;
                    if(scene)c->faces[c->n-1].tile=node_tile(k,k==PORTAL?4:3);
                }
                continue;
            }
            if(k==RAIL||component[k]||k==PUSHER||k==STICKY_HEAD){
                if(on_rail(k)||component[k]==SW_DUST){
                    if(track(w,c,x,y,z,bx,by,bz,k))return -1;
                    continue;
                }
                int t=component[k];
                if(t==SW_RELAY||t==SW_COMP||t==SW_NOZZLE||t==SW_WATCH||t==SW_HOPPER||
                   t==SW_PISTON||k==PUSHER||k==STICKY_HEAD){
                    if(device_mesh(w,c,x,y,z,bx,by,bz,k))return -1;
                    continue;
                }
            }
            if(path[k]&SHAPE){
                int p[3]={x,y,z};
                if(shape(w,c,p,k,bx+x,by+y,bz+z))return -1;
                /* A submerged plant occupies a water cell. Retain the
                 * crossed sprite, then merge its exposed liquid faces
                 * into the same greedy planes as neighbouring water. */
                if(!(path[k]&WET_PLANT)||!scene||!(scene->detail&1))continue;
                k=WATER;
            }
box:
#define PLANE(n,a,u,v,test) do { if(test){CELL(n,a)[(v)*side+(u)]=k;planes[n]|=1u<<(a);} }while(0)
            PLANE(0,x,y,z,bx+x==0||l==INT_MIN||visible(k,b[l]));
            PLANE(1,x,y,z,bx+x+1==w->w||rgt==INT_MIN||visible(k,b[rgt]));
            PLANE(2,y,z,x,by+y>0&&visible(k,b[-layer]));
            PLANE(3,y,z,x,by+y+1==w->h||(b[layer]!=SNOW_DUST&&visible(k,b[layer])));
            PLANE(4,z,x,y,bz+z==0||back==INT_MIN||visible(k,b[back]));
            PLANE(5,z,x,y,bz+z+1==w->l||fwd==INT_MIN||visible(k,b[fwd]));
#undef PLANE
        }
    }
#if !defined(FULL_PATCH_SCAN) && !defined(PATCH_ROWS_ONLY)
emit_faces:
#endif
#ifdef SECTION_COST
    sc_done(stage_id,stage_start,prior_count);stage_start=ns();
#endif
    c->special=c->n;
#ifdef CROSS_SNOW
    /* The special prefix contains only two-sixteenths-high snow sides
     * in ascending Y order. Leave ordinary planes and mixed models alone. */
    if(side==8&&skirts&&c->special)c->cut_planes|=1u<<27;
#endif
    for(int n=0;n<6;n++){
        unsigned bits=planes[n];
        while(bits){
            unsigned b=__builtin_ctz(bits);bits&=bits-1;
            if(greedy(w,c,n,b,CELL(n,b),side))return -1;
        }
    }
#ifdef SECTION_COST
    sc_done(SC_GREEDY,stage_start,c->n-c->special);
#endif
    c->dirty=0;c->state=1;
    if(side!=8)c->last=w->age;
    return 0;
}
#undef CELL
#if defined(CANCEL_PATCH) && defined(SLICE_PATCH)
/* One ordinary placement can change the facing slots on six pairs
 * of cells. The greedy algorithm never joins two directional slices,
 * so only slices containing changed slots need reconstruction. */
typedef struct {uint16_t at;Kind value;} Replacement;
typedef struct {
#ifdef CROWD_FLAKES
    uint32_t snow_rows;
    unsigned removed;
#endif
    Replacement slot[8*12];
    uint8_t changed[48];
#ifdef CROWD_SPLICE
    uint8_t tail[48];
#endif
    unsigned count;
} SliceWork;
static inline void replace_slot(SliceWork *d,int n,int slice,int slot,Kind old,Kind now){
    if(old==now)return;
    unsigned plane=n*8+slice;
#ifdef CROWD_SPLICE
    /* 1..96 index the pending cells. Each token stores a 6-bit
     * position and the next index. Never reorder adjacent edits. */
    unsigned index=d->count+1;
    if(!d->changed[plane])d->changed[plane]=index;
    else d->slot[d->tail[plane]-1].at|=index<<6;
    d->tail[plane]=index;
    d->slot[d->count++]=(Replacement){slot,now};
#else
    if(!d->changed[plane]){
        d->changed[plane]=1;
        memset(mask+64*plane,0,64*sizeof(Kind));
    }
    d->slot[d->count++]=(Replacement){64*plane+slot,now};
#endif
}
static inline Kind box_slot(Kind k,Kind other,int n,int valid){
#ifdef CROWD_FLAKES
    if(k==SNOW_DUST)return n==3&&visible(k,other)?k:AIR;
#endif
    return k&&visible(k,other)&&(n!=2||valid)&&(n!=3||other!=SNOW_DUST)?k:AIR;
}
/* The old and new kind on BOTH sides matter. Two neighbouring edits
 * can otherwise leave a spurious internal face. The log also contains
 * edits just outside this patch which affect its border. */
static int collect_slices(const Level *w,SliceWork *d,int bx,int by,int bz,
                          unsigned count,const unsigned *pos,const Kind *before){
    const int stride[]={1,w->layer,w->w},dim[]={w->w,w->h,w->l};
    for(unsigned i=0;i<count;i++){
        unsigned p=pos[i];
        int at[]={p&255,(p>>8)&255,p>>16};
        int here=address(w,at[0],at[1],at[2]);
        Kind old=before[i],now=w->blocks[here];
        if(now==old)continue;
        if((path[old]|path[now])&WET_PLANT)return 0;
        int off[]={at[0]-bx,at[1]-by,at[2]-bz};
#ifdef CROWD_FLAKES
        if(old==SNOW_DUST){
            d->removed=1;
            if((unsigned)(off[0]|off[1]|off[2])<8)
                d->snow_rows|=1u<<(4*off[1]+(off[2]>>1));
        }
#endif
        for(int a=0;a<3;a++){
            int u=off[a==2?0:a+1],v=off[a==0?2:a-1],b=off[a];
            if((unsigned)(u|v)>=8)continue;
            int slot=u+8*v;
            for(int t=0;t<2;t++){
                int n=2*a+t,step=2*t-1,next=b+step;
                if((unsigned)b>=8&&(unsigned)next>=8)continue;
                int valid=(unsigned)(at[a]+step)<(unsigned)dim[a];
                int there=here+step*stride[a];
                Kind other=valid?w->blocks[there]:AIR,prior=other;
                if(valid&&count>1){
                    unsigned adjacent=p+((unsigned)step<<(8*a));
                    for(unsigned j=0;j<count;j++)if(pos[j]==adjacent){prior=before[j];break;}
                }
                if((unsigned)b<8)
                    replace_slot(d,n,b,slot,box_slot(old,prior,n,valid),box_slot(now,other,n,valid));
                if((unsigned)next>=8)continue;
                if(other==SNOW_DUST){
                    /* A snow top participates in ordinary greedy merging.
                     * A changed thin side needs the original special order. */
                    if(n==3)continue;
                    if(n!=2){
#ifdef CROWD_FLAKES
                        if(visible(other,old)!=visible(other,now)){
                            int z=a==2?next:off[2];
                            d->snow_rows|=1u<<(4*off[1]+(z>>1));
                        }
#else
                        if(visible(other,old)!=visible(other,now))return 0;
#endif
                        continue;
                    }
                }else if((path[other]|path[prior])&WET_PLANT){
                    if(visible(WATER,old)!=visible(WATER,now))return 0;
                    continue;
                }else if((path[other]&SPECIAL)||other==ARMOR_STAND||
                         other==PAINTING||other==HANGING_FLAG)continue;
                replace_slot(d,n^1,next,slot,box_slot(prior,old,n^1,1),box_slot(other,now,n^1,1));
            }
        }
    }
    return 1;
}
#ifdef CROWD_FLAKES
/* Snow sides are the only prefix records that a logged cube edit can
 * change. They are in y,z,x,normal order and span only their own cell.
 * Replace complete touched pairs of z rows and retain their neighbours
 * byte for byte. Leave mixed special prefixes to the general builder. */
static int patch_flakes(Level *w,Chunk *c,int bx,int by,int bz,uint32_t *rows,uint32_t dirty){
    if(bx+8>w->w||by+8>w->h||bz+8>w->l||c->special>sizeof keep/sizeof *keep)return 0;
#ifdef CROSS_SNOW
    if(c->special?!(c->cut_planes&(1u<<27)):(*rows&~dirty))return 0;
#endif
    Chunk draft={.faces=keep,.cap=sizeof keep/sizeof *keep};
    unsigned previous=0,cuts=0;
    uint32_t next=*rows&~dirty;
    const int step[]={-1,1,0,0,-w->w,w->w};
    for(;;){
        unsigned pair=dirty?(unsigned)__builtin_ctz(dirty):32;
        unsigned start=previous,clean=0;
        while(previous<c->special){
            const Face *f=c->faces+previous;
            if(f->kind!=SNOW_DUST)return 0;
            unsigned key=4u*(f->p[1]>>4)+(((f->p[2]>>4)-(f->n==5))>>1);
            if(key>pair)break;
            if(key<pair){
                unsigned a=f->n>>1;
                cuts|=1u<<(9*a+(f->p[a]>>4));clean++;
            }
            previous++;
        }
        if(clean){
            if(draft.n+clean>draft.cap)return 0;
            memcpy(keep+draft.n,c->faces+start,clean*sizeof *keep);
            draft.n+=clean;
        }
        if(!dirty)break;
        dirty&=dirty-1;
        int y=pair>>2,first=(pair&3)*2;
        for(int z=first;z<first+2;z++){
            const Kind *r=w->blocks+address(w,bx,by+y,bz+z);
            for(int x=0;x<8;x++){
                Kind k=r[x];
                if(!(path[k]&SPECIAL))continue;
                if(k!=SNOW_DUST)return 0;
                next|=1u<<pair;
                for(int n=0;n<6;n++){
                    if(n==2||n==3)continue;
                    if((!n&&bx+x==0)||(n==1&&bx+x+1==w->w)||
                       (n==4&&bz+z==0)||(n==5&&bz+z+1==w->l))continue;
                    if(!visible(k,r[x+step[n]]))continue;
                    if(draft.n==draft.cap)return 0;
                    Face f={{x*16,y*16,z*16},n<2?2:16,n<2?16:2,n,item[k].tex[n],k};
                    f.p[n>>1]+=(n&1)*16;
                    if(append(w,&draft,f))return -1;
                }
            }
        }
    }
    /* During preparation the prefix was private. All fallback paths
     * above leave the old mesh and the ordinary scratch masks intact. */
    unsigned count=c->n-c->special;
    /* Do not grow the allocation for an intermediate layout. */
    if(count+draft.n>c->cap)return 0;
    if(count&&c->special!=draft.n)
        memmove(c->faces+draft.n,c->faces+c->special,count*sizeof *keep);
    if(draft.n)memcpy(c->faces,keep,draft.n*sizeof *keep);
    c->special=draft.n;c->n=count+draft.n;
    cuts|=draft.cut_planes;
#ifdef CROSS_SNOW
    if(draft.n)cuts|=1u<<27;
#endif
    for(unsigned i=c->special;i<c->n;i++){
        const Face *f=c->faces+i;
        unsigned a=f->n>>1;
        cuts|=1u<<(9*a+(f->p[a]>>4));
    }
    c->cut_planes=cuts;
    *rows=next;
    return 1;
}
#endif
static int copy_run(Level *w,Chunk *c,const Face *from,unsigned n){
    while(c->n+n>c->cap)if(grow_faces(w,c))return -1;
    memcpy(c->faces+c->n,from,n*sizeof *from);c->n+=n;
    return 0;
}
#ifdef CROWD_SPLICE
/* A single removal cannot alter an earlier rectangle when the old
 * cell was itself a singleton. Later rectangles see an already consumed
 * cell either way. Adding a cell is equally local when it cannot connect
 * to a surviving rectangle of the same kind. Check all four edges. */
static inline int singleton(const Face *old,unsigned length,unsigned n,const Replacement *r,
        unsigned *where,unsigned *drop){
    int a=n>>1,u=a==2?0:a+1,v=a==0?2:a-1;
    unsigned slot=r->at&63;
    int tx=slot&7,ty=slot>>3;
    unsigned count=0,remove=0;
    if(r->value==SNOW_DUST&&n!=3)return 0;
    for(unsigned i=0;i<length;i++){
        const Face *f=old+i;
        int x=f->p[u]>>4,y=f->p[v]>>4;
        int dx=tx-x,dy=ty-y,w=f->w>>4,h=f->h>>4;
        int inside_x=(unsigned)dx<(unsigned)w,inside_y=(unsigned)dy<(unsigned)h;
        if(inside_x&&inside_y){
            if(w!=1||h!=1)return 0;
            remove=1;
            continue;
        }
        if(f->kind==r->value&&((inside_x&&(dy==-1||dy==h))||(inside_y&&(dx==-1||dx==w))))
            return 0;
        count+=(unsigned)(y*8+x)<slot;
    }
    *where=count;*drop=remove;
    return 1;
}
/* If the output cursor still equals the old position, no preceding
 * rewrite could have touched this run. Conventional realloc preserves
 * the entire prior allocation, including the yet-unread suffix. */
static inline int keep_span(Level *w,Chunk *c,unsigned prefix,unsigned passed,unsigned run){
    if(c->n!=prefix+passed)return copy_run(w,c,keep+passed,run);
    c->n+=run;
    return 0;
}
static inline unsigned face_bit(const Face *f){
    unsigned a=f->n>>1;
#ifdef CROSS_PLANE
    return face_plane(f->n,f->p[a]);
#else
    unsigned v=(unsigned)f->p[a];
    return (v>>4)<=8?1u<<(9*a+(v>>4)):0x80000000u;
#endif
}
static inline int add_single(Level *w,Chunk *c,unsigned plane,const Replacement *r){
    unsigned n=plane>>3;
    Kind k=r->value;
    if(!k)return 0;
    unsigned tile=item[k].tex[n];
    if(!tile)return 0;
    unsigned p=((plane&7)+(n&1))*16-(k==SNOW_DUST&&n==3?14:0);
    unsigned u=(r->at&7)*16,v=((r->at>>3)&7)*16;
#ifdef DIRECT_WORD_MESH
    return emit_words(w,c,n,p,u,v,16,16,tile,k);
#else
    unsigned a=n>>1;
    Face f={.n=n,.w=16,.h=16,.tile=tile,.kind=k};
    f.p[a]=p;f.p[a==2?0:a+1]=u;f.p[a==0?2:a-1]=v;
    return append(w,c,f);
#endif
}
#endif
static int patch_slices(Level *w,unsigned id,Chunk *c,int bx,int by,int bz){
    const Kind *before;
    const unsigned *pos;
    uint32_t rows;
    if(c->n-c->special>(int)(sizeof keep/sizeof *keep))return 0;
    unsigned count=patch_log(w,id,c,&rows,&pos,&before);
    if(!count)return 0;
#ifdef SECTION_COST
    int64_t start=ns();
#endif
    SliceWork d;
    memset(d.changed,0,sizeof d.changed);d.count=0;
#ifdef CROWD_FLAKES
    d.snow_rows=d.removed=0;
#endif
    if(!collect_slices(w,&d,bx,by,bz,count,pos,before))return 0;
#ifdef CROWD_FLAKES
    if(d.snow_rows){
        int result=patch_flakes(w,c,bx,by,bz,&rows,d.snow_rows);
        if(result<=0)return result;
    }
#endif
    c->refresh=rows;c->changes=0;c->dirty=0;
    if(!d.count){
#ifdef CROWD_FLAKES
        /* These cases previously went through region(), which also
         * marks a touched but unchanged border section as rebuilt. */
        if(d.removed||d.snow_rows)return 1;
#endif
#ifdef SECTION_COST
        sc_done(SC_UNDO,start,c->n);
#endif
        return 2; /* Final mesh is byte-identical despite the edit. */
    }
#ifdef CROWD_SPLICE
    unsigned prefix=c->special,first=0;
    while(!d.changed[first])first++;
    uint8_t length[48]={0};
    /* Keep the entire ordered suffix in one contiguous copy. The short
     * length table locates each old slice even if an earlier edit grows
     * or shrinks the output. The prefix is already in its final position. */
    for(unsigned i=c->special;i<c->n;i++){
        const Face *f=c->faces+i;
        unsigned n=f->n,a=n>>1,p=f->p[a],plane=8*n+((p-(n&1))>>4);
        if(plane<first)prefix++;else length[plane]++;
    }
    unsigned saved=c->n-prefix;
    if(saved)memcpy(keep,c->faces+prefix,saved*sizeof *keep);
#ifdef SECTION_COST
    sc_done(SC_REVISE,start,c->n);start=ns();
    unsigned copied=0;
#endif
    /* An old cut can only disappear on a changed plane. The old mask
     * already includes every surviving special and ordinary record. */
    unsigned missing=0;
    c->n=prefix;
    unsigned passed=0,run=0;
    for(unsigned plane=first;plane<48;plane++){
        unsigned len=length[plane],head=d.changed[plane];
        if(!head){run+=len;continue;}
        const Face *old=keep+passed+run;
        const Replacement *slot=d.slot+head-1;
        unsigned n=plane>>3,where,drop;
        if(!(slot->at>>6)&&singleton(old,len,n,slot,&where,&drop)){
            /* Unchanged records on both sides coalesce with adjacent
             * clean runs. Only the singleton itself requires a new face. */
            run+=where;
            if(run&&keep_span(w,c,prefix,passed,run))return -1;
#ifdef SECTION_COST
            copied+=run;
#endif
            passed+=run+drop;
            run=len-where-drop;
            unsigned prior=c->n;
            if(add_single(w,c,plane,slot))return -1;
            if(drop&&(n==3||(len==1&&c->n==prior)))missing|=face_bit(old+where);
            continue;
        }
        if(run&&keep_span(w,c,prefix,passed,run))return -1;
#ifdef SECTION_COST
        copied+=run;
#endif
        passed+=run+len;run=0;
        /* Only complex planes need a raster mask. Reuse the same 128
         * bytes and replay replacements in their original order. */
        memset(mask,0,64*sizeof *mask);
        int a=n>>1,u=a==2?0:a+1,v=a==0?2:a-1;
        for(unsigned i=0;i<len;i++){
            const Face *f=old+i;
            int x=f->p[u]>>4,y=f->p[v]>>4;
            int right=x+(f->w>>4),bottom=y+(f->h>>4);
            for(int j=y;j<bottom;j++)for(int k=x;k<right;k++)mask[j*8+k]=f->kind;
        }
        do{
            unsigned token=d.slot[head-1].at;
            mask[token&63]=d.slot[head-1].value;
            head=token>>6;
        }while(head);
        unsigned prior=c->n;
        if(greedy(w,c,n,plane&7,mask,8))return -1;
        if(len){
            if(n==3){
                /* Snow and solid tops in the same slice differ by 14/16. */
                unsigned lost=0;
                for(unsigned i=0;i<len;i++)lost|=face_bit(old+i);
                for(unsigned i=prior;i<c->n;i++)lost&=~face_bit(c->faces+i);
                missing|=lost;
            }else if(c->n==prior)missing|=face_bit(old);
        }
    }
    if(run&&keep_span(w,c,prefix,passed,run))return -1;
    /* A removed plane can still have an opposite normal or a special
     * on the same cut. Drop a bit only after checking every survivor. */
    if(missing){
        for(unsigned i=0;i<c->n&&missing;i++){
            const Face *f=c->faces+i;
            if(f->n<6)missing&=~face_bit(f);
        }
        c->cut_planes&=~missing;
    }
#ifdef SECTION_COST
    sc_done(SC_GREEDY,start,c->n-prefix-copied-run);
#endif
#else
    /* Copy clean runs in scan order. Save only the suffix after the
     * first dirty slice. Crossing plants and unchanged snow sides
     * remain in place at the front, even when the face buffer grows. */
    unsigned cuts=0,prefix=c->special,saved=0;
#ifdef CROSS_SNOW
    cuts=c->cut_planes&(1u<<27); /* Special prefix is untouched here. */
#endif
    unsigned first=0;
    while(!d.changed[first])first++;
    uint8_t length[48]={0};
    for(unsigned i=0;i<c->special;i++){
        const Face *f=c->faces+i;
#ifdef CROSS_PLANE
        if(f->n<6)cuts|=face_plane(f->n,f->p[f->n>>1]);
#else
        if(f->n<6){unsigned a=f->n>>1;cuts|=1u<<(9*a+(f->p[a]>>4));}
#endif
    }
    for(unsigned i=c->special;i<c->n;i++){
        const Face *f=c->faces+i;
        int n=f->n,a=n>>1,p=f->p[a];
        unsigned plane=n*8+((p-(n&1))>>4);
        if(!d.changed[plane]){
            cuts|=1u<<(9*a+(p>>4));
            if(plane<first)prefix++;
            else {
#ifdef DIRECT_WORD_MESH
                *(WordMesh *)(keep+saved++)=*(const WordMesh *)f;
#else
                keep[saved++]=*f;
#endif
                length[plane]++;
            }
            continue;
        }
        int u=a==2?0:a+1,v=a==0?2:a-1;
        int x=f->p[u]>>4,y=f->p[v]>>4;
        int right=x+(f->w>>4),bottom=y+(f->h>>4);
        Kind *cells=mask+64*plane;
        for(int j=y;j<bottom;j++)for(int k=x;k<right;k++)cells[j*8+k]=f->kind;
    }
    for(unsigned i=0;i<d.count;i++)mask[d.slot[i].at]=d.slot[i].value;
#ifdef SECTION_COST
    sc_done(SC_REVISE,start,c->n);start=ns();
#endif
    c->cut_planes=cuts;c->n=prefix;
    unsigned passed=0,run=0;
    for(unsigned plane=first;plane<48;plane++){
        if(!d.changed[plane]){run+=length[plane];continue;}
        if(run){
            if(copy_run(w,c,keep+passed,run))return -1;
            passed+=run;run=0;
        }
        if(greedy(w,c,plane>>3,plane&7,mask+64*plane,8))return -1;
    }
    if(run&&copy_run(w,c,keep+passed,run))return -1;
#ifdef SECTION_COST
    sc_done(SC_GREEDY,start,c->n-prefix-saved);
#endif
#endif
    return 1;
}
#endif
/* A visible 8^3 section has exactly the same set of neighbours on a
 * cold load as it has after editing. Build only that section with the
 * edit mesher. It preserves the six-direction order, 1/16 positions,
 * snow sides, cutouts and per-section UV origins. Other sections stay
 * unallocated until they enter the selection sphere. */
int first_patch(Level *w,Chunk *group,int x,int y,int z){
    if(!group->patches){
        group->patches=calloc(8,sizeof(Chunk));
        if(!group->patches)return -1;
        group->state=2;
    }
    unsigned id=(x&1)|((y&1)<<1)|((z&1)<<2);
    Chunk *c=group->patches+id;
    if(c->state)return 0;
#ifdef CROSS_EMPTY
    /* The common all-air section has no faces or dynamic rows.
     * Streamed columns still need their neighbour registration. */
    if(budget&&!w->land){
        Kind *r=w->blocks+address(w,x*8,y*8,z*8);
        if(!((uintptr_t)r&3)){
            for(int j=0;j<8;j++){
                for(int t=0;t<8;t++)if(!vacant8(r+t*w->w))goto occupied;
                if(j!=7)r+=w->layer;
            }
            c->n=c->special=0;c->cut_planes=c->refresh=0;
            c->changes=0;c->dirty=0;c->state=1;
            return 1;
        }
    }
occupied:;
#endif
#ifdef DRAFT_PATCH
    if(!c->faces&&!c->cap)c->faces=keep;
#endif
    int failed=w->land?region(w,c,x*8,y*8,z*8,8,mask,1):
                       region(w,c,x*8,y*8,z*8,8,mask,0);
#ifdef DRAFT_PATCH
    if(c->faces==keep){
        /* Publish exactly one allocation, with the original capacity.
         * Empty sections retain no allocation or scratch pointer. */
        c->faces=c->cap&&!failed?malloc(c->cap*sizeof(Face)):NULL;
        if(c->faces)memcpy(c->faces,keep,c->n*sizeof(Face));
        else if(c->cap||failed){
            w->allocated-=c->cap*sizeof(Face);
            *c=(Chunk){0};return -1;
        }
    }
#endif
    if(failed)return -1;
    unsigned n=(unsigned)group->n+c->n;
    group->n=n>65535?65535:n;
    return 1;
}
#ifdef REFERENCE_PATCHES
int rebuild(Level *w,int idx,int cx,int cy,int cz){
    Chunk *c=w->chunks+idx;release_chunk(w,c);
    return w->land?region(w,c,cx*CW,cy*CW,cz*CW,CW,mask,1):
        region(w,c,cx*CW,cy*CW,cz*CW,CW,mask,0);
}
#endif
/* The immutable 16^3 mesh defines the same affine patches as before.
 * After the first edit only its affected 8^3 patches need new faces.
 * Reuse allocations. At a shared edge, touch() queued both neighbours. */
int update_patches(Level *w,int ix,int x,int y,int z){
    Chunk *c=w->chunks+ix;
#ifdef REFERENCE_PATCHES
    if(build_patches(w,c))return -1;
#endif
    if(!c->patches){
        c->patches=calloc(8,sizeof(Chunk));if(!c->patches)return -1;
    }
    if(c->faces){
        w->allocated-=c->cap*sizeof(Face);free(c->faces);c->faces=NULL;c->cap=0;
    }
    unsigned bits=c->dirty;c->patched=bits;
#ifdef REUSE_FACES
    c->identical=0;
#endif
    while(bits){
        int j=__builtin_ctz(bits);bits&=bits-1;
        int bx=x*16+(j&1)*8,by=y*16+(j&2)*4,bz=z*16+(j&4)*2;
        if(bx>=w->w||by>=w->h||bz>=w->l)continue;
#ifdef CANCEL_PATCH
        if(unchanged_patch(w,(unsigned)ix*8+j,c->patches+j)){
#ifdef REUSE_FACES
            c->identical|=1u<<j;
#endif
#ifdef SECTION_COST
            sc[SC_CANCEL].count++;sc[SC_CANCEL].units+=c->patches[j].n;
#endif
            continue;
        }
#ifdef SLICE_PATCH
        int changed=patch_slices(w,(unsigned)ix*8+j,c->patches+j,bx,by,bz);
        if(changed<0)return -1;
#ifdef REUSE_FACES
        if(changed==2)c->identical|=1u<<j;
#endif
        if(changed)continue;
#endif
#endif
        if(w->land?region(w,c->patches+j,bx,by,bz,8,mask,1):
           region(w,c->patches+j,bx,by,bz,8,mask,0))return -1;
    }
    unsigned count=0;
    for(int j=0;j<8;j++)count+=c->patches[j].n;
    c->n=count>65535?65535:count;c->special=0;c->state=2;c->last=w->age;c->dirty=0;
    return 0;
}
void remesh(Level *w){
    ++w->age;
    /* Drop old geometry outside the view. Bound work per frame. */
    if(w->allocated<3*1024*1024)return;
    int j=(w->age&7u)*512;
    for(int i=j;i<j+512&&i<w->chunks_n;i++){
        Chunk *c=w->chunks+i;
        if((c->cap||c->patches)&&!c->dirty&&w->age-c->last>120){
            release_chunk(w,c);
        }
    }
}

void release_chunk(Level *w,Chunk *c){
    if(c->patches){
        for(int i=0;i<8;i++)release_chunk(w,c->patches+i);
        free(c->patches);
    }
    w->allocated-=c->cap*sizeof(Face);
    free(c->faces);*c=(Chunk){0};
}

#ifdef REFERENCE_PATCHES
/* Keep affine texel phase exactly consistent at a legacy 8-cell boundary.
 * A 16-cell surface is the source of truth. Slicing its covered cells here
 * costs nothing per frame and keeps depth, UV endpoints and fog identical
 * when a surface straddles a distance or cell boundary.
 *
 * Each cuboid child is a visibility/UV patch. Empty regions allocate no
 * vertex data. All coordinates remain multiples of 1/16 world units. */
static Kind plane[6][16][256] __attribute__((aligned(32)));
static uint16_t tile_order[4096];
static int append_local(Level *w,Chunk *child,Face f,int x,int y,int z){
    f.p[0]-=(x&8)*16;f.p[1]-=(y&8)*16;f.p[2]-=(z&8)*16;
    return append(w,child+((x>>3)|((y>>3)<<1)|((z>>3)<<2)),f);
}
int build_patches(Level *w,Chunk *c){
    if(c->patches||!c->n)return 0;
    Chunk *kids=calloc(8,sizeof *kids);
    if(!kids)return -1;
    uint16_t used[6]={0};
    memset(tile_order,0,sizeof tile_order);
    /* Patches of arbitrary node-box shapes are not axis-aligned full cubes.
     * Link the original definition once per cell to retain its face order. */
    for(int i=0;i<c->special;i++){
        Face f=c->faces[i];
        int p[3]={f.p[0],f.p[1],f.p[2]};
        if(f.n<6&&(f.n&1))p[f.n>>1]--;
        int cell=(p[1]>>4)*256+(p[2]>>4)*16+(p[0]>>4);
        if((unsigned)cell>=4096)goto bad;
        if(!tile_order[cell])tile_order[cell]=i+1;
    }
    for(int i=c->special;i<c->n;i++){
        Face f=c->faces[i];
        int n=f.n,a=n>>1,u=(a+1)%3,v=(a+2)%3;
        int k=(f.p[a]-(n&1))>>4;
        if((unsigned)k>=16)goto bad;
        Kind *m=plane[n][k];
        if(!(used[n]&(1<<k))){memset(m,0,256*sizeof *m);used[n]|=1<<k;}
        int endx=(f.p[u]+f.w+15)>>4,endy=(f.p[v]+f.h+15)>>4;
        for(int y=f.p[v]>>4;y<endy;y++)for(int x=f.p[u]>>4;x<endx;x++){
            m[y*16+x]=f.kind;
            if(f.kind==SNOW_DUST&&a!=1){
                int ix=a==0?(x*256+y*16+k):(y*256+k*16+x);
                tile_order[ix]=0xffff;
            }
        }
    }
    if(c->special||used[0]||used[1]||used[4]||used[5])for(int i=0;i<4096;i++){
        int first=tile_order[i];
        if(!first)continue;
        int x=i&15,y=i>>8,z=(i>>4)&15;
        if(first==0xffff){
            for(int n=0;n<6;n++){
                int axis=n>>1;if(axis==1)continue;
                int k=axis?z:x,cell=axis?y*16+x:z*16+y;
                if(!(used[n]&(1<<k))||plane[n][k][cell]!=SNOW_DUST)continue;
                plane[n][k][cell]=0;
                Face f={{x*16,y*16,z*16},axis?16:2,axis?2:16,n,item[SNOW_DUST].tex[n],SNOW_DUST};
                f.p[axis]+=(n&1)*16;
                if(append_local(w,kids,f,x,y,z))goto bad;
            }
        }else{
            for(int j=first-1;j<c->special;j++){
                Face f=c->faces[j];
                int p[3]={f.p[0],f.p[1],f.p[2]};
                if(f.n<6&&(f.n&1))p[f.n>>1]--;
                if(p[0]>>4!=x||p[1]>>4!=y||p[2]>>4!=z)break;
                f.tile|=0x8000; /* orientation and connection masks survive patch splitting */
                if(append_local(w,kids,f,x,y,z))goto bad;
            }
        }
    }
    for(int i=0;i<8;i++)kids[i].special=kids[i].n;
    for(int n=0;n<6;n++){
        int a=n>>1,u=(a+1)%3,v=(a+2)%3;
        unsigned bits=used[n];
        while(bits){
            int slice=__builtin_ctz(bits);bits&=bits-1;
            Kind *m=plane[n][slice];
            for(int j=0;j<16;j++)for(int i=0;i<16;){
                Kind k=m[j*16+i];if(!k){i++;continue;}
                int dx=1,dy=1;
                while((i&7)+dx<8&&m[j*16+i+dx]==k)dx++;
                for(;(j&7)+dy<8;dy++){
                    int l=0;while(l<dx&&m[(j+dy)*16+i+l]==k)l++;
                    if(l<dx)break;
                }
                for(int t=1;t<dy;t++)for(int q=0;q<dx;q++)m[(j+t)*16+i+q]=0;
    #ifdef DIRECT_WORD_MESH
            if(side==8){
                unsigned raw=item[k].tex[n];
                unsigned p=(slice+(n&1))*16-(k==SNOW_DUST&&n==3?14:0);
                if(raw&&emit_words(w,c,n,p,i*16,j*16,dx*16,dy*16,raw,k))return -1;
                i+=dx;
                continue;
            }
#endif
            Face f={.n=n,.tile=item[k].tex[n],.kind=k,.w=dx*16,.h=dy*16};
                int p[3];p[a]=slice;p[u]=i;p[v]=j;
                f.p[a]=(slice+(n&1))*16;f.p[u]=i*16;f.p[v]=j*16;
                if(n==3&&k==SNOW_DUST)f.p[1]-=14;
                if(append_local(w,kids,f,p[0],p[1],p[2]))goto bad;
                i+=dx;
            }
        }
    }
    c->patches=kids;return 0;
bad:
    for(int i=0;i<8;i++)release_chunk(w,kids+i);
    free(kids);return -1;
}
#endif
