/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Mineclonia Smartbook port • integer terrain and offline regions */
#include "session.h"
#include "world_info.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>



const char *const map_names[MAP_COUNT]={
    "Oakwater","Snow Village","Birch woods","Savanna","Old spruce","Flat grass","Winter lodge","New terrain","Frontier","Millpond"};
const char *const map_files[MAP_COUNT]={
    "marsh.mcm","frost.mcm","birch.mcm","savanna.mcm","forest.mcm",NULL,NULL,NULL,NULL,NULL};
uint32_t crc32_data(const void *data,size_t n){return crc32_add(0,data,n);}
uint32_t crc32_add(uint32_t previous,const void *data,size_t n){
    static uint32_t table[256];
    if(!table[1])for(uint32_t x=0;x<256;x++){
        uint32_t t=x;for(int j=0;j<8;j++)t=(t>>1)^(t&1?0xedb88320u:0);
        table[x]=t;
    }
    const uint8_t *p=data;uint32_t crc=~previous;
    while(n--)crc=(crc>>8)^table[(crc^*p++)&255];
    return ~crc;
}
void setup(Game *g,Level *w){
    memset(g,0,sizeof *g);memset(w,0,sizeof *w);
    g->world=w;g->hud=1;g->range=24;g->mouse_x=200;g->mouse_y=120;
    g->preferred=0;g->world_seed=8505;g->light=15;g->look_speed=3;g->clock=7000;g->day_mode=0;g->sound=1;
    g->player.hp=20;g->player.hunger=20;g->player.saturation=5;g->player.air=300;
    g->active_store=-1;g->dig_index=-1;g->hit=-1;g->save_ok=1;
    memcpy(g->player_name,"Explorer",9);
}
void free_mesh(Level *w){
    if(w->chunks)for(int i=0;i<w->chunks_n;i++)release_chunk(w,w->chunks+i);
    free(w->chunks);w->chunks=NULL;w->allocated=0;
}
void free_world(Level *w){
    free(w->orient.v);free_travel_items(&w->personal);
    free_mesh(w);if(!scene||w->blocks!=scene->blocks)free(w->blocks);free(w->changed);
    if(w->land){free(w->land->approach);free(w->land->asleep);free(w->land->stored);}
    free(w->market);free(w->land);memset(w,0,sizeof *w);
}
int allocate_world(Level *w,int x,int y,int z){
    /* A tall column world still fits the original shared arena. Keep
     * the old dense-map and wire limits, even in a 384-high world. */
    int tall=y==LAND_TALL&&x==16*LAND_WIDTH&&z==16*LAND_WIDTH;
    if(x<8||y<8||z<8||x>MAX_WORLD||(!tall&&y>MAX_WORLD)||z>MAX_WORLD||((x|y|z)&7))return -1;
    Level t={.w=x,.h=y,.l=z,.layer=x*z,.count=x*y*z,.nx=(x+15)/16,.ny=(y+15)/16,.nz=(z+15)/16,
        .chunks_n=((x+15)/16)*((y+15)/16)*((z+15)/16)};
    /* Claim every possible write before a failed load could return.
     * A smaller level, including the title backdrop, cannot lower this. */
    if(scene&&worker.borrowed<(unsigned)t.count)worker.borrowed=(unsigned)t.count;
    t.blocks=scene?scene->blocks:calloc(t.count,sizeof(Kind));
    t.chunks=calloc(t.chunks_n,sizeof(Chunk));
    t.changed=calloc(1,(size_t)(t.count+7)/8);
    if(!t.blocks||!t.chunks||!t.changed){free_world(&t);return -1;}
    /* Every acquired slot is completely initialized by its generator.
     * Leave unused slots in the shared arena untouched. */
    free_world(w);*w=t;if(scene&&!tall)memset(t.blocks,0,t.count*sizeof(Kind));return 0;
}
#include "facing.inc"
/* MCM2 appends sorted little-endian position/direction words to the runs.
 * Their starting offset need not be word aligned on ARM926. The map CRC is
 * checked before this call. A failed parse discards the entire world. */
