/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by actors.c. All OBJ coordinates use 1/256 nodes. Invisible
 * quads are culled in model space before projecting or composing a trim. */
typedef struct {
    uint8_t corners[4];int8_t norm[3];uint8_t shade,slot;
    uint16_t surface[8],mask[TEMPLATE_COUNT];
} RackFace;
#include "mannequin.inc"
enum { FIRST_INLAY=3584, INLAYS=512 };
static struct {uint32_t key,frame;} inlays[INLAYS];
static uint32_t paint_frame;
static int pick_cell(uint32_t key);
#include "wall_survey.h"
static struct {uint16_t token,slot[18];uint32_t mask;} writing_cache[MAX_STORES];
void clear_overlays(void){
    worker.cave.generator=worker.cave.cover=0;
    memset(inlays,0,sizeof inlays);memset(writing_cache,0,sizeof writing_cache);
    clear_wall_surveys();paint_frame=1;
}
static int inlay(int material,int mask,int pigment){
    /* Freeing a texture referenced by a span earlier this frame would
       recolor distant stands. Reclaim only tiles idle for this frame. */
    unsigned key=(pigment<<22)|(mask<<12)|material;
    int available=-1;
    for(unsigned h=(key*2654435761u)>>23,j=0;j<INLAYS;j++,h=(h+1)&511){
        if(inlays[h].key==key){
            inlays[h].frame=paint_frame;return FIRST_INLAY+h;
        }
        if(available<0&&inlays[h].frame!=paint_frame)available=h;
        if(!inlays[h].key)break;
    }
    if(available<0)return material-1;
    const uint8_t *dye=rack_paint[pigment],*src=scene->textures[material-1];
    uint8_t *dst=scene->textures[FIRST_INLAY+available];
    for(int j=0;j<256;j++){
        int m=rack_mask[mask][j];
        dst[j]=m?dye[m]:src[j];
    }
    inlays[available].key=key;inlays[available].frame=paint_frame;
    return FIRST_INLAY+available;
}
static void rack_wear(int slot,unsigned metal,Stack stack);
static void rack_model(const Store *r){
    int first=active->actor_spans+worker.folded;
    int pieces[5]={1},styles[5]={0};
    for(int i=1;i<=4;i++){
        Stack a=r->cells[i-1];
        if(!a.kind||item[a.kind].slot!=i)continue;
        pieces[i]=rack_metal[base_kind(a.kind)];styles[i]=a.style;
        if(pieces[i]&&pieces[i]<8){
            rack_wear(i-1,pieces[i],a);
            pieces[i]=0;
        }
    }
    int eye[3]={-dot(origin,ex)>>8,-dot(origin,ey)>>8,-dot(origin,ez)>>8};
    enum { TOTAL_POINTS=sizeof rack_points/sizeof *rack_points };
    Vec vertex[TOTAL_POINTS];
#ifndef RACK_REF
    ScreenCorner out[TOTAL_POINTS];
#endif
    uint8_t ready[TOTAL_POINTS]={0};
    for(unsigned i=0;i<sizeof rack_faces/sizeof *rack_faces;i++){
        const RackFace *f=rack_faces+i;int suit=pieces[f->slot];
        if(!suit)continue;
        int tile=f->surface[suit-1];if(!tile)continue;
        const uint8_t *ix=f->corners;
        const int16_t *v=rack_points[ix[0]];
        if((eye[0]-v[0])*f->norm[0]+(eye[1]-v[1])*f->norm[1]+(eye[2]-v[2])*f->norm[2]<=0)continue;
        int fast=1;
        for(int k=0;k<4;k++){
            unsigned j=ix[k];if(ready[j]){fast&=ready[j];continue;}
            const int16_t *point=rack_points[j];
            vertex[j]=plus(origin,plus(scale(ey,point[1]*256),
                        plus(scale(ex,point[0]*256),scale(ez,point[2]*256))));
#ifdef RACK_REF
            ready[j]=2;fast=0;
#else
            Vec q=vertex[j];
            if(q.z<ZNEAR||abs(q.x)>32*q.z||abs(q.y)>32*q.z){ready[j]=2;fast=0;continue;}
            Fx iz=lens*inv_pos(q.z);
            out[j]=(ScreenCorner){UNIT(200)+times(q.x,iz),UNIT(120)-times(q.y,iz),iz};
            ready[j]=1;
#endif
        }
        int style=styles[f->slot];
        unsigned mask=style?f->mask[(style-1)/MINERAL_COUNT]:0;
        extra=mask?inlay(tile,mask,(style-1)%MINERAL_COUNT):tile-1;
#ifndef RACK_REF
        if(fast){box_face(out,ix[0],ix[1],ix[2],ix[3],0,f->shade);continue;}
#else
        (void)fast;
#endif
        face(vertex[ix[0]],vertex[ix[1]],vertex[ix[2]],vertex[ix[3]],0,f->shade);
    }
    extra=-1;
    if(active->actor_spans+worker.folded>first)active->drawn++;
}
typedef struct {uint8_t corners[4];int8_t norm[3];uint8_t shade;uint16_t tile;} DeskFace;
#include "lectern.inc"
static void desk_model(int filled){
    int eye[3]={-dot(origin,ex)>>4,-dot(origin,ey)>>4,-dot(origin,ez)>>4};
    enum { POINTS=sizeof desk_points/sizeof *desk_points };
    Vec vertices[POINTS];uint8_t ready[POINTS]={0};
    int first=active->actor_spans+worker.folded;
    unsigned count=filled?sizeof desk_faces/sizeof *desk_faces:EMPTY_FACES;
    for(unsigned i=0;i<count;i++){
        const DeskFace *f=desk_faces+i;
        const uint8_t *ix=f->corners;
        const int16_t *v=desk_points[ix[0]];
        if((eye[0]-v[0])*f->norm[0]+(eye[1]-v[1])*f->norm[1]+(eye[2]-v[2])*f->norm[2]<=0)continue;
        for(int k=0;k<4;k++){
            unsigned j=ix[k];if(ready[j])continue;
            const int16_t *p=desk_points[j];
            vertices[j]=plus(origin,plus(scale(ey,p[1]*16),plus(scale(ex,p[0]*16),scale(ez,p[2]*16))));
            ready[j]=1;
        }
        extra=f->tile-1;
        face(vertices[ix[0]],vertices[ix[1]],vertices[ix[2]],vertices[ix[3]],0,f->shade);
    }
    extra=-1;
    if(active->actor_spans+worker.folded>first)active->drawn++;
}
#include "sign_paint.h"
/* Three axis-aligned parts measured from mcl_beacon.b3d, in 1/32
 * blocks. A full-height beam has a single span of geometry between
 * stained glass changes. It never puts invisible nodes in a save. */
