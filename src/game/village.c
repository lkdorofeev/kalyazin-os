/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Village schedules, local navigation and community defence. Jobs and beds
 * are world blocks. Claims use physical slots so a window shift costs zero.
 * Only one resident may plan a new route in a simulation tick. */
#include "play.h"
#include <stdlib.h>
#include <string.h>
enum { DX_LIMIT=15, GRID=31, CELLS=GRID*GRID };
static const int8_t dx[]={1,-1,0,0},dz[]={0,0,1,-1};
static int doors(Kind k){return walk_door(k);}
static int bottom(Kind k){return walk_door(k)&&variant(k)<=2;}
static int open_kind(Kind k){return walk_door(k)&&variant(k)==2;}
/* Zero means no work. Save indices use the old zero-based job IDs. */
int market_job(Kind k){
    if(compost_bin(k)||k==FARM||k==WET)return FARMER+1;
    if(k==BLAST||k==BLAST+1)return JOB_ARMORER+1;
    if(k==SMOKER||k==SMOKER+1)return JOB_BUTCHER+1;
    if(k==CARTOGRAPHY_TABLE)return JOB_CARTOGRAPHER+1;
    if(brewing(k))return JOB_CLERIC+1;
    if(k==BARREL||k==BARREL+1)return JOB_FISHERMAN+1;
    if(k==FLETCHING_TABLE)return JOB_FLETCHER+1;
    if((unsigned)(k-CAULDRON)<13)return JOB_LEATHER+1;
    if(k==STONECUTTER)return JOB_MASON+1;
    if(k==LOOM)return JOB_SHEPHERD+1;
    if(k==GRIND)return JOB_WEAPONSMITH+1;
    if(k==TABLE||hearth(k)||k==SMITH||is_anvil(k))return SMITH_WORKER+1;
    if(k==LECTERN||k==LECTERN+1||k==BOOKS)return LIBRARIAN+1;
    return 0;
}
static int distance(Vec a,Vec b){
    int x=abs(a.x-b.x),z=abs(a.z-b.z);
    return (x>z?x:z)+(abs(a.y-b.y)>>1);
}
static int occupant(Game *g,int x,int y,int z){
    Vec p=g->player.at;
    if((p.x>>16)==x&&(p.z>>16)==z&&abs(((p.y-EYE)>>16)-y)<=1)return 1;
    for(int i=0;i<MAX_MOBS;i++){
        Mob *m=g->mobs+i;if(!m->type)continue;
        if(m->at.x>>16==x&&m->at.z>>16==z&&abs((m->at.y>>16)-y)<=1)return 1;
    }
    return 0;
}
static int door_at(Game *g,int x,int y,int z,int open){
    Level *w=g->world;
    Kind k=block(w,x,y,z);
    if(!bottom(k)||open_kind(k)==open)return 0;
    if(!open&&occupant(g,x,y,z))return 0;
    return hinge_set(g,x,y,z,open,0);
}
static int claimed(const Game *g,int index){
    for(int i=0;i<MAX_CITIZENS;i++){
        const Citizen *c=g->villagers+i;
        if(c->owner&&(c->bed==index||c->work==index))return 1;
    }
    return 0;
}
static void claim(Game *g,Citizen *c,const Mob *m){
    Level *w=g->world;int x0=m->at.x>>16,y0=m->at.y>>16,z0=m->at.z>>16;
    int best_bed=999,best_work=999,bed=0,work=0;
    const Merchant *history=market_find(w,c->owner-1);
    int locked=history&&history->xp?history->job+1:0;
    for(int d=0;d<=DX_LIMIT;d++){
        if((c->bed||best_bed<=d)&&(c->work||best_work<=d))break;
        for(int j=-d;j<=d;j++){
            int k=d-abs(j);
            for(int side=0;side<=(k!=0);side++){
                int x=x0+j,z=z0+(side?-k:k);
                for(int y=y0-2;y<=y0+2;y++){
                    int cost=d+abs(y-y0)*3;
                    Kind kind=block(w,x,y,z);
                    if(!kind)continue;
                    if(bed_foot(kind)&&!c->bed&&cost<best_bed){
                        int ix=address(w,x,y,z)+1;
                        if(!claimed(g,ix)){bed=ix;best_bed=cost;}
                    }
                    int trade=!c->work?market_job(kind):0;
                    if(trade&&(!locked||trade==locked)){
                        /* Prefer the actual workstation. Older prebuilt houses have
                         * only a shelf, table, regular stove, anvil or tilled soil. */
                        int legacy=kind==TABLE||is_anvil(kind)||kind==BOOKS||kind==FARM||kind==WET||
                            (trade==SMITH_WORKER+1&&hearth(kind));
                        int score=cost+(legacy?18:0);
                        if(score>=best_work)continue;
                        int ix=address(w,x,y,z)+1;
                        if(!claimed(g,ix)){work=ix;best_work=score;}
                    }
                }
            }
        }
    }
    if(bed)c->bed=bed;
    if(work){
        c->work=work;c->profession=market_job(w->blocks[work-1])-1;
        market_switch(g,c->owner-1,c->profession);
    }
}
static int floor_y(const Level *w,int x,int y,int z){
    if(!within(w,x,y,z)||address(w,x,y,z)<0)return -1;
    for(int i=0;i<3;i++){
        int yy=y+(i==0?0:i==1?1:-1);
        if(yy<1||yy>=w->h)continue;
        Kind support=block(w,x,yy-1,z);
        if(!solid(support)||doors(support)||liquid(support)||(item[support].flags&(BED|LEAF)))continue;
        Kind foot=block(w,x,yy,z),head=block(w,x,yy+1,z);
        if(liquid(foot)||liquid(head))continue;
        if((solid(foot)&&!bottom(foot)&&foot!=SNOW_DUST)||(solid(head)&&!doors(head)))continue;
        if(yy>y&&solid(block(w,x,yy+2,z)))continue;
        return yy;
    }
    return -1;
}
static int plan(Game *g,Citizen *c,const Mob *m,int xgoal,int ygoal,int zgoal,int stop){
    /* A 31^2 flood. Store each 9-bit local height above a three-bit
     * parent direction, using the same scratch space as two byte arrays.
     * The nearest 32 moves survive if the route is longer. */
    int base_x=(m->at.x>>16)-DX_LIMIT,base_z=(m->at.z>>16)-DX_LIMIT;
    uint16_t queue[CELLS],path[CELLS]={0};
    int start=CELLS/2,first=0,end=1,hit=-1,y0=m->at.y>>16;
    c->waypoint=c->journey=0;c->next=0;
    if((unsigned)y0>=(unsigned)g->world->h)return 0;
    queue[0]=start;path[start]=(uint16_t)((y0<<3)|7);
    while(first<end){
        int p=queue[first++],x=p%GRID,z=p/GRID,y=path[p]>>3;
        if(abs(x+base_x-xgoal)+abs(z+base_z-zgoal)<=stop&&abs(y-ygoal)<=1){hit=p;break;}
        for(int j=0;j<4;j++){
            int u=x+dx[j],v=z+dz[j],n=v*GRID+u;
            if((unsigned)u>=GRID||(unsigned)v>=GRID||path[n])continue;
            int a=floor_y(g->world,u+base_x,y,v+base_z);
            if(a<1)continue;
            path[n]=(uint16_t)((a<<3)|(j+1));queue[end++]=(uint16_t)n;
        }
    }
    if(hit<0)return 0;
    /* Reuse the scratch queue as a reversed list of directions. */
    int n=0;
    while(hit!=start){
        int d=(path[hit]&7)-1;
        queue[n++]=d;hit-=dz[d]*GRID+dx[d];
    }
    while(n&&c->journey<sizeof c->route)c->route[c->journey++]=(uint8_t)queue[--n];
    return 1;
}
static void travel(Game *g,Citizen *c,Mob *m){
    Level *w=g->world;
    int x,y,z;
    if(!c->next&&c->waypoint<c->journey){
        int j=c->route[c->waypoint++];
        x=(m->at.x>>16)+dx[j];z=(m->at.z>>16)+dz[j];
        y=floor_y(w,x,m->at.y>>16,z);
        if(y<1)goto again;
        c->next=address(w,x,y,z)+1;
    }
    if(!c->next||!located(w,c->next-1,&x,&y,&z))goto again;
    Kind k=block(w,x,y,z);
    if(bottom(k)){
        if(door_at(g,x,y,z,1)){c->door=c->next;c->door_ticks=24;}
    }else if(solid(k)&&k!=SNOW_DUST)goto again;
    Fx vx=UNIT(x)+HALF-m->at.x,vz=UNIT(z)+HALF-m->at.z;
    int speed=c->phase==REST?5800:4300;
    m->vx=limit(vx,-speed,speed);m->vz=limit(vz,-speed,speed);
    m->at.x+=m->vx;m->at.z+=m->vz;
    Fx high=UNIT(y)+(k==SNOW_DUST?8192:0);
    m->at.y+=limit(high-m->at.y,-9500,11400);
    m->yaw=abs(vx)>abs(vz)?(vx>0?1024:3072):(vz>0?0:2048);
    m->phase=(m->phase+224)&4095;
    if(vx==m->vx&&vz==m->vz&&m->at.y==high)c->next=0;
    return;
again:
    c->journey=c->waypoint=c->next=0;c->repath=8;m->vx=m->vz=0;
}
static Citizen *resident(Game *g,int i){
    Citizen *empty=NULL;
    for(int j=0;j<MAX_CITIZENS;j++){
        Citizen *c=g->villagers+j;
        if(c->owner==i+1)return c;
        if(!c->owner&&!empty)empty=c;
    }
    if(!empty)return NULL;
    Merchant *m=market_find(g->world,i);
    *empty=(Citizen){.owner=i+1,.stock=8,.profession=m?m->job:i%3};
    return empty;
}
int village_role(const Game *g,int i){
    if(g->mobs[i].type==BEAST_WANDERING_TRADER)return JOB_WANDERER;
    for(int j=0;j<MAX_CITIZENS;j++)if(g->villagers[j].owner==i+1)return g->villagers[j].profession;
    Merchant *m=market_find(g->world,i);
    return m?m->job:i%3;
}
Vec village_bed(const Game *g,int index){
    Vec p=g->mobs[index].at;
    for(int i=0;i<MAX_CITIZENS;i++){
        const Citizen *c=g->villagers+i;
        int x,y,z;
        if(c->owner==index+1&&c->bed&&located(g->world,c->bed-1,&x,&y,&z))
            return (Vec){UNIT(x)+HALF,UNIT(y)+48000,UNIT(z)};
    }
    return p;
}
static void schedule(Game *g,int i,int *budget){
    Mob *m=&g->mobs[i];Level *w=g->world;
    Citizen *c=resident(g,i);
    if(!c)return;
    int x,y,z;
    m->vx=m->vz=0;
    if(c->door&&!c->door_ticks){
        if(located(w,c->door-1,&x,&y,&z)&&open_kind(w->blocks[c->door-1])){
            if(!door_at(g,x,y,z,0))c->door_ticks=8;else c->door=0;
        }else c->door=0;
    }
    if(c->door_ticks)c->door_ticks--;
    if(c->bed&&!bed_foot(w->blocks[c->bed-1]))c->bed=0;
    if(c->work&&market_job(w->blocks[c->work-1])!=c->profession+1){
        c->work=0;c->day=0;c->stall=0;
    }
    if((!c->bed||!c->work)&&*budget>0&&(!c->day||!((g->ticks+i)%157))){
        claim(g,c,m);c->day=1;--*budget;
    }
    int phase=g->night?REST:g->clock>=5400&&g->clock<13600?WORKING:MEET;
    int dest=phase==REST?c->bed:phase==WORKING?c->work:0;
    if(phase!=WORKING)c->stall=0;
    if(phase!=c->phase||dest!=c->target){
        c->phase=phase;c->journey=c->waypoint=c->next=c->repath=0;c->target=dest;
        m->state&=~SLEEPING;
    }
    if(c->repath)c->repath--;
    if(c->next||c->waypoint<c->journey){travel(g,c,m);return;}
    if(dest&&located(w,dest-1,&x,&y,&z)){
        int steps=abs((m->at.x>>16)-x)+abs((m->at.z>>16)-z);
        if(steps<=1&&abs((m->at.y>>16)-y)<=1){
            if(phase==REST)m->state|=SLEEPING;
            if(phase==WORKING){
                if(!c->stall){m->timer=8;c->stall=1;}
                if(w->markets)market_tick(g,i,1);
                m->yaw=(x>(m->at.x>>16)?1024:x<(m->at.x>>16)?3072:z>(m->at.z>>16)?0:2048);
            }else c->stall=0;
            return;
        }
        if(!c->repath&&*budget>0){
            --*budget;if(!plan(g,c,m,x,y,z,1))c->repath=44;
        }
    }else if(*budget>0&&!c->repath){
        int r=(int)(random_u(g)&3);
        int steps=1+(int)(random_u(g)&3);
        x=(m->at.x>>16)+dx[r]*steps;z=(m->at.z>>16)+dz[r]*steps;
        y=m->at.y>>16;
        if(c->bed&&located(w,c->bed-1,&x,&y,&z)){
            x+=dx[r]*steps;z+=dz[r]*steps;
        }
        --*budget;plan(g,c,m,x,y,z,0);c->repath=80;
    }
}
static void guardian(Game *g,Mob *m){
    Mob *target=NULL;int range=UNIT(14);
    if(m->timer)m->timer--;
    for(int i=0;i<MAX_MOBS;i++){
        Mob *a=g->mobs+i;
        if(!enemy(a->type))continue;
        int r=distance(m->at,a->at);
        if(r<range){range=r;target=a;}
    }
    m->vx=m->vz=0;
    if(!target){
        for(int i=0;i<MAX_MOBS;i++){
            Mob *a=g->mobs+i;
            if(a->type!=VILLAGER)continue;
            int r=distance(m->at,a->at);
            if(r<range){range=r;target=a;}
        }
        if(!target||range<UNIT(5))return;
    }
    Fx x=target->at.x-m->at.x,z=target->at.z-m->at.z;
    m->yaw=abs(x)>abs(z)?(x>0?1024:3072):(z>0?0:2048);
    if(range<UNIT(2)&&enemy(target->type)){
        if(!m->timer){
            if(solid(block(g->world,(m->at.x+target->at.x)>>17,(m->at.y+ONE)>>16,
                           (m->at.z+target->at.z)>>17)))return;
            harm_mob(g,target,12);target->vy=15360;m->timer=22;
        }
        return;
    }
    int v=enemy(target->type)?7540:2900;
    int px=m->at.x+limit(x,-v,v),pz=m->at.z+limit(z,-v,v);
    int y=floor_y(g->world,px>>16,m->at.y>>16,pz>>16);
    if(y<1||solid(block(g->world,px>>16,y+2,pz>>16)))return;
    m->vx=px-m->at.x;m->vz=pz-m->at.z;m->at=(Vec){px,UNIT(y),pz};
    m->phase=(m->phase+179)&4095;
}
void villagers_join(Game *g){
    if(g->region||net_online()||g->mode==RUN_BENCH)return;
    if(g->world->land&&!generated_structures(g->world->land))return;
    int x=g->player.at.x>>16,z=g->player.at.z>>16,y=(g->player.at.y-EYE)>>16;
    if(g->world_id==MAP_FRONTIER){
        int a=x+g->extra.ox,b=z+g->extra.oz;
        int u=((a+256)&511)-256,v=((b+256)&511)-256;
        if(g->world->land&&g->world->land->natural)settlement(g->seed,a,b,&u,&v);
        int deck=g->world->h==LAND_TALL?SURFACE_TOWN+1:35;
        if(abs(u)>23||abs(v)>23||abs(y-deck)>10)return;
        x-=u;z-=v;y=deck;
    }else if(g->world_id==MAP_VILLAGE){
        if(abs(x-137)>36||abs(z-18)>36)return;
        x=137;z=18;
    }else if(g->world_id==MAP_DEPOT){
        x=61;z=41;y=36;
    }else if(g->world_id==MAP_WINTER){
        x=32;z=18;
    }else return;
    int n=0,guard=0;
    for(int i=0;i<MAX_MOBS;i++){
        int t=g->mobs[i].type;n+=t==VILLAGER;guard+=t==GOLEM;
    }
    int f=g->world_id==MAP_FRONTIER;
    for(int i=n;i<2;i++){
        int xx=x+(i?1:-1)*(f?9:4),zz=z+(f?2:4);
        if(add_mob(g,VILLAGER,xx,zz,y,2048)){
            for(int j=0;j<MAX_MOBS;j++)if(g->mobs[j].type==VILLAGER&&
                (g->mobs[j].at.x>>16)==xx&&(g->mobs[j].at.z>>16)==zz)g->mobs[j].timer=8;
        }else add_mob(g,VILLAGER,x+(i?3:-3),z+6,y,2048);
    }
    if(!guard)add_mob(g,GOLEM,x+(f?2:5),z+7,y,2048);
}
void village_tick(Game *g){
    if(!g->residents||!(g->ticks&255)){villagers_join(g);g->residents=1;}
    for(int j=0;j<MAX_CITIZENS;j++){
        Citizen *c=g->villagers+j;
        if(c->owner&&g->mobs[c->owner-1].type!=VILLAGER)*c=(Citizen){0};
    }
    int budget=1;
    int first=g->ticks%MAX_MOBS;
    for(int k=0;k<MAX_MOBS;k++){
        int i=(first+k)%MAX_MOBS;
        if(g->mobs[i].type==VILLAGER){
            if(g->world->markets&&!((i+g->ticks)&63))market_tick(g,i,0);
            schedule(g,i,&budget);
        }
        else if(g->mobs[i].type==GOLEM)guardian(g,g->mobs+i);
    }
}
