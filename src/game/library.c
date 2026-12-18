/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Six actual slots in a chiseled shelf. A signed title gets one immutable
 * volume across the inventory, chests and dimensions. Copies refer to the
 * same text. Their generation occupies the high two bits of Stack.style. */
#include "play.h"
#include <stdlib.h>
#include <string.h>
const Volume *edition(const Level *w,Stack s){
    int n=s.style&63;
    return !n||!manuscript(s.kind)?NULL:w->personal.volumes[n-1];
}
void recycle_book(Level *w,Stack s){
    const Volume *v=edition(w,s);
    if(s.kind==QUILL&&v&&!v->signed_text){
        int index=(s.style&63)-1;
        free(w->personal.volumes[index]);w->personal.volumes[index]=NULL;
    }
}
static int read_book(Game *g,Stack *s,int stand){
    Level *w=g->world;TravelItems *c=&w->personal;
    int i=(s->style&63)-1;
    const Volume *v=edition(w,*s);
    int locked=s->kind==WRITTEN||stand>=0||(v&&v->signed_text);
    if(i>=0&&!v){last_message(g,"The book is missing");return 1;}
    if(!locked){
        if(i<0){
            for(i=0;i<LIBRARY_SIZE&&c->volumes[i];i++){}
            if(i==LIBRARY_SIZE){last_message(g,"All 63 book slots are full");return 1;}
        }
        unsigned n=book_bytes(MAX_PAGES_TEXT);
        Volume *edit=v?realloc(c->volumes[i],n):calloc(1,n);
        if(!edit){last_message(g,"No space to edit this book");return 1;}
        c->volumes[i]=edit;s->style=i+1;g->auto_save=1;
    }else if(!v&&stand<0){last_message(g,"This copy has no text");return 1;}
    int page=stand>=0?w->stores[stand].recipe:0;
    g->reading=(Reader){.volume=i,.stand=stand,.page=page,.readonly=locked,.copy=s->style>>6};
    go_menu(g,READING);return 1;
}
void book_close(Game *g){
    Reader *r=&g->reading;
    if(!r->readonly&&(unsigned)r->volume<LIBRARY_SIZE&&r->stand<0){
        Volume **p=g->world->personal.volumes+r->volume;
        Volume *v=*p;
        if(v){
            if(!v->len&&!v->signed_text){
                if(selected(g)->kind==QUILL&&selected(g)->style==r->volume+1){
                    free(v);*p=NULL;selected(g)->style=0;
                }
            }else{
                unsigned size=book_bytes(v->len);
                Volume *small=realloc(v,size);if(small)*p=small;
            }
        }
    }
    g->reading=(Reader){.volume=-1,.stand=-1};go_menu(g,PLAY);
}
static void mark_slot(Game *g,Store *c){
    Level *w=g->world;
    mark_column(w,c->pos-1);w->wiring.dirty=1;g->auto_save=1;
}
int library_signal(Level *w,int p){
    int i=store_at(w,p,0);return i<0?0:limit(w->stores[i].heat,0,15);
}
int store_book_level(Game *g,int page,int total){
    int i=g->reading.stand;
    if((unsigned)i>=MAX_STORES||total<1||page<0||page>=total)return 0;
    Store *c=g->world->stores+i;
    if(c->pos<=0||g->world->blocks[c->pos-1]!=LECTERN+1)return 0;
    int n=total==1?15:1+(14*page)/(total-1);
    if(n!=c->heat||page!=c->recipe){c->heat=n;c->recipe=page;mark_slot(g,c);}
    return 1;
}
static int pull_book(Game *g,Stack *s){
    if(!s->kind||!add_stack(g->bag,BAG,*s)){last_message(g,"Free a slot in your backpack");return 0;}
    const Volume *v=edition(g->world,*s);
    last_message(g,v&&v->title[0]?v->title:item[s->kind].title);
    *s=(Stack){0};return 1;
}
int take_lectern_book(Game *g,int slot){
    if((unsigned)slot>=MAX_STORES)return 0;
    Level *w=g->world;Store *c=w->stores+slot;int x,y,z;
    if(!located(w,c->pos-1,&x,&y,&z)||block(w,x,y,z)!=LECTERN+1||!pull_book(g,c->cells))return 0;
    place(w,x,y,z,LECTERN);mark_slot(g,c);c->recipe=c->heat=0;play_sfx(FX_POP);return 1;
}
void update_shelf(Level *w,Store *c,int slot){
    int x,y,z,p=c->pos-1;
    if(!located(w,p,&x,&y,&z)||!bookcase(w->blocks[p]))return;
    unsigned bits=0;
    for(int j=0;j<6;j++)if(c->cells[j].kind)bits|=1u<<j;
    place(w,x,y,z,CARVED_SHELF+bits);
    c->heat=slot+1;mark_column(w,p);w->wiring.dirty=1;
}
int shelf_slot(Game *g,Aim a,int slot){
    Level *w=g->world;
    if(!a.valid||!bookcase(a.kind)||(unsigned)slot>=6||block(w,a.x,a.y,a.z)!=a.kind)return 0;
    Stack *s=selected(g);
    int p=address(w,a.x,a.y,a.z),i=store_at(w,p,readable(s->kind));
    if(i<0){
        last_message(g,readable(s->kind)?"No more storage nearby":"Place a book in one of the six slots");return 1;
    }
    Store *c=w->stores+i;Stack *cell=c->cells+slot;
    if(cell->kind){
        if(!pull_book(g,cell))return 1;
    }else if(readable(s->kind)){
        *cell=*s;cell->n=1;take(s,1);
    }else{last_message(g,"Empty shelf slot");return 1;}
    update_shelf(w,c,slot);g->auto_save=1;g->swing=5;play_sfx(FX_WOOD);
    return 1;
}
static int section(Game *g,Aim a){
    Player *p=&g->player;Fx cp=cosq(p->pitch);
    int y=p->at.y+times(a.distance,sinq(p->pitch))-UNIT(a.y);
    int x=p->at.x+times(a.distance,times(cp,sinq(p->yaw)))-UNIT(a.x);
    int z=p->at.z+times(a.distance,times(cp,cosq(p->yaw)))-UNIT(a.z);
    int across=a.px<a.x?ONE-z:a.px>a.x?z:a.pz>a.z?ONE-x:x;
    return (y<HALF?3:0)+limit((3*across)>>16,0,2);
}
int book_use(Game *g,Aim a,int sneak){
    Level *w=g->world;Stack *s=selected(g);
    if(a.valid&&lectern(a.kind)&&base_kind(s->kind)==DRIVER){
        int i=store_at(w,address(w,a.x,a.y,a.z),1);
        if(i<0)return 0;
        Store *d=w->stores+i;
        d->progress=(d->progress+(sneak?3:1))&3;
        mark_mesh(w,a.x,a.y,a.z);mark_slot(g,d);
        wear_tool(g);g->swing=6;play_sfx(FX_CLICK);return 1;
    }
    if(a.valid&&bookcase(a.kind)&&!sneak)return shelf_slot(g,a,section(g,a));
    if(a.valid&&a.kind==LECTERN&&!sneak&&manuscript(s->kind)){
        int p=address(w,a.x,a.y,a.z),slot=store_at(w,p,1);
        if(slot<0){last_message(g,"No room for a lectern");return 1;}
        Store *c=w->stores+slot;
        if(c->cells[0].kind||!place(w,a.x,a.y,a.z,LECTERN+1))return 1;
        c->cells[0]=*s;c->cells[0].n=1;take(s,1);
        c->heat=1;mark_slot(g,c);g->swing=5;play_sfx(FX_WOOD);return 1;
    }
    if(a.valid&&a.kind==LECTERN+1){
        int i=store_at(w,address(w,a.x,a.y,a.z),0);
        if(i<0||!manuscript(w->stores[i].cells[0].kind)){
            place(w,a.x,a.y,a.z,LECTERN);g->auto_save=1;return 1;
        }
        if(sneak){take_lectern_book(g,i);return 1;}
        return read_book(g,w->stores[i].cells,i);
    }
    if(manuscript(s->kind)&&(!a.valid||sneak||!inventory_node(a.kind)))return read_book(g,s,-1);
    return 0;
}
