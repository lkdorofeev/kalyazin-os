/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Underground geology for the new terrain version only. All heights in
 * this file are absolute. A vertical slab and an entire column must agree,
 * even when made in a different order or across a negative chunk seam. */
#ifndef MCL_UNDERGROUND_H
#define MCL_UNDERGROUND_H
#include <stdlib.h>

enum { UNDER_NONE, UNDER_DARK, UNDER_DRIPSTONE, UNDER_LUSH, UNDER_ICE, UNDER_SULFUR };
enum {
    UG_AMETHYST=4, UG_CLUSTER=5, UG_CALCITE=8, UG_BASALT=185, UG_SMOOTH=187,
    UG_YELLOW=518, UG_BLUE_ICE=673, UG_PACKED_ICE=820, UG_DEEP=880, UG_TUFF=914,
    UG_DRIP=1028, UG_UP_BASE=1029, UG_DOWN_BASE=1034, UG_FERN=1274,
    UG_AZALEA=1403, UG_VINE=1404, UG_BERRY=1405, UG_ROOTS=1413,
    UG_ROOT_SOIL=1416, UG_SPORE=1417, UG_MAGMA=1679,
    UG_CATALYST=2333, UG_SCULK=2335, UG_VEIN=2336
};

/* Four stacked networks. Cells line up with groups of four chunks, but
 * each hall has its own location, height, extent and mineral association.
 * A shared pass on either side of a cell edge controls route continuity.
 * Only one hall plan is needed in memory, irrespective of world height. */
typedef struct {
    int slope,bow,run,rise,width,roof,mouth,alcove,size;
} UnderLink;
typedef struct {
    int x,z,y,rx,rz,height,spur_x,spur_z,spur_r;
    unsigned rock,key;
    UnderLink leg[4];
} UnderHall;
typedef struct {
    int floor,roof,route,mouth;
    unsigned noise;
} UnderCut;

static unsigned under_hash(unsigned seed,int x,int z){
    return dice(seed ^ ((uint32_t)x*0x5e31da4bu) ^ ((uint32_t)z*0x93c467e3u));
}
static unsigned under_seed(unsigned seed,int x,int z,int layer){
    return under_hash(seed+0x12976d3bu+(unsigned)layer*0x327dc5a9u,x,z);
}
static int under_floor(unsigned key,int layer,int sea){
    return layer==4?sea+10:27*layer-50+(int)(key>>29);
}
static inline int under_min(int x,int y){return x<y?x:y;}
static inline int under_max(int x,int y){return x>y?x:y;}

/* Across each east-west boundary one ramp joins consecutive levels or
 * opens toward the surface. North-south routes always continue at grade.
 * Rule numbers describe the western endpoint first, independent of which
 * column computes them. A 16-chunk region has no edge random state. */
