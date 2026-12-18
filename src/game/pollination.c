/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Local foraging. Cache two column slots per bee. Recheck their kind,
 * distance and physical owner whenever a window slides or a player edits
 * a cell. The itinerary is disposable. No path graph or worker thread. */
#include "play.h"
#include "mob_ai.h"
#include <stdlib.h>

static int nest(Kind k){return k>=NEST&&k<HIVE+6;}
static int full(Kind k){return k==NEST+5||k==HIVE+5;}
static int greater_gap(int a,int b){return a>b?a:b;}
static Fx gap(Vec a,Vec b){
    return greater_gap(abs(a.x-b.x),greater_gap(abs(a.z-b.z),abs(a.y-b.y)));
}
static Vec center(int x,int y,int z){return (Vec){UNIT(x)+HALF,UNIT(y)+ONE/5,UNIT(z)+HALF};}
static int open_flight(const Level *w,Vec p,Fx r,Fx h){
    int x=p.x>>16,y=p.y>>16,z=p.z>>16;
    return within(w,x,y,z)&&address(w,x,y,z)>=0&&
        !liquid(block(w,x,y,z))&&!body_blocked(w,p,r,h);
}
/* Land on the nearest free ledge beside or below the nest. Do not
 * summon an animal inside a trunk, a canopy, water or a sealed box. */
static int landing(const Level *w,int p,int door,Vec *out){
    static const int8_t sides[5][3]={{0,0,1},{1,0,0},{0,0,-1},{-1,0,0},{0,-1,0}};
    int x,y,z;
    if(!located(w,p,&x,&y,&z)||!nest(w->blocks[p]))return 0;
    for(int j=0;j<5;j++){
        int side=(door+j)%5;
        const int8_t *v=sides[side];
        Vec q=center(x+v[0],y+v[1],z+v[2]);
        if(!open_flight(w,q,mob_width(BEAST_BEE),mob_height(BEAST_BEE)))continue;
        *out=q;return side+1;
    }
    return 0;
}
int active_colony(const Game *g,int x,int y,int z){
    int p=address(g->world,x,y,z)+1;
    Vec c=center(x,y,z);
    for(int i=0;i<MAX_MOBS;i++)
        if(g->mobs[i].type==BEAST_BEE&&g->trip[i].home==p&&gap(c,g->mobs[i].at)<=UNIT(16))return 1;
    return 0;
}
int wake_colony(Game *g,int x,int y,int z){
    Level *w=g->world;
    if(g->region||g->night||!nest(block(w,x,y,z)))return 0;
    int p=address(w,x,y,z),here=0,near=0,wild=0,used=0;
    Vec c=center(x,y,z);
    if(precipitation_at(g,c))return 0;
    for(int i=0;i<MAX_MOBS;i++){
        const Mob *m=g->mobs+i;
        if(!m->type)continue;
        used++;
        if(m->type!=BEAST_BEE)continue;
        if(!(g->animal[i].flags&PERSIST))wild++;
        Fx d=gap(c,m->at);
        if(d<UNIT(9))near++;
        BeeTrip *b=g->trip+i;
        if(d>UNIT(15))continue;
        if(!b->home&&d<UNIT(7))b->home=p+1;
        if(b->home==p+1)here++;
    }
    if(here>=2||near>=4||wild>=6||used>=MAX_MOBS-6)return here;
    for(int j=0;j<5&&here<2&&wild<6&&used<MAX_MOBS-6;j++){
        Vec q;
        int d=landing(w,p,j,&q);
        if(!d||d-1!=j||gap(q,g->player.at)<ONE)continue;
        int n=summon(g,BEAST_BEE,q,j*1024)-1;
        if(n<0)continue;
        g->trip[n]=(BeeTrip){.home=p+1,.door=j,.seek=(uint16_t)(n*53%169)};
        used++;here++;wild++;
    }
    return here;
}
/* Sweep five short vertical lines per tick. Once in 6.25 seconds a
 * stationary player's whole 25x25 neighborhood has been checked. */
