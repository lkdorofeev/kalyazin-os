/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Deterministic overlays for Lua structures that require an active server
 * after terrain generation. Base areas are never saved as thousands of
 * edits. Player deltas are applied after the overlay on every load. */
#include "mine.h"
#include <stdlib.h>

/* One portal room per 512-block region of a Frontier world. Using absolute
 * coordinates here makes border columns independent of generation order. */
enum { GATE_X=88,GATE_Z=88,GATE_Y=12 };
static int relative(int x){return ((x+256)&511)-256;}
static int gate_axis(const Level *w,int origin,int at,int first){
    int gate=at-relative(origin+at-first);
    if(w->land->natural>=LAND_CLIMATE){
        /* At the edge the nearest point of the repeating grid can be
         * beyond playable terrain. Step one period back into the world. */
        if(origin+gate< -WORLD_EDGE)gate+=512;
        else if(origin+gate>=WORLD_EDGE)gate-=512;
    }
    return gate;
}
void gate_location(Game *g,int *x,int *y,int *z){
    Level *w=g->world;
    if(w->land){
        int a=g->player.at.x>>16,b=g->player.at.z>>16;
        *x=gate_axis(w,g->extra.ox,a,GATE_X);
        *z=gate_axis(w,g->extra.oz,b,GATE_Z);*y=GATE_Y;
    }else{
        *x=w->w>=192?w->w-38:w->w>=128?w->w-25:w->w-17;
        *z=w->l>=192?w->l-43:w->l>=128?w->l-29:w->l-13;
        *y=w->h>=192?93:g->world_id==MAP_FLAT?4:g->world_id==MAP_WINTER?3:13;
    }
}
int ring_coord(int x,int z){
    return (abs(x)==2&&abs(z)<2)||(abs(z)==2&&abs(x)<2);
}
static Kind masonry(int x,int y,int z){
    unsigned n=dice(x*70581u^y*131u^z*9521u)&15;
    return n==2?CRACKED:n<5?MOSS_BRICK:SLATE;
}
static Kind vault(int x,int y,int z){
    /* y=0 is the level of the eye sockets. A double bottom keeps the
     * pool contained even where this room intersects a natural cave. */
    Kind stone=masonry(x,y,z);
    int a=abs(x);
    if(y==-2||y==6)return stone;
    if(a==7||z==6||z==-15){
        if(y>=1&&y<=3&&((a==7&&z%4==1)||(z==6&&a==4)))return BARS;
        return stone;
    }
    if(y==-1){
        if(a<=1&&abs(z)<=1)return LAVA;
        if(a==5&&abs(z)<3)return LAVA;
        return stone;
    }
    if(!y&&ring_coord(x,z))return END_FRAME;
    if(z==-6&&a>1)return y>0&&y<4&&a<5?BARS:stone;
    if(z==-6&&y>=4)return stone;
    if((a==4&&(z==-4||z==4||z==-8||z==-13))||
        (a==6&&z%4==0))return y==3?LAMP:stone;
    if(y==5&&((z&3)==0||a==5))return stone;
    if(y==4&&a==3&&(z==4||z==-4||z==-8||z==-13))return TORCH;
    if(z<=-9&&z>=-13&&a>=5&&y<=3)return BOOKS;
    if(y==0&&z==-13&&x==2)return TABLE;
    if(y==0&&z==-13&&x==-2)return CHEST;
    if(y==0&&z==-10&&a==3)return TORCH;
    if(y==0&&z==5&&a==0)return SPAWNER;
    if(y==0&&a==5&&abs(z)==3)return BARS;
    return AIR;
}
/* Streamed vaults can exist many windows away from the spawn point.
 * Match the pristine chest against its absolute column on first open. */