static int map_facing(Level *w,const uint8_t *p,size_t bytes){
    if(!bytes)return 0;
    size_t n=bytes/4;
    if(bytes%4||n>(size_t)w->count||n>65536)return -1;
    uint32_t *v=malloc(bytes);
    if(!v)return -1;
    for(size_t i=0;i<n;i++,p+=4){
        uint32_t x=p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
        uint32_t pos=x>>4,r=x&15;
        if(!r||r>7||pos>=(uint32_t)w->count||!w->blocks[pos]||
           (i&&pos<=(v[i-1]>>4))){
            free(v);return -1;
        }
        v[i]=x;
    }
    w->orient=(Orient){v,(unsigned)n,(unsigned)n};
    return 0;
}
static int unpack(Level *w,const char *file){
    int fd=asset_open(file);if(fd<0)return -1;
    struct stat st;int ok=-1;
    if(fstat(fd,&st)||st.st_size<36||st.st_size>32*1024*1024){close(fd);return -1;}
    const uint8_t *map=mmap(NULL,st.st_size,PROT_READ,MAP_PRIVATE,fd,0);close(fd);
    if(map==MAP_FAILED)return -1;
    const uint32_t *h=(const uint32_t*)map;
    const uint16_t *id=(const uint16_t*)(h+8);
    int v2=h[0]==0x324d434d;
    if((!v2&&h[0]!=0x314d434d)||h[1]!=CATALOG_ID||!h[5]||h[5]>256||32+2*h[5]>=st.st_size)goto done;
    const uint8_t *p=(const uint8_t*)(id+h[5]),*end=map+st.st_size;
    for(unsigned i=0;i<h[5];i++)if(id[i]>=ITEMS)goto done;
    if(crc32_data(p,(size_t)(end-p))!=h[7]||allocate_world(w,(int)h[2],(int)h[3],(int)h[4]))goto done;
    Kind *a=w->blocks;unsigned left=w->count;
    w->seed=h[6];w->base_crc=h[7];
    while(p<end&&left){
        unsigned k=*p++,run=0,shift=0;
        if(k>=h[5])goto bad;
        uint8_t b;
        do{
            if(p>=end||shift>21)goto bad;
            b=*p++;run|=(b&127u)<<shift;shift+=7;
        }while(b&128);
        if(!run||run>left)goto bad;
        Kind v=id[k];
        if(v)for(unsigned j=0;j<run;j++)a[j]=v;
        a+=run;left-=run;
    }
    if(left)goto bad;
    if(v2 ? map_facing(w,p,(size_t)(end-p)) : (p!=end||restore_village(w)))goto bad;
    ok=0;goto done;
bad:free_world(w);
done:munmap((void*)map,st.st_size);return ok;
}
static void set(Level *w,int x,int y,int z,Kind k){
    if(within(w,x,y,z))w->blocks[address(w,x,y,z)]=k;
}
static void cuboid(Level *w,int x,int y,int z,int dx,int dy,int dz,int kind){
    for(int i=0;i<dy;i++)for(int j=0;j<dz;j++)for(int k=0;k<dx;k++)set(w,x+k,y+i,z+j,(Kind)kind);
}
static void cabin(Level *w,int x,int y,int z){
    cuboid(w,x,y-2,z,9,3,7,STONE);
    for(int j=1;j<5;j++){
        for(int i=0;i<9;i++){
            int kind=i==0||i==8?SP_LOG:PLANK;
            int windows=((i==1||i==2||i==6||i==7)&&(j==2||j==3));
            if(i!=4||j==4)set(w,x+i,y+j,z,windows?(j==2?LAMP:GLASS):kind);
            set(w,x+i,y+j,z+6,windows?LAMP:kind);
        }
        for(int k=1;k<6;k++){
            int kind=k>=2&&k<=4&&j>=2&&j<=3?GLASS:PLANK;
            set(w,x,y+j,z+k,kind);set(w,x+8,y+j,z+k,kind);
        }
    }
    cuboid(w,x+1,y+4,z+1,7,1,5,PLANK);
    set(w,x+4,y+3,z+4,LAMP);
    for(int i=-1;i<=9;i++){
        int h=5+(5-abs(i-4))/2;
        for(int j=5;j<h;j++){
            set(w,x+i,y+j,z,BRICK);set(w,x+i,y+j,z+6,BRICK);
        }
        cuboid(w,x+i,y+h,z-1,1,1,9,SLATE);
        cuboid(w,x+i,y+h+1,z-1,1,1,9,SNOW);
    }
    cuboid(w,x+7,y+5,z+3,1,5,1,BRICK);
    cuboid(w,x+3,y,z-2,3,1,2,SP_LOG);
    for(int i=0;i<2;i++){
        cuboid(w,x+i*8,y+1,z-1,1,4,1,SP_LOG);
        set(w,x+2+i*4,y+4,z-1,LAMP);
    }
}
static void tree(Level *w,int x,int y,int z,unsigned seed){
    int h=4+(int)(seed%4);
    cuboid(w,x,y,z,1,h,1,SP_LOG);
    for(int i=0;i<h-1;i++){
        int r=i<2&&h>=5?2:i==h-2?0:1;
        for(int dz=-r;dz<=r;dz++)for(int dx=-r;dx<=r;dx++){
            if(abs(dx)+abs(dz)>r+1||(!dx&&!dz&&i<h-2))continue;
            set(w,x+dx,y+i+2,z+dz,i==h-2?SNOW:SP_LEAVES);
        }
    }
}
static unsigned hash(int x,int z){return dice((x*71563u)^(z*93377u)^0x14614749u);}
static void lodge(Level *w){
    enum {SIDE=64};
    int heights[SIDE][SIDE];
    for(int z=0;z<SIDE;z++)for(int x=0;x<SIDE;x++){
        int d=abs(x-32)+abs(z-23);
        int ridge=abs(x-32)*2+abs(z-25);
        int h=5+(ridge>32?(ridge-28)/8:0);
        if(d>13)h+=(sinq(x*97+z*65)*2+cosq(z*191-x*46))/ONE;
        h=bound(h,3,17);
        int stream=abs(x-(24+(sinq(z*107+1200)*3/ONE)));
        if(stream<5&&z<42)h=5;
        if(x>=33&&x<=48&&z>=23&&z<=36)h=5;
        if(x>27&&x<37&&z>8&&z<28)h=5;
        heights[z][x]=h;
        for(int y=0;y<=h;y++)set(w,x,y,z,y==0?BEDROCK:y==h?SNOW:y==h-1?SOIL:STONE);
        if(stream<=2&&z<40)set(w,x,h,z,ICE);
        if(x>=30&&x<=33&&z>=21&&z<=28)set(w,x,h,z,SPRUCES);
    }
    for(int z=2;z<SIDE-2;z++)for(int x=2;x<SIDE-2;x++){
        unsigned v=hash(x,z);
        if(v%67!=0)continue;
        if((x>20&&x<47&&z>7&&z<38)||block(w,x,heights[z][x],z)==ICE)continue;
        tree(w,x,heights[z][x]+1,z,v);
    }
    tree(w,28,6,23,1);tree(w,20,6,24,3);tree(w,46,6,24,2);
    tree(w,31,6,35,3);tree(w,26,6,32,0);
    cabin(w,35,6,27);
    cuboid(w,19,6,27,11,1,3,PLANK);
    for(int x=20;x<=29;x+=3)for(int z=27;z<=29;z+=2){
        cuboid(w,x,7,z,1,1,1,WOOD);set(w,x,8,z,x==20||x==29?LAMP:TRIM);
    }
}
static void seeded(Level *w,int flat,uint32_t seed){
    for(int z=0;z<w->l;z++)for(int x=0;x<w->w;x++){
        unsigned v=dice(hash(x,z)^seed);
        int h=flat?5:34+((sinq(x*38+(seed&4095))*6+cosq(z*47+(seed>>20))*5+sinq((x+z)*112)*2+cosq((x-z)*98))>>16);
        for(int y=0;y<=h;y++){
            Kind k=y==0?BEDROCK:y==h?(h>=32||flat?GRASS:SAND):y>=h-3?SOIL:STONE;
            if(k==STONE&&!flat){
                unsigned r=dice(v^(uint32_t)y);
                if((r&127)==0)k=y<11?DIAMOND_ORE:y<23?IRON_ORE:COAL_ORE;
                if(y>2&&y<22&&abs(sinq(x*108+y*220)+cosq(z*183-y*113)+sinq(x*47+z*122))>ONE*2)k=AIR;
            }
            set(w,x,y,z,k);
        }
        if(flat)continue;
        for(int y=h+1;y<=31;y++)set(w,x,y,z,WATER);
        if(h>32&&(v%61)==0&&abs(x-64)+abs(z-64)>5)tree(w,x,h+1,z,v);
        else if(h>32&&(v&7)==1)set(w,x,h+1,z,(v&16)?TALL_GRASS:(v&32)?POPPY:DANDELION);
    }
}
/* Millpond. The unmodified depot is terrain, not a thousand saved
 * player edits. Its equipment and vehicles spawn only in a new world. */
