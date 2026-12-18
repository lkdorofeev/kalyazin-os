/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* New named dimensions only. Keep seeded_realms.h bit-for-bit for earlier
 * world descriptors. All sample coordinates are absolute, independent of
 * window position, streaming order and height slice. Included by biome.c.
 *
 * Climate points, decorations and erosion cuts use the supplied Mineclonia
 * mcl_levelgen/{biomes,presets,surface_presets}.lua. Noise and island scale
 * are adapted to the Smartbook's compact dragon arena, not a Lua runtime. */
#ifndef MCL_DIMENSIONS_H
#define MCL_DIMENSIONS_H
enum {
    DIM_NETHER_WASTES, DIM_SOUL_SAND_VALLEY, DIM_CRIMSON_FOREST,
    DIM_WARPED_FOREST, DIM_BASALT_DELTAS, DIM_THE_END, DIM_END_HIGHLANDS,
    DIM_END_MIDLANDS, DIM_SMALL_END_ISLANDS, DIM_END_BARRENS
};
enum { D_SOUL_FIRE=204,D_BONE=674,D_SPROUT=870,D_TWIST=872,D_WEEP=877,
       D_FIRE=1209,D_BROWN=1605,D_RED=1606 };
typedef struct {
    Kind *p;
    int x,z,y,h,row,layer;
} DimWindow;
static inline void dim_put(const DimWindow *a,int x,int y,int z,Kind k){
    int i=x-a->x,j=z-a->z,v=y-a->y;
    if((unsigned)(i|j)<16&&(unsigned)v<(unsigned)a->h)
        a->p[v*a->layer+j*a->row+i]=k;
}
static void dim_box(const DimWindow *a,int x,int y,int z,int sx,int sy,int sz,Kind k){
    int x0=limit(x-a->x,0,16),x1=limit(x-a->x+sx,0,16);
    int z0=limit(z-a->z,0,16),z1=limit(z-a->z+sz,0,16);
    if(x0>=x1||z0>=z1)return;
    int y0=limit(y-a->y,0,a->h),y1=limit(y-a->y+sy,0,a->h);
    for(int j=y0;j<y1;j++)for(int i=z0;i<z1;i++){
        Kind *p=a->p+j*a->layer+i*a->row;
        for(int u=x0;u<x1;u++)p[u]=k;
    }
}
static inline int dim_radius(int dx,int dz){
    return abs(dx)>abs(dz)?abs(dx):abs(dz);
}

/* The Nether LUT has two active climate axes. Pre-subtract the common
 * squared distance from all five Q8.8 scores. Distances of 0.4, 0.5 and
 * the two offsets of 0.375 and 0.175 become 102, 128, 96 and 45. */