void nearby_nests(Game *g){
    if(g->region||g->night)return;
    Level *w=g->world;Vec at=g->player.at;
    int base=limit((at.y>>16)-5,0,w->h-1),end=limit(base+11,0,w->h);
    int stride=w->land?256:w->layer;
    unsigned n=(g->ticks%125)*5;
    for(unsigned j=n;j<n+5;j++){
        int x=(at.x>>16)-12+(int)(j%25),z=(at.z>>16)-12+(int)(j/25);
        if(!within(w,x,base,z))continue;
        int p=address(w,x,base,z);
        if(p<0)continue;
        for(int y=base;y<end;y++,p+=stride)
            if(w->blocks[p]>=NEST&&w->blocks[p]<HIVE){wake_colony(g,x,y,z);return;}
    }
}
int disturb_bees(Game *g,Vec at){
    if(g->creative||g->card.difficulty==PEACEFUL)return 0;
    int alert=0;
    for(int i=0;i<MAX_MOBS;i++){
        Mob *m=g->mobs+i;
        if(m->type!=BEAST_BEE||(m->state&SHORN)||g->animal[i].growing||gap(at,m->at)>UNIT(8))continue;
        g->temper[i]=260;m->timer=0;m->state=(m->state&FED)|PURSUE;
        alert++;
    }
    return alert;
}
/* Each search costs at most 5 x 10 block reads in an ordinary tick.
 * The coprime step mixes rows so a colony visits several flowers. */
