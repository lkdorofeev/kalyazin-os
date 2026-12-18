/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Rolling terrain for SDW5/6. A sample is independent of chunk loading
 * order. All X/Z values are absolute. Y is a positive array index here
 * and converts to an altitude with WORLD_FLOOR at the UI and cave API. */
#include "climate_names.inc"

/* Surface 27..348, biome 0..67, distance 0..1024 and interpolated
 * noise -128..127. Two words per sample on the target. */
typedef struct {int16_t y,bio,distance;int8_t grain,detail;} Earth;
_Static_assert(sizeof(Earth)==8,"earth sample");
static int snowfield(int b){
    switch(b){
    case BIO_SNOWY_PLAINS:case BIO_SNOWY_TAIGA:case BIO_SNOWY_BEACH:
    case BIO_SNOWY_SLOPES:case BIO_GROVE:case BIO_ICE_SPIKES:
    case BIO_FROZEN_RIVER:case BIO_FROZEN_OCEAN:case BIO_DEEP_FROZEN_OCEAN:
    case BIO_JAGGED_PEAKS:case BIO_FROZEN_PEAKS:return 1;
    default:return 0;
    }
}
static int dryland(int b){
    return b==BIO_DESERT||b==BIO_BADLANDS||b==BIO_WOODED_BADLANDS||b==BIO_ERODED_BADLANDS;
}
static int warmplain(int b){
    return b==BIO_SAVANNA||b==BIO_SAVANNA_PLATEAU||b==BIO_WINDSWEPT_SAVANNA;
}
static int rainforest(int b){
    return b==BIO_SPARSE_JUNGLE||b==BIO_JUNGLE||b==BIO_BAMBOO_JUNGLE;
}
static int firwood(int b){
    return b==BIO_TAIGA||b==BIO_OLD_GROWTH_PINE_TAIGA||b==BIO_OLD_GROWTH_SPRUCE_TAIGA;
}
static int habitat_of(int b){
    if(snowfield(b)||firwood(b))return TAIGA;
    if(dryland(b))return DESERT;
    if(b==BIO_STONY_PEAKS||b==BIO_WINDSWEPT_HILLS||b==BIO_WINDSWEPT_GRAVELLY_HILLS||
       b==BIO_WINDSWEPT_FOREST||b==BIO_MEADOW)return MOUNTAINS;
    return PLAINS;
}
static int sea_family(int t,int deep){
    if(t< -54)return deep?BIO_DEEP_FROZEN_OCEAN:BIO_FROZEN_OCEAN;
    if(t< -16)return deep?BIO_DEEP_COLD_OCEAN:BIO_COLD_OCEAN;
    if(t<23)return deep?BIO_DEEP_OCEAN:BIO_OCEAN;
    return t>56&&!deep?BIO_WARM_OCEAN:deep?BIO_DEEP_LUKEWARM_OCEAN:BIO_LUKEWARM_OCEAN;
}
/* A 16-wide patch touches at most two adjacent cells on each axis.
 * The unwarped detail field covers exactly two 8-wide cells. The
 * displaced fields span at most [-16,+30] (32-wide cells or larger),
 * and the river spans [-24,+37] in 128-wide cells. Reuse their nine
 * lattice corners, with the original fixed-point interpolation order. */
enum { CL_DX,CL_DZ,CL_HEAT,CL_BREEZE,CL_RAIN,CL_DAMP,CL_COAST,CL_SHELF,
       CL_RIDGE,CL_FLOW,CL_DETAIL,CL_LAYERS };
static const struct {uint16_t salt;uint8_t power,pad;} cl_layer[CL_LAYERS]={
    {0x53bb,5,0},{0x993a,5,0},{923,8,16},{294,6,16},{1516,7,16},
    {153,5,16},{712,8,16},{4281,6,16},{2,7,16},{5511,7,24},{391,3,0}
};
typedef struct {int origin;uint8_t corner[9];} Lattice;
static void climate_grid(Lattice *g,unsigned seed,int x0,int z0){
    for(int i=0;i<CL_LAYERS;i++){
        int p=cl_layer[i].power,d=cl_layer[i].pad;
        int a=(x0-d)>>p,b=(z0-d)>>p;
        g[i].origin=a+3*b;
        for(int z=0;z<3;z++)for(int x=0;x<3;x++)
            g[i].corner[z*3+x]=field(seed+cl_layer[i].salt,a+x,b+z)&255;
    }
}
/* ease(i), i=0..255, for the two axes of all 11 fields. */
static const uint8_t cl_curve[256]={
      0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  1,  1,  1,  1,  2,  2,
      2,  3,  3,  4,  4,  4,  5,  5,  6,  6,  7,  7,  8,  9,  9, 10,
     11, 11, 12, 13, 13, 14, 15, 16, 16, 17, 18, 19, 20, 20, 21, 22,
     23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38,
     40, 41, 42, 43, 44, 45, 46, 48, 49, 50, 51, 53, 54, 55, 56, 58,
     59, 60, 61, 63, 64, 65, 67, 68, 69, 71, 72, 74, 75, 76, 78, 79,
     81, 82, 83, 85, 86, 88, 89, 90, 92, 93, 95, 96, 98, 99,101,102,
    104,105,107,108,110,111,113,114,116,117,119,120,122,123,125,126,
    128,129,130,132,133,135,136,138,139,141,142,144,145,147,148,150,
    151,153,154,156,157,159,160,162,163,165,166,167,169,170,172,173,
    175,176,177,179,180,181,183,184,186,187,188,190,191,192,194,195,
    196,197,199,200,201,202,204,205,206,207,209,210,211,212,213,214,
    216,217,218,219,220,221,222,223,224,225,226,227,228,229,230,231,
    232,233,234,235,235,236,237,238,239,239,240,241,242,242,243,244,
    245,245,246,246,247,248,248,249,249,250,250,251,251,251,252,252,
    253,253,253,254,254,254,254,255,255,255,255,255,255,255,255,255,
};
static inline __attribute__((always_inline)) int cl_noise(const Lattice *g,unsigned seed,int x,int z,int i){
    int p=cl_layer[i].power;
    if(!g)return noise(seed+cl_layer[i].salt,x,z,p);
    int u=cl_curve[((unsigned)x<<(8-p))&255],v=cl_curve[((unsigned)z<<(8-p))&255];
    const uint8_t *c=g[i].corner+((x>>p)+3*(z>>p)-g[i].origin);
    return mix(mix(c[0],c[1],u),mix(c[3],c[4],u),v)-128;
}
/* Temperature, moisture and highlands have separate watersheds. Surface
 * detail is finer than any of them. The two offsets bend the river
 * contour as it descends into the sea, including through chunk corners. */