static unsigned under_rule(unsigned seed,int left,int z){
    return under_hash(seed^0x85c709b1u,left,z)>>29;
}
static int under_hall(UnderHall *h,unsigned seed,int gx,int gz,int layer,int sea){
    unsigned west=under_rule(seed,gx-1,gz);
    if(layer==4&&west<6)return 0;
    unsigned east=under_rule(seed,gx,gz);
    unsigned k=under_seed(seed,gx,gz,layer);
    h->x=24+(k&15);
    h->z=24+((k>>4)&15);
    h->y=under_floor(k,layer,sea);
    h->rx=9+((k>>8)&7);
    h->rz=9+((k>>11)&7);
    h->height=8+((k>>14)&7);
    h->key=k;
    int long_x=k&(1u<<23);
    h->spur_x=(h->rx*(long_x?7:3)/8+((k>>24)&1))*((k>>21)&1?1:-1);
    h->spur_z=(h->rz*(long_x?3:7)/8+((k>>25)&1))*((k>>22)&1?1:-1);
    h->spur_r=5+((k>>26)&3);
    unsigned biome=(k>>17)&15;
    if(!layer)h->rock=biome<8?UNDER_DARK:biome<14?UNDER_SULFUR:UNDER_DRIPSTONE;
    else if(layer==1)h->rock=biome<4?UNDER_DARK:biome<8?UNDER_SULFUR:biome<12?UNDER_DRIPSTONE:biome<14?UNDER_LUSH:UNDER_ICE;
    else h->rock=biome<6?UNDER_LUSH:biome<11?UNDER_DRIPSTONE:UNDER_ICE;
    for(int i=0;i<4;i++){
        UnderLink *l=h->leg+i;
        int dir=i&1?1:-1;
        int target=layer,axis=i>>1;
        int nx=gx+(axis?0:dir),nz=gz+(axis?dir:0);
        l->width=0;
        if(layer==4&&i)continue;
        if(!axis){
            unsigned rule=i?east:west;
            int low=rule<3?(int)rule:rule<6?(int)rule-3:3;
            if(layer==low||layer==low+1){
                int left=rule<3?low+1:low;
                int here=i?left:2*low+1-left;
                if(layer!=here)continue;
                target=2*low+1-here;
            }
        }
        unsigned n=under_seed(seed,nx,nz,target);
        unsigned seam=dice((n^k)+(axis?0x5ce123u:0x389a7u));
        int at=axis?h->z:h->x,side=axis?h->x:h->z;
        int len=dir>0?64-at:at;
        int exit=24+(seam&15);
        int end=(under_floor(n,target,sea)+h->y)>>1;
        int climb=end-h->y;
        /* Initial flat at the center and exact endpoint. Even the longest
         * ramp climbs at most one block per step. Q12 slopes are computed
         * once per link, with no division in any column-filling loop. */
        static const uint16_t inv[41]={
            0,4096,2048,1365,1024,819,683,585,512,455,410,372,341,315,293,
            273,256,241,228,216,205,195,186,178,171,164,158,152,146,141,137,
            132,128,124,120,117,114,111,108,105,102};
        l->width=1+((seam>>7)&1);
        l->roof=4+((seam>>8)&1);
        l->mouth=target==4||layer==4;
        l->alcove=len-8-(int)((seam>>10)&7);
        l->size=l->mouth?0:2+(int)((seam>>13)&7);
        l->slope=(exit-side)*inv[len];
        int bend=(int)((seam>>4)&7)-3;
        int limit=((4096-abs(l->slope))*inv[len])>>12;
        l->bow=under_max(-limit,under_min(limit,bend*20));
        int flat=under_min(len-abs(climb),(axis?h->rz:h->rx)-1);
        l->run=under_max(0,flat);
        l->rise=climb*inv[len-l->run];
    }
    return 1;
}

static inline int under_swing(const UnderLink *l,int distance,int len){
    return (l->slope*distance+l->bow*distance*(len-distance)+2048)>>12;
}
/* Cache 16 east-west profiles and one north-south profile per row
 * instead of computing both arcs, stairs and widths for every individual block in a horizontal slice. */
typedef struct {
    int16_t floor,roof;
    uint8_t center,inner,outer,mouth;
} UnderStrip;
static inline UnderStrip under_strip(const UnderHall *h,int layer,int axis,int n){
    int at=axis?h->z:h->x,step=n-at;
    const UnderLink *l=&h->leg[2*axis+(step>=0&&layer!=4)];
    if(!l->width||(layer==4&&step>0))return (UnderStrip){0};
    int d=abs(step);
    int extra=under_max(0,l->size-abs(d-l->alcove))>>1;
    int y=h->y+(d>l->run?(l->rise*(d-l->run)+2048)>>12:0);
    int center=(axis?h->x:h->z)+under_swing(l,d,step>=0?64-at:at);
    return (UnderStrip){y,y+l->roof+(extra>1?extra:0),center,l->width,l->width+extra,l->mouth};
}
static inline int under_sample(const UnderHall *h,int x,int z,int layer,UnderCut *c,
                               const UnderStrip *a,const UnderStrip *b){
    int dx=x-h->x,dz=z-h->z;
    c->route=c->mouth=0;
    /* Passes take precedence over local features and stay dry under
     * the center of each passage, including where two passages meet. */
    int off=abs(z-a->center);
    if(!a->outer||off>a->outer){a=b;off=abs(x-a->center);}
    if(a->outer&&off<=a->outer){
        c->floor=a->floor;
        c->roof=a->roof+(off<a->inner);
        c->route=1;c->mouth=a->mouth;
    }
    if(layer!=4&&abs(dx)<=23&&abs(dz)<=23){
        /* Two folded strata and a secondary pocket break the outline
         * into a jagged lip, a high vault and a lower side chamber. */
        int ridge=abs(((dx+dz*2+(int)(h->key&31))&31)-16)-8;
        int fold=abs(((dz*3-dx+(int)((h->key>>4)&15))&15)-8)-4;
        int ax=(dx+((ridge+fold)>>2))*h->rz;
        int az=(dz+((2*fold-ridge)>>2))*h->rx;
        int radius=h->rx*h->rz;
        int core=(radius*radius-ax*ax-az*az)>>11;
        int u=dx-h->spur_x+(fold>>2),v=dz-h->spur_z+(ridge>>3);
        int spur=(h->spur_r*h->spur_r-u*u-v*v)>>3;
        int depth=under_max(core,spur);
        if(depth>=0){
            if(!c->route)c->floor=h->y;
            c->noise=under_hash(h->key,x,z);
            int roof=h->y+4+under_min(h->height-4,depth);
            if(!c->route&&!(c->noise&15))roof++;
            if(!c->route||roof>c->roof)c->roof=roof;
            return 1;
        }
    }
    if(c->route)c->noise=under_hash(h->key,x,z);
    return c->route;
}

