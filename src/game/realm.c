/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Nether barters and hostile behaviors, ported from the supplied mobs_mc.
 * Barter weights and stack ranges follow piglin.lua. Counts and cooldowns
 * use the shared 20 Hz game clock. */
#include "play.h"
#include <stdlib.h>
#include <string.h>

typedef struct {Kind k;uint8_t weight,min,max;} Loot;
static const Loot exchanges[]={
    {OBSIDIAN,40,1,1},{GRAVEL,40,8,16},{MCL_LEATHER,40,4,10},{SOUL_SAND,40,4,16},
    {NETHER_BRICK,40,4,16},{THREAD,20,3,9},{QUARTZ,20,4,10},{WATER_BOTTLE,40,1,1},
    {IRON_NUGGET,10,10,36},{PEARL,10,2,6},{FIRE_PROOF,8,1,1},{FIRE_SPLASH,8,1,1},
    {BOOK_MAGIC,5,1,1},{IRON_BOOTS,8,1,1},{BLACKSTONE,40,8,16},{MCL_ARROW,40,6,12},
    {CRYING,40,1,1},{FIREBALL,40,1,1}
};
static Fx span(Vec a,Vec b){
    int x=abs(a.x-b.x),z=abs(a.z-b.z);
    return x>z?x:z;
}
int gold_worn(Game *g){
    for(int i=0;i<4;i++){
        Kind k=base_kind(g->armor[i].kind);
        if(k==GOLD_BOOTS||k==GOLD_LEGS||k==GOLD_CHEST||k==GOLD_HELM)return 1;
    }
    return 0;
}
Stack barter_reward(Game *g){
    int total=0;
    for(unsigned i=0;i<sizeof exchanges/sizeof *exchanges;i++)total+=exchanges[i].weight;
    int r=random_u(g)%total;
    for(unsigned i=0;i<sizeof exchanges/sizeof *exchanges;i++){
        const Loot *q=&exchanges[i];
        if((r-=q->weight)<0){
            Stack s={q->k,q->min+random_u(g)%(q->max-q->min+1),.wear=0};
            if(s.kind==BOOK_MAGIC||s.kind==IRON_BOOTS){
                add_charm(&s,EN_SOUL_SPEED,1+random_u(g)%3);
            }
            return s;
        }
    }
    return (Stack){0};
}
int barter(Game *g,Mob *m){
    if(m->type!=PIGLIN)return 0;
    if(m->state&ADMIRE){last_message(g,"Inspecting the gold...");return 1;}
    if(selected(g)->kind!=INGOT_GOLD){
        if(!selected(g)->kind)last_message(g,"Offer a gold ingot to barter");
        return !selected(g)->kind;
    }
    if(g->temper[m-g->mobs]){last_message(g,"Angry piglins will not trade");return 1;}
    if(!g->creative)take(selected(g),1);
    m->state=ADMIRE;m->timer=120;m->vx=m->vz=0;
    g->auto_save=1;g->swing=5;play_sfx(FX_POP);last_message(g,"Piglin is inspecting the gold");return 1;
}
static int piglin(Game *g,Mob *m,int i,Fx dist,int *hostile){
    if(!(m->state&ADMIRE)&&!g->temper[i]&&!(g->ticks&7)){
        for(int j=0;j<MAX_DROPS;j++){
            Drop *d=&g->drops[j];
            if(d->stack.kind!=INGOT_GOLD||span(d->at,m->at)>ONE+HALF||abs(d->at.y-m->at.y)>UNIT(2))continue;
            take(&d->stack,1);m->state=ADMIRE;m->timer=120;m->vx=m->vz=0;g->auto_save=1;break;
        }
    }
    if(m->state&ADMIRE){
        m->yaw=bearing(g->player.at.x-m->at.x,g->player.at.z-m->at.z);
        if(m->timer&&--m->timer)return 1;
        Stack s=barter_reward(g);
        Vec p=m->at;p.y+=HALF;
        if(dist<UNIT(6)){p.x+=sinq(m->yaw);p.z+=cosq(m->yaw);}
        if(!within(g->world,p.x>>16,p.y>>16,p.z>>16)||solid(block(g->world,p.x>>16,p.y>>16,p.z>>16)))p=m->at;
        spawn_drop(g,p,s);play_sfx(FX_CRAFT);g->extra.traded++;attain(g,BARTERED);
        if(dist<UNIT(7))last_message(g,item[s.kind].title);
        m->state=0;m->timer=60;g->auto_save=1;return 1;
    }
    *hostile=g->temper[i]||(!gold_worn(g)&&selected(g)->kind!=INGOT_GOLD);
    if(!*hostile&&dist<UNIT(6)&&selected(g)->kind==INGOT_GOLD){
        m->yaw=bearing(g->player.at.x-m->at.x,g->player.at.z-m->at.z);
        if(dist<UNIT(3)){m->vx=m->vz=0;return 1;}
        m->state|=MOVE;
    }
    return 0;
}
/* Locations in the old central islands are absolute block coordinates.
 * Convert before entering Q16.16 or indexing the resident column grid. */