static Earth earth_sample(unsigned seed,int x,int z,int distance,const Lattice *g){
    if(distance<=20)return (Earth){SURFACE_TOWN,BIO_PLAINS,distance,0,0};
    int sea=SURFACE_SEA;
    int u=cl_noise(g,seed,x,z,CL_DX),v=cl_noise(g,seed,x,z,CL_DZ);
    int X=x+(u>>3),Z=z+(v>>3);
    int temp=mix(cl_noise(g,seed,X,Z,CL_HEAT),cl_noise(g,seed,X,Z,CL_BREEZE),50);
    int wet=mix(cl_noise(g,seed,X,Z,CL_RAIN),cl_noise(g,seed,X,Z,CL_DAMP),46);
    int coast=mix(cl_noise(g,seed,X,Z,CL_COAST),cl_noise(g,seed,X,Z,CL_SHELF),68);
    int ridge=cl_noise(g,seed,X,Z,CL_RIDGE);
    int flow=abs(cl_noise(g,seed,X+(v>>4),Z+(u>>4),CL_FLOW));
    int detail=cl_noise(g,seed,x,z,CL_DETAIL);
    int y=sea+3+((coast*40+u*11+detail*4)>>8);
    int b=BIO_PLAINS,edge=limit((coast+28)*6,0,256);
    int lift=limit(ridge-13,0,120),steep=abs(v);
    /* Broad hills become broken ridges at higher uplift. The smooth
     * coastal weight also lets cliffs meet the water in rocky areas. */
    int high=(lift*(100+steep+((detail+128)>>2))+lift*lift*2)>>8;
    y+=(edge*high)>>8;
    if(coast< -22)y-=(3*(-22-coast))>>3;
    int mesa=temp>35&&wet< -29;
    int island=coast< -24&&ridge< -40&&v>23;
    int swale=wet>52&&y<sea+12&&coast> -24&&ridge<29;
    if(island){
        int shelf=limit((-24-coast)*14,0,256);
        shelf=(shelf*limit((-40-ridge)*12,0,256))>>8;
        shelf=(shelf*limit((v-23)*10,0,256))>>8;
        y=mix(y,sea+8+(detail>>5),shelf);
    }
    if(mesa&&y>sea){
        int uplift=limit((temp-35)*17,0,256)*limit((-29-wet)*14,0,256)>>8;
        uplift=uplift*limit((y-sea)*22,0,256)>>8;
        int hoodoo=u>20?limit((u-20)*4,0,256):0;
        int capped=limit(7+((v+100)>>3),2,28);
        y+=(uplift*(capped+((hoodoo*limit(detail-12,0,68))>>9)))>>8;
    }
    if(swale){
        int flat=limit((wet-52)*13,0,256)*limit((sea+12-y)*32,0,256)>>8;
        y=mix(y,sea+(u>>5),flat);
    }
    int river=0;
    if(flow<17&&coast> -31&&ridge<55&&!island){
        int cut=limit((17-flow)*22,0,256);
        cut=cut*limit((55-ridge)*12,0,256)>>8;
        cut=cut*limit((coast+31)*19,0,256)>>8;
        int bed=sea-5+(flow*flow>>5);
        if(bed<y)y=mix(y,bed,cut);
        river=flow<9&&y<sea&&coast> -18;
    }
    if(distance<52)y=mix(SURFACE_TOWN,y,ease((distance-20)<<3));
    if(distance<24)b=BIO_PLAINS;
    else if(river&&y<sea)b=temp< -43?BIO_FROZEN_RIVER:BIO_RIVER;
    else if(island&&y>=sea)b=BIO_MUSHROOM_FIELDS;
    else if(swale&&y>=sea-3&&y<=sea+4)b=temp>18?BIO_MANGROVE_SWAMP:BIO_SWAMP;
    else if(y<sea)b=sea_family(temp,y<sea-16);
    else if(y<=sea+2&&coast<20)b=temp< -44?BIO_SNOWY_BEACH:ridge>32?BIO_STONY_SHORE:BIO_BEACH;
    else if(y>=sea+51)b=temp>16?BIO_STONY_PEAKS:wet< -8?BIO_JAGGED_PEAKS:BIO_FROZEN_PEAKS;
    else if(y>sea+26&&temp< -22)b=y>sea+37||wet<0?BIO_SNOWY_SLOPES:BIO_GROVE;
    else if(temp< -52)b=wet> -8?BIO_SNOWY_TAIGA:ridge>1?BIO_ICE_SPIKES:BIO_SNOWY_PLAINS;
    else if(mesa)b=u>20?BIO_ERODED_BADLANDS:ridge>8?BIO_WOODED_BADLANDS:BIO_BADLANDS;
    else if(temp>36&&wet<6)b=BIO_DESERT;
    else if(temp>27&&wet>27)b=wet<47?BIO_SPARSE_JUNGLE:u>18?BIO_BAMBOO_JUNGLE:BIO_JUNGLE;
    else if(temp>28)b=y>sea+31?BIO_WINDSWEPT_SAVANNA:y>sea+14?BIO_SAVANNA_PLATEAU:BIO_SAVANNA;
    else if(y>sea+26||ridge>45){
        if(ridge>51&&wet>18)b=BIO_WINDSWEPT_FOREST;
        else if(wet< -19)b=steep>48?BIO_WINDSWEPT_GRAVELLY_HILLS:BIO_WINDSWEPT_HILLS;
        else b=wet>12&&temp> -7?BIO_CHERRY_GROVE:BIO_MEADOW;
    }else if(temp< -22){
        if(wet< -32)b=BIO_SNOWY_PLAINS;
        else if(wet<16)b=BIO_TAIGA;
        else b=u<0?BIO_OLD_GROWTH_PINE_TAIGA:BIO_OLD_GROWTH_SPRUCE_TAIGA;
    }else if(wet>45)b=ridge>9?BIO_PALE_GARDEN:BIO_DARK_FOREST;
    else if(wet>20)b=u>30?BIO_OLD_GROWTH_BIRCH_FOREST:u< -30?BIO_DAPPLED_FOREST:BIO_BIRCH_FOREST;
    else if(wet> -9)b=v>35?BIO_FLOWER_FOREST:BIO_FOREST;
    else if(wet> -24&&u>24)b=BIO_SUNFLOWER_PLAINS;
    return (Earth){limit(y,27,LAND_TALL-36),b,distance,u,detail};
}
static Earth earth_at(unsigned seed,int x,int z,int structures){
    int distance=1024;
    if(structures){
        int dx,dz;settlement(seed,x,z,&dx,&dz);
        distance=greater(abs(dx),abs(dz));
    }
    return earth_sample(seed,x,z,distance,NULL);
}
int climate_height(unsigned seed,int x,int z,int structures){
    return earth_at(seed,x,z,structures).y;
}
int surface_biome(unsigned seed,int x,int z,int structures){
    return earth_at(seed,x,z,structures).bio;
}
int climate_habitat(unsigned seed,int x,int z,int structures){
    return habitat_of(surface_biome(seed,x,z,structures));
}
int current_biome(const Game *g,int x,int y,int z){
    const Level *w=g->world;
    if(!w||!w->land||w->land->natural<LAND_CLIMATE)return -1;
    x+=g->extra.ox;z+=g->extra.oz;
    if(w->region){
        int i=dimension_biome(w->region,w->seed,x,z);
        return (unsigned)i<sizeof other_biomes?other_biomes[i]:BIO_THE_VOID;
    }
    if(w->land->natural==LAND_VOID)return BIO_THE_VOID;
    if(w->land->natural==LAND_LEVEL)return BIO_PLAINS;
    Earth a=earth_at(w->seed,x,z,generated_structures(w->land));
    if(y<a.y-1&&y<=SURFACE_SEA+16){
        unsigned i=underground_type(w->seed,x,y+WORLD_FLOOR,z);
        if(i&&i<sizeof cave_biomes)return cave_biomes[i];
    }
    return a.bio;
}
int seasonal_climate(const Game *g,int x,int y,int z){
    if(!g->world||g->world->region||!g->world->land||
       g->world->land->natural<LAND_CLIMATE||g->world->land->natural>=LAND_VOID)return 0;
    int b=surface_biome(g->world->seed,x+g->extra.ox,z+g->extra.oz,generated_structures(g->world->land));
    if(snowfield(b)||firwood(b)||b==BIO_COLD_OCEAN||b==BIO_DEEP_COLD_OCEAN||y>SURFACE_SEA+93)return -1;
    return dryland(b)||rainforest(b)||warmplain(b)||b==BIO_MANGROVE_SWAMP||b==BIO_WARM_OCEAN;
}
static Relief expanded_relief(unsigned seed,int x,int z){
    Earth s=earth_at(seed,x,z,1);
    int zone=s.bio==BIO_MANGROVE_SWAMP||s.bio==BIO_SWAMP?Z_MARSH:
        rainforest(s.bio)?Z_MIXED:s.bio==BIO_BIRCH_FOREST?Z_BIRCH:Z_PLAIN;
    return (Relief){s.y-(SURFACE_SEA-SEA),zone,habitat_of(s.bio),s.distance};
}
uint16_t climate_color(unsigned seed,int x,int z,int structures){
    static const uint32_t pigments[BIO_COUNT]={
        [BIO_BADLANDS]=0xc47144,
        [BIO_BAMBOO_JUNGLE]=0x698632,
        [BIO_BEACH]=0xe0c786,
        [BIO_BIRCH_FOREST]=0x78a94b,
        [BIO_CHERRY_GROVE]=0xe8a4bb,
        [BIO_COLD_OCEAN]=0x4378a7,
        [BIO_DAPPLED_FOREST]=0xa89b45,
        [BIO_DARK_FOREST]=0x345831,
        [BIO_DEEP_COLD_OCEAN]=0x224970,
        [BIO_DEEP_FROZEN_OCEAN]=0x8fbdd6,
        [BIO_DEEP_LUKEWARM_OCEAN]=0x257aa0,
        [BIO_DEEP_OCEAN]=0x295689,
        [BIO_DESERT]=0xe7bf69,
        [BIO_ERODED_BADLANDS]=0xb95e34,
        [BIO_FLOWER_FOREST]=0x99b74e,
        [BIO_FOREST]=0x578a39,
        [BIO_FROZEN_OCEAN]=0xa2cee5,
        [BIO_FROZEN_PEAKS]=0xf7fbfc,
        [BIO_FROZEN_RIVER]=0x9ed5f9,
        [BIO_GROVE]=0x83a6a2,
        [BIO_ICE_SPIKES]=0xb9dfef,
        [BIO_JAGGED_PEAKS]=0xa4a9a9,
        [BIO_JUNGLE]=0x397827,
        [BIO_LUKEWARM_OCEAN]=0x399bc2,
        [BIO_MANGROVE_SWAMP]=0x546531,
        [BIO_MEADOW]=0x9fb956,
        [BIO_MUSHROOM_FIELDS]=0x9b798c,
        [BIO_OCEAN]=0x3d80bc,
        [BIO_OLD_GROWTH_BIRCH_FOREST]=0x82a942,
        [BIO_OLD_GROWTH_PINE_TAIGA]=0x506344,
        [BIO_OLD_GROWTH_SPRUCE_TAIGA]=0x3a6451,
        [BIO_PALE_GARDEN]=0xb1b59e,
        [BIO_PLAINS]=0x92b35c,
        [BIO_RIVER]=0x3374af,
        [BIO_SAVANNA]=0xb8b354,
        [BIO_SAVANNA_PLATEAU]=0xad964a,
        [BIO_SNOWY_BEACH]=0xe3eff4,
        [BIO_SNOWY_PLAINS]=0xdae9f2,
        [BIO_SNOWY_SLOPES]=0xeff5f9,
        [BIO_SNOWY_TAIGA]=0x80a198,
        [BIO_SPARSE_JUNGLE]=0x78a343,
        [BIO_STONY_PEAKS]=0x8d8e86,
        [BIO_STONY_SHORE]=0x939893,
        [BIO_SUNFLOWER_PLAINS]=0xc4be56,
        [BIO_SWAMP]=0x637843,
        [BIO_TAIGA]=0x41734c,
        [BIO_WARM_OCEAN]=0x4fbcb3,
        [BIO_WINDSWEPT_FOREST]=0x64824e,
        [BIO_WINDSWEPT_GRAVELLY_HILLS]=0x97948d,
        [BIO_WINDSWEPT_HILLS]=0x879360,
        [BIO_WINDSWEPT_SAVANNA]=0xb8a94d,
        [BIO_WOODED_BADLANDS]=0x9b683d,
    };
    Earth s=earth_at(seed,x,z,structures);
    unsigned c=s.distance<=19?0xc89c62:pigments[s.bio];
    int shade=limit(222+(s.y-SURFACE_SEA)+((s.detail+64)>>3),173,284);
    int r=limit((int)(c>>16)*shade>>8,0,255),g=limit((int)((c>>8)&255)*shade>>8,0,255);
    int b=limit((int)(c&255)*shade>>8,0,255);
    return (uint16_t)(((r&248)<<8)|((g&252)<<3)|(b>>3));
}
void climate_origin(unsigned seed,int structures,int *x,int *z){
    unsigned draw=dice(seed^0x83f521a4u);
    *x=0;*z=0;
    for(int i=0;i<192;i++){
        draw=dice(draw+0x9e3779b9u);
        int a=((int)(draw%43)-21)*16,b=((int)((draw>>12)%43)-21)*16;
        Earth s=earth_at(seed,a,b,structures);
        if(s.distance<34||s.y<=SURFACE_SEA+2||s.y>SURFACE_SEA+46||
           (structures&&wild_shaft(a,b,5))||underground_entrance(seed,a,b,WORLD_SEA)>WORLD_FLOOR)continue;
        if(abs(climate_height(seed,a+4,b,structures)-s.y)>3||
           abs(climate_height(seed,a,b+4,structures)-s.y)>3)continue;
        *x=a;*z=b;return;
    }
    if(structures){
        int u,v;settlement(seed,0,0,&u,&v);*x=-u;*z=-v;
    }
}