static void signal_post(Level *w,int x,int z){
    cuboid(w,x,36,z,1,2,1,SP_LOG);
    set(w,x,38,z,LAMP);set(w,x,39,z,SLAB);
}
static void millpond(Level *w){
    for(int z=38;z<=87;z++)for(int x=36;x<=90;x++){
        unsigned v=dice((unsigned)x*1261+z*93133+w->seed);
        int dx=x-64,dz=z-63;
        int bank=(dx*dx*8+dz*dz*13)+(int)(v%78)-40;
        int pond=bank<2000;
        int h=pond?35-(bank<1460?2:1):35;
        for(int y=29;y<=60;y++){
            Kind k=y>35?AIR:y>h?WATER:y==h?pond?(v%5?GRAVEL:SAND):GRASS:y>=h-2?SOIL:STONE;
            set(w,x,y,z,k);
        }
        if(!pond&&v%5==0)set(w,x,36,z,v%9?TALL_GRASS:v&1?POPPY:DANDELION);
    }
    for(int z=40;z<86;z+=4)for(int x=38;x<89;x+=4){
        unsigned r=dice(x*8841u+z*5213u+w->seed);
        int X=x+(r&1),Z=z+((r>>1)&1);
        if((X<45||X>82||Z>78||(Z<46&&(X<51||X>73)))&&r%3)tree(w,X,36,Z,r);
    }
    /* Two stops. The outer loop has a detection circuit and powered
     * sections with a nine-cell propagation bound. */
    for(int z=50;z<=75;z++)for(int x=48;x<=79;x++){
        int ew=z==50||z==75;
        if(x!=48&&x!=79&&!ew)continue;
        int d=ew?x-48:z-50;
        int power=ew?(d==5||d==18||d==27):(d==8||d==20);
        Kind k=ew?(d==15||d==23?SENSOR_RAIL:(d>=4&&d<=6)||(d>=17&&d<=20)||(d>=26&&d<=28)?BOOST_RAIL:RAIL):
            (d>=7&&d<=10)||(d>=19&&d<=21)?BOOST_RAIL:RAIL;
        if(!(d%4))cuboid(w,x,32,z,1,4,1,SP_LOG);
        set(w,x,35,z,power?RED_BLOCK:d%4?SP_WOOD:SP_LOG);
        set(w,x,36,z,k);
        if(k==SENSOR_RAIL){
            int f=z==50?-1:1;
            cuboid(w,x,35,z+(f<0?-2:1),1,1,2,PLANK);
            set(w,x,36,z+f,WIRE);set(w,x,36,z+2*f,RED_LAMP);
        }
    }
    /* A sheltered platform and a two-storey station house. */
    cuboid(w,52,35,41,18,1,9,PLANK);
    cuboid(w,52,36,41,18,5,7,AIR);
    cuboid(w,52,36,48,10,1,2,AIR);
    cuboid(w,64,36,49,6,1,1,AIR);
    for(int i=0;i<2;i++){
        int x=54+i*13;
        cuboid(w,x,36,42,1,5,5,SP_WOOD);
        cuboid(w,x,37,43,1,2,3,GLASS);
        cuboid(w,x,36,42,1,6,1,SP_LOG);
        cuboid(w,x,36,46,1,6,1,SP_LOG);
        signal_post(w,52+i*17,49);
    }
    cuboid(w,55,36,42,12,5,1,BIRCH_PLANK);
    cuboid(w,56,37,42,10,2,1,GLASS);
    cuboid(w,53,40,41,16,1,7,SP_WOOD);
    for(int j=0;j<4;j++)cuboid(w,53,41+j,41+j,16,1,7-2*j,BRICK);
    cuboid(w,66,41,44,1,5,1,COBBLE);
    for(int i=0;i<2;i++){
        set(w,61+i,36,43,BED_RED);set(w,61+i,36,44,BED_TOP);
        set(w,55+11*i,39,45,LAMP);
    }
    set(w,65,36,44,TABLE);set(w,65,36,43,SMITH);
    set(w,59,36,43,COMPOST);set(w,66,36,43,ANVIL);
    set(w,56,36,44,CHEST);set(w,56,37,44,HOPPER);set(w,56,38,44,CHEST);
    set(w,57,37,44,LEVER);set(w,57,36,44,COBBLE);
    set(w,58,36,44,FURNACE);set(w,58,37,44,HOPPER);set(w,58,38,44,CHEST);
    /* Birch islet at the bend in the lake. */
    for(int dx=-5;dx<=5;dx++)for(int dz=-4;dz<=4;dz++){
        int r=2*dx*dx+3*dz*dz+((dx*dz+5)&3);
        if(r>46)continue;
        cuboid(w,69+dx,33,61+dz,1,3,1,r>33?SAND:SOIL);
        if(r<=33)set(w,69+dx,36,61+dz,GRASS);
        if(r>7&&r<30&&(r&1))set(w,69+dx,37,61+dz,(r&4)?POPPY:TALL_GRASS);
    }
    for(int i=0;i<2;i++){
        int x=i?67:71,z=i?60:62;
        cuboid(w,x-2,40+i,z-2,5,2,5,BIRCH_LEAF);
        cuboid(w,x-1,42+i,z-1,3,1,3,BIRCH_LEAF);
        cuboid(w,x,37,z,1,5+i,1,BIRCH);
    }
    /* Docks and a landing at the far side of the loop. */
    cuboid(w,56,35,51,6,1,3,PLANK);
    cuboid(w,56,36,51,6,1,3,AIR);
    cuboid(w,56,35,54,2,1,5,SP_WOOD);
    cuboid(w,56,32,58,1,5,1,SP_LOG);
    cuboid(w,57,32,58,1,4,1,SP_LOG);
    set(w,56,37,58,TORCH);
    for(int z=54;z<=57;z++)for(int x=58;x<=62;x++){
        set(w,x,34,z,SAND);set(w,x,35,z,WATER);set(w,x,36,z,AIR);
    }
    cuboid(w,63,35,71,7,1,4,PLANK);
    cuboid(w,63,36,71,7,1,4,AIR);
    signal_post(w,64,73);signal_post(w,69,73);
    for(int i=0;i<3;i++){
        signal_post(w,46,52+10*i);signal_post(w,81,52+10*i);
    }
}
Fx ground_at(const Level *w,int x,int z){
    if((unsigned)x>=(unsigned)w->w||(unsigned)z>=(unsigned)w->l)return 0;
    for(int y=w->h-1;y>=0;y--){
        Kind k=block(w,x,y,z);
        if(solid(k)||liquid(k))return UNIT(y+1);
    }
    return 0;
}
static Vec spawn_at(const Level *w,int x0,int z0){
    for(int n=0;n<48;n++)for(int dz=-n;dz<=n;dz++)for(int dx=-n;dx<=n;dx++){
        if(abs(dx)!=n&&abs(dz)!=n)continue;
        int x=x0+dx,z=z0+dz;
        if(x<3||x>=w->w-3||z<3||z>=w->l-3)continue;
        int y0=w->region==NETHER?92:w->h-4;
        for(int y=y0;y>=1;y--){
            Kind k=block(w,x,y,z);
            if(!solid(k)&&!liquid(k))continue;
            if(k==CACTUS||magma(k)||k==LAMP||k==WEB)break;
            if((item[k].flags&(LIQUID|LEAF|LOGS))||k==BEDROCK){if(w->region!=NETHER)break;continue;}
            if(solid(block(w,x,y+1,z))||solid(block(w,x,y+2,z))||liquid(block(w,x,y+1,z)))continue;
            return (Vec){UNIT(x)+HALF,UNIT(y+1)+EYE+64,UNIT(z)+HALF};
        }
    }
    return (Vec){UNIT(w->w/2)+HALF,UNIT(w->h+2),UNIT(w->l/2)+HALF};
}
int generate(Game *g,int map,int region,uint32_t seed){
    if((unsigned)map>=MAP_COUNT||(unsigned)region>=REGIONS)return -1;
    Level *w=g->world;
    const char *file=region==NETHER?"nether.mcm":region==END?"end.mcm":map_files[map];
    if(region&&map==MAP_FRONTIER&&g->slot_prefix[0]){
        int cities=0,v=world_features(g,seed,NULL,&cities);
        if(v<1)return -1;
        if(v>=LAND_CLIMATE){
            if(frontier_dimension(g,region,seed,v,cities))return -1;
        }else if(seed_dimension(w,region,seed))return -1;
    }else if(file){
        if(unpack(w,file))return -1;
    }else if(map==MAP_FRONTIER){
        if(frontier_start(g,seed))return -1;
    }else{
        int side=map==MAP_WINTER?64:128;
        if(allocate_world(w,side,map==MAP_WINTER?40:80,side))return -1;
        w->seed=seed;w->base_crc=dice(seed+map*17u);
        if(map==MAP_WINTER)lodge(w);else seeded(w,map==MAP_FLAT,w->seed);
    }
    if(!region&&map==MAP_DEPOT)millpond(w);
    w->region=g->region=region;g->world_id=map;
    w->simulator=g->mode!=RUN_BENCH;
    if(region==OVERWORLD)g->seed=w->seed;
    g->rng=dice(w->seed^37901u)|1;
    static const int spawn[MAP_COUNT][4]={
        {97,73,250,-75},{137,18,350,-100},{95,89,320,-70},{89,104,910,-68},
        {96,96,390,-85},{64,64,0,-100},{32,15,40,-38},{64,64,390,-79},{80,80,10,-75},{58,47,213,-219}};
    int x=region==OVERWORLD?spawn[map][0]:region==END?125:96;
    int z=region==OVERWORLD?spawn[map][1]:96;
    if(region&&w->land){x-=g->extra.ox;z-=g->extra.oz;}
    /* Enter beneath the station canopy, not on the roof picked by
     * the ordinary sky-down search. The platform is always at y=36. */
    if(!region&&map==MAP_DEPOT)g->spawn[0]=(Vec){UNIT(58)+HALF,UNIT(36)+EYE,UNIT(47)+HALF};
    else if(!g->resume_land)g->spawn[region]=spawn_at(w,x,z);
    g->player.at=g->spawn[region];
    g->player.yaw=region==END?3072:spawn[map][2];g->player.pitch=spawn[map][3];
    if(!region&&w->land&&g->slot_prefix[0])g->player.yaw=dice(seed^0x5a13u)&4095;
    landmarks(g);
    g->player.vel=0;g->player.ground=1;g->player.fall=0;
    clear_overlays();
    memset(g->subtitles,0,sizeof g->subtitles);
    g->world_ready=1;g->dirty=1;g->active_store=-1;g->other_store=0;g->dig_index=-1;g->hit=-1;
    return 0;
}
void invalidate_all(Level *w){
    clear_overlays();
    /* Complete world replacement, e.g. save load. There is no valid
     * previous scene to retain while dirty geometry catches up. */
    for(int i=0;i<w->chunks_n;i++)release_chunk(w,w->chunks+i);
    memset(w->pending,0,sizeof w->pending);w->cursor=w->pending_count=0;
}
#ifdef CANCEL_PATCH
/* A short edit log belongs to one pending, already drawn section.
 * Save actual source locations, even for a neighbouring patch.
 * A collision, model update, new chunk, streamed column or ninth
 * distinct position invalidates the shortcut until the next rebuild.
 * No hash is used for the comparison itself. */
