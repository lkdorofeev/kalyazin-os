/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Dragon arena. The supplied island has a permanent central fountain at
 * 96,72,96. A separate compact boss record survives saving during a phase. */
#include "play.h"
#include <stdlib.h>
#include <string.h>
/* Boss and spire positions are permanently relative to the original
 * 192-square arena. Only actors, effects and hits cross the window.
 * translate() never moves Dragon.pos or Dragon.target. */
static const Land *arena_window(const Game *g){
    const Land *l=g->world->land;
    return l&&l->natural>=LAND_CLIMATE?l:NULL;
}
int end_arena(const Game *g){
    if(g->region!=END)return 0;
    const Land *l=arena_window(g);
    if(!l)return 1;
    int x=l->ox+(g->player.at.x>>16),z=l->oz+(g->player.at.z>>16);
    return (unsigned)(x-32)<=128&&(unsigned)(z-32)<=128;
}
static Vec offset_point(const Game *g,Vec p,int sign){
    const Land *l=arena_window(g);
    if(l){
        /* Never scale a distant multi-million-block origin to Q16.16. */
        if((unsigned)(l->ox+256)>512||(unsigned)(l->oz+256)>512)
            return (Vec){-UNIT(2048),0,-UNIT(2048)};
        p.x+=UNIT(sign*l->ox);p.z+=UNIT(sign*l->oz);
    }
    return p;
}
Vec end_local(const Game *g,Vec p){return offset_point(g,p,-1);}
static int arena_loaded(const Game *g,int x,int z){
    const Land *l=arena_window(g);
    if(!l)return 1;
    x-=l->ox;z-=l->oz;
    return within(g->world,x,72,z)&&address(g->world,x,72,z)>=0;
}
static Vec center(void){return (Vec){UNIT(96)+HALF,UNIT(72),UNIT(96)+HALF};}
static int maxabs(int a,int b){a=abs(a);b=abs(b);return a>b?a:b;}
static int close_to(Vec a,Vec b,Fx extent){
    return abs(a.x-b.x)<extent&&abs(a.z-b.z)<extent&&abs(a.y-b.y)<extent;
}
Vec crystal_pos(int i){
    return (Vec){UNIT(spire[i][0])+HALF,UNIT(spire[i][1]+2),UNIT(spire[i][2])+HALF};
}
Vec dragon_head(Dragon *d){
    Fx lift=d->phase==D_PERCH? -HALF :ONE/4;
    return (Vec){d->pos.x+times(sinq(d->yaw),UNIT(4)),d->pos.y+lift,d->pos.z+times(cosq(d->yaw),UNIT(4))};
}
static int keeps_items(Kind k){
    return inventory_node(k)||mounted(k)||k==DRAGON_EGG;
}
static int fountain(Game *g,int open){
    Level *w=g->world;
    Vec c=end_local(g,center());
    int a=c.x>>16,b=c.z>>16,exits=0;
    for(int x=-2;x<=2;x++)for(int z=-2;z<=2;z++){
        if((!x&&!z)||x*x+z*z>5)continue;
        Kind k=block(w,x+a,72,z+b);
        if(k==BEDROCK||keeps_items(k))continue;
        if(!open){if(k==END_PORTAL)place(w,x+a,72,z+b,AIR);continue;}
        if(k==END_PORTAL||place(w,x+a,72,z+b,END_PORTAL))exits++;
    }
    return exits;
}
static void phase(Dragon *d,int stage,int ticks){
    d->phase=stage;d->time=ticks;
}
void dragon_start(Game *g,int next){
    Dragon *d=&g->extra.dragon;
    uint16_t fights=next?d->cycles+1:0;
    *d=(Dragon){.pos={UNIT(110)+HALF,UNIT(78),UNIT(93)+HALF},
        .yaw=1130,.hp=200,.phase=D_ORBIT,.crystals=(1u<<SPIRES)-1,.time=112,.cycles=fights};
    if(next){
        fountain(g,0);
        for(int i=0;i<SPIRES;i++){
            Vec p=end_local(g,crystal_pos(i));
            int x=p.x>>16,z=p.z>>16,y=spire[i][1];
            for(int j=70;j<y;j++)place(g->world,x,j,z,OBSIDIAN);
            place(g->world,x,y,z,BEDROCK);
            for(int j=1;j<4;j++)place(g->world,x,y+j,z,AIR);
        }
        last_message(g,"The dragon returns");
    }
    g->auto_save=1;
}
int revive(Game *g,Aim a){
    Dragon *d=&g->extra.dragon;
    if(!a.valid||g->region!=END||d->phase!=D_CLEAR||a.kind!=BEDROCK||a.y!=72||
       selected(g)->kind!=CRYSTAL)return 0;
    if(!end_arena(g))return 0;
    Vec c=end_local(g,center());
    int x=a.x-(c.x>>16),z=a.z-(c.z>>16);
    if(abs(x)+abs(z)!=3||(x&&z))return 0;
    int j=x<0?0:x>0?1:z<0?2:3;
    if(d->summon&(1<<j))return 0;
    if((d->summon|(1<<j))==15){
        for(int i=0;i<SPIRES;i++)if(!arena_loaded(g,spire[i][0],spire[i][2])){
            last_message(g,"Move closer to the fountain");return 1;
        }
    }
    d->summon|=1<<j;g->auto_save=1;
    if(!g->creative)take(selected(g),1);
    play_sfx(FX_POP);
    if(d->summon==15)dragon_start(g,1);
    else last_message(g,"Place one crystal on each side");
    return 1;
}
static void hurt_dragon(Game *g,int power){
    Dragon *d=&g->extra.dragon;
    if(!d->hp||power<=0)return;
    d->hit=5;g->auto_save=1;play_sfx(FX_HURT);
    if(power>=d->hp){
        d->hp=0;d->beam=0;
        phase(d,D_DYING,160);
        for(int i=0;i<MAX_FLYING;i++){
            Flying *f=&g->flying[i];if(f->state==FL_MAGIC||f->state==FL_CLOUD)f->life=0;
        }
        last_message(g,"The dragon is falling");return;
    }
    d->hp-=power;
}
static int strike_part(Game *g,Vec point,int power,int ranged){
    Dragon *d=&g->extra.dragon;
    if(!d->hp||!end_arena(g))return 0;
    point=offset_point(g,point,1);
    for(int i=0;i<SPIRES;i++){
        if(!(d->crystals&(1<<i)))continue;
        Vec p=crystal_pos(i);
        if(!close_to(point,p,ONE))continue;
        d->crystals&=~(1<<i);g->auto_save=1;
        if(d->beam==i+1){d->beam=0;hurt_dragon(g,10);}
        burst(g,end_local(g,p),4);play_sfx(FX_STONE);
        last_message(g,d->crystals?"End crystal shattered":"All crystals destroyed");
        return 1;
    }
    int head=close_to(point,dragon_head(d),ONE+ONE/4);
    if(!head){
        int dx=point.x-d->pos.x,dz=point.z-d->pos.z;
        int side=times(dx,cosq(d->yaw))-times(dz,sinq(d->yaw));
        int depth=times(dx,sinq(d->yaw))+times(dz,cosq(d->yaw));
        int h=abs(point.y-d->pos.y);
        int wing=abs(side)<UNIT(5)&&abs(depth)<UNIT(2)&&h<ONE;
        int body=abs(side)<ONE+HALF&&depth> -UNIT(5)&&depth<UNIT(3)&&h<ONE+HALF;
        if(!body&&!wing)return 0;
    }
    if(ranged&&d->phase==D_PERCH){last_message(g,"Perched! Strike the head up close");return 1;}
    if(d->hit)return 1;
    if(!ranged)power=gear_damage(g,limit(item[selected(g)->kind].damage,1,24));
    hurt_dragon(g,head?power:power/4+1);return 1;
}
int end_strike(Game *g,Vec point,int power,int ranged){return strike_part(g,point,power,ranged);}
int end_melee(Game *g){
    if(!g->extra.dragon.hp||!end_arena(g))return 0;
    Player *p=&g->player;
    Fx h=cosq(p->pitch);
    Vec at=p->at,step={times(h,sinq(p->yaw))>>2,sinq(p->pitch)>>2,times(h,cosq(p->yaw))>>2};
    for(int i=0;i<16;i++){
        at.x+=step.x;at.y+=step.y;at.z+=step.z;
        if(solid(block(g->world,at.x>>16,at.y>>16,at.z>>16)))break;
        if(strike_part(g,at,1,0)){g->swing=5;return 1;}
    }
    return 0;
}
static void link_crystal(Dragon *d){
    int best=INT_MAX;
    d->beam=0;
    for(int i=0;i<SPIRES;i++){
        if(!(d->crystals&(1<<i)))continue;
        Vec c=crystal_pos(i);
        int x=(d->pos.x-c.x)>>10,y=(d->pos.y-c.y)>>10,z=(d->pos.z-c.z)>>10;
        int n=x*x+y*y+z*z;
        if(n<best){best=n;d->beam=1+i;}
    }
}
static void approach(Dragon *d,Vec dest,Fx speed,int turn){
    int x=dest.x-d->pos.x,y=dest.y-d->pos.y,z=dest.z-d->pos.z;
    int step=maxabs(maxabs(x,z),y);
    if(step>speed){
        int f=ratio(speed,step);
        x=times(x,f);y=times(y,f);z=times(z,f);
    }
    if(turn&&(abs(x)+abs(z)>4096)){
        int a=((bearing(x,z)-d->yaw+2048)&4095)-2048;
        d->yaw=(d->yaw+limit(a,-turn,turn))&4095;
    }
    d->pos.x+=x;d->pos.y+=y;d->pos.z+=z;
}
/* Hold a real orbit around the fountain, strafe, dive, descend and perch.
 * Re-aim a dive once, before it starts. The player can dodge the pass. */