/* Material strata and small features use separate hash salts. Changing
 * flowers cannot move a shoreline, tunnel, ore vein or tree. */
enum {
    EC_PODZOL=822,EC_MYCELIUM=817,EC_COARSE=685,EC_MUD=1536,EC_SNOW_TURF=696,
    EC_ROOTS=1419,EC_KELP=1744,EC_GRASS=1914,EC_LILY=1304,EC_MOSS=1929,EC_HANG=1927,
    EC_CAP=1671,EC_STEM=1672,EC_BROWN=1602,EC_BROWN_STEM=1603,EC_SPORE=1605,
    EC_JUNGLE=3359,EC_MANGROVE=3360,EC_PALE=3362,EC_DARK=3358,EC_WILD=3323,
    EC_DARK_LEAF=3321,EC_MANGROVE_LEAF=3325,EC_PALE_LEAF=3329,EC_ICE=820
};
static Kind terrain_cap(Earth s,unsigned r){
    int b=s.bio;
    if(b==BIO_MUSHROOM_FIELDS)return EC_MYCELIUM;
    if(b==BIO_SWAMP||b==BIO_MANGROVE_SWAMP)return s.y<SURFACE_SEA||s.detail<17?EC_MUD:GRASS;
    if(b==BIO_DESERT||b==BIO_BEACH||b==BIO_SNOWY_BEACH||b==BIO_WARM_OCEAN||
       b==BIO_LUKEWARM_OCEAN||b==BIO_DEEP_LUKEWARM_OCEAN)return SAND;
    if(b==BIO_STONY_SHORE||b==BIO_STONY_PEAKS)return s.detail< -56?GRAVEL:s.detail>90?UG_CALCITE:STONE;
    if(b==BIO_FROZEN_PEAKS)return s.detail< -15?EC_ICE:SNOW;
    if(b==BIO_JAGGED_PEAKS)return s.detail> -23?STONE:SNOW;
    if(b==BIO_SNOWY_SLOPES||b==BIO_ICE_SPIKES)return SNOW;
    if(s.y<SURFACE_SEA)return s.grain< -42?CLAY:s.detail>38?SAND:GRAVEL;
    if(b==BIO_WOODED_BADLANDS)return s.detail<0?EC_COARSE:GRASS;
    if(dryland(b))return Z_RED_SAND;
    if(b==BIO_WINDSWEPT_GRAVELLY_HILLS)return s.detail<61?GRAVEL:STONE;
    if(b==BIO_WINDSWEPT_HILLS&&s.detail<2)return STONE;
    if(b==BIO_WINDSWEPT_SAVANNA&&s.detail<30)return s.detail< -40?STONE:EC_COARSE;
    if(b==BIO_PALE_GARDEN&&s.detail<48)return EC_MOSS;
    if((b==BIO_OLD_GROWTH_SPRUCE_TAIGA||b==BIO_OLD_GROWTH_PINE_TAIGA)&&s.detail<41)
        return !(r&7)?EC_COARSE:EC_PODZOL;
    return snowfield(b)?EC_SNOW_TURF:GRASS;
}
static void climate_stone(Kind *p,Earth s,unsigned r){
    int y=s.y,b=s.bio;
    Kind top=terrain_cap(s,r);
    int thick=3+(int)(r&1);
    int feet=s.y-thick;
    if(top==SAND){
        for(int j=feet-4;j<=feet;j++)p[j<<8]=SANDSTONE;
    }
    Kind fill=top==SAND?SAND:top==GRAVEL?GRAVEL:top==EC_MUD?EC_MUD:
        top==STONE||top==UG_CALCITE?STONE:top==SNOW||top==EC_ICE?top:SOIL;
    for(int j=feet+1;j<y;j++)p[j<<8]=fill;
    if(dryland(b)&&b!=BIO_DESERT){
        static const Kind layers[]={502,502,512,512,512,515,505,502,502,518,512,512,512,517,
            516,517,502,502,512,515,515,512,502,502,505,502,512,512,518,502,515,502};
        int shift=(s.grain+80)>>5;
        for(int j=SURFACE_SEA-11;j<y;j++)p[j<<8]=layers[(j+shift)&31];
        if(b!=BIO_WOODED_BADLANDS)p[(y-1)<<8]=Z_RED_STONE;
    }
    p[y<<8]=top;
    for(int j=y+1;j<=SURFACE_SEA;j++)p[j<<8]=WATER;
    if(y<SURFACE_SEA&&snowfield(b)){
        p[SURFACE_SEA<<8]=ICE;
        if(b!=BIO_FROZEN_RIVER&&s.detail>38){
            int shelf=(s.detail-38)>>3;
            for(int j=-limit(1+shelf,0,SURFACE_SEA-y-1);j<=shelf;j++)
                p[(SURFACE_SEA+j)<<8]=j==shelf?SNOW:j< -2?UG_BLUE_ICE:EC_ICE;
        }
    }
}
static void climate_flowers(Kind *p,Earth s,unsigned seed,int x,int z){
    unsigned r=field(seed+5153,x,z);
    int b=s.bio,y=s.y,top=p[y<<8],roll=r&255;
    if(s.distance<=20||!top||(p[(y+1)<<8]==AIR&&y<SURFACE_SEA))return;
    if(y<SURFACE_SEA){
        if(snowfield(b))return;
        if((b==BIO_SWAMP||b==BIO_MANGROVE_SWAMP)&&roll<46)p[(SURFACE_SEA+1)<<8]=EC_LILY;
        /* Two scales of absolute noise give contiguous groups of the
         * same species with swimming channels between them. Always
         * leave an unbroken layer of water over each fan or branch. */
        if(b==BIO_WARM_OCEAN&&s.detail>16&&y<SURFACE_SEA-1){
            int ridge=noise(seed+0x4495,x,z,2)+(s.detail>>1);
            if(ridge>49){
                static const Kind corals[]={1711,1714,1734,1737,1922};
                int room=SURFACE_SEA-y-1;
                int length=limit(1+((ridge-49)>>5),1,room);
                int family=(noise(seed+0x5d29,x,z,3)+128)*5>>8;
                Kind coral=corals[limit(family,0,4)];
                for(int j=1;j<=length;j++)p[(y+j)<<8]=coral;
                if(length<room&&(r&3))p[(y+length+1)<<8]=coral+((r&8)?1:-1);
                return;
            }
        }
        if(roll<22&&y<SURFACE_SEA-2&&!dryland(b)){
            int length=roll<6?limit(1+((r>>8)&7),1,SURFACE_SEA-y-1):1;
            for(int j=1;j<=length;j++)p[(y+j)<<8]=length>1?EC_KELP:EC_GRASS;
        }
        return;
    }
    if(p[(y+1)<<8])return;
    int k=0,next=0;
    if(snowfield(b)){
        if(top!=EC_ICE&&(top!=STONE||roll<79))k=SNOW_DUST;
    }else if(dryland(b)){
        if(roll<3&&top!=GRASS&&top!=EC_COARSE){
            for(int j=1;j<=1+(int)((r>>9)%3);j++)p[(y+j)<<8]=CACTUS;
        }else if(roll<12)k=DEAD_BUSH;
    }else if(b==BIO_MUSHROOM_FIELDS||b==BIO_DARK_FOREST){
        if(roll<(b==BIO_MUSHROOM_FIELDS?50:15))k=EC_SPORE+((r>>9)&1);
        else if(b==BIO_DARK_FOREST&&roll<36)k=1277+((r>>8)&3);
    }else if(b==BIO_CHERRY_GROVE){
        if(roll<64)k=1288+((r>>12)&3);
        else if(roll<92)k=TALL_GRASS;
    }else if(b==BIO_PALE_GARDEN){
        if(roll<15)k=1272;else if(roll<68)k=1930;
    }else if(b==BIO_MANGROVE_SWAMP||b==BIO_SWAMP){
        if(roll<12)k=1264;else if(roll<16)k=1275;else if(roll<45)k=TALL_GRASS;
    }else if(b==BIO_SUNFLOWER_PLAINS&&roll<29){
        k=Z_SUN;next=Z_SUN_TIP;
    }else if(b==BIO_BAMBOO_JUNGLE&&roll<39){
        int h=4+((r>>11)&7);
        for(int j=2;j<=h;j++)if(p[(y+j)<<8]){h=j-1;break;}
        if(h<3)return;
        for(int j=1;j<=h;j++)p[(y+j)<<8]=j==h?97:j==h-1?98:96;
    }else if(b==BIO_MEADOW||b==BIO_FLOWER_FOREST){
        static const Kind beds[]={1262,1263,1283,1284,1300,1301,1302,1303,DANDELION,POPPY};
        if(roll<(b==BIO_FLOWER_FOREST?107:63))k=beds[limit((s.detail+128)*10>>8,0,9)];
        else if(roll<133)k=TALL_GRASS;
    }else if(b==BIO_DAPPLED_FOREST&&roll<84)k=1277+((r>>10)&3);
    else if(firwood(b)&&roll<65)k=roll<7?1155:Z_FERN;
    else if((top==GRASS||top==EC_COARSE)&&roll<63){
        if(roll<5)k=(r>>10)&1?DANDELION:POPPY;
        else if(roll<7&&!warmplain(b)){k=Z_LILAC;next=Z_LILAC_TIP;}
        else k=rainforest(b)?Z_FERN:TALL_GRASS;
    }
    if(next&&p[(y+2)<<8])return;
    if(k)p[(y+1)<<8]=k;
    if(next)p[(y+2)<<8]=next;
}
static void wild_set(WildTile *t,int x,int y,int z,Kind k,int solid_trunk){
    int i=x-t->x0,j=z-t->z0;
    if((unsigned)(i|j)>=16||(unsigned)y>=LAND_TALL)return;
    Kind *p=t->p+(y<<8)+j*16+i;
    int flags=item[*p].flags;
    if(!*p||*p==SNOW_DUST||*p==EC_LILY||(flags&PLANT)||
       (solid_trunk&&((flags&LEAF)||*p==WATER))) *p=k;
}
static void wild_bough(WildTile *t,int x,int y,int z,int radius,Kind cap,unsigned r){
    for(int j=-radius;j<=radius;j++)for(int i=-radius;i<=radius;i++){
        if(i*i+j*j>radius*radius+1||((abs(i)==radius||abs(j)==radius)&&
           !(field(r,x+i,z+j)&7)))continue;
        wild_set(t,x+i,y,z+j,cap,0);
    }
}
static void wild_giant(WildTile *t,int x,int y,int z,int b,unsigned r){
    if(b==BIO_ICE_SPIKES){
        int tall=7+(int)((r>>19)%15);
        for(int j=-3;j<tall;j++){
            int width=j<tall/3?2:j<tall*3/4?1:0;
            for(int u=-width;u<=width;u++)for(int v=-width;v<=width;v++)
                if(abs(u)+abs(v)<width+2)wild_set(t,x+u,y+j,z+v,j<0?UG_BLUE_ICE:EC_ICE,1);
        }
        return;
    }
    if(b==BIO_MUSHROOM_FIELDS||(b==BIO_DARK_FOREST&&!(r&64))){
        /* Match the supplied huge and giant .mts caps, including pore
         * undersides. Face suffix bits are +Y,-Y,+X,-X,+Z,-Z. The two
         * height variants share the same crown and an 11:1 frequency. */
        int h=(r>>20)%12?4:15,red=(r>>15)&1,rad=red?2:3;
        Kind skin=(red?EC_CAP:EC_BROWN)-63;
        for(int j=0;j<h;j++)wild_set(t,x,y+j,z,red?EC_STEM:EC_BROWN_STEM,1);
        for(int j=red?-3:-1;j<=0;j++){
            int edge=rad-(j==0);
            for(int c=-edge;c<=edge;c++)for(int a=-edge;a<=edge;a++){
                int u=abs(a),v=abs(c);
                if(j&&u<edge&&v<edge)continue;
                if(j==-1&&u==edge&&v==edge)continue;
                int rim=edge-(j==-1);
                int mask=(a<=-rim?4:a>=rim?8:0)|(c<=-rim?1:c>=rim?2:0);
                if(j>=-1||(j==-2&&u==edge&&v==edge))mask|=32;
                wild_set(t,x+a,y+h+j,z+c,skin+mask,0);
            }
        }
        return;
    }
    int jungle=rainforest(b),mangrove=b==BIO_MANGROVE_SWAMP,pale=b==BIO_PALE_GARDEN;
    int giant=jungle&&b!=BIO_SPARSE_JUNGLE&&(r&(1u<<29));
    Kind stem=mangrove?EC_MANGROVE:pale?EC_PALE:jungle?EC_JUNGLE:EC_DARK;
    Kind leaves=mangrove?EC_MANGROVE_LEAF:pale?EC_PALE_LEAF:jungle?EC_WILD:EC_DARK_LEAF;
    int h=(giant?15:jungle?9:6)+((r>>20)&3);
    int wide=giant||(!mangrove&&!jungle);
    if(mangrove){
        for(int k=0;k<4;k++)for(int j=0;j<4;j++){
            int dx=(k&1)?0:k?-1:1,dz=(k&1)?k==1?1:-1:0;
            wild_set(t,x+dx*(2-j/2),y+j,z+dz*(2-j/2),EC_ROOTS,1);
        }
    }
    /* A two-by-two trunk on a slope needs an independent footing in
     * each occupied column, even for a tree rooted in another chunk. */
    for(int v=0;v<=wide;v++)for(int u=0;u<=wide;u++){
        int a=x+u-t->x0,c=z+v-t->z0;
        if((unsigned)(a|c)>=16)continue;
        int start=0;
        while(wide&&(u||v)&&y+start>1){
            Kind under=t->p[((y+start-1)<<8)+a+16*c];
            if(under&&under!=WATER&&under!=SNOW_DUST&&!(item[under].flags&(LEAF|PLANT)))break;
            start--;
        }
        for(int j=start;j<h;j++)
            wild_set(t,x+u,y+j,z+v,mangrove&&j<2?EC_ROOTS:stem,1);
    }
    for(int k=0;k<3;k++){
        int sign=((r>>(k+9))&1)?1:-1,dx=k==1?0:sign,dz=k==0?0:k==1?sign:-sign;
        int top=y+h-2-(giant?3*k:0);
        for(int j=0;j<3;j++)wild_set(t,x+dx*j,top-1+(j>>1),z+dz*j,stem,1);
        int X=x+2*dx,Z=z+2*dz;
        wild_bough(t,X,top,Z,2,leaves,r+k);
        wild_bough(t,X,top+1,Z,1,leaves,r+26+k);
        if((pale||jungle||mangrove)&&(field(r,X,Z)&4))
            for(int j=1;j<3+((int)((r>>(k+4))&3));j++)
                wild_set(t,X+dx,top-j,Z+dz,pale?EC_HANG:862,0);
    }
    wild_bough(t,x,y+h-1,z,giant?4:3,leaves,r+1);
    wild_bough(t,x,y+h,z,2,leaves,r+2);
    wild_bough(t,x,y+h+1,z,1,leaves,r+3);
}
enum { EC_LARGE=111 };
static int canopy_type(Earth s,unsigned r){
    int b=s.bio,form=(r>>12)&31;
    int chance=(r>>4)&255;
    if(s.distance<26||s.y<SURFACE_SEA-(b==BIO_MANGROVE_SWAMP?2:0)||s.y>LAND_TALL-35)return -1;
    switch(b){
    case BIO_SNOWY_TAIGA:case BIO_TAIGA:case BIO_GROVE:
        return chance<115?WL_SPRUCE_1+form%6:-1;
    case BIO_OLD_GROWTH_SPRUCE_TAIGA:case BIO_OLD_GROWTH_PINE_TAIGA:
        if(chance>125)return -1;
        return (form&3)==0?WL_SPRUCE_1+form%5:WL_SPRUCE_TALL;
    case BIO_BIRCH_FOREST:case BIO_OLD_GROWTH_BIRCH_FOREST:
        return chance<116?(b==BIO_BIRCH_FOREST?WL_BIRCH:WL_BIRCH_TALL):-1;
    case BIO_CHERRY_GROVE:return chance<92?WL_CHERRY_BLOSSOM_TREE_1+form%3:-1;
    case BIO_SAVANNA:case BIO_SAVANNA_PLATEAU:case BIO_WINDSWEPT_SAVANNA:
        return chance<32?WL_ACACIA_1:-1;
    case BIO_SWAMP:return chance<66?WL_OAK_SWAMP:-1;
    case BIO_BAMBOO_JUNGLE:case BIO_JUNGLE:return chance<112?EC_LARGE:-1;
    case BIO_SPARSE_JUNGLE:return chance<40?EC_LARGE:-1;
    case BIO_MANGROVE_SWAMP:return chance<114?EC_LARGE:-1;
    case BIO_PALE_GARDEN:case BIO_DARK_FOREST:return chance<145?EC_LARGE:-1;
    case BIO_ICE_SPIKES:return chance<43?EC_LARGE:-1;
    case BIO_MUSHROOM_FIELDS:return chance<41?EC_LARGE:-1;
    case BIO_PLAINS:case BIO_SUNFLOWER_PLAINS:case BIO_MEADOW:case BIO_WOODED_BADLANDS:
        if(chance>10)return -1;
        break;
    case BIO_DAPPLED_FOREST:case BIO_FOREST:case BIO_WINDSWEPT_FOREST:case BIO_FLOWER_FOREST:
        if(chance>(b==BIO_DAPPLED_FOREST?137:98))return -1;
        if(form<7)return WL_BIRCH;
        break;
    default:return -1;
    }
    return form>=29?WL_OAK_LARGE_2:form>=24?WL_OAK_LARGE_1:
           form&1?WL_OAK_BALLOON:WL_OAK_CLASSIC;
}
/* Canopy roots may be in an adjacent column. Use the same admission
 * test and hash for both a predicted root and an ordinary cold build. */
