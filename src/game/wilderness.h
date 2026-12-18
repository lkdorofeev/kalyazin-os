/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SDW2, included by biome.c. Keep SDW1 and unnamed Frontier generation
 * independent. Every placement, including chest contents, is a pure
 * function of the world seed and absolute coordinates. */
#include "play.h"
typedef struct {uint16_t first;uint8_t sx,sy,sz,pool,pools;} WildPlan;
typedef struct {uint16_t code;uint8_t rotate,chance;} WildNode;
typedef struct {uint16_t kind;uint8_t weight,lo,hi,magic;} WildPrize;
typedef struct {uint8_t start,count,lo,hi;uint16_t weight;} WildPool;
#include "wild_plans.inc"
enum { WL_PATH=790, WL_FENCE=1193, WL_LANTERN=1382, WL_LADDER=796 };
typedef struct {
    int id,turn,x,y,z,w,d; /* minimum x,y,z and rotated width and depth */
} WildPiece;
typedef struct {
    Kind *p;
    Orient *orient;
    int first,x0,z0;
} WildTile;
static WildPiece wild_piece(int id,int x,int y,int z,int turn){
    const WildPlan *s=wild_plans+id;
    int w=turn&1?s->sz:s->sx,d=turn&1?s->sx:s->sz;
    return (WildPiece){id,turn,x-w/2,y,z-d/2,w,d};
}
static int wild_distance(const WildPiece *a,int x,int z){
    int i=x-a->x,j=z-a->z;
    return greater(greater(-i,i+1-a->w),greater(-j,j+1-a->d));
}
/* Keep the original trial chamber's 5x5 shaft clear. Its surface
 * entrance repeats at (-59,-32) modulo 128, even west of the origin. */
static int wild_shaft(int x,int z,int r){
    return abs(((x+59+64)&127)-64)<=r+2&&abs(((z+32+64)&127)-64)<=r+2;
}
/* Inverse rotation. The same lookup is used for generation and for the
 * first open of a chest, so crossing a column never changes its loot. */
static const uint16_t *wild_profile(const WildPiece *a,int x,int z){
    const WildPlan *s=wild_plans+a->id;
    int u=x-a->x,v=z-a->z;
    if((unsigned)u>=(unsigned)a->w||(unsigned)v>=(unsigned)a->d)return NULL;
    int i=u,j=v;
    switch(a->turn){
    case 1:i=s->sx-1-v;j=u;break;
    case 2:i=s->sx-1-u;j=s->sz-1-v;break;
    case 3:i=v;j=s->sz-1-u;break;
    }
    unsigned pos=wild_profiles[s->first+j*s->sx+i];
    return pos?wild_runs+(pos-1):NULL;
}
/* The high bit marks the final run. The bottom five bits give an
 * exclusive height. Palette index zero preserves the existing terrain. */
