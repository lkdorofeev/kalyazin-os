/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Named worlds use their seed throughout. Never edit a .mcm file or
 * change its key: earlier saves still depend on the exported base map.
 * Coordinates of the portal, merchants, boss arena and the ten crystal
 * mounts are contracts with landmarks.c, realm.c and end.c. */
enum {
    R_BASALT=185,R_SOUL_SOIL=205,R_RED_MUSHROOM=867,R_RED_GROUND=868,
    R_RED_ROOT=869,R_LIGHT=871,R_TEAL_MUSHROOM=873,R_TEAL_GROUND=874,
    R_TEAL_ROOT=875,R_TEAL_CAP=876,R_FLOWER=1058,R_CHORUS=1062,
    R_MAGMA=1679,R_RED_CAP=1687,R_QUARTZ=1698,R_RED_TRUNK=3357,R_TEAL_TRUNK=3364
};
static void rput(Level *w,int x,int y,int z,Kind k){
    if(within(w,x,y,z))w->blocks[(y*w->l+z)*w->w+x]=k;
}
static int arrival(int x,int z){return x>=85&&x<=134&&z>=85&&z<=107;}
static void giant_fungus(Level *w,int x,int y,int z,int blue,uint32_t r){
    int h=5+(r>>8&7);
    Kind stem=blue?R_TEAL_TRUNK:R_RED_TRUNK,cap=blue?R_TEAL_CAP:R_RED_CAP;
    for(int k=1;k<=h;k++)rput(w,x,y+k,z,stem);
    for(int j=-2;j<=2;j++)for(int i=-2;i<=2;i++){
        if(abs(i)+abs(j)==4||arrival(x+i,z+j))continue;
        int rim=abs(i)==2||abs(j)==2;
        r=dice(r+13u);
        int top=y+h+1-rim;
        for(int k=0;k<=(rim?(int)(r&3):1);k++){
            if(!k||!block(w,x+i,top-k,z+j))
                rput(w,x+i,top-k,z+j,k&&!(r&48)?R_LIGHT:cap);
        }
    }
}
static void underworld(Level *w,unsigned seed){
    /* Compute the two vault surfaces a row at a time. The layer-major
     * writes keep all 192 horizontal samples contiguous in SDRAM. */
    struct Cell {uint8_t floor,roof;uint16_t top,rock;uint32_t r;} cells[192];
    for(int z=0;z<192;z++){
        for(int x=0;x<192;x++){
            int heat=noise(seed+157,x,z,5);
            int arch=noise(seed+290,x,z,4);
            int ledge=noise(seed+786,x,z,3);
            int floor=37+((noise(seed+83,x,z,5)*34+arch*14+ledge*7)>>8);
            int roof=93+((noise(seed+990,x,z,5)*39-ledge*18)>>8);
            int rock=BRIMSTONE,top=rock;
            unsigned r=field(seed^0x7935u,x,z);
            if(heat>36)top=R_RED_GROUND;
            else if(heat< -35)top=R_TEAL_GROUND;
            else if(arch>45){top=R_BASALT;rock=BLACKSTONE;floor+=ledge>20?(r&3):0;}
            else if(arch< -28)top=(r&7)?SOUL_SAND:R_SOUL_SOIL;
            int dist=abs(x-96)+abs(z-96);
            if(arrival(x,z)){floor=dist<10?38:26;top=rock=BRIMSTONE;}
            else if(ledge>96&&arch>27)floor=roof;
            if(floor<=31&&top!=R_BASALT)top=r%17?BRIMSTONE:R_MAGMA;
            cells[x]=(struct Cell){limit(floor,7,113),limit(roof,66,118),top,rock,r};
        }
        for(int y=0;y<w->h;y++){
            Kind *row=w->blocks+y*w->layer+z*192;
            for(int x=0;x<192;x++){
                const struct Cell *c=cells+x;
                if(!y||y==127)row[x]=BEDROCK;
                else if(y<c->floor||y>=c->roof)row[x]=c->rock;
                else if(y==c->floor)row[x]=c->top;
                else if(y<=30)row[x]=HOT_LAVA;
            }
        }
        for(int x=0;x<192;x++){
            const struct Cell *c=cells+x;
            unsigned r=c->r;
            if((r&31)==2)rput(w,x,8+(r>>12)%11,z,DEBRIS);
            if(!(r&7))rput(w,x,6+(r>>17)%(c->floor-5),z,(r&64)?R_QUARTZ:NETHER_GOLD);
            if(!(r%117)){
                for(int k=0;k<=1+(int)(r>>7&3);k++)rput(w,x,c->roof-k,z,LAMP);
            }
            if(arrival(x,z)||c->floor<32||c->floor+17>=c->roof)continue;
            if(c->top==R_RED_GROUND||c->top==R_TEAL_GROUND){
                int blue=c->top==R_TEAL_GROUND;
                if(!(r&7))rput(w,x,c->floor+1,z,r&16?
                    (blue?R_TEAL_ROOT:R_RED_ROOT):(blue?R_TEAL_MUSHROOM:R_RED_MUSHROOM));
            }
            if(!(r%127)&&c->top==R_BASALT)
                for(int k=1;k<4+(int)(r>>12&15);k++)rput(w,x,c->floor+k,z,R_BASALT);
        }
    }
    /* A separate pass prevents a tree crossing a row edge from being
     * cut in half by a later row. Solid ledges and arrival stay clear. */
    for(int z=3;z<189;z++)for(int x=3;x<189;x++){
        if(arrival(x,z))continue;
        unsigned r=field(seed^0x17754u,x,z);
        if((r&63)!=31)continue;
        int y=61;
        for(;y>=32;y--){
            Kind k=block(w,x,y,z);
            if(k!=R_RED_GROUND&&k!=R_TEAL_GROUND)continue;
            if(!block(w,x,y+4,z)&&!block(w,x,y+12,z))
                giant_fungus(w,x,y,z,k==R_TEAL_GROUND,r);
            break;
        }
    }
}
static void outer_islands(Level *w,unsigned seed){
    /* Adapt the supplied mcl_end_island density rule to the local arena:
     * the squared horizontal radius competes with four seeded octaves.
     * Approximate the vertical parabola with successive integer layers. */
    unsigned s=seed+99999u;
    for(int z=0;z<192;z++)for(int x=0;x<192;x++){
        int dx=x-96,dz=z-96,r2=dx*dx+dz*dz;
        int a=noise(s,x,z,5),b=noise(s+1,x,z,4),c=noise(s+2,x,z,3),d=noise(s+3,x,z,2);
        int density=3900-r2+8*a+5*b+3*c+2*d;
        int island=r2>5800&&a+((2*b+c)>>2)>64;
        if(island)density=limit((a+((2*b+c)>>2)-64)*21,0,1450);
        if(density<=0)continue;
        int y=r2<96?71:island?61+(a>>4):70+((a+b+c)>>6);
        int h=0;
        while(h<32&&(h+1)*(h+1)*6<=density)h++;
        for(int j=0;j<=h;j++)rput(w,x,y-j,z,END_STONE);
        if(island){
            unsigned v=field(seed+96,x,z);
            if(!(v&31)){
                int n=2+(v>>9&3),i=v&128?1:-1;
                for(int j=1;j<=n;j++)rput(w,x,y+j,z,R_CHORUS);
                rput(w,x,y+n+1,z,R_FLOWER);
                if(v&64){rput(w,x+i,y+n-1,z,R_CHORUS);rput(w,x+i,y+n,z,R_FLOWER);}
            }
        }
    }
    for(int i=0;i<SPIRES;i++){
        int X=spire[i][0],Z=spire[i][2],Y=spire[i][1];
        unsigned k=dice(seed+121u*i);
        int r=2+k%4;
        for(int dz=-r;dz<=r;dz++)for(int dx=-r;dx<=r;dx++)if(dx*dx+dz*dz<=r*r+1)
            for(int y=54;y<=Y;y++)rput(w,X+dx,y,Z+dz,OBSIDIAN);
        if((k&15)<4&&Y<107){
            for(int z=-2;z<=2;z++)for(int x=-2;x<=2;x++)
                for(int y=1;y<=4;y++)if(abs(x)==2||abs(z)==2||y==4)rput(w,X+x,Y+y,Z+z,BARS);
        }
    }
    for(int z=-3;z<=3;z++)for(int x=-3;x<=3;x++){
        int r=x*x+z*z;
        if(r<=10)rput(w,96+x,71,96+z,BEDROCK);
        if(r>=6&&r<=10)rput(w,96+x,72,96+z,BEDROCK);
    }
    for(int y=72;y<=75;y++)rput(w,96,y,96,BEDROCK);
    for(int i=0;i<4;i++)rput(w,96+(i==0)-(i==2),74,96+(i==1)-(i==3),TORCH);
}
int seed_dimension(Level *w,int region,unsigned seed){
    if(region!=NETHER&&region!=END)return -1;
    if(allocate_world(w,192,region==NETHER?128:112,192))return -1;
    w->seed=seed;w->base_crc=dice(seed^((region==NETHER)?0xe5710b34u:0xced76510u));
    if(region==NETHER)underworld(w,seed);else outer_islands(w,seed);
    return 0;
}