static int tree_root(unsigned seed,int a,int b,int *x,int *z,unsigned *r){
    *r=field(seed^0x86afa931u,a>>2,b>>2);
    if(((*r>>4)&255)>=145)return 0;
    *x=a+1+(int)(*r&1);*z=b+1+(int)((*r>>2)&1);return 1;
}
/* Attach the nest to the underside of a real canopy. tree_root()
 * keeps the trunk at least one cell inside its owner column, so both
 * this lookup and placement are independent of the streaming order. */
static void wild_nest(WildTile *t,int u,int v,Earth s,unsigned r,int rows){
    if((unsigned)(u|v)>=16)return;
    unsigned odds=s.bio==BIO_MEADOW?144:
        s.bio==BIO_FLOWER_FOREST||s.bio==BIO_CHERRY_GROVE?26:
        s.bio==BIO_PLAINS||s.bio==BIO_SUNFLOWER_PLAINS?14:
        s.bio==BIO_BIRCH_FOREST||s.bio==BIO_OLD_GROWTH_BIRCH_FOREST?3:0;
    if(((r>>19)&255)>=odds)return;
    static const int delta[4]={1,16,-1,-16};
    /* A precomputed column may stop at the crown. Reserve the row of
     * leaves above the nest, never inspect the previous owner's tail. */
    int last=rows-s.y-3;
    if(last<1)return;
    if(last>7)last=7;
    int base=u+v*16+(s.y+1)*256;
    if(!(item[t->p[base]].flags&LOGS))return;
    for(int i=0;i<4;i++){
        int off=delta[((r>>27)+i)&3];
        for(int h=1;h<=last;h++){
            int p=base+h*256+off;
            if(t->p[p]||!(item[t->p[p+256]].flags&LEAF))continue;
            if(!(item[t->p[p-off]].flags&LOGS))continue;
            t->p[p]=NEST;return;
        }
    }
}
static int canopy(WildTile *t,unsigned seed,const WildPiece *site,int structures,
                  const Earth *samples,const Earth *border,int *top,int nest_rows){
    for(int j=-8;j<24;j+=4)for(int i=-8;i<24;i+=4){
        unsigned r;int x,z;
        if(!tree_root(seed,t->x0+i,t->z0+j,&x,&z,&r))continue;
        int u=x-t->x0,v=z-t->z0;
        Earth s=(unsigned)(u|v)<16?samples[u+(v<<4)]:
            border?border[(j+8)*2+((i+8)>>2)]:earth_at(seed,x,z,structures);
        int id=canopy_type(s,r);
        if(id<0||(structures&&wild_shaft(x,z,5))||(site&&wild_distance(site,x,z)<7))continue;
        if(s.y<SURFACE_SEA+17&&underground_entrance(seed,x,z,WORLD_SEA)>WORLD_FLOOR)continue;
        /* Include roots from beyond this column. A supplied canopy run
         * ends at a five-bit height, plus the trunk start and snow.
         * Giants and ice spikes have a strictly smaller reach. */
        if(*top<s.y+34)*top=s.y+34;
        if(id==EC_LARGE){wild_giant(t,x,s.y+1,z,s.bio,r);continue;}
        int dy=(s.y-GREEN)*256;
        WildTile out={t->p+dy,t->orient,t->first+dy,t->x0,t->z0};
        WildPiece a=wild_piece(id,x,GREEN+1,z,r>>30);
        if(wild_stamp(&out,&a,r,snowfield(s.bio)))return -1;
        if(nest_rows)wild_nest(t,u,v,s,r,nest_rows);
    }
    return 0;
}
static int climate_plants(WildTile *t,unsigned seed,const WildPiece *site,int structures,
                          const Earth *samples,const Earth *border,int *top,int nest_rows){
    if(canopy(t,seed,site,structures,samples,border,top,nest_rows))return -1;
    /* Reserve trunks before scattering petals, leaf litter and shoots.
     * Unlike ordinary grass, these models can occupy a whole cell at
     * the foot of a tree. Aquatic plants remain below mangrove roots. */
    for(int j=0;j<256;j++)if(samples[j].y>=SURFACE_SEA){
        if(*top<samples[j].y+12)*top=samples[j].y+12; /* bamboo included */
        climate_flowers(t->p+j,samples[j],seed,t->x0+(j&15),t->z0+(j>>4));
    }
    return 0;
}
static int climate_samples(Earth *samples,unsigned seed,int x0,int z0,int structures){
    Lattice grid[CL_LAYERS];climate_grid(grid,seed,x0,z0);
    /* Settlement regions and station wraps are 512 apart, aligned
     * to the same 16-block boundaries. Reuse their exact origin. */
    int dx=0,dz=0;
    if(structures)settlement(seed,x0,z0,&dx,&dz);
    int least=LAND_TALL;
    for(int j=0;j<256;j++){
        int distance=structures?greater(abs(dx+(j&15)),abs(dz+(j>>4))):1024;
        Earth s=earth_sample(seed,x0+(j&15),z0+(j>>4),distance,grid);
        samples[j]=s;
        if(least>s.y)least=s.y;
    }
    return least;
}