int vault_library(int x,int y,int z){
    return y==GATE_Y&&relative(x-GATE_X)==-2&&relative(z-GATE_Z)==-13;
}
void stock_library(Store *s){
    static const Stack library[]={{BOOK,4,.wear=0},{MCL_ARROW,16,.wear=0},{THREAD,3,.wear=0},{LAPIS,3,.wear=0},
        {BREAD,3,.wear=0},{EMERALD,2,.wear=0}};
    for(unsigned i=0;i<sizeof library/sizeof *library;i++)s->cells[(i*7)%27]=library[i];
}
void vault_column(Kind *p,int cx,int cz){
    int X=relative(16*cx-GATE_X),Z=relative(16*cz-GATE_Z);
    if(X>7||X+15< -7||Z>6||Z+15< -15)return;
    for(int z=limit(-15-Z,0,15);z<16&&z+Z<=6;z++){
        for(int x=limit(-7-X,0,15);x<16&&x+X<=7;x++){
            for(int y=-2;y<=6;y++)p[((y+GATE_Y)<<8)+(z<<4)+x]=vault(x+X,y,z+Z);
        }
    }
}
static void put(Level *w,int x,int y,int z,Kind k){
    int i=within(w,x,y,z)?address(w,x,y,z):-1;
    if(i>=0)w->blocks[i]=k;
}
static void brick(Level *w,int x,int y,int z,int sx,int sy,int sz,Kind k){
    for(int j=0;j<sy;j++)for(int i=0;i<sz;i++)for(int a=0;a<sx;a++)put(w,x+a,y+j,z+i,k);
}
static void overworld(Game *g){
    Level *w=g->world;if(w->land)return;
    int X,Y,Z;gate_location(g,&X,&Y,&Z);
    for(int x=-7;x<=7;x++)for(int z=-15;z<=6;z++)for(int y=-2;y<=6;y++)
        put(w,X+x,Y+y,Z+z,vault(x,y,z));
    /* Original generator maps contain their own ores and vegetation. The
     * small hand-built maps also need a way to reach the Nether in survival. */
    if(g->world_id<MAP_FLAT)return;
    if(g->world_id==MAP_SEEDED||g->world_id==MAP_DEPOT){
        for(int z=0;z<w->l;z++)for(int x=0;x<w->w;x++){
            unsigned r=dice(x*51979u+z*91939u+w->seed);
            if(abs(x-X)<9&&abs(z-Z)<17)continue;
            for(int y=2;y<20;y++){
                unsigned n=dice(r+y);
                if(block(w,x,y,z)==STONE){
                    if(y<11&&(n&127)==1)put(w,x,y,z,GOLD_ORE);
                    else if((n&63)==2)put(w,x,y,z,GRAVEL);
                    else if((n&255)==5)put(w,x,y,z,LAPIS_ORE);
                    else if((n&127)==3)put(w,x,y,z,REDSTONE_ORE);
                }else if(y<5&&!block(w,x,y,z))put(w,x,y,z,LAVA);
            }
        }
        return;
    }
    if(g->creative)return;
    int x=11,z=10;
    for(int i=0;i<12;i++){
        static const Kind seam[]={COAL_ORE,IRON_ORE,COAL_ORE,GRAVEL,IRON_ORE,DIAMOND_ORE,
            LAPIS_ORE,GOLD_ORE,REDSTONE_ORE,IRON_ORE,GOLD_ORE,EMERALD_ORE};
        brick(w,x+i,2,z,1,1,6,seam[i]);
    }
    brick(w,x,3,z+8,5,1,4,OBSIDIAN);
    if(g->world_id!=MAP_FLAT)return;
    brick(w,37,5,32,10,1,6,WATER);
    for(int j=0;j<10;j++){
        int a=50-(j*9)%23,b=39+j*5;
        brick(w,a-2,9,b-2,5,2,5,LEAVES);
        brick(w,a-1,11,b-1,3,1,3,LEAVES);
        brick(w,a,6,b,1,5,1,WOOD);
    }
}
static void nether(Game *g){
    Level *w=g->world;
    /* A basalt landing connected to the crimson forest, a bartering
     * outpost and a bridge to the fortress over the original lava sea. */
    for(int z=82;z<=113;z++)for(int x=89;x<=131;x++){
        int a=x-97,b=z-96;
        int d=a*a+b*b;
        if(d>100+(int)(dice(x+271u*z)&15))continue;
        int y=d<65?39:38;
        for(int j=31+(d>>4);j<=y;j++)
            put(w,x,j,z,(j<y-2&&((j*41+x+z)%21==0))?NETHER_GOLD:BRIMSTONE);
        if(d<75)brick(w,x,40,z,1,8,1,AIR);
        if(d>50&&d<65&&b!=0&&!(dice(z*1787u+x)&3))put(w,x,y,z,NETHER_GOLD);
    }
    brick(w,92,39,93,8,1,7,BLACKSTONE);
    for(int z=94;z<=97;z++)for(int y=39;y<=43;y++)
        put(w,93,y,z,y==39||y==43||z==94||z==97?OBSIDIAN:PORTAL);
    brick(w,98,39,88,7,1,6,BLACKSTONE);
    for(int x=98;x<=104;x+=6)for(int z=88;z<=93;z+=5){
        brick(w,x,31,z,1,13,1,BLACKSTONE);put(w,x,43,z,LAMP);
    }
    brick(w,98,44,88,7,1,6,BLACKSTONE);
    brick(w,99,40,89,5,4,4,AIR);
    brick(w,99,40,88,5,1,1,GOLD);
    put(w,99,40,90,CHEST);
    /* Arcade and bridge. Safely clear only the interior span. */
    brick(w,100,40,93,30,10,7,AIR);
    brick(w,100,38,93,30,2,7,NETHER_BRICKS);
    for(int x=101;x<=122;x++)for(int i=-1;i<=1;i+=2){
        int z=96+i*3;
        if(x%6==1){
            brick(w,x,29,z,2,16,1,NETHER_BRICKS);
            brick(w,x,44,93,2,1,7,NETHER_BRICKS);
            put(w,x,43,96,LAMP);
        }else if(x%6!=2)put(w,x,40,z,NETHER_FENCE);
    }
    for(int x=117;x<=131;x++)for(int z=88;z<=104;z++){
        brick(w,x,40,z,1,11,1,AIR);
        brick(w,x,37,z,1,3,1,NETHER_BRICKS);
        if((x==117||x==131||z==88||z==104)&&!(x==117&&abs(z-96)<3)){
            brick(w,x,40,z,1,6,1,NETHER_BRICKS);
            if(((x==117||x==131)?z:x)%4)brick(w,x,41,z,1,3,1,NETHER_FENCE);
        }
    }
    for(int x=117;x<=131;x+=7)for(int z=88;z<=104;z+=8){
        if(z==96&&x==117)continue;
        brick(w,x,30,z,1,16,1,NETHER_BRICKS);
        put(w,x,43,z,LAMP);
    }
    for(int z=89;z<=103;z+=14){
        brick(w,119,39,z,10,1,1,SOUL_SAND);brick(w,119,40,z,10,1,1,WART_CROP);
        brick(w,117,46,z-1,15,1,3,NETHER_BRICKS);
    }
    brick(w,123,40,94,5,1,5,NETHER_BRICKS);
    put(w,125,41,96,SPAWNER);put(w,119,40,101,CHEST);
    brick(w,118,46,95,13,1,3,NETHER_BRICKS);
    for(int z=92;z<=100;z+=8)for(int x=119;x<=129;x+=10){
        brick(w,x,40,z,1,7,1,NETHER_BRICKS);put(w,x,43,z,LAMP);
    }
    for(int z=90;z<=102;z++)for(int x=118;x<=130;x++)
        if(!(dice(x*129u+z)&15))put(w,x,35,z,NETHER_GOLD);
    g->spawn[NETHER]=g->player.at=(Vec){UNIT(96)+HALF,UNIT(40)+EYE+64,UNIT(96)+HALF};
    g->player.yaw=1170;g->player.pitch=-58;
}
/* Bedrock caps from the supplied End. One tower reached the export's
 * ceiling. Fit its cap and crystal entirely inside that same region. */