static int wild_stamp_at(WildTile *t,const WildPiece *a,unsigned key,int snowy,int tide){
    int x0=greater(a->x-t->x0,0),z0=greater(a->z-t->z0,0);
    int x1=limit(a->x+a->w-t->x0,0,16),z1=limit(a->z+a->d-t->z0,0,16);
    if(x0>=x1||z0>=z1)return 0;
    int tree=a->id<WL_HOUSE_1_BED,village_lot=a->id<WL_DESERT_TEMPLE;
    if(a->y<1||a->y+wild_plans[a->id].sy>=(tide==SEA?LAND_HEIGHT:LAND_TALL))return -1;
    for(int z=z0;z<z1;z++)for(int x=x0;x<x1;x++){
        const uint16_t *r=wild_profile(a,t->x0+x,t->z0+z);
        if(!r)continue;
        Kind *base=t->p+x+16*z;
        int y=a->y,dust=0,hull=0;
        unsigned run;
        do{
            run=*r++;
            int end=a->y+(run&31);
            const WildNode *n=wild_nodes+((run>>5)&1023);
            Kind k=n->code&KIND_MASK;
            if(!n->chance||(village_lot&&!k)){
                /* The supplied wreck marks its hold as probability-zero
                 * air. Flood the hold only above actual boards, never a
                 * rectangular cut through the surrounding seabed. */
                if(tide==SURFACE_SEA&&hull)
                    for(;y<end;y++)base[y<<8]=y<=tide?WATER:AIR;
                y=end;continue;
            }
            int turn=n->rotate?((n->code>>12)&12)|(((n->code>>12)+a->turn)&3):0;
            for(;y<end;y++){
                if(n->chance<127&&(field(key+y,x+t->x0,z+t->z0)&127)>=n->chance)continue;
                Kind old=base[y<<8];
                if(tree){
                    if(old&&old!=SNOW_DUST&&!(item[old].flags&PLANT)&&
                       !((item[old].flags&LEAF)&&(item[k].flags&LOGS)))continue;
                    if(snowy&&(item[k].flags&LEAF))dust=y+1;
                }else if(a->id==WL_SHIPWRECK_FULL_NORMAL){
                    /* Don't excavate a rectangular water tank under or
                     * beside a beached wreck. Only flood inside the hull. */
                    /* One of the four chests is completely boxed in at
                     * (8,4,5). Leave an open hatch over its lid. */
                    if(!k||(tide==SURFACE_SEA&&hull&&coffer(base[(y-1)<<8]))){
                        if(hull)base[y<<8]=y<=tide?WATER:AIR;
                        continue;
                    }
                    /* A tunnel can undercut the predicted sea floor. Set
                     * the footing only along the actual bottom planks. */
                    if(tide==SURFACE_SEA&&y==a->y+1&&!solid(base[a->y<<8]))
                        base[a->y<<8]=STONE;
                    hull=1;
                }else if(!k&&(a->id==WL_RUINED_PORTAL_3||a->id==WL_RUINED_PORTAL_5||
                         ((a->id==WL_IGLOO_TOP||a->id==WL_PILLAGER_OUTPOST)&&y==a->y)))continue;
                if(turn&&(!legal_shape(k|(turn<<12))||
                   !set_heading(t->orient,t->first+(y<<8)+(z<<4)+x,turn)))return -1;
                base[y<<8]=k;
            }
        }while(!(run&32768));
        if(dust&&!base[dust<<8])base[dust<<8]=SNOW_DUST;
    }
    return 0;
}
static int wild_stamp(WildTile *t,const WildPiece *a,unsigned key,int snowy){
    return wild_stamp_at(t,a,key,snowy,SEA);
}
/* Only the upper tunnel in soil() can reach roots above sea level.
 * Query the same cut using the trunk coordinates, including when that
 * point belongs to a different, possibly unloaded, column. */