/* Whole 16x16 Kind rows only. 1 = repeated fill, 2 = copy, 3 = both.
 * Keep the ordinary C path for non-ARM builds and unaligned callers. */
#ifndef CLIMATE_BURST
#define CLIMATE_BURST 3
#endif
_Static_assert(sizeof(Kind)==2,"terrain row words");
static void climate_fill(Kind *p,int rows,Kind k){
    if(rows<=0)return;
#if (CLIMATE_BURST&1) && defined(__arm__) && !defined(__thumb__)
    if(!((uintptr_t)p&3)){
        unsigned count=(unsigned)rows*4,word=k|((unsigned)k<<16);
        __asm__ volatile(
            "mov r2,%[word]\n\t"
            "mov r3,%[word]\n\t"
            "mov r4,%[word]\n\t"
            "mov r5,%[word]\n\t"
            "mov r6,%[word]\n\t"
            "mov r8,%[word]\n\t"
            "mov r10,%[word]\n\t"
            "mov r12,%[word]\n\t"
            "1:\n\t"
            "stmia %[dst]!,{r2-r6,r8,r10,r12}\n\t"
            "stmia %[dst]!,{r2-r6,r8,r10,r12}\n\t"
            "stmia %[dst]!,{r2-r6,r8,r10,r12}\n\t"
            "subs %[n],%[n],#1\n\t"
            "stmia %[dst]!,{r2-r6,r8,r10,r12}\n\t"
            "bne 1b"
            : [dst]"+&r"(p),[n]"+&r"(count)
            : [word]"r"(word)
            : "r2","r3","r4","r5","r6","r8","r10","r12","cc","memory");
        return;
    }
#endif
    if(!k)memset(p,0,(size_t)rows*256*sizeof *p);
    else for(int i=0;i<rows*256;i++)p[i]=k;
}
static void climate_copy(Kind *p,const Kind *src,int rows){
    if(rows<=0)return;
#if (CLIMATE_BURST&2) && defined(__arm__) && !defined(__thumb__)
    if(!(((uintptr_t)p|(uintptr_t)src)&3)){
        unsigned count=(unsigned)rows*8;
        __asm__ volatile(
            "1:\n\t"
            "ldmia %[src]!,{r2-r6,r8,r10,r12}\n\t"
            "stmia %[dst]!,{r2-r6,r8,r10,r12}\n\t"
            "ldmia %[src]!,{r2-r6,r8,r10,r12}\n\t"
            "subs %[n],%[n],#1\n\t"
            "stmia %[dst]!,{r2-r6,r8,r10,r12}\n\t"
            "bne 1b"
            : [dst]"+&r"(p),[src]"+&r"(src),[n]"+&r"(count)
            :
            : "r2","r3","r4","r5","r6","r8","r10","r12","cc","memory");
        return;
    }
#endif
    memcpy(p,src,(size_t)rows*256*sizeof *p);
}