static int under_cut(const UnderHall *h,int x,int z,int layer,UnderCut *c){
    UnderStrip a=under_strip(h,layer,0,x),b=under_strip(h,layer,1,z);
    return under_sample(h,x,z,layer,c,&a,&b);
}
static inline int under_x(unsigned seed,int x){return x+(int)((seed>>5)&48);}
static inline int under_z(unsigned seed,int z){return z+(int)((seed>>17)&48);}
/* Returns the absolute floor of a potential surface approach, INT_MIN
 * everywhere else. This is independent of base terrain. Suppress a
 * tree or ground plant if top > floor and top is within the opening. */
int underground_entrance(uint32_t seed,int x,int z,int sea){
    x=under_x(seed,x);z=under_z(seed,z);
    if((z&63)<12||(z&63)>51)return INT_MIN;
    UnderHall h;UnderCut c;
    int gx=x>>6,gz=z>>6;
    for(int layer=3;layer<5;layer++){
        if(layer==3&&((x&63)<24||under_rule(seed,gx,gz)<6))continue;
        if(!under_hall(&h,seed,gx,gz,layer,sea))continue;
        if(under_cut(&h,x&63,z&63,layer,&c)&&c.mouth&&c.floor>=sea-12)return c.floor;
    }
    return INT_MIN;
}
/* Sample at absolute foot height. Use the surface biome when the player
 * has open sky above a ramp, or an edit has replaced the original cave.
 * The normal overworld uses a sea level of 63. */
unsigned underground_type(uint32_t seed,int x,int y,int z){
    if(y< -50||y>79)return UNDER_NONE;
    x=under_x(seed,x);z=under_z(seed,z);
    UnderHall h;UnderCut c;
    for(int i=0;i<5;i++){
        if(y<27*i-72||y>27*i-17)continue;
        if(!under_hall(&h,seed,x>>6,z>>6,i,63))continue;
        if(under_cut(&h,x&63,z&63,i,&c)&&y>=c.floor&&y<c.roof)return h.rock;
    }
    return UNDER_NONE;
}

static inline int under_rock(Kind k){return k==STONE||k==UG_DEEP;}
static inline int under_mineral(Kind k){
    return (unsigned)(k-COAL_ORE)<=6||(unsigned)(k-889)<=7||k==COPPER_ORE;
}
static inline int under_top(Kind k){
    return k==GRASS||k==SOIL||k==SAND||k==GRAVEL||k==SANDSTONE||k==SNOW||k==SNOW_DUST;
}
static inline Kind under_spike(int base,int i,int n){
    return base+(i==n-1?3:i==n-2?1:i==0?0:2);
}

