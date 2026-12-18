/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Equipment and character rules derived from the supplied mcl_armor,
 * mcl_tools and mcl_experience modules. No FP state or Lua runtime. */
#include "play.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int experience(int v){
    if(v<1)return 0;
    if(v<=16)return v*v+6*v;
    if(v<=31)return (5*v*v-81*v+720)>>1;
    if(v>22000)return INT_MAX;
    return (int)(((int64_t)9*v*v-325*v+4440)>>1);
}
int xp_level(int xp){
    static int last_level,lo,hi;
    if(xp<lo||xp>=hi){
        int low=0,high=16;
        while(high<16384&&experience(high)<=xp){low=high;high*=2;}
        while(high-low>1){
            int mid=(low+high)>>1;
            if(experience(mid)>xp)high=mid;else low=mid;
        }
        last_level=low;lo=experience(low);hi=experience(high);
    }
    return last_level;
}
int xp_spend(Game *g,int cost){
    if(g->creative||cost<=0)return 1;
    int v=xp_level(g->player.xp);
    if(v<cost)return 0;
    int rem=g->player.xp-experience(v),base=experience(v-cost);
    g->player.xp=base+(int)(((int64_t)rem*(experience(v-cost+1)-base))/(experience(v+1)-experience(v)));
    g->auto_save=1;return 1;
}
void xp_gain(Game *g,int xp){
    for(int i=0;i<6&&xp>0;i++){
        Stack *s=i<4?g->armor+i:i==4?selected(g):&g->extra.pack.offhand;
        if(!bonus(*s,EN_MENDING)||!used(*s))continue;
        int repair=bound(used(*s),0,xp*2);
        s->wear-=repair;xp-=(repair+1)>>1;
    }
    g->player.xp=bound(g->player.xp+xp,0,1000000000);
    g->auto_save=1;
}
void hand_swap(Game *g){
    if(net_online())return;
    change_hand(g);g->left_swing=0;
    Stack tmp=*selected(g);*selected(g)=g->extra.pack.offhand;g->extra.pack.offhand=tmp;
    g->casting=g->using_item=0;
    g->attack=0;g->auto_save=1;
    if(selected(g)->kind)last_message(g,item[selected(g)->kind].title);
}
/* Armor uses a fixed point intermediate. Toughness reduces the penalty
 * from heavy hits. Damage to each equipped piece depends on the raw hit. */
int armor_damage(Game *g,int amount,int cause,Mob *from){
    if(amount<=0)return 0;
    amount=limit(amount,1,1000);
    int armor=0,tough=0,prot=0,thorns=0,thorn_count=0;
    Stack *spikes[4];
    for(int i=0;i<4;i++){
        Stack *a=g->armor+i;
        if(!a->kind)continue;
        int n=bonus(*a,EN_THORNS);
        if(n&&from&&from->type){
            spikes[thorn_count++]=a;
            if(thorns<4&&(int)(random_u(g)%100)<15*n)thorns+=1+(random_u(g)&3);
        }
        prot+=bonus(*a,EN_PROTECTION);
        if(cause==ATTACK_BURST)prot+=2*bonus(*a,EN_BLAST_PROTECTION);
        if(cause==ATTACK_RANGED)prot+=2*bonus(*a,EN_PROJECTILE_PROTECTION);
        if(cause==ATTACK_FIRE)prot+=2*bonus(*a,EN_FIRE_PROTECTION);
        if(cause==ATTACK_FALL)prot+=3*bonus(*a,EN_FEATHER_FALLING);
        if(cause==ATTACK_FALL||!item[a->kind].armor)continue;
        armor+=item[a->kind].armor;tough+=item[a->kind].toughness;
        wear_slot(g,a,bound(amount/4,1,80));
    }
    if(thorns){
        wear_slot(g,spikes[random_u(g)%thorn_count],2);
        harm_mob(g,from,limit(thorns,1,4));
    }
    int points=limit(armor*256-(amount*1024)/(8+tough),armor*256/5,20*256);
    int dealt=(amount*(25*256-points)*(25-bound(prot,0,20))+80000)/160000;
    return limit(dealt,1,1000);
}
int effective_armor(Game *g,int amount){return armor_damage(g,amount,ATTACK_HIT,NULL);}
int guard_hit(Game *g,Vec from,int amount,int cause,Mob *attacker){
    Player *p=&g->player;
    if(g->creative||p->hp<1)return 0;
    Stack *s=shield_item(selected(g)->kind)?selected(g):&g->extra.pack.offhand;
    if(g->blocking&&shield_item(s->kind)&&
       times(from.x-p->at.x,sinq(p->yaw))+times(from.z-p->at.z,cosq(p->yaw))>=0){
        if(amount>=3&&wear_slot(g,s,amount+1)){
            if(g->blocking==GUARD_USE)g->using_item=0;
            g->blocking=0;
        }
        play_sfx(FX_WOOD);g->shield_hit=4;return 1;
    }
    take_hit(g,amount,cause,attacker);return 0;
}
int defend(Game *g,Vec from,int amount){return guard_hit(g,from,amount,ATTACK_HIT,NULL);}
/* Recovery and wear are committed only after the target accepts the hit.
 * Merely testing against its damage window must not consume a weapon. */
