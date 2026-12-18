/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Tower, bridge and ship profiles baked from the supplied mcl_end templates.
 * A site owns at most one ship and the moonward approach on its own island.
 * Regenerate in absolute coordinates before applying the saved column delta. */
#include "spire_city.inc"
static void spire_rotate(int i,int j,int turn,int *x,int *z){
    switch(turn&3){
    case 0:*x=i;*z=j;break;
    case 1:*x=j;*z=-i;break;
    case 2:*x=-i;*z=-j;break;
    default:*x=-j;*z=i;break;
    }
}
int spire_origin(unsigned seed,int u,int v,int *x,int *y,int *z,int *r,int *dock){
    /* The far gate always has a landing within sight. Its three-block
     * apron abuts the end of the path, never a wall or a foundation. */
    if((u==-1&&!v)||(!u&&v==-1)){
        dimension_gateway(seed,1,x,y,z);
        if((*x==16)!=!!u)return 0;
        *r=u?0:3;
        if(u)*x-=13;else *z-=13;
        *y-=3;*dock=1;
        return 1;
    }
    /* Outlying city centres are at least two island pitches apart. Keep
     * the two neighbours of the guaranteed ship clear, even after rotation. */
    if(((u|v)&1)||(!u&&!v)||(u==-2&&!v)||(v==-2&&!u))return 0;
    unsigned h=field(seed^0x5c6e891du,u,v);
    if((h&3u)==0)return 0;
    *r=(h>>3)&3;*dock=(h>>6)&1;
    *x=96+80*u;*z=96+80*v;
    DimIsland a=dim_island(seed,*x,*z);
    if(a.biome!=DIM_END_HIGHLANDS)return 0;
    *y=a.top;
    return 1;
}
static int spire_place(Level *w,int slot,int x0,int z0,int x,int y,int z,int turn,int dock){
    int i,j;
    spire_rotate(x0-x,z0-z,-turn,&i,&j);
    const int left=dock?CITY_LEFT:-10;
    if(i<left-15||i>CITY_RIGHT+15||j<CITY_BACK-15||j>CITY_FRONT+15)return 0;
    int first=slot*w->h*256;
    for(int dz=0;dz<16;dz++)for(int dx=0;dx<16;dx++){
        int a,b;
        spire_rotate(x0+dx-x,z0+dz-z,-turn,&a,&b);
        if(a<left||a>CITY_RIGHT||b<CITY_BACK||b>CITY_FRONT)continue;
        int q=spire_index[(b-CITY_BACK)*(1+CITY_RIGHT-CITY_LEFT)+a-CITY_LEFT];
        if(!q)continue;
        int cell=first+16*dz+dx;
        Kind *p=w->blocks+cell;
        if(!spire_runs[q].bottom){
            /* Only the load-bearing base meets natural terrain. Clear
             * local chorus stalks, leaving the rest of the island intact. */
            for(int h=y;h<=y+17;h++)p[h*256]=AIR;
            for(int h=y-1;h>=y-11&&p[h*256]!=END_STONE;h--)
                p[h*256]=h>=y-2?1065:END_STONE;
        }
        for(;spire_runs[q].top;q++){
            unsigned node=spire_runs[q].node;
            Kind k=node&KIND_MASK;
            unsigned face=node>>12;
            if(k==3089||coffer(k)||in_frame(k))face=(face&4)|((face+turn)&3);
            for(int h=y+spire_runs[q].bottom;h<y+spire_runs[q].top;h++){
                int at=cell+h*256;
                w->blocks[at]=k;
                if(face&&!set_heading(&w->orient,at,face))return -1;
                if(k==FRAME_ITEM)w->land->ship_frame[slot]=(uint16_t)(at-first+1);
            }
        }
    }
    return 0;
}
/* Look up only the adjoining island pitches, once a second in the End.
 * The post itself is the empty cell from the source template. Its normal
 * terrain edit bit doubles as a tombstone (an explicit air override), so
 * a defeated sentry never needs an always-resident sleeping entity. */
int spire_posts(const Level *w,Vec at,int *positions,int room){
    const Land *l=w->land;
    if(!l||!l->cities||w->region!=END||w->h!=256)return 0;
    int px=at.x>>16,py=at.y>>16,pz=at.z>>16;
    int u=dim_lattice(l->ox+px-96),v=dim_lattice(l->oz+pz-96),n=0;
    for(int j=v-1;j<=v+1;j++)for(int i=u-1;i<=u+1;i++){
        int cx,cy,cz,r,dock;
        if(!spire_origin(w->seed,i,j,&cx,&cy,&cz,&r,&dock))continue;
        cx-=l->ox;cz-=l->oz;
        for(unsigned m=0;m<sizeof(spire_post)/sizeof(*spire_post);m++){
            const int8_t *p=spire_post[m];
            if(!dock&&p[0]<-10)continue;
            int x,z,y=cy+p[1];
            spire_rotate(p[0],p[2],r,&x,&z);
            x+=cx;z+=cz;
            if(abs(px-x)>19||abs(pz-z)>19||abs(py-y)>19||!within(w,x,y,z))continue;
            int a=address(w,x,y,z);
            if(a<0||w->blocks[a]||(w->changed[a>>3]&(1<<(a&7))))continue;
            /* Eligibility is checked by the spawner. Keep the coordinate
             * discoverable even after a supporting block was broken, so a
             * guard which teleports away can consume its original post. */
            if(n<room)positions[n++]=a;
        }
    }
    return n;
}
int spire_column(Level *w,int slot){
    Land *l=w->land;
    if(!l||!l->cities||w->region!=END||w->h!=256||(unsigned)slot>=LAND_CELLS)return -1;
    int x0=l->cell[slot].cx*16,z0=l->cell[slot].cz*16;
    int u=dim_lattice(x0-96+8),v=dim_lattice(z0-96+8);
    for(int j=v-1;j<=v+1;j++)for(int i=u-1;i<=u+1;i++){
        int x,y,z,r,dock;
        if(!spire_origin(w->seed,i,j,&x,&y,&z,&r,&dock))continue;
        if(spire_place(w,slot,x0,z0,x,y,z,r,dock))return -1;
    }
    return 0;
}