static void under_carve(Kind *p,int base,int height,int sea,const UnderHall *h,
                        const UnderCut *c,int x,int z){
    int floor=c->floor,roof=c->roof,level=floor;
    if(roof<base||floor-2>=base+height)return;
    unsigned r=c->noise;
    int dx=x-h->x,dz=z-h->z;
    int px=dx-((h->key&0x200000u)?h->rx/2:-h->rx/2);
    int pz=dz-((h->key&0x400000u)?h->rz/2:-h->rz/2);
    int lake=px*px+pz*pz;
    Kind bed=floor<0?UG_DEEP:STONE,cap=bed,liquid=AIR,plant=AIR,tip=AIR;
    int up=0,down=0;
    if(!c->route&&lake<14&&h->rock!=UNDER_DARK){
        liquid=h->rock==UNDER_SULFUR?LAVA:WATER;
        floor-=1+(lake<6);
    }
    switch(h->rock){
    case UNDER_DARK:
        if((r&7)!=0)bed=UG_SCULK;
        if((r&63)==0)bed=UG_CATALYST;
        if((r&24)==8)cap=UG_TUFF;
        if(!c->route&&(r&31)==7)plant=UG_VEIN;
        break;
    case UNDER_DRIPSTONE:
        /* Use independent bits for stone and protrusions so a dripstone
           spike does not imply a square calcite pedestal. */
        bed=((r>>16)&7)==0?UG_CALCITE:UG_DRIP;
        cap=((r>>20)&15)==0?UG_CALCITE:UG_DRIP;
        if(!c->route){
            if(!liquid&&!(r&7))up=1+((r>>5)&3);
            if(!(r&24))down=1+((r>>9)&3);
            down=under_min(down,roof-floor-2-up);
            if((r&255)==253){bed=UG_AMETHYST;plant=UG_CLUSTER;}
        }
        break;
    case UNDER_LUSH:
        bed=lake<20?CLAY:(r&7)?MOSS:UG_ROOT_SOIL;
        cap=(r&1)?UG_ROOT_SOIL:MOSS;
        if(!c->route){
            if(!liquid){
                if((r&63)==9)plant=UG_AZALEA;
                else if((r&7)==5)plant=UG_FERN;
            }
            if(!(r&7)){
                down=under_min(roof-floor-3,1+(int)((r>>8)&3));
                tip=r&32?UG_BERRY:UG_VINE;
            }else if((r&31)==1){down=1;tip=UG_ROOTS;}
            else if((r&127)==3){down=1;tip=UG_SPORE;}
        }
        break;
    case UNDER_ICE:
        cap=(r&7)?UG_PACKED_ICE:UG_BLUE_ICE;
        bed=(r&15)?UG_PACKED_ICE:UG_BLUE_ICE;
        if(!c->route){
            if((r&31)==4&&!liquid)up=1+((r>>7)&1);
            if(!(r&15))down=under_min(roof-floor-3,1+(int)((r>>10)&3));
        }
        break;
    case UNDER_SULFUR:
        /* Basalt, yellow mineral crust and magma are existing harvestable
         * materials. No invented ID or hidden per-column state. */
        bed=lake<21&&!c->route?UG_MAGMA:(r&7)<2?UG_YELLOW:UG_BASALT;
        cap=(r&15)?UG_SMOOTH:UG_YELLOW;
        if(!c->route&&!liquid&&(r&31)==11)plant=UG_BASALT;
        break;
    }
    int first=under_max(base,floor),last=under_min(base+height-1,roof);
    for(int y=first;y<=last;y++){
        Kind *dst=&p[(y-base)<<8];
        Kind k=*dst;
        if(!under_rock(k)){
            if(under_mineral(k)){
                if(y==floor||y==roof)continue;
            }else if(!(c->mouth&&y>=sea-12&&under_top(k)))continue;
        }
        if(c->mouth&&y>=sea-12){
            if(y>floor&&y<roof)*dst=AIR;
            else if(y==roof&&(k==SAND||k==GRAVEL))*dst=SANDSTONE;
            continue;
        }
        if(y==floor)k=bed;
        else if(y==roof)k=cap;
        else if(y<=level)k=h->rock==UNDER_ICE&&y==level?ICE:liquid;
        else if(y-floor<=up)k=h->rock==UNDER_ICE?UG_BLUE_ICE:under_spike(UG_UP_BASE,y-floor-1,up);
        else if(roof-y<=down){
            if(h->rock==UNDER_DRIPSTONE)k=under_spike(UG_DOWN_BASE,roof-y-1,down);
            else if(h->rock==UNDER_ICE)k=UG_PACKED_ICE;
            else k=roof-y==down?tip:UG_VINE;
        }else k=y==floor+1?plant:AIR;
        *dst=k;
    }
}

