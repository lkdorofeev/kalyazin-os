/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Suspend actors outside the moving terrain window. Everything that
 * can move between columns is in one checksummed player/region save,
 * so eviction cannot leave an older copy on disk behind the player. */
#include "stream_entities.h"
#include <stdlib.h>
#include <string.h>

enum { MIDPOINT=LAND_WIDTH*8 };
static Claim claim_of(const Level *w,int index,const Mob *m){
    int x,y,z;
    if(!index||!located(w,index-1,&x,&y,&z))return (Claim){0};
    return (Claim){x-(m->at.x>>16),z-(m->at.z>>16),y+1};
}
static Household remember(const Game *g,const Citizen *c){
    const Mob *m=&g->mobs[c->owner-1];
    return (Household){.owner=c->owner,.job=c->profession,.stall=c->stall,
        .stock=c->stock,.timer=c->door_ticks,.bed=claim_of(g->world,c->bed,m),
        .work=claim_of(g->world,c->work,m),.door=claim_of(g->world,c->door,m)};
}
int resident_claims(const Game *g,Household *out){
    int n=0;
    for(int j=0;j<MAX_CITIZENS;j++){
        const Citizen *c=g->villagers+j;
        if(c->owner&&g->mobs[c->owner-1].type==VILLAGER)out[n++]=remember(g,c);
    }
    return n;
}
static int valid_claim(const Level *w,Claim c){
    return abs(c.x)<=MAX_WORLD&&abs(c.z)<=MAX_WORLD&&c.y<=local_ceiling(w)&&
           (c.y||(!c.x&&!c.z));
}
int valid_house(const Level *w,const Household *h){
    return h->owner&&h->owner<=MAX_MOBS&&h->job<=JOB_WEAPONSMITH&&h->stall<=1&&
        !h->pad&&valid_claim(w,h->bed)&&valid_claim(w,h->work)&&valid_claim(w,h->door);
}
static int new_address(const Level *w,Claim c,const Mob *m){
    if(!c.y)return 0;
    int x=(m->at.x>>16)+c.x,y=c.y-1,z=(m->at.z>>16)+c.z;
    return within(w,x,y,z)?address(w,x,y,z)+1:0;
}
static int taken(const Game *g,int index){
    if(!index)return 0;
    for(int j=0;j<MAX_CITIZENS;j++){
        const Citizen *p=g->villagers+j;
        if(p->owner&&(p->work==index||p->bed==index))return 1;
    }
    return 0;
}
static void settle(Game *g,int slot,const Household *h){
    if(!h->owner)return;
    Citizen *c=g->villagers;
    while(c<g->villagers+MAX_CITIZENS&&c->owner)c++;
    if(c==g->villagers+MAX_CITIZENS)return;
    Mob *m=g->mobs+slot;Level *w=g->world;
    int bed=new_address(w,h->bed,m),work=new_address(w,h->work,m);
    if(taken(g,bed))bed=0;
    if(taken(g,work)||work==bed)work=0;
    /* Paths are deliberately recomputed. They may cross a replaced
     * column or an open door that closed while this person was away. */
    *c=(Citizen){.owner=slot+1,.bed=bed,.work=work,.door=new_address(w,h->door,m),
        .profession=h->job,.stock=h->stock,.stall=h->stall,.door_ticks=h->timer};
    if(!bed)m->state&=~SLEEPING;
}
void rebind_residents(Game *g,const Household *v,int n){
    memset(g->villagers,0,sizeof g->villagers);
    for(int i=0;i<n;i++)settle(g,v[i].owner-1,v+i);
}
static int legal_point(const Level *w,Vec p,int x,int z){
    int limit=absolute_bound(w);
    return (unsigned)p.x<ONE&&(unsigned)p.z<ONE&&p.y>=-UNIT(4)&&p.y<=UNIT(local_ceiling(w)+12)
        &&x>=-limit&&x<=limit&&z>=-limit&&z<=limit;
}
int valid_sleep(const Level *w,const Sleeping *v,const Trials *q){
    const Mob *m=&v->m;
    if(!m->type||m->type==FRIEND||m->type>=MOB_TYPES||!m->hp||m->yaw>=4096||
       m->vx< -ONE||m->vx>ONE||m->vy< -ONE||m->vy>ONE||m->vz< -ONE||m->vz>ONE||
       !legal_point(w,m->at,v->x,v->z)||v->slot>=MAX_MOBS||v->fuse>=30||
       (v->pet.flags&~(PERSIST|PET|LEASHED|STAY))||v->pet.fleece>16||
       (v->pet.barding&&!horse_defense(v->pet.barding))||(v->status.mask>>EF_COUNT))return 0;
    if(m->type==BEAST_WITHER&&(wither_health(m)>WITHER_HP||m->timer>WITHER_TICKS))return 0;
    if(v->house.owner&&(m->type!=VILLAGER||!valid_house(w,&v->house)||v->house.owner!=v->slot+1))return 0;
    if(v->trial&&(!q||v->trial>q->count||!q->record[v->trial-1].cage||
                 q->record[v->trial-1].cooldown||!enemy(m->type)))return 0;
    for(int i=0;i<EF_COUNT;i++){
        const Status *s=v->status.status+i;
        if(s->rank>8||!!s->time!=!!s->rank)return 0;
    }
    return 1;
}
int valid_stash(const Level *w,const Stashed *v){
    const Drop *d=&v->item;
    return legal_point(w,d->at,v->x,v->z)&&valid_stack(d->stack)&&d->stack.kind&&(unsigned)d->age<6000;
}
static int durable(const Game *g,int i){
    const Mob *m=&g->mobs[i];
    const Animal *pet=&g->animal[i];
    return pet->flags||pet->barding||pet->growing||(pet->fleece&&m->type<BEAST_FOX)||g->trials.owner[i]||
        m->type<=HEN||m->type==VILLAGER||m->type==BEAST_WANDERING_TRADER||m->type==GOLEM||m->type==BEAST_WITHER||
        (m->state&(SHORN|FED));
}
static int inside(int x,int z,int radius){
    return (unsigned)(x-MIDPOINT+radius)<(unsigned)(2*radius)&&
           (unsigned)(z-MIDPOINT+radius)<(unsigned)(2*radius);
}
static int distant(Vec p,int dx,int dz,int radius){
    return !inside((p.x>>16)-dx,(p.z>>16)-dz,radius);
}
static void *extend(void *base,unsigned *room,unsigned n,unsigned size){
    unsigned goal=*room?*room:8;
    while(goal<n)goal*=2;
    void *v=realloc(base,size*goal);
    if(v)*room=goal;
    return v;
}
static int reserve_stacks(Land *l,unsigned count){
    if(count<=l->bins)return 1;
    Stashed *v=extend(l->stored,&l->bins,count,sizeof *v);
    if(!v)return 0;
    l->stored=v;
    return 1;
}
static void stash(Game *g,Drop *p){
    Land *l=g->world->land;
    Stashed *v=l->stored+l->stacks++;
    *v=(Stashed){g->extra.ox+(p->at.x>>16),g->extra.oz+(p->at.z>>16),*p};
    v->item.at.x&=65535;v->item.at.z&=65535;
    /* Transfer instead of retiring. Books and sealed boxes still
     * own their backing pages for the entire absence. */
    *p=(Drop){0};g->auto_save=1;
}
/* A full pile under a dying player can wait in the existing Frontier
 * records. Keep enough capacity for a subsequent whole-window shift. */