static void column_light(Vec base,int bottom,int top,int shade){
    if(bottom>=top)return;
    Vec p=camera(minus(base,eye_at(active)));
    Vec a=plus(p,(Vec){0,cp*bottom,sp*bottom}),b=plus(p,(Vec){0,cp*top,sp*top});
    if(a.z<ZNEAR&&b.z<ZNEAR)return;
    Vec u={8192,0,0};
    extra=(scene->detail&1)?beacon_glow[shade]-1:node_tile(LAMP,3)-1;
    bank=0;light=12;
    face(minus(b,u),plus(b,u),plus(a,u),minus(a,u),0,0);
    extra=-1;
}
static void lamp_model(Level *w,Store *s,Vec at,int x,int y,int z){
    if(abs(at.x-active->player.at.x)>UNIT(active->range+1)||
       abs(at.z-active->player.at.z)>UNIT(active->range+1))return;
    int first=active->actor_spans+worker.folded;
    if(begin(at,0,1)){
        light=11;bank=0;
        if(scene->detail&1){
            /* Top and sides use different source rectangles. */
            extra=beacon_tiles[3]-1;box(0,3,0,24,6,24,0,0);
            extra=beacon_tiles[4]-1;box(0,6,0,24,1,24,0,0);
            extra=beacon_tiles[1]-1;box(0,16,0,20,20,20,0,0);
            extra=beacon_tiles[2]-1;box(0,26,0,20,1,20,0,0);
            extra=beacon_tiles[0]-1;box(0,16,0,32,32,32,0,0);extra=-1;
        }else{extra=node_tile(BEACON,3)-1;box(0,16,0,32,32,32,0,0);extra=-1;}
    }
    if(w->light_at[s-w->stores]){
        int start=1,shade=0,h=limit(w->h-y,1,80);
        for(int i=1;i<h;i++){
            Kind k=block(w,x,y+i,z);
            if((unsigned)(k-GLASS-1)>=16||shade==k-GLASS)continue;
            column_light(at,start,i,shade);start=i;shade=k-GLASS;
        }
        column_light(at,start,h,shade);
    }
    if(active->actor_spans+worker.folded>first)active->drawn++;
}
static void show_displays(Game *g){
    Level *w=g->world;find_displays(w);
    if(w->region==END&&w->land&&w->land->cities){
        for(int i=0;i<LAND_CELLS;i++)if(w->land->ship_frame[i]){
            int p=(i<<16)+w->land->ship_frame[i]-1,x,y,z;
            if(!ship_rack(w,p)||!located(w,p,&x,&y,&z)||store_at(w,p,0)>=0)continue;
            Vec at={UNIT(x)+HALF,UNIT(y),UNIT(z)+HALF};
            if(begin(at,heading(w,p)*1024,1)){
                Store rack={.pos=p+1,.cells={{.kind=WINGS,.n=1}}};
                wall_art(w,&rack,FRAME_ITEM);
            }
        }
    }
    if(!w->displays.n&&!g->view_active)return;
    for(unsigned j=0;j<w->displays.n;j++){
        Store *s=w->stores+w->displays.index[j];
        int x,y,z;if(!located(w,s->pos-1,&x,&y,&z))continue;
        Vec at={UNIT(x)+HALF,UNIT(y),UNIT(z)+HALF};
        Kind k=w->blocks[s->pos-1];
        if(k==BEACON){lamp_model(w,s,at,x,y,z);continue;}
        if(k==PAINTING){wall_picture(at,s);continue;}
        if(mounted(k)){
            int turn=heading(w,s->pos-1);
            if(begin(at,turn<4?turn*1024:0,1))wall_art(w,s,k);
            continue;
        }
        int desk=lectern(k);
        if(!begin(at,((desk?s->progress:s->heat)&3)*1024,1))continue;
        if(desk)desk_model(k==LECTERN+1);
        else rack_model(s);
    }
}
