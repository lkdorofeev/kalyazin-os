/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Deterministic terrain in absolute coordinates. A column can be regenerated
 * in any order, including the four neighbours of a tree at a chunk seam.
 * Only edited cells have to go to the SD card. */
#include "mine.h"
#include <stdlib.h>
#include <string.h>
enum { SEA=31, GREEN=34 };
static inline unsigned field(unsigned seed,int x,int z){
    return dice((seed+0x965413bu)^(x*0x7383a59du)^(z*0x1ee83c99u));
}
static inline int ease(int r){ return (r*r*(768-2*r))>>16; }
static inline int mix(int a,int b,int k){return a+(((b-a)*k)>>8);}
static int noise(uint32_t seed,int x,int z,int power){
    int a=x>>power,b=z>>power,u=ease(((unsigned)x<<(8-power))&255),v=ease(((unsigned)z<<(8-power))&255);
    int n=mix(field(seed,a,b)&255,field(seed,a+1,b)&255,u);
    int s=mix(field(seed,a,b+1)&255,field(seed,a+1,b+1)&255,u);
    return mix(n,s,v)-128;
}
static int station(int v){return ((v+256)&511)-256;}
static inline int centre(int x,int z){
    int a=abs(station(x)),b=abs(station(z));return a>b?a:b;
}
static int climate(int warmth,int ridge,int d){
    if(d<21)return PLAINS;
    if(ridge>48)return MOUNTAINS;
    return warmth>37?DESERT:warmth< -32?TAIGA:PLAINS;
}
int biome_at(uint32_t seed,int x,int z){
    return climate(noise(seed+35,x,z,6),noise(seed+2,x,z,6),centre(x,z));
}
static int heights(unsigned seed,int x,int z,int *type){
    int d=centre(x,z),warmth=noise(seed+35,x,z,6);
    int ridge=noise(seed+2,x,z,6);
    *type=climate(warmth,ridge,d);
    if(d<=19)return GREEN;
    int a=noise(seed+55,x,z,5),b=noise(seed^130u,x,z,3);
    int y=35+((a*20+b*5)>>8);
    if(ridge>26)y+=((ridge-26)*(83+(abs(b)>>1)))>>8;
    if(d<38)y=GREEN+((y-GREEN)*(d-19)>>4);
    return limit(y,21,79);
}
#define VOX(i,j,k) p[((j)<<8)+((k)<<4)+(i)]
int trial_surface(unsigned seed,int x,int z){
    int biome;
    return limit(heights(seed,x,z,&biome),SEA+1,LAND_HEIGHT-6);
}
#include "natural.h"
static Relief expanded_relief(unsigned,int,int);
static void soil(Kind *p,uint32_t seed,int x0,int z0,int x,int z,int named){
    int X=x+x0,Z=z+z0,b;
    Relief s={0};int top;
    if(named){s=relief(seed,X,Z);top=s.height;b=s.base;}
    else top=heights(seed,X,Z,&b);
    int distance=named?s.distance:centre(X,Z);
    int dry=b==DESERT,cold=b==TAIGA||top>49;
    Kind surface=dry||top<=SEA?SAND:top>51?SNOW:b==MOUNTAINS&&top>42?STONE:GRASS;
    Kind under=dry?SANDSTONE:SOIL;
    unsigned r=field(seed^0x856u,X,Z);
    VOX(x,0,z)=BEDROCK;
    for(int y=1;y<top-3;y++)VOX(x,y,z)=STONE;
    for(int y=top-3;y<top;y++)VOX(x,y,z)=under;
    VOX(x,top,z)=surface;
    /* Make long, branching cave arcs, including open entrances. The two
     * tunnel heights are shared across columns; no boundary PRNG state. */
    int xx=X&4095,zz=Z&4095;
    if(named){
        /* Seed both tunnel networks, not just their mineral contents. */
        unsigned skew=dice(seed^0x843ea71bu);
        xx=(xx+skew)&4095;zz=(zz+(skew>>13))&4095;
    }
    int cave=sinq(xx*73+zz*27+(int)(seed&4095))+cosq(zz*91-xx*43);
    int level=11+((cosq(xx*52-zz*19)*6+sinq(zz*46+xx*37)*5)>>16);
    int wall=abs(cave)>>13;
    if(wall<5)for(int y=limit(level-2+(wall>>1),2,top);y<=level+3-(wall>>1)&&y<=top;y++)
        VOX(x,y,z)=y<=5?LAVA:AIR;
    int cut=abs(sinq(xx*37+zz*45)+cosq(zz*41-xx*63))>>13;
    if(cut<4){
        int h=21+((cosq(xx*57+zz*18)*8+sinq(zz*39+xx*46)*7)>>16);
        if(distance<=20&&h>26)h=26;
        for(int y=h-2+(cut>>1);y<=top&&y<=h+2-(cut>>1);y++)
            VOX(x,y,z)=y<12&&cave>ONE/2?WATER:AIR;
    }
    for(int y=top+1;y<=SEA;y++)VOX(x,y,z)=cold&&y==SEA?ICE:WATER;
    if(surface!=VOX(x,top,z)||distance<20)return;
    if(top<=SEA){if(named)flora(p,x,z,s,r);return;}
    if(cold&&top<=50)VOX(x,top+1,z)=SNOW_DUST;
    else if(dry){
        if((r&63)==1)for(int h=1;h<=1+(int)((r>>6)%3);h++)VOX(x,top+h,z)=CACTUS;
        else if((r&31)==3)VOX(x,top+1,z)=DEAD_BUSH;
    }else if(surface==GRASS&&(r&7)==2)
        VOX(x,top+1,z)=(r&0x38)?TALL_GRASS:(r&64)?POPPY:DANDELION;
    if(named)flora(p,x,z,s,r);
}
static void veins(Kind *p,unsigned seed,int cx,int cz){
    unsigned r=field(seed+4,cx,cz);
    static const Kind ores[]={COAL_ORE,IRON_ORE,COPPER_ORE,IRON_ORE,COAL_ORE,
        REDSTONE_ORE,GOLD_ORE,DIAMOND_ORE,LAPIS_ORE,EMERALD_ORE};
    static const int extent[]={47,36,42,36,48,16,22,12,26,38};
    for(int i=0;i<42;i++){
        r=dice(r+i+1);int type=i%10;
        int x=r&15,z=(r>>4)&15,y=2+(r>>8)%extent[type];
        int n=type==7||type==9?3:9;
        while(n--){
            if(VOX(x,y,z)==STONE)VOX(x,y,z)=ores[type];
            r=dice(r+1);
            int step=(r&1)?1:-1;
            if((r&6)==2)y=limit(y+step,1,62);
            else if((r&6)==4)x=limit(x+step,0,15);
            else z=limit(z+step,0,15);
        }
    }
}
static void trees(Kind *p,uint32_t seed,int x0,int z0,int named){
    for(int z=-2;z<18;z++)for(int x=-2;x<18;x++){
        int X=x+x0,Z=z+z0;
        uint32_t r=field(seed^987u,X,Z);
        if((r&31)!=5)continue;
        int b,top,zone;
        if(named){
            Relief s=relief(seed,X,Z);zone=s.zone;top=s.height;b=s.base;
            if(s.distance<22||zone==Z_RIVER||zone==Z_SHORE)continue;
        }else{
            if(centre(X,Z)<21)continue;
            top=heights(seed,X,Z,&b);zone=b;
        }
        int forest=zone==Z_BIRCH||zone==Z_MIXED||zone==Z_CHERRY;
        if(b==DESERT||top<32||top>48||(!forest&&b!=TAIGA&&(r&0x60)))continue;
        int pine=b==TAIGA||b==MOUNTAINS;
        int h=(pine?5:4)+((r>>8)&3);
        int birch=zone==Z_BIRCH||(zone==Z_MIXED&&(r&64));
        Kind log=pine?SP_LOG:birch?BIRCH:zone==Z_CHERRY?Z_SAPLING_PINK:WOOD;
        Kind leaf=pine?SP_LEAVES:birch?BIRCH_LEAF:zone==Z_CHERRY?Z_PINK_LEAF:LEAVES;
        if((unsigned)x<16&&(unsigned)z<16){
            if(!VOX(x,top,z))VOX(x,top,z)=SOIL;
            for(int y=1;y<=h;y++)VOX(x,top+y,z)=log;
        }
        for(int y=pine?3:h-2;y<=h+1;y++){
            int width=y>h?1:pine?1+((h-y)&1):2;
            for(int dz=-width;dz<=width;dz++)for(int dx=-width;dx<=width;dx++){
                int a=x+dx,c=z+dz;
                if((unsigned)a>=16||(unsigned)c>=16||abs(dx)+abs(dz)>width+1)continue;
                if(!VOX(a,top+y,c))VOX(a,top+y,c)=leaf;
                if(pine&&y>h&&!VOX(a,top+y+1,c))VOX(a,top+y+1,c)=SNOW_DUST;
            }
        }
    }
}
/* Two workshop cottages around a spring. All of the props here are
 * ordinary removable world blocks, including doors, beds and crops. */