int strike_power(const Game *g,int amount){
    const Stack *s=g->bag+g->player.slot;
    const Item *m=&item[s->kind];
    int full=g->recovery_span,ready=limit(full-g->attack_wait,0,full);
    int charged=charged_attack(g);
    if(m->dig==DIG_SWORD||base_kind(s->kind)==MACE||base_kind(s->kind)==TRIDENT)
        amount+=bonus(*s,EN_SHARPNESS);
    amount+=3*benefit(g,EF_STRENGTH)-4*benefit(g,EF_WEAKNESS);
    if(amount<1)amount=1;
    if(charged&&base_kind(s->kind)==MACE&&g->player.fall>ONE+HALF){
        amount+=limit((g->player.fall>>14)+((g->player.fall>>17)*bonus(*s,EN_DENSITY)),0,65);
        amount+=amount*15*bonus(*s,EN_BREACH)/100;
    }else if(charged&&g->player.vel< -ONE&&!g->player.ground&&!g->underwater&&
        !g->run&&!g->player.fly&&!g->extra.riding&&!g->gliding)amount+=amount/2;
    /* 20% + 80% * attack strength squared. A weak early swing
     * no longer has the same force as a nearly recovered one. */
    if(full&&ready<full){
        int span=full*full;
        amount=limit((amount*(span+4*ready*ready)+2*span)/(5*span),1,1000);
    }
    return amount;
}
void finish_strike(Game *g){
    exert(g,COST_STRIKE);
    Stack *s=selected(g);
    const Item *m=&item[s->kind];
    if(charged_attack(g)&&base_kind(s->kind)==MACE&&g->player.fall>ONE+HALF){
        g->player.fall=0;
        g->player.vel=UNIT(limit(2+8*bonus(*s,EN_WIND_BURST),2,24));g->player.ground=0;
    }
    g->attack_wait=limit(m->interval,5,40);
    if(g->extra.pack.haste)g->attack_wait=(g->attack_wait*100+50)/(100+10*haste_level(g));
    g->recovery_span=g->attack_wait;
    if((m->flags&TOOL)&&!m->slot&&m->damage>1)
        wear_slot(g,s,m->dig&&m->dig!=DIG_SWORD?2:1);
}
int gear_damage(Game *g,int amount){
    int power=strike_power(g,amount);
    finish_strike(g);
    return power;
}
static int change_tool(Game *g,Aim a,Kind k){
    if(!a.valid||!place(g->world,a.x,a.y,a.z,k))return 0;
    g->swing=6;wear_tool(g);play_sfx(FX_GRASS);g->auto_save=1;return 1;
}
static int fishing_wait(Game *g,int ticks){
    /* Rain shortens both the first bite and later waits. Check the
     * bobber's water block so even a roof directly above it counts. */
    Vec p=g->cast_at;p.y-=HALF;
    if(g->world->land&&g->world->land->natural>=LAND_CLIMATE&&
       wet_sky(g,p)==SKY_RAIN)return (ticks*3+2)>>2;
    return ticks;
}
/* Trace a single continuous parabolic cast. The probe is done only
 * on use. Keep the landing position in world coordinates and the
 * launch relative to it, so frontier shifts move the whole arc. */