typedef struct {
    uintptr_t world;
    unsigned id,rows,count;
    unsigned pos[8];
    Kind before[8];
} EditRecord;
static EditRecord edits[128];
static EditRecord *record_for(unsigned id,int insert){
#ifdef SLICE_PATCH
    /* Four entries per set avoid dropping an otherwise usable journal
     * when neighbouring edits collide. Full id and world still checked. */
    static uint8_t cursor[32];
    unsigned set=(id*2654435761u)>>27;
    EditRecord *v=edits+4*set;
    for(unsigned i=0;i<4;i++)if(v[i].id==id)return v+i;
    return v+(insert?(cursor[set]++&3):0);
#else
    (void)insert;
    return &edits[(id*2654435761u)>>25];
#endif
}
static void record_edit(Level *w,unsigned id,const Chunk *part,int first,int at,Kind before){
    EditRecord *v=record_for(id,first);
    if(first){
        v->world=(uintptr_t)w;v->id=id;v->count=0;
        if(!part||!part->state||w->land||(part->cut_planes&(1u<<30)))return;
        v->rows=part->refresh;
    }else if(v->world!=(uintptr_t)w||v->id!=id||!v->count)return;
    if(at<0){v->count=0;return;}
    for(unsigned j=0;j<v->count;j++)if(v->pos[j]==(unsigned)at)return;
    if(v->count>=8){v->count=0;return;}
    v->pos[v->count]=(unsigned)at;v->before[v->count++]=before;
}
#ifdef SLICE_PATCH
/* Borrow the immutable journal only while this dirty patch is rebuilt.
 * A collision or a nonlocal model has already invalidated its count. */
