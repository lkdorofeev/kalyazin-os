/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Behaviour from Mineclonia mobs_mc/wither.lua and mcl_wither_spawning.
 * Normal difficulty, 20 Hz. Preserve the save layout of the existing
 * roster, including a partial volley, charge direction and windup. */
#include "play.h"
#include <stdlib.h>

static inline int soul(Kind k){return k==SOUL_SAND||k==SOUL_SOIL;}
static int width(Vec a,Vec b){
    int x=abs(a.x-b.x),z=abs(a.z-b.z);
    return x>z?x:z;
}
void wither_shape(Game *g,int x,int y,int z){
    Level *w=g->world;
    if(y<2||block(w,x,y,z)!=WITHER_HEAD||!soul(block(w,x,y-1,z)))return;
    for(int side=0;side<2;side++)for(int offset=-1;offset<=1;offset++){
        int dx=1-side,dz=side;
        int a=x+dx*offset,b=z+dz*offset;
        if(!soul(block(w,a,y-2,b)))continue;
        int i=-1;
        for(;i<=1;i++){
            if(block(w,a+i*dx,y,b+i*dz)!=WITHER_HEAD||
               !soul(block(w,a+i*dx,y-1,b+i*dz)))break;
        }
        if(i!=2)continue;
        Vec p={UNIT(a)+HALF,UNIT(y-1),UNIT(b)+HALF};
        /* Reserve an actual entity first. A mob cap or a blocked site
         * leaves every item in place so the player can retry. */
        if(!summon(g,BEAST_WITHER,p,side*1024)){
            last_message(g,"Clear space around the skulls");return;
        }
        for(i=-1;i<=1;i++){
            place(w,a+i*dx,y,b+i*dz,AIR);
            place(w,a+i*dx,y-1,b+i*dz,AIR);
        }
        place(w,a,y-2,b,AIR);
        attain(g,WITHERING_HEIGHTS);g->auto_save=1;
        play_sfx(FX_CRAFT);return;
    }
}
int wither_hurt(Game *g,Mob *m,int n){
    if(m->state&W_SPAWN)return 0;
    int hp=wither_health(m)-n;
    if(hp<=0)return 1;
    wither_set(m,hp);
    m->state|=W_HIT;g->auto_save=1;
    if(hp<WITHER_HP/2&&!(m->state&W_SHELL)){
        /* Resolve the transition at the next tick. Blasting while the
         * damage loop is running would recursively hurt nearby Withers. */
        m->state|=W_SHELL;
        g->animal[m-g->mobs].cooldown=1;
    }
    return 0;
}
int wither_visible(const Game *g){
    int found=-1;Fx dist=UNIT(80);
    for(int i=0;i<MAX_MOBS;i++)if(g->mobs[i].type==BEAST_WITHER){
        Vec a=g->mobs[i].at,b=g->player.at;
        int d=width(a,b);if(abs(a.y-b.y)>d)d=abs(a.y-b.y);
        if(d<dist){found=i;dist=d;}
    }
    return found;
}
/* Use the same Q16.16 speed convention as mob steering. Avoid crossing
 * the loaded rim of a streaming map even during an uninterrupted dash. */