static int dim_nether_biome(unsigned seed,int x,int z){
    int u=x-96,v=z-96,r=dim_radius(u,v);
    if(arrival(x,z))return DIM_NETHER_WASTES;
    int t=noise(seed+0x8a31u,x,z,5),h=noise(seed+0xd902u,x,z,5);
    if(r<84){
        /* A seed-rotated climate gradient near the return portal makes
         * each forest, the valley and the deltas reachable even in a small
         * window. Its influence disappears outside the first few chunks. */
        unsigned turn=dice(seed^0x70a1u);
        if(turn&1){int swap=u;u=v;v=swap;}
        if(turn&2)u=-u;
        if(turn&4)v=-v;
        int blend=limit((r-52)*8,0,256);
        t=mix(4*u+(t>>1),2*t,blend);
        h=mix(4*v+(h>>1),2*h,blend);
    }else{t*=2;h*=2;}
    int best=0,id=DIM_NETHER_WASTES;
    int soul=-256*h-128*128,red=204*t-102*102;
    int blue=256*h-128*128-96*96,basalt=-256*t-128*128-45*45;
    if(soul>best){best=soul;id=DIM_SOUL_SAND_VALLEY;}
    if(red>best){best=red;id=DIM_CRIMSON_FOREST;}
    if(blue>best){best=blue;id=DIM_WARPED_FOREST;}
    return basalt>best?DIM_BASALT_DELTAS:id;
}
typedef struct {
    uint8_t biome,floor,roof,base,cap;
    Kind top,under,rock;
    unsigned r;
} DimVault;
static DimVault dim_vault(unsigned seed,int x,int z){
    int biome=dim_nether_biome(seed,x,z),dx=x-96,dz=z-96;
    int radius=dim_radius(dx,dz);
    unsigned r=field(seed^0x91447u,x,z);
    int mass=noise(seed+83,x,z,5),arch=noise(seed+290,x,z,4);
    int shelf=noise(seed+786,x,z,3);
    int floor=39+((mass*31+arch*16+shelf*8)>>8);
    int roof=94+((noise(seed+990,x,z,5)*35-shelf*14)>>8);
    Kind rock=BRIMSTONE,under=rock,top=rock;
    if(biome==DIM_BASALT_DELTAS){
        int stack=field(seed^0xe3u,x>>1,z>>1)&7;
        floor+=stack==7?6:stack-3;
        rock=BLACKSTONE;under=R_BASALT;
        top=(r&31)?R_BASALT:R_MAGMA;
    }else if(biome==DIM_SOUL_SAND_VALLEY){
        top=arch<0?SOUL_SAND:R_SOUL_SOIL;
        under=R_SOUL_SOIL;
    }else if(biome==DIM_CRIMSON_FOREST)top=R_RED_GROUND;
    else if(biome==DIM_WARPED_FOREST)top=R_TEAL_GROUND;
    else if(floor<36&&arch>0)top=GRAVEL;
    if(radius<50){
        int k=limit((radius-16)*12,0,256);
        floor=mix(39,floor,k);
        if(floor<34)floor=34;
    }
    if(arrival(x,z)){
        /* The outpost and bridge stay above the lava. Three walkable
         * shoulders connect the original landing to the new vault. */
        floor=abs(dx)+abs(dz)<10?38:26;
        if((dx<0&&abs(dz)<3)||abs(dx)<3)floor=39;
        top=under=rock=BRIMSTONE;
    }else if(radius>50&&shelf>92&&arch>30)floor=roof;
    if(floor<=31)top=biome==DIM_BASALT_DELTAS?R_BASALT:(r&7)?BRIMSTONE:R_MAGMA;
    return (DimVault){biome,limit(floor,7,118),limit(roof,66,117),
                      r&3,127-((r>>7)&3),top,under,rock,r};
}

/* An island chain just beyond the existing spike ring leads to an
 * unbounded field of seeded outlying islands. The smooth erosion scalar
 * uses the supplied cuts +32, -8 and -28 in 1/128 units. The central
 * fight and the floor under the crystal towers stay on solid land. */