static void forage(Game *g,int i,Vec at,int want_home){
    Level *w=g->world;BeeTrip *b=g->trip+i;
    int low=limit((at.y>>16)-5,0,w->h-1),hi=limit(low+10,0,w->h);
    int stride=w->land?256:w->layer;
    for(int n=0;n<5;n++){
        unsigned j=b->seek;
        b->seek=(j+53)%169;
        int x=(at.x>>16)-6+(int)(j%13),z=(at.z>>16)-6+(int)(j/13);
        if(!within(w,x,low,z))continue;
        int p=address(w,x,low,z);
        if(p<0)continue;
        for(int y=low;y<hi;y++,p+=stride){
            Kind k=w->blocks[p];
            if(!k)continue;
            if(want_home){
                if(!nest(k))continue;
                Vec q;
                int d=landing(w,p,0,&q);
                if(!d)continue;
                b->home=p+1;b->door=d-1;b->stuck=0;return;
            }
            if(!bee_flower(k))continue;
            Vec q=center(x,y+1,z);
            if(!open_flight(w,q,mob_width(BEAST_BEE),mob_height(BEAST_BEE)))continue;
            b->flower=p+1;b->stuck=0;return;
        }
    }
}
static void fly_to(Game *g,int i,Vec q,int haste){
    Mob *m=g->mobs+i;BeeTrip *b=g->trip+i;Level *w=g->world;
    Vec prev=m->at,v=prev;
    Fx r=body_scale(g,i,mob_width(BEAST_BEE)),h=body_scale(g,i,mob_height(BEAST_BEE));
    int dx=q.x-prev.x,dz=q.z-prev.z;
    if(abs(dx)+abs(dz)>ONE/8){
        int a=abs(dx)>2*abs(dz)?1024:abs(dz)>2*abs(dx)?0:512;
        if(dz<0)a=2048-a;
        if(dx<0)a=-a;
        int diff=((a-m->yaw+2048)&4095)-2048;
        m->yaw=(m->yaw+limit(diff,-224,224))&4095;
    }
    int speed=haste?8950:5000;
    if(abs(dx)>speed&&abs(dz)>speed)speed=(speed*181)>>8;
    /* Slide first. A blocked approach gets a short vertical hop or a
     * lateral detour under a low ceiling. No teleport through a wall. */
    v.x+=limit(dx,-speed,speed);
    if(!open_flight(w,v,r,h))v.x=prev.x;
    v.z+=limit(dz,-speed,speed);
    if(!open_flight(w,v,r,h))v.z=prev.z;
    int blocked=(abs(dx)>ONE/4&&v.x==prev.x)||(abs(dz)>ONE/4&&v.z==prev.z);
    if(blocked){
        v.y+=3700;
        if(!open_flight(w,v,r,h)){
            v.y=prev.y;
            int d=(b->door&1)?-4200:4200;
            if(abs(dx)>abs(dz))v.z+=d;else v.x+=d;
            if(!open_flight(w,v,r,h))v=prev;
        }
    }else{
        v.y+=limit(q.y-v.y,-4000,4000);
        if(!open_flight(w,v,r,h))v.y=prev.y;
    }
    if(gap(v,q)>ONE/3&&gap(v,q)>=gap(prev,q)){
        if(b->stuck<255)b->stuck++;
    }else if(!blocked)b->stuck=0;
    m->at=v;m->vx=v.x-prev.x;m->vy=v.y-prev.y;m->vz=v.z-prev.z;
}
static void bring_home(Game *g,int i,int p){
    Level *w=g->world;
    int x,y,z;
    if(!located(w,p,&x,&y,&z))return;
    Kind k=w->blocks[p];
    if(!nest(k)||(!full(k)&&!place(w,x,y,z,k+1)))return;
    if(k==HIVE+4)cancel_growth(w,p);
    g->animal[i].fleece&=~BEE_NECTAR;
    g->trip[i].flower=0;g->mobs[i].timer=140;
    g->auto_save=1;
}
static void defend_colony(Game *g,int i){
    Mob *m=g->mobs+i;
    Vec target=g->player.at;target.y-=HALF;
    fly_to(g,i,target,1);
    if(m->timer){m->timer--;return;}
    if(gap(target,m->at)>ONE||!sight(g,m))return;
    int hp=g->player.hp;
    int blocked=guard_hit(g,m->at,2,ATTACK_HIT,m);
    if(!m->type)return;
    if(blocked||hp<=g->player.hp){m->timer=15;return;}
    if(g->card.difficulty!=EASY_GAME&&g->player.hp)
        apply_status(g,NULL,EF_POISON,1,g->card.difficulty==HARD_GAME?300:160);
    m->state=SHORN;m->timer=200;g->temper[i]=0;
}
void bee_ai(Game *g,int i){
    Mob *m=g->mobs+i;BeeTrip *b=g->trip+i;Animal *a=g->animal+i;
    Level *w=g->world;
    m->phase=(m->phase+1031)&4095;
    m->state&=(SHORN|FED|PURSUE);
    if(m->state&SHORN){
        if(!m->timer||!--m->timer){harm_mob(g,m,200);return;}
    }else if(m->state&PURSUE){
        if(!g->creative&&g->card.difficulty!=PEACEFUL&&g->temper[i]&&--g->temper[i]){
            defend_colony(g,i);return;
        }
        m->state&=~PURSUE;m->timer=0;g->temper[i]=0;
    }
    Vec dest=m->at;
    int follow=herd_goal(g,i,&dest);
    if(follow&&!(m->state&SHORN)){
        if(gap(dest,m->at)<follow){
            dest.x=m->at.x;dest.z=m->at.z;
        }
        fly_to(g,i,dest,0);return;
    }
    if(b->stuck>=34){
        if(b->flower)b->flower=0;
        b->door=(b->door+1)%5;b->stuck=0;
        if(!(m->state&SHORN))m->timer=0;
    }
    if(!b->home)forage(g,i,m->at,1);
    int d=b->home?landing(w,b->home-1,b->door,&dest):0;
    if(!d||gap(dest,m->at)>UNIT(16)){
        b->home=b->flower=0;
        /* Keep circling while looking for another nest. Holding a
         * flower above still lets a player guide a displaced bee. */
        int t=((g->ticks+i*79)&511)*8;
        Vec drift=m->at;
        drift.x+=sinq(t)>>6;drift.z+=cosq(t)>>6;
        int x=drift.x>>16,y=drift.y>>16,z=drift.z>>16;
        if(!solid(block(w,x,y-1,z)))drift.y-=ONE/64;
        else drift.y+=ONE/64;
        fly_to(g,i,drift,0);return;
    }
    b->door=d-1;
    int rain=g->night||precipitation_at(g,dest);
    int nectar=a->fleece&BEE_NECTAR;
    if(nectar||rain||(m->state&SHORN)||(!b->flower&&m->timer)){
        if(gap(dest,m->at)<ONE/6){
            if(!(m->state&SHORN)){
                if(nectar&&!rain)bring_home(g,i,b->home-1);
                if(m->timer)m->timer--;
            }
            m->state|=ADMIRE;m->vx=m->vy=m->vz=0;
            return;
        }
        fly_to(g,i,dest,0);
        if(nectar&&!rain&&((g->ticks+i)&15)==0)
            pollinate_crop(g,m->at.x>>16,m->at.y>>16,m->at.z>>16);
        return;
    }
    if(!b->flower)forage(g,i,dest,0);
    int x,y,z;
    if(!b->flower||!located(w,b->flower-1,&x,&y,&z)||!bee_flower(w->blocks[b->flower-1])){
        b->flower=0;m->timer=0;
        dest.y+=sinq((g->ticks*61+m->yaw)&4095)>>3;
        fly_to(g,i,dest,0);return;
    }
    dest=center(x,y+1,z);
    if(gap(dest,m->at)>UNIT(14)){b->flower=0;m->timer=0;return;}
    if(gap(dest,m->at)<ONE/3){
        if(++m->timer>=64){
            a->fleece|=BEE_NECTAR;m->timer=0;b->flower=0;
            g->auto_save=1;return;
        }
        dest.x+=sinq((m->timer*79)&4095)>>3;
        dest.z+=cosq((m->timer*79)&4095)>>3;
        dest.y-=ONE/6;
    }
    fly_to(g,i,dest,0);
}