static int wild_open(unsigned seed,int X,int Z,int top){
    if(top>38)return 0;
    unsigned skew=dice(seed^0x843ea71bu);
    int xx=(X+skew)&4095,zz=(Z+(skew>>13))&4095;
    int cut=abs(sinq(xx*37+zz*45)+cosq(zz*41-xx*63))>>13;
    if(cut>=4)return 0;
    int h=21+((cosq(xx*57+zz*18)*8+sinq(zz*39+xx*46)*7)>>16);
    return abs(top-h)<=2-(cut>>1);
}
static int wild_tree(Relief s,unsigned r){
    unsigned chance=(r>>4)&255,form=(r>>12)&31;
    if(s.distance<24||s.height<=SEA||s.height>49||s.zone==Z_RIVER||
       s.zone==Z_SHORE||s.base==DESERT)return -1;
    if(s.base==TAIGA||s.base==MOUNTAINS){
        if(chance>=(s.base==TAIGA?103:26)||s.height>46)return -1;
        return WL_SPRUCE_1+(form%6);
    }
    if(s.zone==Z_MARSH)return chance<68?WL_OAK_SWAMP:-1;
    if(s.zone==Z_CHERRY)return chance<74?WL_CHERRY_BLOSSOM_TREE_1+(int)(form%3):-1;
    if(chance>=(s.zone==Z_MIXED||s.zone==Z_BIRCH?110:14))return -1;
    if(s.zone==Z_BIRCH||(s.zone==Z_MIXED&&form<7))
        return r&0x100000?WL_BIRCH_TALL:WL_BIRCH;
    if(s.zone==Z_PLAIN&&form<8)return WL_ACACIA_1;
    return form>=29?WL_OAK_LARGE_2:form>=24?WL_OAK_LARGE_1:
           form&1?WL_OAK_BALLOON:WL_OAK_CLASSIC;
}
static int wild_forest(WildTile *t,unsigned seed,const WildPiece *site){
    /* One jittered sample per 4x4 plot. Include the seven-block halo
     * of the widest cherry tree. Iteration order is absolute on seams. */
    for(int j=-8;j<24;j+=4)for(int i=-8;i<24;i+=4){
        unsigned r=field(seed^0x86afa931u,(t->x0+i)>>2,(t->z0+j)>>2);
        if(((r>>4)&255)>=110)continue;
        int x=t->x0+i+1+(r&1),z=t->z0+j+1+((r>>2)&1);
        Relief s=relief(seed,x,z);
        int id=wild_tree(s,r);
        if(id<0||wild_open(seed,x,z,s.height)||wild_shaft(x,z,4))continue;
        WildPiece a=wild_piece(id,x,s.height+1,z,r>>30);
        if(site&&wild_distance(site,x,z)<=1+greater(a.w,a.d)/2)continue;
        if(wild_stamp(t,&a,r,s.base==TAIGA))return -1;
    }
    return 0;
}
/* These are the same lots on either side of a streamed boundary. Doors
 * face the path, beds stay within the villagers' walk radius, and the
 * farmers and smiths use actual claimable stations from the schematics. */
static int wild_village(unsigned seed,int x,int z,WildPiece lots[6],int *u,int *v){
    unsigned style=settlement(seed,x,z,u,v);
    if(abs(*u)>35||abs(*v)>35)return 0;
    int a=x-*u,b=z-*v,n=0;
    for(int side=-1;side<=1;side+=2){
        int X=a+9*side;
        int id=WL_HOUSE_1_BED+((style>>(side<0?1:4))%3);
        if(n&&id==lots[0].id)id=WL_HOUSE_1_BED+(id-WL_HOUSE_1_BED+1+((style>>11)&1))%3;
        if(wild_shaft(X,b+12,6))id=WL_HOUSE_2_BED;
        lots[n++]=wild_piece(id,X,GREEN,b+(id==WL_HOUSE_3_BED?11:9),2);
    }
    int d=style&1?1:-1;
    int smith=style&64?WL_BLACKSMITH:WL_TOOLSMITH;
    int farm=style&128?WL_FARM_SMALL_1:WL_FARM_SMALL_2;
    lots[n++]=wild_piece(smith,a+14*d,GREEN,b-8,d>0?0:2);
    lots[n++]=wild_piece(farm,a-14*d,GREEN,b-8,d>0?2:0);
    if(!wild_shaft(a,b-10,7))
        lots[n++]=wild_piece(style&256?WL_LIBRARY:WL_HOUSE_4_BED,a,GREEN,b-10,0);
    lots[n++]=wild_piece(WL_WELL,a,GREEN-2,b+12,0);
    return n;
}
static int wild_town(WildTile *t,unsigned seed){
    WildPiece lots[6];int u,v;
    int n=wild_village(seed,t->x0,t->z0,lots,&u,&v);
    if(!n)return 0;
    Kind *p=t->p;
    for(int z=0;z<16;z++)for(int x=0;x<16;x++){
        int X=u+x,Z=v+z,a=abs(X);
        if(a>19||abs(Z)>19)continue;
        unsigned r=field(seed,t->x0+x,t->z0+z);
        int road=abs(Z-2)<=1||((a==9||a==8)&&Z>=-10&&Z<=7)||
            (a<=1&&Z>=-5&&Z<=9)||(abs(Z+8)<=1&&a>=8&&a<=14);
        if(road)VOX(x,GREEN,z)=!(r&15)?GRAVEL:WL_PATH;
        else if(a==4&&(Z==0||Z==16)){
            VOX(x,GREEN+1,z)=WL_FENCE;VOX(x,GREEN+2,z)=WL_FENCE;
            VOX(x,GREEN+3,z)=WL_LANTERN;
        }
        if(X>=15&&X<=18&&Z>7&&Z<15){
            if(X==15||X==18||Z==8||Z==14){
                VOX(x,GREEN,z)=SAND;
                if(X>15&&X<18)for(int j=1;j<=3;j++)VOX(x,GREEN+j,z)=Z_REED;
            }else{
                VOX(x,GREEN,z)=WATER;VOX(x,GREEN-1,z)=CLAY;
            }
        }
    }
    for(int i=0;i<n;i++)if(wild_stamp(t,lots+i,seed,0))return -1;
    /* A second work surface at each roadside stall keeps both trades
     * reachable from bed inside the residents' 31x31 search area. */
    for(int sign=-1;sign<=1;sign+=2){
        int X=sign*11;
        if(wild_shaft(t->x0-u+X,t->z0-v-2,0))X=sign*7;
        int x=X-u,z=-2-v;
        int forge=(lots[2].x+lots[2].w/2-t->x0+u)*sign>0;
        if((unsigned)x<16&&(unsigned)z<16){
            VOX(x,GREEN,z)=COBBLE;
            VOX(x,GREEN+1,z)=forge?(lots[2].id==WL_BLACKSMITH?BLAST:SMITH):COMPOST;
        }
    }
    for(int z=0;z<16;z++)for(int x=0;x<16;x++){
        int X=u+x,Z=v+z;
        if(abs(X)>19||abs(Z)>19||VOX(x,GREEN,z)!=GRASS||VOX(x,GREEN+1,z))continue;
        unsigned r=field(seed^73u,t->x0+x,t->z0+z);
        if((abs(X)>13||abs(Z)>13)&&!(r&15))VOX(x,GREEN+1,z)=r&16?POPPY:DANDELION;
    }
    return 0;
}
/* A 128-block district owns at most one surface landmark. Its inset
 * covers the largest rotated wreck plus the tree halo. No neighbouring
 * district needs to be generated to decide what belongs in this one. */