void end_tick(Game *g){
    Dragon *d=&g->extra.dragon;
    if(!d->phase||d->phase==D_CLEAR||!end_arena(g))return;
    /* A short view range can evict one of the four fountain columns.
     * Wait for all four before committing the portal, egg and XP. */
    if(d->phase==D_DYING&&d->time<=1&&
       (!arena_loaded(g,94,94)||!arena_loaded(g,98,94)||
        !arena_loaded(g,94,98)||!arena_loaded(g,98,98)))return;
    /* Keep the final tick pending only if the egg pad is occupied by
     * valuables or not even one exit can open. Clearing it is recoverable
     * after a save, without re-granting XP or overwriting a container. */
    if(d->phase==D_DYING&&d->time<=1){
        Vec p=end_local(g,center());
        if(!d->cycles&&keeps_items(block(g->world,p.x>>16,76,p.z>>16))){
            if(!(g->ticks&31))last_message(g,"Clear the top of the fountain");
            return;
        }
        if(!fountain(g,1)){
            if(!(g->ticks&31))last_message(g,"Move storage off the fountain");
            return;
        }
    }
    Vec aim=offset_point(g,g->player.at,1),c=center(),to=c;
    if(d->time)d->time--;
    if(d->hit)d->hit--;
    if(d->blink)d->blink--;
    d->clock++;
    if(d->phase==D_DYING){
        to.y+=UNIT(4)+(160-d->time)*3584;
        approach(d,to,45056,20);d->yaw=(d->yaw+34)&4095;
        if(!(d->time&7)){
            unsigned r=random_u(g)&4095;
            Vec at={d->pos.x+sinq(r)*2,d->pos.y,d->pos.z+cosq(r)*2};
            fly_item(g,end_local(g,at),(Vec){0,14500,0},FL_SPARK,0,0,0);
        }
        if(!d->time){
            phase(d,D_CLEAR,0);attain(g,VICTORY);
            Vec local=end_local(g,c);
            if(!d->cycles)place(g->world,local.x>>16,76,local.z>>16,DRAGON_EGG);
            for(int i=0;i<10;i++){
                Vec p={c.x+4*sinq(i*410),UNIT(74),c.z+4*cosq(i*410)};
                summon_xp(g,end_local(g,p),d->cycles?50:1200);
            }
            g->auto_save=1;play_sfx(FX_CRAFT);last_message(g,"Return through the fountain");
        }
        return;
    }
    if(!d->crystals)d->beam=0;
    else if(!d->beam||!(d->clock&7))link_crystal(d);
    if(d->beam&&d->hp<200&&!(d->clock%10))d->hp++;
    switch(d->phase){
    case D_ORBIT:{
        int a=(d->clock*13+1080)&4095;
        to.x+=sinq(a)*19;to.z+=cosq(a)*19;to.y+=UNIT(8)+sinq(a*2)*3;
        approach(d,to,32000,60);
        if(!d->time)phase(d,D_STRAFE,74);
        break;
    }
    case D_STRAFE:{
        to.x=aim.x-UNIT(10);to.z=aim.z+UNIT(8);
        to.y=limit(aim.y+UNIT(6),UNIT(77),UNIT(99));
        approach(d,to,31900,0);
        d->yaw=bearing(aim.x-d->pos.x,aim.z-d->pos.z);
        if(!g->creative&&(d->time==42||d->time==13))
            lob(g,end_local(g,dragon_head(d)),g->player.at,FL_MAGIC,5,MAX_MOBS+1);
        if(!d->time){
            d->target=aim;d->target.y=limit(aim.y,UNIT(73),UNIT(101));phase(d,D_DIVE,48);
        }
        break;
    }
    case D_DIVE:
        approach(d,d->target,48000,100);
        if(d->time<=10||close_to(d->pos,d->target,ONE)){
            phase(d,D_LAND,94);
        }
        break;
    case D_LAND:
        to.y+=UNIT(4);
        approach(d,to,49000,41);
        if(!d->time||close_to(d->pos,to,ONE/3)){
            d->pos=to;phase(d,D_PERCH,136);
            d->yaw=bearing(aim.x-to.x,aim.z-to.z);
        }
        break;
    case D_PERCH:
        d->pos.y=UNIT(75)+HALF+(sinq(d->clock*47)>>2);
        if(d->time>78){
            int a=((bearing(aim.x-d->pos.x,aim.z-d->pos.z)-d->yaw+2048)&4095)-2048;
            d->yaw=(d->yaw+limit(a,-46,46))&4095;
        }
        if(!g->creative&&d->time==72){
            Vec p=dragon_head(d);
            p.x+=sinq(d->yaw)*2;p.z+=cosq(d->yaw)*2;p.y=UNIT(73);
            fly_item(g,end_local(g,p),(Vec){0},FL_CLOUD,0,5,MAX_MOBS+1);
        }
        if(!d->time)phase(d,D_ASCEND,42);
        break;
    case D_ASCEND:
        to.y=UNIT(83);to.x+=sinq(d->yaw)*9;to.z+=cosq(d->yaw)*9;
        approach(d,to,26500,32);
        if(!d->time)phase(d,D_ORBIT,166);
        break;
    }
    if(d->phase==D_DIVE&&!d->blink&&
       (close_to(aim,dragon_head(d),UNIT(2))||close_to(aim,d->pos,UNIT(2)))){
        defend(g,end_local(g,d->pos),9);d->blink=20;g->player.vel=UNIT(4);
    }
}