int defer_drop(Game *g,Drop *p){
    Land *l=g->world->land;
    if(!l||(unsigned)p->age>=6000||l->stacks>=MAX_STASHED-MAX_DROPS||
       !reserve_stacks(l,l->stacks+1))return 0;
    stash(g,p);l->retry_wake=1;
    return 1;
}
static void unlink_mount(Game *g,int id){
    for(int i=0;i<MAX_RIDES;i++){
        Ride *r=&g->extra.rides[i];
        if(r->kind!=SADDLE||r->pad!=id+1)continue;
        *r=(Ride){0};g->cargo[i]=(Store){0};
        if(g->extra.riding==i+1)g->extra.riding=0;
    }
}
/* Prepare all space before transferring ownership. The first move
 * must not lose half a group if the second allocation fails. */
int pause_entities(Game *g,int ox,int oz,int radius){
    Land *l=g->world->land;
    int dx=ox-g->extra.ox,dz=oz-g->extra.oz,span=16*radius-2;
    unsigned actors=l->sleepers,stacks=l->stacks;
    for(int i=0;i<MAX_MOBS;i++)if(g->mobs[i].type&&distant(g->mobs[i].at,dx,dz,span))
        actors+=durable(g,i);
    for(int i=0;i<MAX_DROPS;i++)if(g->drops[i].stack.kind&&distant(g->drops[i].at,dx,dz,span))stacks++;
    if(actors>MAX_SLEEPING||stacks>MAX_STASHED)return -1;
    if(actors>l->rooms){
        Sleeping *v=extend(l->asleep,&l->rooms,actors,sizeof *v);
        if(!v)return -1;
        l->asleep=v;
    }
    if(!reserve_stacks(l,stacks))return -1;
    for(int i=0;i<MAX_MOBS;i++){
        Mob *m=&g->mobs[i];if(!m->type||!distant(m->at,dx,dz,span))continue;
        if(durable(g,i)){
            Sleeping *v=l->asleep+l->sleepers++;
            *v=(Sleeping){.x=g->extra.ox+(m->at.x>>16),.z=g->extra.oz+(m->at.z>>16),
                .m=*m,.pet=g->animal[i],.status=g->condition[i],.slot=i,.name=g->named[i],
                .temper=g->temper[i],.fuse=g->fuse[i],.trial=g->trials.owner[i]};
            v->m.at.x&=65535;v->m.at.z&=65535;
            for(int j=0;j<MAX_CITIZENS;j++){
                Citizen *c=g->villagers+j;if(c->owner!=i+1)continue;
                if(m->type==VILLAGER)v->house=remember(g,c);
                *c=(Citizen){0};
            }
            market_move(g->world,i,MAX_MOBS+l->sleepers-1);
            g->auto_save=1;
        }else market_forget(g->world,i);
        unlink_mount(g,i);leave_school(g,i);
        *m=(Mob){0};g->animal[i]=(Animal){0};g->condition[i]=(Condition){0};
        g->impacts[i]=(Impact){0};g->named[i]=0;
        g->temper[i]=0;g->fuse[i]=g->chase[i]=0;g->trials.owner[i]=0;
    }
    for(int i=0;i<MAX_DROPS;i++){
        Drop *p=&g->drops[i];if(!p->stack.kind||!distant(p->at,dx,dz,span))continue;
        stash(g,p);
    }
    return 0;
}
void drop_trial_members(Game *g,int owner){
    Land *l=g->world->land;if(!l)return;
    for(unsigned i=l->sleepers;i--;)if(l->asleep[i].trial==owner){
        l->asleep[i]=l->asleep[--l->sleepers];
        market_move(g->world,MAX_MOBS+l->sleepers,MAX_MOBS+i);
    }
}
static int spare_mob(const Game *g,int wanted){
    if(!g->mobs[wanted].type)return wanted;
    for(int i=0;i<MAX_MOBS;i++)if(!g->mobs[i].type)return i;
    return -1;
}
/* Wake within the inner window, with at least one column of neighbours
 * for pathfinding. Hysteresis avoids moving records on a boundary walk.
 * If the local population is full, keep its visitors in the save. */