typedef struct {int biome,top,bottom;} DimIsland;
static int dim_lattice(int x){return x>=0?(x+40)/80:-((39-x)/80);}
static DimIsland dim_island(unsigned seed,int x,int z){
    int dx=x-96,dz=z-96,r=dim_radius(dx,dz);
    int r2=r<=90?dx*dx+dz*dz:16384;
    unsigned s=seed+99999u;
    if(r2<=64*64){
        int a=noise(s,x,z,5),b=noise(s+1,x,z,4),c=noise(s+2,x,z,3);
        int mass=3840-r2+6*a+3*b+2*c;
        if(mass<=0)return (DimIsland){DIM_THE_END,-1,0};
        int y=r2<96?71:70+((a+b+c)>>6);
        int depth=limit(3+(mass>>7),3,32);
        return (DimIsland){DIM_THE_END,y,y-depth};
    }
    int u=dim_lattice(dx),v=dim_lattice(dz);
    unsigned h=field(s^0xefa1u,u,v);
    int i=dx-u*80+4-(int)(h&7),j=dz-v*80+4-(int)((h>>3)&7);
    int e=70-((i*i+j*j)>>3)+(noise(s+5,x,z,4)>>3)+(noise(s+6,x,z,3)>>4);
    if(r2<6400){
        int rim=((r2-4900)*3>>5)-28;
        if(e>rim)e=rim;
    }
    if(e>=-28){
        int id=e>32?DIM_END_HIGHLANDS:e>=-8?DIM_END_MIDLANDS:DIM_END_BARRENS;
        int y=61+(e>>3)+(int)((h>>7)&3);
        return (DimIsland){id,y,y-(2+((e+28)>>2))};
    }
    /* SmallEndIslands covers the void too. Use a separate low, tapered
     * body, rather than describing empty air with a new biome name. */
    if((u==-1&&!v)||(v==-1&&!u)){
        /* One low, walkable satellite touches the barren rim of each
         * return isle. Other satellites still demand a jump or bridge. */
        int along=u?j:i,across=u?i:j;
        int mass=49-across*across-(along-29)*(along-29);
        if(mass>0){
            int y=57+(int)((h>>7)&3)+(mass>>5);
            return (DimIsland){DIM_SMALL_END_ISLANDS,y,y-2-(mass>>3)};
        }
    }
    unsigned b=field(s+93,x>>4,z>>4);
    int a=(x&15)-6-(int)(b&3),c=(z&15)-6-(int)((b>>2)&3);
    int fall=9+(int)((b>>9)&15)-a*a-c*c;
    if(r2<70*70||fall<0||((b>>4)&3)==3)return (DimIsland){DIM_SMALL_END_ISLANDS,-1,0};
    int y=51+(int)((b>>14)&15)+(fall>>4);
    return (DimIsland){DIM_SMALL_END_ISLANDS,y,y-2-(fall>>2)};
}

int dimension_biome(int region,unsigned seed,int x,int z){
    if(x< -33554432||x>33554432||z< -33554432||z>33554432)return -1;
    if(region==NETHER)return dim_nether_biome(seed,x,z);
    if(region==END)return dim_island(seed,x,z).biome;
    return -1;
}

static void dim_huge_fungus(const DimWindow *a,int x,int y,int z,int blue,unsigned r){
    int h=5+((r>>8)&7);
    Kind stem=blue?R_TEAL_TRUNK:R_RED_TRUNK,cap=blue?R_TEAL_CAP:R_RED_CAP;
    dim_box(a,x,y+1,z,1,h,1,stem);
    for(int j=-2;j<=2;j++)for(int i=-2;i<=2;i++){
        if((abs(i)+abs(j)==4)||arrival(x+i,z+j))continue;
        r=dice(r+13);
        int rim=abs(i)==2||abs(j)==2;
        int top=y+h+1-rim,n=rim?1+(int)(r&3):i||j?2:1;
        dim_box(a,x+i,top-n+1,z+j,1,n,1,cap);
        if(n>1&&!(r&48))dim_put(a,x+i,top-n+1,z+j,R_LIGHT);
        if(!blue&&rim&&((r>>10)&3)==0)
            dim_box(a,x+i,top-n-1,z+j,1,2,1,D_WEEP);
    }
}
static void dim_chorus(const DimWindow *a,int x,int y,int z,unsigned r){
    int h=3+((r>>12)&3);
    dim_box(a,x,y+1,z,1,h,1,R_CHORUS);
    dim_put(a,x,y+h+1,z,R_FLOWER);
    for(int k=0;k<4;k++){
        if(!(r&(1u<<(k+16))))continue;
        int i=x+(k==0)-(k==2),j=z+(k==1)-(k==3);
        int y0=y+h-1,n=1+((r>>(2*k+20))&3);
        dim_box(a,i,y0,j,1,n,1,R_CHORUS);
        dim_put(a,i,y0+n,j,R_FLOWER);
    }
}
static void dim_fossil(const DimWindow *a,int x,int y,int z,unsigned r){
    int across=r&1;
    for(int j=-2;j<=2;j++){
        int u=x+(across?j:0),v=z+(across?0:j);
        dim_put(a,u,y,v,D_BONE);
        if(j&1)continue;
        for(int s=-1;s<=1;s+=2){
            int h=2+((r>>(j+8+s))&3);
            dim_box(a,u+(across?0:s),y,v+(across?s:0),1,h,1,D_BONE);
            dim_put(a,u+(across?0:2*s),y+h-1,v+(across?2*s:0),D_BONE);
        }
    }
}
/* Visit a halo of decoration anchors. Only the intersection with this
 * column is written. A crown, fossil or chorus branch can cross either
 * seam and survives loading the neighbour before its source. */