static int cast_rod(Game *g){
    const Player *p=&g->player;
    Fx forward=cosq(p->pitch);
    Vec dir={times(sinq(p->yaw),forward),sinq(p->pitch),times(cosq(p->yaw),forward)};
    Vec start=p->at;start.y-=ONE/8;
    for(Fx t=ONE/16;t<=UNIT(32);t+=ONE/16){
        Vec pos={start.x+times(dir.x,t),start.y+times(dir.y,t)-times(times(t,t),CAST_FALL),
                 start.z+times(dir.z,t)};
        int x=pos.x>>16,y=pos.y>>16,z=pos.z>>16;
        if(!within(g->world,x,y,z))break;
        Kind k=block(g->world,x,y,z);
        if(solid(k)||magma(k))break;
        if(!water(k))continue;
        pos.y=UNIT(y+1);
        g->cast_at=pos;
        g->cast_back=(Vec){start.x-pos.x,start.y-pos.y,start.z-pos.z};
        g->cast_time=t;g->cast_age=0;
        return 1;
    }
    return 0;
}
static int over_line_limit(Game *g){
    /* Q8 differences keep a 32-block squared radius in one register.
     * Check the axes first, including teleports and world changes. */
    int dx=(g->cast_at.x-g->player.at.x)>>8,dy=(g->cast_at.y-g->player.at.y)>>8;
    int dz=(g->cast_at.z-g->player.at.z)>>8;
    return abs(dx)>8192||abs(dy)>8192||abs(dz)>8192||dx*dx+dy*dy+dz*dz>8192*8192;
}
static int rod(Game *g){
    if(g->casting){
        if(g->hook>0){
            Stack fish=fishing_reward(g);
            if(!add_stack(g->bag,BAG,fish))spawn_drop(g,g->player.at,fish);
            last_message(g,item[fish.kind].title);
            g->reel_kind=fish.kind;g->reel_left=REEL_TIME;g->reel_at=g->cast_at;
            xp_gain(g,1+random_u(g)%6);wear_tool(g);
        }else last_message(g,"Reeled in");
        g->casting=g->hook=0;g->swing=6;
        return 1;
    }
    if(!cast_rod(g)){last_message(g,"Cast into water");return 1;}
    g->swing=6;g->casting=1;g->hook_cd=60+random_u(g)%220;g->hook=0;
    g->hook_cd=fishing_wait(g,limit(g->hook_cd-25*bonus(*selected(g),EN_LURE),25,300));
    last_message(g,"Watch for a bite");return 1;
}
static int uncover(Game *g,Aim a){
    if(!a.valid||!((a.kind>=SUSP_SAND&&a.kind<=SUSP_SAND+3)||
       (a.kind>=SUSP_GRAVEL&&a.kind<=SUSP_GRAVEL+3)))return 0;
    Kind base=a.kind>=SUSP_SAND?SUSP_SAND:SUSP_GRAVEL;
    if(a.kind-base<3){
        place(g->world,a.x,a.y,a.z,a.kind+1);g->swing=5;play_sfx(FX_GRASS);
    }else{
        static const Kind prizes[]={EMERALD,GOLD_NUGGET,COAL,BRICK_ITEM,GRAIN,DIAMOND,IRON,QUARTZ};
        if(change_tool(g,a,base==SUSP_SAND?SAND:GRAVEL)){
            unsigned roll=random_u(g);
            Kind k=(roll&3)?clay_piece(1+(roll>>2)%SHERDS):prizes[(roll>>2)&7];
            if(!(roll&31))k=FIRST_DISC+((roll&32)?2:4);
            award(g,k,1,g->player.at);
        }
    }
    return 1;
}
/* Non-node tools get first refusal. Returning zero preserves placement
 * and the ordinary right click action on a targeted container. */