void resume_entities(Game *g){
    Land *l=g->world->land;
    int span=(l->radius-1)*16;
    l->retry_wake=0;
    for(unsigned i=l->sleepers;i--;){
        Sleeping *v=l->asleep+i;
        int x=v->x-l->ox,z=v->z-l->oz;
        if(!inside(x,z,span))continue;
        int k=spare_mob(g,v->slot);
        if(k<0){l->retry_wake=1;break;}
        market_forget(g->world,k);
        market_move(g->world,MAX_MOBS+i,k);
        leave_school(g,k);g->mobs[k]=v->m;g->named[k]=v->name;
        g->impacts[k]=(Impact){0};
        g->mobs[k].at.x+=UNIT(x);g->mobs[k].at.z+=UNIT(z);
        g->trip[k]=(BeeTrip){0};
        g->animal[k]=v->pet;g->condition[k]=v->status;
        g->temper[k]=v->temper;g->fuse[k]=v->fuse;g->chase[k]=0;
        g->trials.owner[k]=v->trial;
        settle(g,k,&v->house);
        *v=l->asleep[--l->sleepers];
        market_move(g->world,MAX_MOBS+l->sleepers,MAX_MOBS+i);
        g->auto_save=1;
    }
    int k=0;
    for(unsigned i=l->stacks;i--;){
        Stashed *v=l->stored+i;
        int x=v->x-l->ox,z=v->z-l->oz;
        if(!inside(x,z,span))continue;
        while(k<MAX_DROPS&&g->drops[k].stack.kind)k++;
        if(k==MAX_DROPS){l->retry_wake=1;break;}
        g->drops[k]=v->item;g->drops[k].at.x+=UNIT(x);g->drops[k].at.z+=UNIT(z);
        *v=l->stored[--l->stacks];g->auto_save=1;
    }
}