/* One candidate per 24x24 chunks, matching Mineclonia's wreck set.
 * Stay inside a single existing 8x8 owner for generation and first loot
 * access. A 32-block margin leaves at least four chunks between ships. */
static int wreck_site(unsigned seed,int x,int z,int turn,WildPiece *a){
    int cx=x>>7,cz=z>>7;
    int gx=(cx-2*(cx<0))/3,gz=(cz-2*(cz<0))/3;
    if(field(seed^165745295u,gx,gz)%9!=(unsigned)((cz-3*gz)*3+cx-3*gx))return 0;
    x=(x&~127)+limit(x&127,32,95);
    z=(z&~127)+limit(z&127,32,95);
    switch(surface_biome(seed,x,z,1)){
    case BIO_OCEAN:case BIO_WARM_OCEAN:case BIO_LUKEWARM_OCEAN:case BIO_COLD_OCEAN:
    case BIO_FROZEN_OCEAN:case BIO_DEEP_OCEAN:case BIO_DEEP_LUKEWARM_OCEAN:
    case BIO_DEEP_COLD_OCEAN:case BIO_DEEP_FROZEN_OCEAN:
    case BIO_BEACH:case BIO_SNOWY_BEACH:break;
    default:return 0;
    }
    /* The supplied 33x25x15 hull has a thirteen-block keel along
     * (10..22,1,5), offset from its pivot (16,7). Sample that footprint
     * in the same rotation as wild_profile. Sit the keel on the low
     * side, refusing steep banks or a dry site. */
    int low=LAND_TALL,high=0;
    for(int u=-6;u<=6;u++){
        int dx=turn&1?-2:u,dz=turn&1?-u:-2;
        int h=climate_height(seed,x+(turn&2?-dx:dx),z+(turn&2?-dz:dz),1);
        if(h<low)low=h;
        if(h>high)high=h;
    }
    if(high-low>4||low>SURFACE_SEA||high>SURFACE_SEA+2)return 0;
    *a=wild_piece(WL_SHIPWRECK_FULL_NORMAL,x,low-(SURFACE_SEA-SEA),z,turn);
    return 1;
}
static int wild_site_for(unsigned seed,int x,int z,WildPiece *a,int expanded){
    unsigned r=field(seed^0x49da7127u,x>>7,z>>7);
    int X=(x&~127)+26+(int)(r%76),Z=(z&~127)+26+(int)((r>>8)%76);
    if(wild_shaft(X,Z,20))return 0;
    Relief s=expanded?expanded_relief(seed,X,Z):relief(seed,X,Z);
    if(s.distance<46||s.height>62)return 0;
    int id;
    if(expanded&&s.height<=SEA+1)return wreck_site(seed,X,Z,r>>30,a);
    if(s.height<=SEA)id=WL_SHIPWRECK_FULL_NORMAL;
    else if(s.height<=SEA+1)return 0;
    else if(s.base==TAIGA||s.height>=50)id=WL_IGLOO_TOP;
    else if(s.base==DESERT)id=WL_DESERT_TEMPLE;
    else if(s.zone==Z_MIXED||s.zone==Z_BIRCH||s.zone==Z_MARSH)id=WL_JUNGLE_TEMPLE;
    else id=r&0x40000?WL_PILLAGER_OUTPOST:r&0x80000?WL_RUINED_PORTAL_3:WL_RUINED_PORTAL_5;
    *a=wild_piece(id,X,s.height,Z,r>>30);
    int high=s.height,low=s.height;
    for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++){
        if(!i&&!j)continue;
        int px=X+i*(a->w/2),pz=Z+j*(a->d/2);
        int y=expanded?climate_height(seed,px,pz,1)-(SURFACE_SEA-SEA):natural_height(seed,px,pz);
        if(y>high)high=y;
        if(y<low)low=y;
    }
    if(id==WL_SHIPWRECK_FULL_NORMAL){
        if(high>SEA+4)return 0;
        a->y=SEA-5;
    }else{
        if(high-low>6||low<SEA)return 0;
        int ground=id==WL_DESERT_TEMPLE?11:id==WL_JUNGLE_TEMPLE?4:
            id==WL_RUINED_PORTAL_3?5:id==WL_RUINED_PORTAL_5?6:0;
        a->y=(high+low+2*s.height+2)/4-ground;
        /* Only the temple pit extends deep enough to meet an underground
         * trial gallery. Preserve both structures by skipping that site. */
        if(a->y<26&&abs(((X+60+64)&127)-64)<24&&abs(((Z+20+64)&127)-64)<41)return 0;
    }
    return 1;
}
static int wild_site(unsigned seed,int x,int z,WildPiece *a){
    return wild_site_for(seed,x,z,a,0);
}
static int wild_landmark_for(WildTile *t,unsigned seed,const WildPiece *a,int expanded){
    Kind *p=t->p;
    int id=a->id;
    if(expanded&&id==WL_SHIPWRECK_FULL_NORMAL){
        /* The legacy structure coordinate system starts at world Y=32.
         * Deep wrecks can fall below that origin. Stamp against the full
         * column while keeping the relative height for wild_reward. */
        int offset=SURFACE_SEA-SEA;
        WildTile full=*t;full.p-=256*offset;full.first-=256*offset;
        WildPiece ship=*a;ship.y+=offset;
        return wild_stamp_at(&full,&ship,seed,0,SURFACE_SEA);
    }
    if(id!=WL_SHIPWRECK_FULL_NORMAL){
        int deck=a->y+(id==WL_DESERT_TEMPLE?11:id==WL_JUNGLE_TEMPLE?4:
            id==WL_RUINED_PORTAL_3?5:id==WL_RUINED_PORTAL_5?6:0);
        for(int z=0;z<16;z++)for(int x=0;x<16;x++){
            int X=t->x0+x,Z=t->z0+z,d=wild_distance(a,X,Z);
            if(d>=4)continue;
            Relief s=expanded?expanded_relief(seed,X,Z):relief(seed,X,Z);
            int y=deck+(d>0?((s.height-deck)*d+(s.height>deck?2:-2))/4:0);
            if(d>0&&y==s.height)continue;
            int sand=id==WL_DESERT_TEMPLE,cold=id==WL_IGLOO_TOP;
            Kind surface=VOX(x,s.height,z);
            if(surface!=STONE&&surface!=SAND&&surface!=SNOW&&surface!=Z_RED_SAND)surface=GRASS;
            for(int k=greater(s.height,y)+3;k>y;k--)VOX(x,k,z)=AIR;
            VOX(x,y,z)=sand?SAND:cold?SNOW:surface;
            for(int k=y-1;k>1&&(k>=s.height-1||!VOX(x,k,z));k--)
                VOX(x,k,z)=sand?SANDSTONE:surface==STONE?STONE:SOIL;
            if(sand&&d==1&&!(field(seed,X,Z)&7))VOX(x,y,z)=SUSP_SAND;
        }
    }
    if(wild_stamp(t,a,seed,0))return -1;
    if(id==WL_IGLOO_TOP){
        WildPiece base=*a;base.id=WL_IGLOO_BASEMENT;base.y-=10;
        if(wild_stamp(t,&base,seed,0))return -1;
        /* The basement's ladder ends directly under a white carpet.
         * Continue the shaft to the snow floor. Leave the floor intact
         * so discovery requires investigating the snow under the carpet. */
        for(int z=0;z<16;z++)for(int x=0;x<16;x++){
            if(wild_distance(a,t->x0+x,t->z0+z)>0||
               VOX(x,base.y+4,z)!=WL_LADDER)continue;
            for(int y=base.y+5;y<a->y;y++)VOX(x,y,z)=WL_LADDER;
        }
    }
    return 0;
}
int open_column(Kind *p,Orient *orient,int first,unsigned seed,int cx,int cz){
    WildTile t={p,orient,first,cx*16,cz*16};
    ground_column(p,seed,cx,cz,1);
    gravel(p,seed,cx,cz);
    return wild_forest(&t,seed,NULL);
}
int wild_column(Kind *p,Orient *orient,int first,unsigned seed,int cx,int cz){
    WildTile t={p,orient,first,cx*16,cz*16};
    ground_column(p,seed,cx,cz,1);
    gravel(p,seed,cx,cz);
    WildPiece site;
    int found=wild_site(seed,t.x0,t.z0,&site);
    if(wild_forest(&t,seed,found?&site:NULL)||wild_town(&t,seed))return -1;
    if(found&&wild_distance(&site,t.x0+8,t.z0+8)<=12){
        if(wild_landmark_for(&t,seed,&site,0))return -1;
    }else ruin(p,seed,cx,cz,1);
    vault_column(p,cx,cz);
    return 0;
}
static const WildPlan *wild_box(const WildPiece *a,int x,int y,int z){
    const WildPlan *s=wild_plans+a->id;
    if(!s->pools||(unsigned)(y-a->y)>=s->sy)return NULL;
    const uint16_t *r=wild_profile(a,x,z);
    if(!r)return NULL;
    unsigned run;
    do{
        run=*r++;
        if(y-a->y<(int)(run&31)){
            Kind k=wild_nodes[(run>>5)&1023].code&KIND_MASK;
            return coffer(k)?s:NULL;
        }
    }while(!(run&32768));
    return NULL;
}
static const WildPlan *wild_reward(unsigned seed,int x,int y,int z,int expanded){
    WildPiece lots[6];int u,v;
    int n=wild_village(seed,x,z,lots,&u,&v);
    for(int i=0;i<n;i++){
        const WildPlan *p=wild_box(lots+i,x,y,z);
        if(p)return p;
    }
    WildPiece a;
    if(!wild_site_for(seed,x,z,&a,expanded))return NULL;
    if(a.id==WL_IGLOO_TOP){a.id=WL_IGLOO_BASEMENT;a.y-=10;}
    return wild_box(&a,x,y,z);
}
/* Find the original, unopened stores in a wreck without rolling any
 * loot or loading extra terrain. The item action visits at most four
 * districts. Use the same profile runs, rotations and Y offset as
 * generation, including wrecks below legacy row zero. */