/* Only the natural, unrotated rock and water pass. A cave carves
 * existing material and cannot extend into empty air above the cap. */
static void climate_bed(Kind *p,unsigned seed,int cx,int cz,const Earth *samples,int least,int height){
    int x0=cx*16,z0=cz*16;
    if(least>height)least=height;
    /* Linear writes for the common substratum. Only the upper slope and
     * the final cap need to be handled in vertical order. */
    climate_fill(p,1,BEDROCK);
    climate_fill(p+256,63,UG_DEEP);
    climate_fill(p+64*256,least-64,STONE);
    climate_fill(p+least*256,height-least,AIR);
    for(int j=0;j<256;j++){
        int x=x0+(j&15),z=z0+(j>>4);
        unsigned r=field(seed+9337,x,z);
        Earth s=samples[j];
        int top=s.y<height?s.y:height;
        for(int k=least;k<top;k++)p[(k<<8)+j]=k<64?UG_DEEP:STONE;
        for(int k=1;k<5;k++)if(((r>>(k*3))&7)>(unsigned)k)p[(k<<8)+j]=BEDROCK;
        if(s.y<height)climate_stone(p+j,s,r);
    }
    underground_column(p,seed,cx,cz,WORLD_FLOOR,height,WORLD_SEA);
    for(int j=0;j<256;j++){
        Earth s=samples[j];
        if(s.distance<=20){
            /* A tunnel under a lot must leave the road and foundation
             * continuous. Its deeper branches are still walkable. */
            for(int k=1;k<=3;k++)p[(s.y-k)*256+j]=SOIL;
            p[s.y*256+j]=GRASS;
        }else if(s.y<SURFACE_SEA)climate_flowers(p+j,s,seed,x0+(j&15),z0+(j>>4));
    }
}