static void dim_plants(const DimWindow *a,int region,unsigned seed){
    for(int v=(a->z>>3)-1;v<=(a->z>>3)+2;v++)
    for(int u=(a->x>>3)-1;u<=(a->x>>3)+2;u++){
        unsigned r=field(seed^0x17754u,u,v);
        if(!(r&3))continue;
        int x=8*u+1+((r>>3)&3)+((r>>6)&1);
        int z=8*v+1+((r>>7)&3)+((r>>10)&1);
        if((unsigned)(x-a->x+2)>=20||(unsigned)(z-a->z+2)>=20)continue;
        if(region==END){
            DimIsland c=dim_island(seed,x,z);
            if(c.biome==DIM_END_HIGHLANDS)dim_chorus(a,x,c.top,z,r);
        }else{
            DimVault c=dim_vault(seed,x,z);
            if(c.floor<32||c.floor+17>=c.roof||arrival(x,z))continue;
            if(c.top==R_RED_GROUND||c.top==R_TEAL_GROUND){
                dim_huge_fungus(a,x,c.floor,z,c.top==R_TEAL_GROUND,r);
            }else if(c.biome==DIM_SOUL_SAND_VALLEY&&!(r&24)&&
                     (x<83||x>136||z<83||z>109))
                dim_fossil(a,x,c.floor,z,r);
        }
    }
}

static void dim_nether_material(const DimWindow *a,unsigned seed,int x,int z,const DimVault *c){
    unsigned r=c->r;
    int y=c->floor+1;
    /* Two-block horizontal veins with one shared depth and exposed tips.
     * Avoid modifying the bedrock gradient or the surface material. */
    unsigned ore=field(seed+71,x>>1,z>>1);
    if(!(ore&3)&&(r&7)!=1){
        int v=5+(((int)(ore>>25)*(c->floor-6))>>7);
        dim_put(a,x,v,z,(ore&16)?R_QUARTZ:NETHER_GOLD);
    }
    unsigned ancient=field(seed+173,x>>1,z>>1);
    if(!(ancient&31)&&(r&1)&&c->floor>8){
        int h=limit(c->floor-7,1,13);
        dim_put(a,x,6+(((int)(ancient>>25)*h)>>7),z,DEBRIS);
    }
    if(arrival(x,z)||y+8>=c->roof)return;
    if(!(r&127)){
        int span=1+((r>>8)&3);
        dim_box(a,x,c->roof-span,z,1,span+1,1,LAMP);
    }
    if(y<32){
        if((r&511)==9)dim_box(a,x,31,z,1,c->roof-31,1,HOT_LAVA);
        return;
    }
    switch(c->biome){
    case DIM_CRIMSON_FOREST:
        if(!(r&7))dim_put(a,x,y,z,r&16?R_RED_ROOT:R_RED_MUSHROOM);
        if((r&31)==1){
            int n=3+((r>>13)&7);
            if(y+n<c->roof)dim_box(a,x,c->roof-n,z,1,n,1,D_WEEP);
        }
        break;
    case DIM_WARPED_FOREST:
        if(!(r&7))dim_put(a,x,y,z,r&16?R_TEAL_ROOT:R_TEAL_MUSHROOM);
        else if((r&15)==1)dim_put(a,x,y,z,D_SPROUT);
        else if((r&31)==2)dim_box(a,x,y,z,1,2+((r>>12)&3),1,D_TWIST);
        break;
    case DIM_BASALT_DELTAS:
        if(!(r&31)){
            int n=2+((r>>10)&15);
            dim_box(a,x,y,z,1,limit(n,1,c->roof-y),1,R_BASALT);
        }else if((r&63)==7)dim_put(a,x,y,z,D_FIRE);
        break;
    case DIM_SOUL_SAND_VALLEY:
        if(!(r&255))dim_box(a,x,y,z,1,c->roof-y,1,R_BASALT);
        else if((r&31)==3)dim_put(a,x,y,z,D_SOUL_FIRE);
        else if((r&63)==5)dim_put(a,x,y,z,R_RED_ROOT);
        break;
    default:
        if(!(r&63))dim_put(a,x,y,z,r&128?D_BROWN:D_RED);
        else if((r&127)==11)dim_put(a,x,y,z,D_FIRE);
        break;
    }
}