int unopened_hull(Level *w,int x,int y,int z){
    if(!within(w,x,y,z))return 0;
    int p=address(w,x,y,z);
    return p>=0&&coffer(w->blocks[p])&&!(w->changed[p>>3]&(1<<(p&7)))&&store_at(w,p,0)<0;
}
int wreck_chests(Level *w,Vec origin,int out[4][3]){
    if(!w->land||w->region||!generated_structures(w->land))return 0;
    int climate=w->land->natural==LAND_CLIMATE;
    if(!climate&&w->land->natural!=LAND_WILD)return 0;
    int ox=w->land->ox,oz=w->land->oz;
    int x=(origin.x>>16)+ox,y=origin.y>>16,z=(origin.z>>16)+oz,count=0;
    int score[4];
    for(int X=(x-64)&~127;X<=x+64;X+=128)for(int Z=(z-64)&~127;Z<=z+64;Z+=128){
        WildPiece a;
        if(!wild_site_for(w->seed,X,Z,&a,climate)||a.id!=WL_SHIPWRECK_FULL_NORMAL||
           wild_distance(&a,x,z)>64)continue;
        for(int u=a.x;u<a.x+a.w;u++)for(int v=a.z;v<a.z+a.d;v++){
            const uint16_t *r=wild_profile(&a,u,v);
            if(!r)continue;
            int top=a.y+(climate?SURFACE_SEA-SEA:0),floor=top;
            unsigned run;
            do{
                run=*r++;
                int start=floor;floor=top+(run&31);
                if(!coffer(wild_nodes[(run>>5)&1023].code&KIND_MASK))continue;
                for(int h=start;h<floor;h++){
                    int d=(u-x)*(u-x)+(v-z)*(v-z)+(h-y)*(h-y);
                    if(d>64*64||!unopened_hull(w,u-ox,h,v-oz))continue;
                    int at=0;
                    while(at<count&&score[at]<=d)at++;
                    if(at>=4)continue;
                    if(count<4)count++;
                    for(int j=count-1;j>at;j--){
                        memcpy(out[j],out[j-1],sizeof out[0]);score[j]=score[j-1];
                    }
                    score[at]=d;out[at][0]=u;out[at][1]=h;out[at][2]=v;
                }
            }while(!(run&32768));
        }
    }
    return count;
}
static unsigned wild_pick(unsigned *r,unsigned count){
    *r=dice(*r+0x9e3779b9u);
    return ((uint64_t)*r*count)>>32;
}
/* store_at calls this only when materialising an untouched container
 * for the first time, including on break. An emptied chest keeps its
 * Store on disk. A replacement block has the changed bit set. */