static void village(Kind *p,int x0,int z0,unsigned style){
    if(centre(x0+8,z0+8)>28)return;
    Kind walls=style&1?BIRCH_PLANK:style&2?SP_WOOD:PLANK;
    Kind pillars=style&1?BIRCH:style&2?SP_LOG:WOOD;
    Kind west=style&4?SLATE:SP_WOOD,east=style&8?WOOD:BRICK;
    for(int z=0;z<16;z++)for(int x=0;x<16;x++){
        int X=station(x+x0),Z=station(z+z0),a=abs(X);
        if(a>19||abs(Z)>19)continue;
        int i=X+9,j=Z-8;if(X>=0)i=X-9;
#define PUT(y,k) VOX(x,GREEN+(y),z)=(k)
        if(a<=1||abs(Z-2)<=1||(a==9&&Z>=2&&Z<=6))PUT(0,GRAVEL);
        if(abs(i)<=4&&abs(j)<=4){
            int rim=abs(i)==3||abs(j)==3;
            int roof=5+(4-abs(style&16?j:i))/2;
            if(abs(i)<=3&&abs(j)<=3){
                PUT(0,COBBLE);
                if(rim)for(int y=1;y<roof;y++){
                    Kind k=abs(i)==3&&abs(j)==3?pillars:walls;
                    if(j== -3&&!i&&y<=2)k=y==1?OAK_BOTTOM:OAK_TOP;
                    else if(y==2&&(abs(i)==2||!j))k=GLASS;
                    PUT(y,k);
                }
                if(i== -2&&(j==2||j==1))PUT(1,j==2?BED_TOP:BED_RED);
                if(i==2&&j==2)PUT(1,X>0?TABLE:COMPOST);
                if(i==2&&j==1)PUT(1,CHEST);
                if(!i&&!j)PUT(4,LAMP);
            }
            PUT(roof,X<0?west:east);
        }
        if(a<=2&&abs(Z-11)<=2){
            int edge=a==2||abs(Z-11)==2;
            PUT(0,edge?COBBLE:WATER);
            if(a==2&&abs(Z-11)==2)for(int y=1;y<=3;y++)PUT(y,SP_LOG);
            PUT(4,edge?SLATE:LAMP);
        }
        if(X>=-14&&X<=-5&&Z>=-12&&Z<=-5){
            int edge=X== -14||X== -5||Z== -5||Z== -12;
            PUT(0,edge?WOOD:X== -10?WATER:WET);
            if(!edge&&X!= -10)PUT(1,WHEAT);
        }
        int pool=(X-10)*(X-10)+(Z+9)*(Z+9);
        if(pool<57){
            PUT(0,pool<46?WATER:SAND);
            PUT(-1,pool<30?WATER:CLAY);
            PUT(-2,SAND);
        }
        if(a==3&&(Z==0||Z==14)){PUT(1,SP_LOG);PUT(2,SP_LOG);PUT(3,LAMP);}
        if((a>12||Z< -4)&&!VOX(x,GREEN+1,z)&&VOX(x,GREEN,z)==GRASS){
            unsigned t=field(545^style,X,Z);
            if(!(t&15))PUT(1,(t&16)?DANDELION:POPPY);
        }
#undef PUT
    }
}
/* Eroded trail shrines poke out of the earth outside settled centers.
 * Sampling the center height keeps their brick floors contiguous across
 * a slope. Never write outside the owning column or remove tree crowns. */