/* Keep the original fortress, portal, trading post and their exact
 * chest, spawner and crop positions from landmarks.c even when the whole
 * column is discarded and then recomputed without running landmarks(). */
static void dim_outpost(const DimWindow *a){
    if(a->x>131||a->x+15<89||a->z>113||a->z+15<82)return;
    for(int z=a->z;z<a->z+16;z++)for(int x=a->x;x<a->x+16;x++){
        if(x<89||x>131||z<82||z>113)continue;
        int dx=x-97,b=z-96;
        int d=dx*dx+b*b;
        if(d>100+(int)(dice(x+271u*z)&15))continue;
        int y=d<65?39:38;
        for(int j=31+(d>>4);j<=y;j++)
            dim_put(a,x,j,z,(j<y-2&&((j*41+x+z)%21==0))?NETHER_GOLD:BRIMSTONE);
        if(d<75)dim_box(a,x,40,z,1,8,1,AIR);
        if(d>50&&d<65&&b!=0&&!(dice(z*1787u+x)&3))dim_put(a,x,y,z,NETHER_GOLD);
    }
    dim_box(a,92,39,93,8,1,7,BLACKSTONE);
    for(int z=94;z<=97;z++)for(int y=39;y<=43;y++)
        dim_put(a,93,y,z,y==39||y==43||z==94||z==97?OBSIDIAN:PORTAL);
    dim_box(a,98,39,88,7,1,6,BLACKSTONE);
    for(int x=98;x<=104;x+=6)for(int z=88;z<=93;z+=5){
        dim_box(a,x,31,z,1,13,1,BLACKSTONE);dim_put(a,x,43,z,LAMP);
    }
    dim_box(a,98,44,88,7,1,6,BLACKSTONE);
    dim_box(a,99,40,89,5,4,4,AIR);
    dim_box(a,99,40,88,5,1,1,GOLD);
    dim_put(a,99,40,90,CHEST);
    /* Arcade and bridge. Safely clear only the interior span. */
    dim_box(a,100,40,93,30,10,7,AIR);
    dim_box(a,100,38,93,30,2,7,NETHER_BRICKS);
    for(int x=101;x<=122;x++)for(int i=-1;i<=1;i+=2){
        int z=96+i*3;
        if(x%6==1){
            dim_box(a,x,29,z,2,16,1,NETHER_BRICKS);
            dim_box(a,x,44,93,2,1,7,NETHER_BRICKS);
            dim_put(a,x,43,96,LAMP);
        }else if(x%6!=2)dim_put(a,x,40,z,NETHER_FENCE);
    }
    for(int x=117;x<=131;x++)for(int z=88;z<=104;z++){
        if((unsigned)((x-a->x)|(z-a->z))>=16)continue;
        dim_box(a,x,40,z,1,11,1,AIR);
        dim_box(a,x,37,z,1,3,1,NETHER_BRICKS);
        if((x==117||x==131||z==88||z==104)&&!(x==117&&abs(z-96)<3)){
            dim_box(a,x,40,z,1,6,1,NETHER_BRICKS);
            if(((x==117||x==131)?z:x)%4)dim_box(a,x,41,z,1,3,1,NETHER_FENCE);
        }
    }
    for(int x=117;x<=131;x+=7)for(int z=88;z<=104;z+=8){
        if(z==96&&x==117)continue;
        dim_box(a,x,30,z,1,16,1,NETHER_BRICKS);
        dim_put(a,x,43,z,LAMP);
    }
    for(int z=89;z<=103;z+=14){
        dim_box(a,119,39,z,10,1,1,SOUL_SAND);dim_box(a,119,40,z,10,1,1,WART_CROP);
        dim_box(a,117,46,z-1,15,1,3,NETHER_BRICKS);
    }
    dim_box(a,123,40,94,5,1,5,NETHER_BRICKS);
    dim_put(a,125,41,96,SPAWNER);dim_put(a,119,40,101,CHEST);
    dim_box(a,118,46,95,13,1,3,NETHER_BRICKS);
    for(int z=92;z<=100;z+=8)for(int x=119;x<=129;x+=10){
        dim_box(a,x,40,z,1,7,1,NETHER_BRICKS);dim_put(a,x,43,z,LAMP);
    }
    for(int z=90;z<=102;z++)for(int x=118;x<=130;x++)
        if(!(dice(x*129u+z)&15))dim_put(a,x,35,z,NETHER_GOLD);
}

