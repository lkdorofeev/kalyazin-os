/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Special cooking and portable containers. A full shulker travels as a
 * single unstackable item. Its payload changes ownership, never aliases a
 * placed store. A failed allocation leaves the whole world transaction alone. */
#include "play.h"
#include "storage.inc"
#include <stdlib.h>
#include <string.h>

void retire_drop(Game *g,Drop *d){
    Stack s=d->stack;
    if(s.kind==QUILL)recycle_book(g->world,s);
    if(crate_base[s.kind]&&s.style){
        Store **payload=g->world->personal.sealed+s.style-1;
        free(*payload);*payload=NULL;
    }
    *d=(Drop){0};
}
Kind prepare_item(Kind oven,Kind k){
    Kind base=hearth(oven);
    int mask=base==SMOKER?2:base==BLAST?1:0;
    if(!base||(mask&&!(chances[k]&mask)))return 0;
    return item[k].smelt?item[k].smelt:item[base_kind(k)].smelt;
}
/* Opening either lid addresses the same left-then-right inventory. The
 * signal from a trapped chest is transient and never written to disk. */
void close_box(Game *g){
    Level *w=g->world;g->other_store=0;
    if(!w||!w->trapped[0])return;
    w->trapped[0]=w->trapped[1]=0;w->wiring.dirty=1;
    if(w->simulator)circuit_tick(g,0);
}
static int lid_blocked(Level *w,int index){
    int x,y,z;coords(w,index,&x,&y,&z);
    Kind above=block(w,x,y+1,z);
    return opaque(above)||crate_base[above];
}
int open_box(Game *g,int x,int y,int z,Kind k){
    Level *w=g->world;int index=within(w,x,y,z)?address(w,x,y,z):-1;
    if(index<0||w->blocks[index]!=k)return 0;
    int peer=chest_neighbour(w,index);
    if((coffer(k)||crate_base[k])&&(lid_blocked(w,index)||(peer>=0&&lid_blocked(w,peer)))){
        last_message(g,"The lid is blocked");return 0;
    }
    if(peer>=0&&chest_half(k)==2){int tmp=index;index=peer;peer=tmp;}
    int current=ender_store(k)?END_STORAGE:store_at(w,index,0);
    int slot=peer<0?-1:store_at(w,peer,0);
    if(current<0||(peer>=0&&slot<0)){
        int want=(current<0)+(peer>=0&&slot<0);
        for(int j=0;j<MAX_STORES&&want;j++)if(!w->stores[j].pos)want--;
        if(want){last_message(g,"No storage slots left");return 0;}
        if(current<0)current=store_at(w,index,1);
        if(peer>=0&&slot<0)slot=store_at(w,peer,1);
    }
    g->active_store=current;g->other_store=slot+1;
    go_menu(g,hearth(k)?OVEN:CONTAINER);
    if(chest_base(k)==TRAPPED){
        w->trapped[0]=index+1;w->trapped[1]=peer+1;
        w->wiring.dirty=1;if(w->simulator)circuit_tick(g,0);
    }
    play_sfx(FX_DOOR);return 1;
}
int place_box(Game *g,int x,int y,int z,Kind k){
    Level *w=g->world;Stack *s=selected(g);
    int p=within(w,x,y,z)?address(w,x,y,z):-1;
    if(!crate_base[k]||s->kind!=k||p<0||!(item[w->blocks[p]].flags&BUILD_OVER))return 0;
    Store **contents=s->style?w->personal.sealed+s->style-1:NULL;
    if(contents&&!*contents){last_message(g,"Missing container data");return 0;}
    int slot=store_at(w,p,1);
    if(slot<0){last_message(g,"No storage slots left");return 0;}
    if(!place(w,x,y,z,k)){w->stores[slot]=(Store){0};return 0;}
    if(contents){
        memcpy(w->stores[slot].cells,(*contents)->cells,sizeof (*contents)->cells);
        free(*contents);*contents=NULL;
    }
    if(!g->creative||s->style)take(s,1);
    g->auto_save=1;g->swing=6;play_sfx(FX_WOOD);return 1;
}
int seal_box(Game *g,Kind k,int x,int y,int z){
    Level *w=g->world;
    if(!crate_base[k]||block(w,x,y,z)!=k)return 0;
    int i=store_at(w,address(w,x,y,z),0);
    Store *old=i<0?NULL:w->stores+i;
    Stack item_out={.kind=crate_base[k],.n=1};Store *parcel=NULL;
    if(old){
        int packed=0;
        for(int j=0;j<27;j++){
            if(crate_base[old->cells[j].kind])return 0;
            if(old->cells[j].kind)packed++;
        }
        if(packed){
            int id=0;while(id<SEALED_LIMIT&&w->personal.sealed[id])id++;
            if(id==SEALED_LIMIT){last_message(g,"Place a filled shulker first");return 0;}
            parcel=calloc(1,sizeof *parcel);if(!parcel)return 0;
            memcpy(parcel->cells,old->cells,sizeof old->cells);item_out.style=id+1;
        }
    }
    int keep=parcel||!g->creative,drop=0;
    Stack next[BAG];memcpy(next,g->bag,sizeof next);
    if(keep&&!add_stack(next,BAG,item_out)){
        drop=1;int j=0;while(j<MAX_DROPS&&g->drops[j].stack.kind)j++;
        if(j==MAX_DROPS){last_message(g,"Make room in your backpack");free(parcel);return 0;}
    }
    if(!place(w,x,y,z,AIR)){free(parcel);return 0;}
    if(parcel)w->personal.sealed[item_out.style-1]=parcel;
    if(old)*old=(Store){0};
    if(keep){
        if(!drop)memcpy(g->bag,next,sizeof next);
        else spawn_drop(g,(Vec){UNIT(x)+HALF,UNIT(y)+HALF,UNIT(z)+HALF},item_out);
        play_sfx(FX_POP);
    }
    g->swing=6;g->auto_save=1;w->wiring.dirty=1;return 1;
}