/* Two predicted edges. The eleventh position retains the corner if
 * X and Z move on the same tick or one tick apart. Keys are absolute,
 * so a turn cannot replay another column's terrain. No saved state,
 * live blocks, orientation records or entities are prepared here. */
enum { CL_STRIDE=LAND_WIDTH+1,CL_CAPACITY=2*CL_STRIDE };
_Static_assert(CL_CAPACITY<=32,"one valid bit per prediction");
enum { CL_BED=176 };
_Static_assert(CL_BED+WORLD_FLOOR-8>WORLD_SEA+16,"surface replay above caves");
typedef struct {int x,z,least;} ClimateKey;
typedef struct {
    Earth sample[256];
    Earth border[64];
    int height,decorated,found;
    WildPiece site;
    Kind bed[CL_BED*256+15];
} ClimatePlan;
/* malloc need only guarantee basic alignment. Use the next cache line
 * inside the array; at most 15 Kind elements are skipped. */
static unsigned climate_offset(const ClimatePlan *p){
    return ((0u-(uintptr_t)p->bed)&31u)>>1;
}
struct ClimateEdge {
    unsigned seed,valid;
    int structures,nests;
    ClimateKey key[CL_CAPACITY];
    ClimatePlan column[CL_CAPACITY];
};
_Static_assert(sizeof(struct ClimateEdge)<=2*1024*1024,"bounded seed cache");
static int climate_index(int x){return (x+WORLD_PAD/16)%CL_STRIDE;}
static int climate_hit(const struct ClimateEdge *a,int i,int x,int z){
    return (a->valid&(1u<<i))&&a->key[i].x==x&&a->key[i].z==z;
}
static int climate_prepare(struct ClimateEdge *a,int i,int x,int z){
    if(x< -WORLD_EDGE/16||x>=WORLD_EDGE/16||z< -WORLD_EDGE/16||z>=WORLD_EDGE/16||
       climate_hit(a,i,x,z))return 0;
    ClimatePlan *plan=&a->column[i];
    int low=climate_samples(plan->sample,a->seed,x*16,z*16,a->structures);
    plan->found=a->structures&&wild_site_for(a->seed,x*16,z*16,&plan->site,1);
    /* Size the unrotated surface conservatively, including overhangs
     * rooted beyond this column. Bamboo can occupy eleven cells above
     * ground, other flowers and cacti at most three. */
    int height=SURFACE_SEA+12,cover=height;
    for(int j=0;j<256;j++){
        Earth s=plan->sample[j];
        height=greater(height,s.y+1);
        cover=greater(cover,s.y+(s.bio==BIO_BAMBOO_JUNGLE?12:4));
    }
    for(int j=-8;j<24;j+=4)for(int k=-8;k<24;k+=4){
        unsigned r;int tx,tz;
        if(!tree_root(a->seed,x*16+k,z*16+j,&tx,&tz,&r))continue;
        Earth s;
        if((unsigned)(j|k)<16)s=plan->sample[(tz&15)*16+(tx&15)];
        else {
            s=earth_at(a->seed,tx,tz,a->structures);
            plan->border[(j+8)*2+((k+8)>>2)]=s;
        }
        int id=canopy_type(s,r);
        if(id>=0)cover=greater(cover,s.y+(id==EC_LARGE?24:wild_plans[id].sy+2));
    }
    /* Tall slopes finish on activation. Only cache complete plant layers
     * when they fit. A future tree with a rotated node falls back to the
     * exact original path, preserving orientation order in the live map. */
    plan->decorated=cover<=CL_BED;
    plan->height=plan->decorated?cover:height<CL_BED?height:CL_BED;
    Kind *bed=plan->bed+climate_offset(plan);
    climate_bed(bed,a->seed,x,z,plan->sample,low,plan->height);
    if(plan->decorated){
        int top=0;
        Orient preview={0};
        WildTile t={bed,&preview,0,x*16,z*16};
        if(climate_plants(&t,a->seed,plan->found?&plan->site:NULL,a->structures,
                          plan->sample,plan->border,&top,a->nests?plan->height:0)||preview.n){
            plan->decorated=0;
            climate_bed(bed,a->seed,x,z,plan->sample,low,plan->height);
        }
        free(preview.v);
    }
    a->key[i]=(ClimateKey){x,z,low};a->valid|=1u<<i;
    return 1;
}
void climate_approach(Land *l,unsigned seed,int sx,int sz){
    struct ClimateEdge *a=l->approach;
    int structures=generated_structures(l);
    if(!a||a->seed!=seed||a->structures!=structures||a->nests!=l->nests){
        if(!a){a=malloc(sizeof *a);if(!a)return;l->approach=a;}
        a->valid=0;a->seed=seed;a->structures=structures;a->nests=l->nests;
    }
    int x=l->ox>>4,z=l->oz>>4;
    int ex=x+(sx>0?LAND_WIDTH:-1),ez=z+(sz>0?LAND_WIDTH:-1);
    /* On a diagonal, nineteen cells arrive together. Prepare the
     * shared corner first. The two trailing cells that only a pure
     * horizontal or vertical shift could need are left until last. */
    if(sx&&sz&&climate_prepare(a,climate_index(ez),ex,ez))return;
    for(int j=0;j<LAND_WIDTH;j++){
        int u=x+(sx>0&&sz?LAND_WIDTH-1-j:j);
        int v=z+(sz>0&&sx?LAND_WIDTH-1-j:j);
        if(sx&&climate_prepare(a,climate_index(v),ex,v))return;
        if(sz&&climate_prepare(a,CL_STRIDE+climate_index(u),u,ez))return;
    }
}
static int climate_build(Kind *p,Orient *orient,int first,unsigned seed,int cx,int cz,
                         int structures,int nests,const struct ClimateEdge *a,uint16_t *air){
    const int x0=cx*16,z0=cz*16;
    Earth scratch[256];
    const Earth *samples=scratch;
    int least=0;
    /* The previous owner left only air above this exclusive row.
     * A new slot or an edited one must initialize the complete sky. */
    unsigned clear=air&&*air?*air:LAND_TALL;
    if(air)*air=0;
    const ClimatePlan *plan=NULL;
    if(a&&a->seed==seed&&a->structures==structures&&a->nests==nests){
        int i=climate_index(cz);
        if(!climate_hit(a,i,cx,cz))i=CL_STRIDE+climate_index(cx);
        if(climate_hit(a,i,cx,cz)){
            plan=&a->column[i];samples=plan->sample;least=a->key[i].least;
        }
    }
    if(!least)least=climate_samples(scratch,seed,x0,z0,structures);
    if(plan){
        climate_copy(p,plan->bed+climate_offset(plan),plan->height);
        climate_fill(p+plan->height*256,(int)clear-plan->height,AIR);
        /* Even the deepest cap (eight blocks of sand and sandstone)
         * starts above the highest cave. A mesa replaces every node
         * from its stripe base with uncarvable terracotta. Restoring
         * those layers here is identical to protecting them in situ. */
        if(plan->height==CL_BED)for(int j=0;j<256;j++){
            Earth s=samples[j];if(s.y<CL_BED)continue;
            for(int k=CL_BED;k<s.y;k++)p[(k<<8)+j]=STONE;
            climate_stone(p+j,s,field(seed+9337,x0+(j&15),z0+(j>>4)));
        }
    }else {
        /* A cold miss may still reuse a slot with a known blank tail.
         * Initialize through the old owner and the new natural cap.
         * The taller of those bounds leaves only genuine air above. */
        int height=greater((int)clear,SURFACE_SEA+12);
        if(height<LAND_TALL)for(int j=0;j<256;j++)height=greater(height,samples[j].y+1);
        climate_bed(p,seed,cx,cz,samples,least,height);
    }
    /* The old township and ruins fit within their original 96-row
     * band. Trial rooms and the vault are lower. Other landmarks
     * deliberately keep an unknown ceiling. */
    int top=structures?LAND_HEIGHT+SURFACE_SEA-SEA:SURFACE_SEA+12;
    WildPiece site;
    WildTile t={p,orient,first,x0,z0};
    int found;
    if(plan){
        found=plan->found;
        if(found)site=plan->site;
    }else found=structures&&wild_site_for(seed,x0,z0,&site,1);
    if(plan&&plan->decorated){
        if(top<plan->height)top=plan->height;
    }else if(climate_plants(&t,seed,found?&site:NULL,structures,samples,
                            plan?plan->border:NULL,&top,nests?LAND_TALL:0))return -1;
    if(!structures){if(air)*air=top;return 0;}
    int dy=(SURFACE_SEA-SEA)*256;
    t.p+=dy;t.first+=dy;
    if(wild_town(&t,seed))return -1;
    if(found&&wild_distance(&site,x0+8,z0+8)<=12){
        if(wild_landmark_for(&t,seed,&site,1))return -1;
        top=LAND_TALL;
    }else ruin(t.p,seed,cx,cz,2);
    vault_column(p,cx,cz);
    if(air)*air=top;
    return 0;
}
int climate_column(Kind *p,Orient *orient,int first,unsigned seed,int cx,int cz,int structures){
    return climate_build(p,orient,first,seed,cx,cz,structures,0,NULL,NULL);
}
int climate_load(Kind *p,Orient *orient,int first,unsigned seed,int cx,int cz,const Land *l){
    return climate_build(p,orient,first,seed,cx,cz,generated_structures(l),l->nests,l->approach,NULL);
}
int climate_refill(Level *w,int slot){
    Land *l=w->land;const LandCell *c=&l->cell[slot];
    int first=slot*column_size(w);
    return climate_build(w->blocks+first,&w->orient,first,w->seed,c->cx,c->cz,
                         generated_structures(l),l->nests,l->approach,l->air+slot);
}