const uint8_t spire[SPIRES][3]={
    {139,80,96},{131,107,121},{109,76,137},{83,100,137},{61,97,121},
    {53,102,96},{61,80,71},{83,107,55},{109,100,55},{131,106,71}
};
static void end_island(Game *g){
    Level *w=g->world;
    for(int i=0;i<SPIRES;i++){
        int x=spire[i][0],y=spire[i][1],z=spire[i][2];
        put(w,x,y,z,BEDROCK);
        if(i==9)brick(w,x-5,y+1,z-5,11,w->h-y-1,11,AIR);
    }
    brick(w,123,71,94,5,1,5,OBSIDIAN);
    brick(w,123,72,94,5,4,5,AIR);
    g->spawn[END]=g->player.at=(Vec){UNIT(125)+HALF,UNIT(72)+EYE+64,UNIT(96)+HALF};
    g->player.yaw=3072;g->player.pitch=82;
}
void landmarks(Game *g){
    Land *l=g->world->land;
    if(g->region&&l&&l->natural>=LAND_CLIMATE){
        /* dimension_column already stamped every structure before player
         * deltas were applied. Never rebuild the fortress over an edit. */
        if(g->resume_land)return;
        int end=g->region==END;
        int x=(end?125:96)-l->ox,z=96-l->oz,y=end?72:40;
        if(!within(g->world,x,y,z))return;
        g->spawn[g->region]=g->player.at=(Vec){UNIT(x)+HALF,UNIT(y)+EYE+64,UNIT(z)+HALF};
        g->player.yaw=end?3072:1170;g->player.pitch=end?82:-58;
        return;
    }
    if(g->region==END)end_island(g);
    else if(g->region==NETHER)nether(g);
    else overworld(g);
}