static const Land *other_window(const Game *g){
    const Land *l=g->world->land;
    return g->region&&l&&l->natural>=LAND_CLIMATE?l:NULL;
}
static int site_mob(Game *g,int type,int x,int z,int y,int yaw){
    const Land *l=other_window(g);
    if(l){
        x-=l->ox;z-=l->oz;
        if(!within(g->world,x,y,z)||address(g->world,x,y,z)<0)return 0;
    }
    return add_mob(g,type,x,z,y,yaw);
}
static Store *empty_chest(Game *g,int x,int y,int z){
    const Land *l=other_window(g);
    if(l){x-=l->ox;z-=l->oz;}
    Level *w=g->world;
    if(block(w,x,y,z)!=CHEST)return NULL;
    int id=store_at(w,address(w,x,y,z),1);
    if(id<0)return NULL;
    Store *s=w->stores+id;
    for(int i=0;i<27;i++)if(s->cells[i].kind)return NULL;
    return s;
}
static void treasure(Game *g,int x,int y,int z,const Stack *in,unsigned n){
    Store *s=empty_chest(g,x,y,z);
    if(!s)return;
    for(unsigned i=0;i<n;i++)s->cells[(i*7)%27]=in[i];
}
void realm_welcome(Game *g){
    if(g->region==END)dragon_start(g,0);
    if(g->region==NETHER){
        const Stack cache[]={{GOLD_NUGGET,15,.wear=0},{BLACKSTONE,14,.wear=0},{CRYING,1,.wear=0},
            {UPGRADE,1,.wear=0},{INGOT_GOLD,5,.wear=0},{FIREBALL,1,.wear=0}};
        treasure(g,99,40,90,cache,sizeof cache/sizeof *cache);
        const Stack fort[]={{GOLD_NUGGET,6,.wear=0},{NETHER_WART,3,.wear=0},{IRON,2,.wear=0},{MCL_ARROW,10,.wear=0},{DIAMOND,1,.wear=0},
            {1495,1,.wear=0},{SOUL_SAND,4,.wear=0}};
        treasure(g,119,40,101,fort,sizeof fort/sizeof *fort);
    }else if(g->region==OVERWORLD&&!g->world->land){
        int x,y,z;gate_location(g,&x,&y,&z);
        Store *s=empty_chest(g,x-2,y,z-13);
        if(s)stock_library(s);
    }
    g->extra.realm_ready=1;
}
static void fortress_guard(Game *g,int a){
    static const int8_t offsets[][2]={{-4,-1},{2,3},{3,-3},{-3,4},{4,1}};
    for(int j=0;j<5;j++){
        int n=(a+j)%5;
        if(site_mob(g,BLAZE,125+offsets[n][0],96+offsets[n][1],41,3072))return;
    }
}
void realm_spawn(Game *g){
    if(g->region==NETHER){
        site_mob(g,PIGLIN,99,94,40,2680);
        site_mob(g,PIGLIN,102,91,40,3500);
        site_mob(g,PIGLIN,97,100,40,2170);
        for(int i=0;i<3;i++)fortress_guard(g,i);
        site_mob(g,ENDERMAN,98,102,40,128);
        site_mob(g,ENDERMAN,116,96,40,2919);
    }else if(g->region==END){
        for(int i=0;i<22;i++){
            int yaw=(i*187)&4095,r=13+(int)(random_u(g)%23);
            int x=96+((r*sinq(yaw))>>16),z=96+((r*cosq(yaw))>>16);
            site_mob(g,ENDERMAN,x,z,72,yaw+1024);
        }
    }
}
static int population(Game *g,int k){
    int n=0;for(int i=0;i<MAX_MOBS;i++)n+=g->mobs[i].type==k;return n;
}
/* More than one landing spot matters when a wandering piglin blocks the
 * bridge, or a player builds over the original arrival points. */