unsigned patch_log(const Level *w,unsigned id,const Chunk *part,
                   uint32_t *rows,const unsigned **pos,const Kind **before){
    const EditRecord *v=record_for(id,0);
    if(w->land||!part->state||!v->count||v->world!=(uintptr_t)w||v->id!=id)return 0;
    *rows=v->rows;*pos=v->pos;*before=v->before;
    return v->count;
}
#endif
int unchanged_patch(Level *w,unsigned id,Chunk *part){
    EditRecord *v=record_for(id,0);
    if(w->land||!part->state||!v->count||v->world!=(uintptr_t)w||v->id!=id)return 0;
    for(unsigned j=0;j<v->count;j++){
        unsigned p=v->pos[j];
#ifdef SLICE_PATCH
        p=address(w,p&255,(p>>8)&255,p>>16);
#endif
        if(w->blocks[p]!=v->before[j])return 0;
    }
    part->refresh=v->rows;part->changes=0;part->dirty=0;
    return 1;
}
#endif
static void touch(Level *w,int x,int y,int z,int at,Kind before){
    if(!within(w,x,y,z))return;
    unsigned i=index3(w,x>>4,y>>4,z>>4);
    if(i>=(unsigned)w->chunks_n)return;
    Chunk *c=w->chunks+i;
    if(!c->state)return; /* first load will read the latest blocks */
    uint32_t bit=1u<<(i&31);
    if(!(w->pending[i>>5]&bit)){
        /* notify_change visits the edited cell before its neighbors.
         * On an empty queue show that cell next, even across a chunk
         * boundary. Never jump ahead of a pending edit in a busy world. */
        if(!w->pending_count)w->cursor=(unsigned)i;
        w->pending[i>>5]|=bit;w->pending_count++;
    }
    unsigned child=((x>>3)&1)|((y>>2)&2)|((z>>1)&4);
#ifdef CANCEL_PATCH
    record_edit(w,i*8+child,c->patches?c->patches+child:NULL,!(c->dirty&(1u<<child)),at,before);
#endif
    c->dirty|=(uint8_t)(1u<<child);
#ifndef FULL_PATCH_SCAN
    if(c->patches){
        /* All six ordinary faces depend only on an adjacent cell.
         * The centre's row contains both X neighbours. mark_mesh
         * separately queues the other patch at any crossed boundary. */
        unsigned row=(unsigned)((y&7)*4+((z&7)>>1));
        uint32_t pair=1u<<row;
        if((z&7)!=0 && !(z&1))pair|=1u<<(row-1);
        if((z&7)!=7 && (z&1))pair|=1u<<(row+1);
        Chunk *patch=c->patches+child;
#ifndef PATCH_ROWS_ONLY
        /* Store up to two distinct local coordinates without making
         * the chunk descriptor larger. Bits 2 and 3 hold their high
         * bits. Count three forces the normal row scan. A mask already
         * present on the first edit denotes a dynamic block model. */
        unsigned n=patch->changes&3;
        if(n<3){
            unsigned p=(x&7)|((y&7)<<3)|((z&7)<<6);
            if(!n&&patch->refresh)patch->changes=3;
            else {
                unsigned j=0;
                while(j<n&&(patch->change[j]|(((patch->changes>>(j+2))&1u)<<8))!=p)j++;
                if(j==n){
                    if(n<2)patch->change[n]=(uint8_t)p;
                    patch->changes=(uint8_t)((patch->changes+1)|((p>>8)<<(n+2)));
                }
            }
        }
#endif
        patch->refresh|=pair|((1u<<row)<<4)|((1u<<row)>>4);
    }
#endif
}
static void notify_change(Level *w,int x,int y,int z,int at,Kind before){
#ifdef SLICE_PATCH
    /* One coordinate byte per axis avoids integer divides when recovering
     * the edited cell. Frontier columns never use this shortcut. */
    _Static_assert(MAX_WORLD<=256,"packed edit coordinates");
    if(at>=0)at=x|(y<<8)|(z<<16);
#endif
    touch(w,x,y,z,at,before);
    if(!(x&7))touch(w,x-1,y,z,at,before);
    if((x&7)==7)touch(w,x+1,y,z,at,before);
    if(!(z&7))touch(w,x,y,z-1,at,before);
    if((z&7)==7)touch(w,x,y,z+1,at,before);
    if(!(y&7))touch(w,x,y-1,z,at,before);
    if((y&7)==7)touch(w,x,y+1,z,at,before);
}
int place(Level *w,int x,int y,int z,unsigned k){
    if(!within(w,x,y,z)||k>=ITEMS||(k&&!(item[k].flags&NODE)))return 0;
    /* Padding columns are addressable so the renderer sees empty space
       beyond the world edge. Never let edits or liquids dirty them. */
    const Land *l=w->land;
    if(l&&l->natural>=LAND_CLIMATE&&
       ((unsigned)(l->ox+x+WORLD_EDGE)>=2u*WORLD_EDGE||
        (unsigned)(l->oz+z+WORLD_EDGE)>=2u*WORLD_EDGE))return 0;
    int i=address(w,x,y,z);
    if(i<0||w->blocks[i]==k)return 0;
    Kind prior=w->blocks[i];
    int prev=w->simulator?device_change(w,i,prior,k):0;
    if(prev<0)return 0;
    if(is_sign(prior))release_sign(w,i);
    mark_column(w,i);
    int split=chest_half(prior)&&chest_base(k)!=chest_base(prior)?chest_neighbour(w,i):-1;
    int same_chest=chest_base(prior)&&chest_base(k)==chest_base(prior);
    if(w->orient.n&&!same_chest&&!(is_vault(prior)&&is_vault(k))&&(!shape_id[prior]||(shape_id[k]>>3)!=(shape_id[prior]>>3)))set_heading(&w->orient,i,0);
    w->blocks[i]=(Kind)k;w->edited=1;w->stamp++;
    if(split>=0){
        int a,b,c;coords(w,split,&a,&b,&c);place(w,a,b,c,chest_base(prior));
    }
    w->changed[i>>3]|=(uint8_t)(1u<<(i&7));
    if(w->simulator&&(!k||liquid(k)||liquid(prior)))flow_wake(w,x,y,z,prior,k);
    if(w->simulator&&(w->wiring.watch||w->wiring.actuators||prev))watch_change(w,x,y,z,prior,k,prev-1);
#ifdef CANCEL_PATCH
#if defined(CROWD_FLAKES) && defined(SLICE_PATCH)
    /* Only removals qualify. New snow, nonlocal models, journal
     * overflow and sparse worlds retain their existing slow path. */
    if((prior==SNOW_DUST||ordinary_edit(prior))&&ordinary_edit(k))notify_change(w,x,y,z,i,prior);
#else
    if(ordinary_edit(prior)&&ordinary_edit(k))notify_change(w,x,y,z,i,prior);
#endif
    else
#endif
    mark_mesh(w,x,y,z);
    return 1;
}
void mark_mesh(Level *w,int x,int y,int z){
    notify_change(w,x,y,z,-1,AIR);
}