static void advance(Game *g,Mob *m){
    Level *w=g->world;
    Vec q={m->at.x+m->vx,m->at.y+m->vy,m->at.z+m->vz};
    q.y=limit(q.y,ONE,UNIT(w->h-4));
    int x=q.x>>16,z=q.z>>16,y=q.y>>16;
    if(!within(w,x,y,z)||address(w,x,y,z)<0)return;
    for(int b=y;b<=(q.y+mob_height(m->type)-1)>>16;b++){
        Kind k=block(w,x,b,z);
        if(!solid(k))continue;
        if(item[k].hardness<0||inventory_node(k)||k==DRAGON_EGG||k==END_FRAME||k==EYE_FRAME||
           k==END_PORTAL||k==PORTAL||k==BEACON||k==BEACON+1)return;
        if(!(m->state&W_DASH)&&((g->ticks&7)||g->creative))return;
        if(!place(w,x,b,z,AIR))return;
        g->auto_save=1;
    }
    m->at=q;
}
static void skull(Game *g,Mob *m,int index,Vec destination){
    int round=m->state&W_VOLLEY;
    int shift=round==1?-1:round==2?1:0;
    Vec start={m->at.x+cosq(m->yaw)*shift,m->at.y+(shift?UNIT(2)+HALF:UNIT(3)),m->at.z-sinq(m->yaw)*shift};
    int d=width(start,destination),v=abs(start.y-destination.y);
    if(v>d)d=v;
    int strong=round==3;
    int speed=strong?39322:55706;
    int ticks=limit((d+speed-1)/speed,1,110);
    Vec delta={(destination.x-start.x)/ticks,(destination.y-start.y)/ticks,(destination.z-start.z)/ticks};
    int shot=fly_item(g,start,delta,FL_SKULL,WITHER_HEAD,8,index+1);
    if(shot)g->flying[shot-1].pad=strong;
    m->state=(m->state&~W_VOLLEY)|((round+1)&3);
    m->timer=strong?40:limit(8+wither_health(m)/36,8,20);
    if(strong&&(m->state&W_SHELL)){m->state|=W_WINDUP;m->timer=18;}
    play_sfx(FX_POP);
}
static void descend(Game *g,Mob *m){
    Level *w=g->world;
    Vec q=m->at;
    int a=q.x>>16,b=q.y>>16,c=q.z>>16;
    for(int i=0;i<8&&b>1&&!solid(block(w,a,b-1,c));i++)b--;
    m->at.y=q.y=UNIT(b);q.y+=ONE*2;
    blast_except(g,q,7,m);
    for(int i=0;i<4;i++){
        int x=a+(i&1?5:-5),z=c+(i&2?5:-5);
        if(!add_mob(g,BEAST_WITHERSKELETON,x,z,b,1024*i))
            add_mob(g,BEAST_WITHERSKELETON,a+(i&1?7:-7),c+(i&2?3:-3),b,1024*i);
    }
    m->timer=20;
}
void wither_ai(Game *g,Mob *m,int i){
    Vec p=g->player.at;
    m->state&=~W_HIT;
    if(m->state&W_SPAWN){
        if(m->timer&&--m->timer){
            m->yaw=(m->timer*512)&4095;
            return;
        }
        m->state&=~W_SPAWN;m->timer=20;
        blast_except(g,m->at,7,m);
        return;
    }
    if(g->animal[i].cooldown){
        g->animal[i].cooldown=0;
        descend(g,m);return;
    }
    int dist=width(p,m->at);
    if(dist>UNIT(40)||g->creative||!g->player.hp){
        if(dist>UNIT(100)&&!(g->ticks%20)&&wither_health(m)<WITHER_HP)
            wither_set(m,wither_health(m)+1);
        m->vx=m->vz=m->vy=0;return;
    }
    if(m->timer)m->timer--;
    if(m->state&W_DASH){
        advance(g,m);
        if(width(p,m->at)<ONE+HALF&&abs(p.y-m->at.y-ONE)<2*ONE)
            guard_hit(g,m->at,15,ATTACK_BURST,m);
        if(!m->timer){m->state&=~W_DASH;m->timer=45;}
        return;
    }
    m->yaw=bearing(p.x-m->at.x,p.z-m->at.z);
    if(m->state&W_WINDUP){
        if(m->timer)return;
        m->state=(m->state&~W_WINDUP)|W_DASH;m->timer=14;
        m->vx=times(sinq(m->yaw),55706);m->vz=times(cosq(m->yaw),55706);
        m->vy=limit((p.y-ONE-m->at.y)>>3,-HALF,HALF);
        return;
    }
    m->phase=(m->phase+27)&4095;
    Fx toward=dist>UNIT(10)?12500:dist<UNIT(6)?-6800:0;
    Fx right=sinq(m->phase)>>3;
    m->vx=times(sinq(m->yaw),toward)+times(cosq(m->yaw),right);
    m->vz=times(cosq(m->yaw),toward)-times(sinq(m->yaw),right);
    Fx y=p.y+((m->state&W_SHELL)?-ONE:ONE+HALF)+(sinq(2*m->phase)>>1);
    m->vy=limit((y-m->at.y)>>4,-9600,9600);
    advance(g,m);
    if(!m->timer){
        p.y-=HALF;
        skull(g,m,i,p);
    }
}