static void replenish(Game *g,int type,int x,int z){
    const Land *l=other_window(g);
    if(l){
        x-=l->ox;z-=l->oz;
        if(!within(g->world,x,40,z)||address(g->world,x,40,z)<0)return;
    }
    for(int i=0;i<16;i++){
        unsigned d=random_u(g);
        int a=x+(int)(d&7)-3,b=z+(int)((d>>8)&3)-1;
        if(abs(a-(g->player.at.x>>16))+abs(b-(g->player.at.z>>16))<6)continue;
        if(add_mob(g,type,a,b,40,d>>20))return;
    }
}
void realm_tick(Game *g){
    if(g->region==END)end_tick(g);
    if(g->region==NETHER){
        const Land *l=other_window(g);
        int ox=l?l->ox:0,oz=l?l->oz:0;
        int x=ox+(g->player.at.x>>16),z=oz+(g->player.at.z>>16);
        if(!(g->ticks%140)&&abs(x-125)<17&&abs(z-96)<16&&
           (block(g->world,125-ox,41,96-oz)==SPAWNER||!(g->ticks%1120))&&population(g,BLAZE)<4)
            fortress_guard(g,random_u(g)%5);
        if(!(g->ticks%160)&&abs(x-122)<24&&abs(z-96)<24&&
           population(g,BEAST_WITHERSKELETON)<4)replenish(g,BEAST_WITHERSKELETON,122,100);
        if(!(g->ticks%320)){
            if(population(g,PIGLIN)<2)replenish(g,PIGLIN,101,91);
            if(population(g,ENDERMAN)<4)replenish(g,ENDERMAN,104,96);
        }
    }else if(g->region==END){
        if(!(g->ticks%240)&&population(g,ENDERMAN)<22){
            int x=(g->player.at.x>>16)+10,z=(g->player.at.z>>16)-5;
            /* Outer islands vary in height. Try the player's walking
             * level and the opposite side if the first column is void. */
            if(!other_window(g))add_mob(g,ENDERMAN,x,z,72,0);
            else{
                int y=(g->player.at.y-EYE)>>16;
                if(!add_mob(g,ENDERMAN,x,z,y,0))add_mob(g,ENDERMAN,x-20,z+10,y,2048);
            }
        }
    }
}
void mob_alert(Game *g,Mob *m){
    if(m->type==PIGLIN){
        if(m->state&ADMIRE){spawn_drop(g,m->at,(Stack){INGOT_GOLD,1,.wear=0});m->state&=~ADMIRE;}
        for(int i=0;i<MAX_MOBS;i++)if(g->mobs[i].type==PIGLIN&&span(m->at,g->mobs[i].at)<UNIT(12))
            g->temper[i]=480;
    }else if(m->type==BEAST_ZOMBIFIED_PIGLIN){
        for(int i=0;i<MAX_MOBS;i++)if(g->mobs[i].type==m->type&&span(m->at,g->mobs[i].at)<UNIT(16))g->temper[i]=600;
    }else if(m->type==ENDERMAN||m->type==SPIDER||m->type==BEAST_WOLF||m->type==BEAST_POLAR_BEAR)g->temper[m-g->mobs]=300;
}
int blink_mob(Game *g,Mob *m){
    Level *w=g->world;int y=(m->at.y>>16)-1;
    for(int j=0;j<16;j++){
        int x=(m->at.x>>16)+(int)(random_u(g)%21)-10,z=(m->at.z>>16)+(int)(random_u(g)%21)-10;
        if(x<1||x>=w->w-1||z<1||z>=w->l-1)continue;
        for(int dy=4;dy>=-6;dy--){
            int v=y+dy;
            if(v<1||v+3>=w->h||!solid(block(w,x,v,z)))continue;
            if(block(w,x,v+1,z)||block(w,x,v+2,z)||block(w,x,v+3,z))break;
            m->at=(Vec){UNIT(x)+HALF,UNIT(v+1),UNIT(z)+HALF};
            m->vx=m->vy=m->vz=0;m->state&=~JUMPING;return 1;
        }
    }
    return 0;
}
static int staring(Game *g,Mob *m,Fx far){
    if(far>UNIT(19)||g->creative)return 0;
    Player *p=&g->player;
    Fx x=m->at.x-p->at.x,y=m->at.y+UNIT(2)+HALF-p->at.y,z=m->at.z-p->at.z;
    Fx forward=times(x,sinq(p->yaw))+times(z,cosq(p->yaw));
    return times(forward,cosq(p->pitch))+times(y,sinq(p->pitch))>0&&
        abs(times(x,cosq(p->yaw))-times(z,sinq(p->yaw)))<ONE/3&&
        abs(times(forward,sinq(p->pitch))-times(y,cosq(p->pitch)))<ONE/3&&sight(g,m);
}
static int blaze(Game *g,Mob *m,int i,Fx dist){
    int turn=(bearing(g->player.at.x-m->at.x,g->player.at.z-m->at.z)-m->yaw+2048)&4095;
    m->yaw=(m->yaw+limit(turn-2048,-110,110))&4095;m->phase=(m->phase+42)&4095;
    if(m->timer)m->timer--;
    if(m->timer<37)m->state&=~FLASH;
    if(dist>UNIT(22)||g->creative)m->state&=~PURSUE;else m->state|=PURSUE;
    int y=m->at.y>>16,x=m->at.x>>16,z=m->at.z>>16;
    Fx want=(g->region==NETHER?UNIT(41):g->player.at.y-EYE)+(sinq(m->phase*2)>>1);
    Fx vy=limit((want-m->at.y)>>3,-4700,4700);
    if(!solid(block(g->world,x,(m->at.y+vy)>>16,z))&&
       !solid(block(g->world,x,(m->at.y+vy+ONE+HALF)>>16,z)))m->at.y+=vy;
    else if(y<41)m->at.y+=3000;
    int dc=dist>UNIT(8)?1:dist<UNIT(3)?-1:0;
    int angle=dc?m->yaw:m->yaw+(sinq(m->phase)>0?1024:-1024);
    Fx dx=times(sinq(angle),dc?dc*3200:2100),dz=times(cosq(angle),dc?dc*3200:2100);
    int a=(m->at.x+dx)>>16,b=(m->at.z+dz)>>16;
    if(dist<UNIT(20)&&!g->creative&&within(g->world,a,y,b)&&!solid(block(g->world,a,y,b))&&
       !solid(block(g->world,a,y+1,b))){
        m->at.x+=dx;m->at.z+=dz;
    }
    int t=(g->ticks+i*31)%126;
    if((m->state&PURSUE)&&(t==60||t==66||t==72)&&dist<UNIT(17)&&sight(g,m)){
        Vec hand=m->at;hand.y+=ONE;
        lob(g,hand,g->player.at,FL_FIRE,5,i+1);
    }
    return 1;
}
int new_behavior(Game *g,Mob *m,int i,Fx far,int *hostile){
    if(g->temper[i])g->temper[i]--;
    if(m->type==PIGLIN)return piglin(g,m,i,far,hostile);
    if(m->type==BLAZE)return blaze(g,m,i,far);
    if(m->type==SPIDER)*hostile=g->night||g->temper[i]>0;
    if(m->type==ENDERMAN){
        if(water(block(g->world,m->at.x>>16,m->at.y>>16,m->at.z>>16))){
            harm_mob(g,m,2);
            if(m->type)blink_mob(g,m);
            return 1;
        }
        if(staring(g,m,far))g->temper[i]=360;
        *hostile=g->temper[i]>0;
        if(*hostile&&far>UNIT(4)&&!((g->ticks+i)%55))blink_mob(g,m);
    }
    if(m->type==CREEPER){
        int close=far<UNIT(g->fuse[i]?5:3)&&!g->creative&&
            abs(m->at.y+EYE-g->player.at.y)<UNIT(3)&&sight(g,m);
        if(close)g->fuse[i]++;else if(g->fuse[i])g->fuse[i]--;
        if(g->fuse[i]>=30){
            Vec pos=m->at;pos.y+=HALF;m->type=m->hp=0;g->fuse[i]=0;g->named[i]=0;
            burst(g,pos,3);return 1;
        }
        if(g->fuse[i]){
            if(g->fuse[i]==1){
                if(close)sound_event(g,FX_SWIM,SUB_ALERT,&m->at);
                else play_sfx(FX_SWIM);
            }
            m->state|=PURSUE;m->timer=g->fuse[i];m->vx=m->vz=0;return 1;
        }
    }
    return 0;
}
