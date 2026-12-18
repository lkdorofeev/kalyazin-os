/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Four clay faces and one optional item stack live entirely in existing
 * records, including during Nether travel and streamed column eviction. */
#include "play.h"
#include <stdio.h>

void pot_grid(Stack *pot,int cell,Kind k){
    static const unsigned char cells[9]={0,0,0,15,0,5,0,10,0};
    if((unsigned)cell>=9||!(cell&1))return;
    unsigned piece=k>=SHERD&&k<=SHERD+SHERDS&&k!=DECORATED_POT?k-SHERD+1-(k>DECORATED_POT):0;
    unsigned shift=cells[cell],code=(pottery(*pot)&~(31u<<shift))|(piece<<shift);
    pot->wear=(uint16_t)code;pot->style=code>>16;
}
int put_ceramic(Game *g,int x,int y,int z){
    Level *w=g->world;
    Stack *s=selected(g);
    Kind k=s->kind;
    if(!within(w,x,y,z)||!ceramic(k)||!valid_stack(*s))return 0;
    int p=address(w,x,y,z),slot=-1;
    if(p<0||!(item[w->blocks[p]].flags&BUILD_OVER))return 0;
    if(planter(k)){
        if(!solid(block(w,x,y-1,z)))return 0;
    }else{
        slot=store_at(w,p,1);
        if(slot<0){last_message(g,"No room for more containers nearby");return 0;}
    }
    Kind prior=w->blocks[p];
    if(!place(w,x,y,z,k)){
        if(slot>=0)w->stores[slot]=(Store){0};
        return 0;
    }
    if(slot>=0){
        unsigned turn=((g->player.yaw+512)>>10)&3;
        if(turn&&!aim_shape(w,x,y,z,turn)){
            place(w,x,y,z,prior);w->stores[slot]=(Store){0};return 0;
        }
        w->stores[slot].heat=s->wear;w->stores[slot].progress=s->style;
    }
    if(!g->creative)take(s,1);
    g->swing=6;g->auto_save=1;play_sfx(FX_STONE);return 1;
}
static void inspect(Game *g,Stack s){
    if(!s.n)last_message(g,"Decorated Pot  /  Empty");
    else{
        char line[64];snprintf(line,sizeof line,"Decorated Pot  /  %d x %.33s",s.n,item[s.kind].title);
        last_message(g,line);
    }
}
int use_ceramic(Game *g,Aim a){
    Level *w=g->world;
    if(!a.valid||!ceramic(a.kind)||block(w,a.x,a.y,a.z)!=a.kind)return 0;
    Stack *s=selected(g);
    if(a.kind==DECORATED_POT){
        int p=address(w,a.x,a.y,a.z),n=store_at(w,p,1);
        if(n<0){last_message(g,"No free storage nearby");return 1;}
        Stack *in=w->stores[n].cells;
        if(!s->kind){inspect(g,*in);return 1;}
        Stack one=*s;one.n=1;
        if(!add_stack(in,1,one)){last_message(g,"Pot full or holding another item");return 1;}
        if(!g->creative)take(s,1);
        mark_column(w,p);w->wiring.dirty=1;w->edited=1;
        inspect(g,*in);play_sfx(FX_POP);
    }else if(a.kind==FLOWER_POT){
        int i=1;while(i<=POTTED&&potted[i]!=s->kind)i++;
        if(i>POTTED){last_message(g,"Use a flower, mushroom or sapling");return 1;}
        if(!place(w,a.x,a.y,a.z,FLOWER_POT+i))return 0;
        if(!g->creative)take(s,1);
        play_sfx(FX_GRASS);
    }else{
        Kind plant=potted[a.kind-FLOWER_POT];
        if(plant==s->kind&&!g->creative)return 1;
        if(!place(w,a.x,a.y,a.z,FLOWER_POT))return 0;
        if(!g->creative){
            if(!s->kind)*s=(Stack){.kind=plant,.n=1};
            else award(g,plant,1,(Vec){UNIT(a.x)+HALF,UNIT(a.y)+HALF,UNIT(a.z)+HALF});
        }
        play_sfx(FX_POP);
    }
    g->swing=6;g->auto_save=1;return 1;
}
/* break_block always releases stored contents separately, even when silk
 * touch keeps a pot intact. Never embed a container inside its own stack. */
void shatter(Game *g,Kind k,Vec at,Store *store){
    if(g->creative)return;
    if(planter(k)){
        award(g,FLOWER_POT,1,at);
        if(k!=FLOWER_POT)award(g,potted[k-FLOWER_POT],1,at);
    }else if(k==DECORATED_POT){
        Stack pot={.kind=k,.n=1};
        if(store&&store->progress<16){
            unsigned code=store->heat|((unsigned)store->progress<<16);
            if(valid_pottery(code)){pot.wear=store->heat;pot.style=store->progress;}
        }
        if(bonus(*selected(g),EN_SILK_TOUCH)){
            if(!add_stack(g->bag,BAG,pot))spawn_drop(g,at,pot);
            else last_message(g,item[k].title);
        }else for(unsigned v=pottery(pot),i=0;i<4;i++,v>>=5)award(g,clay_piece(v&31),1,at);
    }
}
void flower_support(Game *g,int x,int y,int z){
    Level *w=g->world;Kind k=block(w,x,y,z);
    if(!planter(k)||solid(block(w,x,y-1,z)))return;
    if(!place(w,x,y,z,AIR))return;
    shatter(g,k,(Vec){UNIT(x)+HALF,UNIT(y)+HALF,UNIT(z)+HALF},NULL);g->auto_save=1;
}