int gear_use(Game *g,Aim a,int sneak){
    Stack *s=selected(g);
    Kind k=base_kind(s->kind);
    if(shield_item(k)){
        g->blocking=GUARD_USE;return 1;
    }
    if(instrument(k)||k==EMPTY_MAP||k==FILLED_MAP)return navigation_use(g,a);
    if(k==ZOOM_GLASS){g->telescope=1;return 1;}
    if(k==ROD)return rod(g);
    if(k==BOW||k==CROSSBOW||k==CROSS_LOADED||k==TRIDENT||k==PEARL||throwable(k))return ranged_use(g);
    if(k==BRUSH)return uncover(g,a);
    if(k==INSPECTOR&&a.valid){last_message(g,item[a.kind].id);return 1;}
    if(use_elixir(g,k))return 1;
    if(!a.valid)return 0;
    if(k==MCL_SHEARS&&a.kind==PUMPKIN&&change_tool(g,a,CARVED)){
        award(g,PUMPKIN_SEED,4,g->player.at);return 1;
    }
    if(!(item[k].flags&TOOL))return 0;
    if(item[k].dig==DIG_AXE&&item[a.kind].strip)return change_tool(g,a,item[a.kind].strip);
    if(item[k].dig==DIG_SHOVEL&&(a.kind==GRASS||a.kind==SOIL||a.kind==SPRUCES)&&
        !block(g->world,a.x,a.y+1,a.z))return change_tool(g,a,PATH_BLOCK);
    return 0;
}
void gear_release(Game *g){
    cancel_meal(g);
    if(g->extra.bow_ticks)release_charge(g);
    if(g->blocking==GUARD_USE)g->action_cd=0;
    g->telescope=g->blocking=0;
    g->use_ticks=0;
}
void gear_tick(Game *g,const unsigned char *keys){
    Traveler *p=&g->extra.pack;
    if(g->reel_left){
        if(g->player.hp<=0||abs(g->player.at.x-g->reel_at.x)>UNIT(34)||
           abs(g->player.at.z-g->reel_at.z)>UNIT(34))g->reel_left=0;
        else --g->reel_left;
    }
    extra_tick(g);
    if(p->fire)p->fire--;
    if(p->regen&&!(--p->regen%25)&&g->player.hp>0&&g->player.hp<20)g->player.hp++;
    if(g->extra.strength)g->extra.strength--;
    if(g->extra.speed)g->extra.speed--;
    if(g->attack_wait)g->attack_wait--;
    for(int i=0;i<MAX_MOBS;i++){
        if(g->impacts[i].wait)g->impacts[i].wait--;
        if(g->impacts[i].flash)g->impacts[i].flash--;
        if(g->impacts[i].defend)g->impacts[i].defend--;
        if(g->impacts[i].rest)g->impacts[i].rest--;
        if(g->impacts[i].step)push_tick(g,i);
    }
    for(int i=0;i<MAX_FALLEN;i++){
        Fallen *f=g->fallen+i;
        if(f->body.type&&++f->age>=FALL_TIME)f->body.type=0;
    }
    if(g->shield_hit)g->shield_hit--;
    if(g->menu!=PLAY||!g->using_item){g->blocking=g->telescope=0;g->use_ticks=0;}
    else{
        g->use_ticks++;
        if(g->extra.bow_ticks){
            if(selected(g)->kind!=g->charge_slot)g->extra.bow_ticks=0;
            else if(g->extra.bow_ticks<60)g->extra.bow_ticks++;
        }
    }
    if(g->blocking==GUARD_CROUCH)g->blocking=0;
    if(!g->blocking&&g->menu==PLAY&&!g->meal.left&&shield_item(p->offhand.kind)&&
       (keys[KEY_LEFTSHIFT]||keys[KEY_RIGHTSHIFT]))g->blocking=GUARD_CROUCH;
    if(g->casting){
        if(base_kind(selected(g)->kind)!=ROD||over_line_limit(g)||!water(block(g->world,g->cast_at.x>>16,
           (g->cast_at.y>>16)-1,g->cast_at.z>>16)))g->casting=g->hook=0;
        else if(g->cast_age<g->cast_time&&!g->hook){
            g->cast_age+=ONE;
            if(g->cast_age>=g->cast_time)play_sfx(FX_SWIM);
        }else if(g->hook){if(!--g->hook)g->hook_cd=fishing_wait(g,80+random_u(g)%150);}
        else{
            if(g->cast_age<g->cast_time+UNIT(8))g->cast_age+=ONE;
            if(--g->hook_cd<=0){g->hook=27;play_sfx(FX_SWIM);last_message(g,"Bite! Reel in");}
        }
    }
    if(g->gliding&&!(g->ticks%20))wear_slot(g,g->armor+1,1);
}
