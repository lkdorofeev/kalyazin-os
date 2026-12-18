/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* All samples are absolute. Never seed a generator from the order of
 * discovery, the player's heading or the identity of a save folder. */
enum { Z_PLAIN,Z_DUNE,Z_PINE,Z_PEAK,Z_MIXED,Z_BIRCH,Z_CHERRY,Z_MESA,Z_MARSH,Z_RIVER,Z_SHORE };
enum { Z_RED_SAND=825,Z_RED_STONE=826,Z_CLAY_BLOCK=502,Z_ORANGE_CLAY=512,
       Z_RED_CLAY=515,Z_SAPLING_PINK=3356,Z_PINK_LEAF=3319,Z_FERN=1274,
       Z_SUN=1296,Z_SUN_TIP=1297,Z_LILAC=1281,Z_LILAC_TIP=1282,Z_REED=830 };
typedef struct {int height,zone,base,distance;} Relief;
static inline int greater(int a,int b){return a>b?a:b;}
/* Jitter each centre by up to 144 blocks in both axes. Even the nearest
 * edge of a village is well inside its region, including the blend. */
unsigned settlement(unsigned seed,int x,int z,int *dx,int *dz){
    int a=(x+256)>>9,b=(z+256)>>9;
    unsigned k=field(seed^0xb531a732u,a,b);
    *dx=station(x)-((int)(k%19)-9)*16;
    *dz=station(z)-((int)((k>>9)%19)-9)*16;
    return k;
}
static Relief relief(unsigned seed,int x,int z){
    int dx,dz;settlement(seed,x,z,&dx,&dz);
    int dist=greater(abs(dx),abs(dz));
    if(dist<=19)return (Relief){GREEN,Z_PLAIN,PLAINS,dist};
    int warmth=noise(seed+35,x,z,6),ridge=noise(seed+2,x,z,6);
    int humidity=noise(seed+761,x,z,5);
    int variation=noise(seed^130u,x,z,3),rough=noise(seed+55,x,z,5);
    int base=climate(warmth,ridge,dist);
    int zone=base;
    int y=36+((rough*19+variation*6)>>8);
    if(ridge>27)y+=((ridge-27)*(78+(abs(variation)>>1)))>>8;
    if(base==DESERT&&humidity< -44){
        zone=Z_MESA;
        int level=limit((rough+26)>>4,0,6);
        y=greater(y,33+level*3+(variation>>6));
    }else if(base==PLAINS){
        if(humidity>64)zone=Z_BIRCH;
        else if(humidity>18)zone=Z_MIXED;
        else if(ridge>11&&humidity< -19&&y>36)zone=Z_CHERRY;
        else if(y<34&&humidity< -28)zone=Z_MARSH;
    }
    /* A continuous warped contour crosses climate boundaries. Fade it
     * into the mountains so tall ridges remain traversable. */
    int river=abs(noise(seed+1942,x+(variation>>4),z+(rough>>3),6));
    if(river<21&&ridge<47){
        int bed=27+((river*river)>>5);
        if(y>bed)y=bed+((y-bed)*river*river)/441;
        if(river<7&&y<=SEA+1)zone=Z_RIVER;
    }
    if(dist<42)y=GREEN+((y-GREEN)*(dist-19))/23;
    if(y<=SEA+1&&zone!=Z_RIVER&&zone!=Z_MARSH&&base!=TAIGA)zone=Z_SHORE;
    return (Relief){limit(y,18,79),zone,base,dist};
}
/* A 136-block survey around the real starting column. The miniature
 * samples the generation function directly. It never loads a column. */
uint16_t relief_color(unsigned seed,int x,int z){
    static const unsigned colors[]={0x8eb55e,0xead299,0x426e52,0x888b86,0x448340,0x72a743,
        0xe9a3b3,0xc67049,0x608052,0x3979b7,0xd4c28d};
    Relief r=relief(seed,x,z);
    unsigned c=colors[r.zone];
    if(r.distance<=19)c=0xc49f66;
    else if(r.height<SEA)c=r.height<SEA-3?0x2c64a6:0x488bc7;
    else if((r.base==TAIGA&&r.height>=37)||r.height>53)c=0xe2edf3;
    int shade=r.height<SEA?256:limit(236+(r.height-36)*3,193,275);
    int red=limit((int)(c>>16)*shade>>8,0,255),green=limit((int)(c>>8&255)*shade>>8,0,255);
    int blue=limit((int)(c&255)*shade>>8,0,255);
    return (uint16_t)(((red&248)<<8)|((green&252)<<3)|(blue>>3));
}
int natural_height(unsigned seed,int x,int z){
    return relief(seed,x,z).height;
}
int habitat(unsigned seed,int x,int z){
    return relief(seed,x,z).base;
}
const char *landscape(unsigned seed,int x,int z){
    static const char *const names[]={"Meadow","Desert","Taiga","Highlands",
        "Oak forest","Birch forest","Cherry grove","Badlands","Wetland","River","Shore"};
    Relief s=relief(seed,x,z);
    return s.distance<=19?"Village":s.height<SEA-1&&s.zone==Z_SHORE?"Ocean":names[s.zone];
}
/* A named-world column gets a second climate-specific layer. Apart from
 * the surface material this is decoration, never an edit or a save delta. */
static void flora(Kind *p,int x,int z,Relief s,unsigned r){
    int y=s.height;
    if(s.distance<21||!VOX(x,y,z))return;
    if(s.zone==Z_MESA&&y>SEA){
        for(int k=1;k<=12&&k+1<y;k++){
            if(!VOX(x,y-k,z))continue;
            int band=(y-k)&7;
            VOX(x,y-k,z)=band==2?Z_RED_CLAY:band<5?Z_ORANGE_CLAY:band<7?Z_CLAY_BLOCK:Z_RED_STONE;
        }
        VOX(x,y,z)=Z_RED_SAND;
    }
    if(y<=SEA){
        if(s.zone==Z_MARSH&&y>=SEA-1&&VOX(x,SEA,z)==WATER&&!(r&15))
            VOX(x,SEA+1,z)=WATERLILY;
        return;
    }
    if(s.zone==Z_SHORE&&y==SEA+1&&!(r&15)){
        for(int j=1;j<=2+(int)((r>>7)&1);j++)VOX(x,y+j,z)=Z_REED;
        return;
    }
    if(VOX(x,y,z)!=GRASS||VOX(x,y+1,z))return;
    if((s.zone==Z_BIRCH||s.zone==Z_MIXED)&&!(r&15))VOX(x,y+1,z)=Z_FERN;
    if(s.zone==Z_CHERRY&&!(r&3))VOX(x,y+1,z)=r&16?POPPY:DANDELION;
    if(s.zone==Z_PLAIN&&(r&127)==39){
        VOX(x,y+1,z)=r&512?Z_SUN:Z_LILAC;VOX(x,y+2,z)=r&512?Z_SUN_TIP:Z_LILAC_TIP;
    }
}