static void dim_nether(const DimWindow *a,unsigned seed){
    int high=limit(a->y+a->h,0,128),low=limit(a->y,0,128);
    if(low>=high)return;
    for(int dz=0;dz<16;dz++){
        DimVault row[16];
        int z=a->z+dz;
        for(int i=0;i<16;i++)row[i]=dim_vault(seed,a->x+i,z);
        for(int y=low;y<high;y++){
            Kind *p=a->p+(y-a->y)*a->layer+dz*a->row;
            for(int i=0;i<16;i++){
                const DimVault *c=row+i;
                if(y<=c->base||y>=c->cap)p[i]=BEDROCK;
                else if(y>=c->roof||y+3<c->floor)p[i]=c->rock;
                else if(y<c->floor)p[i]=c->under;
                else if(y==c->floor)p[i]=c->top;
                else if(y<=30)p[i]=HOT_LAVA;
            }
        }
        for(int i=0;i<16;i++)dim_nether_material(a,seed,a->x+i,z,row+i);
    }
    dim_plants(a,NETHER,seed);
    dim_outpost(a);
}

/* Side 0 is the main island; side 1 lies in the nearest highlands.
 * Both stay in the first 160-block play window. Keep the seven-block
 * landing apron clear so a player facing either way can step off. */
int dimension_gateway(unsigned seed,int side,int *x,int *y,int *z){
    if((unsigned)side>1||!x||!y||!z)return 0;
    unsigned turn=dice(seed^0xb346u);
    int axis=side?16:66,cross=96+(side?((int)(turn>>27)-16)/4:turn&2?10:-10);
    *x=turn&1?axis:cross;*z=turn&1?cross:axis;
    *y=dim_island(seed,*x,*z).top+3;
    return 1;
}
/* Absolute source block in, absolute destination feet block out.
 * The caller verifies the live block and the completed boss fight. */