static void ruin(Kind *p,unsigned seed,int cx,int cz,int named){
    unsigned key=field(seed^0x5a719u,cx,cz);
    if(key&7)return;
    int type,y;
    if(named){
        Relief s=named==2?expanded_relief(seed,16*cx+8,16*cz+8):relief(seed,16*cx+8,16*cz+8);
        if(s.distance<54)return;
        type=s.base;y=s.height;
    }else{
        if(centre(16*cx+8,16*cz+8)<54)return;
        y=heights(seed,16*cx+8,16*cz+8,&type);
    }
    if(y<=SEA||y>=51)return;
    int dry=type==DESERT;
    for(int z=5;z<=11;z++)for(int x=5;x<=11;x++){
        int u=abs(8-x),v=abs(8-z);
        unsigned stamp=field(key,x,z);
        if(u+v>5||VOX(x,y+1,z))continue;
        Kind k=VOX(x,y,z);
        if(k&&k!=GRASS&&k!=SAND&&k!=SOIL&&k!=STONE&&k!=SANDSTONE)continue;
        if(!VOX(x,y-2,z))continue;
        VOX(x,y-1,z)=dry?SANDSTONE:stamp&4?BRICK:MOSS_BRICK;
        if((u==3||v==3)&&stamp&8){
            VOX(x,y,z)=dry?SANDSTONE:BRICK;
            if(!(stamp&3))VOX(x,y+1,z)=dry?SANDSTONE:MOSS_BRICK;
        }else if((stamp&3)==1||!(u|v))VOX(x,y,z)=dry?SUSP_SAND:SUSP_GRAVEL;
        else VOX(x,y,z)=dry?SAND:stamp&1?GRAVEL:CLAY;
    }
}
static void gravel(Kind *p,unsigned seed,int cx,int cz){
    unsigned key=field(seed^1175,cx,cz);
    for(int i=0;i<18;i++){
        key=dice(key+1);int x=key&15,z=(key>>4)&15,y=7+(key>>8)%18;
        if(VOX(x,y,z)!=STONE)continue;
        VOX(x,y,z)=i?GRAVEL:SUSP_GRAVEL;
        if(x<15&&VOX(x+1,y,z)==STONE)VOX(x+1,y,z)=GRAVEL;
    }
}
static void ground_column(Kind *p,unsigned seed,int cx,int cz,int named){
    memset(p,0,COLUMN_SIZE*sizeof *p);
    for(int z=0;z<16;z++)for(int x=0;x<16;x++)soil(p,seed,16*cx,16*cz,x,z,named);
    veins(p,seed,cx,cz);
}
static void generate_column(Kind *p,uint32_t seed,int cx,int cz,int named){
    ground_column(p,seed,cx,cz,named);
    trees(p,seed,16*cx,16*cz,named);
    int X=16*cx,Z=16*cz;
    unsigned style=0;
    if(named)style=settlement(seed,X,Z,&X,&Z);
    village(p,X,Z,style);
    /* Gravel deposits supply flint. The village pond supplies paper and
     * the archaeology brush has a small number of distinct dig sites. */
    gravel(p,seed,cx,cz);
    if(((X>>4)&31)==0&&((Z>>4)&31)==31){
        for(int x=8;x<14;x++)if(VOX(x,GREEN,14)==SAND||VOX(x,GREEN,14)==GRASS){
            if(water(VOX(x,GREEN,13))||water(VOX(x-1,GREEN,14)))
                for(int k=1;k<=3;k++)VOX(x,GREEN+k,14)=830;
        }
    }
    ruin(p,seed,cx,cz,named);
    vault_column(p,cx,cz);
}
void terrain_column(Kind *p,uint32_t seed,int cx,int cz){generate_column(p,seed,cx,cz,0);}
void natural_column(Kind *p,unsigned seed,int cx,int cz){generate_column(p,seed,cx,cz,1);}
#include "wilderness.h"
#undef VOX
#include "seeded_realms.h"
#include "underground.h"
#include "dimensions.h"
#include "spire.h"
#include "climate.h"