static int wild_supply_for(Store *st,unsigned seed,int x,int y,int z,int expanded){
    const WildPlan *s=wild_reward(seed,x,y,z,expanded);
    if(!s)return 0;
    unsigned r=field(seed^(y*0x6ef13bu),x,z);
    for(int i=0;i<s->pools;i++){
        const WildPool *pool=wild_pools+s->pool+i;
        int rolls=pool->lo+wild_pick(&r,pool->hi-pool->lo+1);
        while(rolls--){
            int n=wild_pick(&r,pool->weight);
            const WildPrize *v=wild_prizes+pool->start;
            while(n>=v->weight){n-=v->weight;v++;}
            int amount=v->lo+wild_pick(&r,v->hi-v->lo+1);
            if(!v->kind||!amount)continue;
            Stack gift={.kind=v->kind,.n=limit(amount,1,stack_limit(v->kind))};
            if(v->magic)trial_enchant(&gift,18,&r);
            int cell=wild_pick(&r,27);
            while(st->cells[cell].kind)cell=cell==26?0:cell+1;
            st->cells[cell]=gift;
        }
    }
    return 1;
}
int wild_supply(Store *st,unsigned seed,int x,int y,int z){
    return wild_supply_for(st,seed,x,y,z,0);
}
int climate_supply(Store *st,unsigned seed,int x,int y,int z){
    return wild_supply_for(st,seed,x,y-(SURFACE_SEA-SEA),z,1);
}