int dimension_gateway_target(unsigned seed,int x,int y,int z,int *tx,int *ty,int *tz){
    if(!tx||!ty||!tz)return 0;
    int side=x<40||z<40,u,v,w;
    dimension_gateway(seed,side,&u,&v,&w);
    if(x!=u||y!=v||z!=w)return 0;
    dimension_gateway(seed,!side,&u,&v,&w);
    *tx=u+2;*ty=v-2;*tz=w;
    return 1;
}
static void dim_gates(const DimWindow *a,unsigned seed){
    if(a->x>110||a->z>110||a->x<0||a->z<0)return;
    for(int i=0;i<2;i++){
        int x,y,z;
        dimension_gateway(seed,i,&x,&y,&z);
        if((unsigned)(x-a->x+3)>=22||(unsigned)(z-a->z+3)>=22)continue;
        dim_box(a,x-3,y-4,z-3,7,2,7,END_STONE);
        dim_box(a,x-3,y-2,z-3,7,9,7,AIR);
        for(int s=-1;s<=1;s+=2){
            dim_box(a,x-1,y+s,z,3,1,1,BEDROCK);
            dim_box(a,x,y+s,z-1,1,1,3,BEDROCK);
            dim_put(a,x,y+2*s,z,BEDROCK);
        }
        dim_put(a,x,y,z,ISLAND_GATE); /* mcl_portals:portal_gateway */
    }
}
static void dim_arena(const DimWindow *a,unsigned seed){
    if(a->x>145||a->x+15<46||a->z>145||a->z+15<46)return;
    for(int i=0;i<SPIRES;i++){
        int x=spire[i][0],z=spire[i][2],y=spire[i][1];
        if((unsigned)(x-a->x+5)>=26||(unsigned)(z-a->z+5)>=26)continue;
        unsigned k=dice(seed+121u*i);
        int r=2+(k&3);
        for(int v=-r;v<=r;v++)for(int u=-r;u<=r;u++)
            if(u*u+v*v<=r*r+1)dim_box(a,x+u,54,z+v,1,y-53,1,OBSIDIAN);
        if((k&15)<4&&y<107){
            for(int v=-2;v<=2;v++)for(int u=-2;u<=2;u++){
                int edge=abs(u)==2||abs(v)==2;
                dim_box(a,x+u,y+(edge?1:4),z+v,1,edge?4:1,1,BARS);
            }
        }
        dim_put(a,x,y,z,BEDROCK);
        if(i==9)dim_box(a,x-5,y+1,z-5,11,127-y,11,AIR);
    }
    for(int z=-3;z<=3;z++)for(int x=-3;x<=3;x++){
        int r=x*x+z*z;
        if(r<=10)dim_put(a,96+x,71,96+z,BEDROCK);
        if(r>=6&&r<=10)dim_put(a,96+x,72,96+z,BEDROCK);
    }
    dim_box(a,96,72,96,1,4,1,BEDROCK);
    for(int i=0;i<4;i++)dim_put(a,96+(i==0)-(i==2),74,96+(i==1)-(i==3),TORCH);
    dim_box(a,123,71,94,5,1,5,OBSIDIAN);
    dim_box(a,123,72,94,5,4,5,AIR);
}
static void dim_end(const DimWindow *a,unsigned seed){
    if(a->y>=112||a->y+a->h<=0)return;
    for(int z=a->z;z<a->z+16;z++)for(int x=a->x;x<a->x+16;x++){
        DimIsland c=dim_island(seed,x,z);
        if(c.top>=0)dim_box(a,x,c.bottom,z,1,c.top-c.bottom+1,1,END_STONE);
    }
    dim_plants(a,END,seed);
    dim_arena(a,seed);
    dim_gates(a,seed);
}
static void dim_generate(const DimWindow *a,int region,unsigned seed){
    if(region==NETHER)dim_nether(a,seed);else dim_end(a,seed);
}
/* 16x16 y-major column. The cell at local (x,y,z) is p[y*256+z*16+x].
 * Y slices may arrive in arbitrary order. No state, allocation or neighbour
 * lookup is needed. Use the same implementation for full stored worlds. */
int dimension_column(Kind *column,int h,int y0,int region,unsigned seed,int cx,int cz){
    if(!column||h<1||h>256||y0< -512||y0>512||
       (region!=NETHER&&region!=END)||cx< -(WORLD_PAD/16+16)||cx>(WORLD_PAD/16+16)||
       cz< -(WORLD_PAD/16+16)||cz>(WORLD_PAD/16+16))return -1;
    DimWindow a={column,cx*16,cz*16,y0,h,16,256};
    memset(column,0,(size_t)h*256*sizeof *column);
    dim_generate(&a,region,seed);
    return 0;
}
int seed_dimension_v2(Level *w,int region,unsigned seed){
    if(!w||(region!=NETHER&&region!=END))return -1;
    if(allocate_world(w,192,region==NETHER?128:112,192))return -1;
    w->seed=seed;
    w->base_crc=dice(seed^(region==NETHER?0x37868d92u:0x5d6c2b18u));
    for(int z=0;z<192;z+=16)for(int x=0;x<192;x+=16){
        DimWindow a={w->blocks+z*w->w+x,x,z,0,w->h,w->w,w->layer};
        dim_generate(&a,region,seed);
    }
    return 0;
}
#endif