/* Small branching veins occupy existing stone and deepslate only. A
 * seed just outside the column can grow across its wall, so evaluate
 * neighboring starts too. Absolute Y never depends on the slab bounds. */
static void under_ores(Kind *p,uint32_t seed,int cx,int cz,int base,int height){
    if(base>55||base+height<=-62)return;
    static const struct {
        Kind stone,deep;
        int8_t low;
        uint8_t span,length,count;
    } ore[]={
        {COAL_ORE,889,-4,56,8,3},{IRON_ORE,894,-55,99,8,5},
        {COPPER_ORE,890,-5,48,9,2},{REDSTONE_ORE,896,-59,66,6,3},
        {GOLD_ORE,893,-56,80,5,2},{LAPIS_ORE,895,-46,71,5,1},
        {DIAMOND_ORE,891,-59,72,5,1},{EMERALD_ORE,892,-19,69,2,1}
    };
    for(int z0=-1;z0<=1;z0++)for(int x0=-1;x0<=1;x0++){
        unsigned roll=under_hash(seed^0x5e1ee3abu,cx+x0,cz+z0);
        for(unsigned i=0;i<sizeof ore/sizeof *ore;i++)for(int j=0;j<ore[i].count;j++){
            roll=dice(roll+0x9e3779b9u);
            unsigned r=roll;
            int x=16*x0+(int)(r&15),z=16*z0+(int)((r>>4)&15);
            if((unsigned)(x+4)>23||(unsigned)(z+4)>23)continue;
            if(ore[i].stone==EMERALD_ORE&&(r&256))continue;
            /* Two draws favor deep diamond seams. Rare spurs still
             * break through to the lowest plain stone caves. */
            int pick=r>>16;
            if(ore[i].stone==DIAMOND_ORE)pick=under_min(pick,(int)(dice(r)>>16));
            int y=ore[i].low+((pick*ore[i].span)>>16);
            if(y<base-4||y>=base+height+4)continue;
            int a=0,b=0,d=0;
            for(int n=0;n<ore[i].length;n++){
                if((unsigned)(x+a)<16&&(unsigned)(z+b)<16&&(unsigned)(y+d-base)<(unsigned)height&&y+d> -63){
                    Kind *dst=&p[((y+d-base)<<8)+((z+b)<<4)+x+a];
                    if(*dst==STONE)*dst=ore[i].stone;
                    else if(*dst==UG_DEEP)*dst=ore[i].deep;
                }
                r=dice(r+19);
                int step=r&8?1:-1;
                int *axis=(r&3)==0?&d:r&1?&a:&b;
                *axis=under_max(-4,under_min(4,*axis+step));
            }
        }
    }
}

/* Run after filling stone, deepslate and soil, before foliage/structures.
 * This leaves water, ice, bedrock and built materials intact. A slab
 * includes base_y and excludes base_y + height, using X + 16 Z + 256 Y. */
void underground_column(Kind *p,uint32_t seed,int cx,int cz,int base_y,int height,int sea){
    if(height<1||base_y>sea+16||base_y+height<=-63)return;
    int ox=under_x(seed,cx*16),oz=under_z(seed,cz*16);
    for(int layer=0;layer<5;layer++){
        if(base_y>27*layer-14||base_y+height<=27*layer-72)continue;
        UnderHall h;
        if(!under_hall(&h,seed,ox>>6,oz>>6,layer,sea))continue;
        UnderStrip west[16];
        for(int x=0;x<16;x++)west[x]=under_strip(&h,layer,0,(ox&63)+x);
        for(int z=0;z<16;z++){
            int Z=(oz&63)+z;
            UnderStrip north=under_strip(&h,layer,1,Z);
            for(int x=0;x<16;x++){
                UnderCut c;int X=(ox&63)+x;
                if(under_sample(&h,X,Z,layer,&c,&west[x],&north))
                    under_carve(p+(z<<4)+x,base_y,height,sea,&h,&c,X,Z);
            }
        }
    }
    under_ores(p,seed,cx,cz,base_y,height);
}
#endif
