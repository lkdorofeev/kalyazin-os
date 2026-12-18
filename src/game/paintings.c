/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Each painting owns one inventory item, one sparse record and a thin
 * selection cell per occupied block. All cells are checked for free space
 * and a solid wall before placement. There is no wandering entity list. */
#include "play.h"
#include "gallery.inc"
#include <stdlib.h>
_Static_assert(sizeof collection/sizeof *collection==PICTURES,"gallery order");
static const int8_t dx[4]={1,0,-1,0},dz[4]={0,-1,0,1};
static int fits(Level *w,int x,int y,int z,int turn,int wide,int high){
    int ix=dx[turn],iz=dz[turn];
    for(int j=0;j<high;j++)for(int i=0;i<wide;i++){
        int u=x+ix*i,v=z+iz*i;
        if(!within(w,u,y+j,v)||address(w,u,y+j,v)<0||block(w,u,y+j,v)||
           !solid(block(w,u-iz,y+j,v+ix)))return 0;
    }
    return 1;
}
static int position(Level *w,Wall target,const Picture *a,Wall *r){
    int t=target.turn;
    for(int j=0;j<a->height;j++)for(int i=0;i<a->width;i++){
        /* Nearest centered arrangement first, then shift if an edge
           would be covered by another painting or an opening. */
        int u=(a->width-1)/2+(i&1?(i+1)/2:-(i/2));
        int v=(a->height-1)/2+(j&1?(j+1)/2:-(j/2));
        int x=target.x-dx[t]*u,y=target.y-v,z=target.z-dz[t]*u;
        if(fits(w,x,y,z,t,a->width,a->height)){
            *r=(Wall){x,y,z,t,0};return 1;
        }
    }
    return 0;
}
int open_gallery(Game *g,Aim a,int x,int y,int z){
    if(!a.valid||!solid(a.kind)||a.y!=y){last_message(g,"Choose a wall for the painting");return 1;}
    int turn=a.x>x?1:a.x<x?3:a.z>z?0:2;
    Wall selected_wall={x,y,z,turn,0},p;
    for(int i=0;i<PICTURES;i++){
        const Picture *art=collection+i;
        int same=i>0&&art->width==art[-1].width&&art->height==art[-1].height;
        if(same?(int)(selected_wall.space>>(i-1))&1:position(g->world,selected_wall,art,&p))
            selected_wall.space|=1u<<i;
    }
    if(!selected_wall.space){last_message(g,"There is no space on this wall");return 1;}
    g->gallery=selected_wall;go_menu(g,GALLERY);return 1;
}
int install_picture(Game *g,int id){
    if(g->menu!=GALLERY||selected(g)->kind!=PAINTING||(unsigned)id>=PICTURES)return 0;
    Wall p;Level *w=g->world;
    const Picture *art=collection+id;
    if(!position(w,g->gallery,art,&p)){
        last_message(g,"This painting needs a larger wall");return 0;
    }
    int n=store_at(w,address(w,p.x,p.y,p.z),1);
    if(n<0){last_message(g,"No space for another display nearby");return 0;}
    int count=0;
    for(int j=0;j<art->height;j++)for(int i=0;i<art->width;i++){
        int u=p.x+dx[p.turn]*i,v=p.z+dz[p.turn]*i;
        if(!place(w,u,p.y+j,v,PAINTING))goto undo;
        count++;
        if(p.turn&&!aim_shape(w,u,p.y+j,v,p.turn))goto undo;
    }
    w->stores[n].recipe=id+1;w->stores[n].progress=p.turn;
    if(!g->creative)take(selected(g),1);
    g->auto_save=1;go_menu(g,PLAY);g->swing=6;
    play_sfx(FX_WOOD);last_message(g,art->title);return 1;
undo:
    for(int j=0;j<count;j++)place(w,p.x+dx[p.turn]*(j%art->width),p.y+j/art->width,p.z+dz[p.turn]*(j%art->width),0);
    w->stores[n]=(Store){0};
    last_message(g,"Cannot hang a painting here");return 0;
}
int picture_at(Level *w,int x,int y,int z,int *slot){
    if(block(w,x,y,z)!=PAINTING)return -1;
    unsigned turn=heading(w,address(w,x,y,z));
    if(turn>3)return -1;
    for(int n=0;n<MAX_STORES;n++){
        const Store *s=w->stores+n;
        int id=s->recipe-1;
        if((unsigned)id>=PICTURES||s->progress!=turn)continue;
        int a,b,c;
        if(!located(w,s->pos-1,&a,&b,&c)||w->blocks[s->pos-1]!=PAINTING)continue;
        int u=(x-a)*dx[turn]+(z-c)*dz[turn];
        if((unsigned)u>=collection[id].width||(unsigned)(y-b)>=collection[id].height||
           x!=a+dx[turn]*u||z!=c+dz[turn]*u)continue;
        if(slot)*slot=n;
        return id;
    }
    return -1;
}
int remove_picture(Game *g,int x,int y,int z){
    Level *w=g->world;int n=0;
    int id=picture_at(w,x,y,z,&n);
    if(id<0)return block(w,x,y,z)==PAINTING&&place(w,x,y,z,AIR);
    Store *s=w->stores+n;
    int a,b,c;coords(w,s->pos-1,&a,&b,&c);
    const Picture *art=collection+id;
    for(int j=0;j<art->height;j++)for(int i=0;i<art->width;i++){
        int u=a+dx[s->progress]*i,v=c+dz[s->progress]*i;
        if(block(w,u,b+j,v)==PAINTING)place(w,u,b+j,v,AIR);
    }
    *s=(Store){0};
    if(!g->creative)award(g,PAINTING,1,(Vec){UNIT(x)+HALF,UNIT(y)+HALF,UNIT(z)+HALF});
    g->auto_save=1;g->swing=6;play_sfx(FX_WOOD);return 1;
}
/* A missing backing block releases its frame, item and sign text. */
void check_support(Game *g,int x,int y,int z){
    flower_support(g,x,y+1,z);
    if(!pad_support(block(g->world,x,y,z)))break_lily(g,x,y+1,z);
    Level *w=g->world;
    for(int j=0;j<6;j++){
        int u=x+(j<4?dz[j]:0),v=z-(j<4?dx[j]:0),h=y+(j==4)-(j==5);
        Kind k=block(w,u,h,v);if(!mounted(k))continue;
        int p=address(w,u,h,v);
        int need=heading(w,p);
        if(is_sign(k)&&k<WALL_SIGN){
            if(k>=POST_SIGN)need=4;
            else if(k<HANG_SIDE||k==2406)need=5;
        }
        if(k==STANDING_FLAG)need=4;
        if(need!=j)continue;
        if(flag_node(k)){take_banner(g,u,h,v);continue;}
        if(k==PAINTING){remove_picture(g,u,h,v);continue;}
        Vec at={UNIT(u)+HALF,UNIT(h)+HALF,UNIT(v)+HALF};
        if(in_frame(k)){
            drop_art(g,p,at);
            int slot=store_at(w,p,0);if(slot>=0)w->stores[slot]=(Store){0};
        }
        if(!place(w,u,h,v,AIR))continue;
        if(!g->creative)award(g,is_sign(k)?sign_item(k):k,1,at);
        g->auto_save=1;
    }
}
