/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Projectiles and experience orbs. All simulation distances, including
 * substeps through a thin target, are 16.16 blocks at 20 ticks/second. */
#include "play.h"
#include <stdlib.h>
#include <string.h>
enum { LOYAL=24, CHANNEL=32, RECALL=128 };
static inline int larger(int a,int b){return a>b?a:b;}
static int separation(Vec a,Vec b){
    return larger(abs(a.x-b.x),larger(abs(a.y-b.y),abs(a.z-b.z)));
}
static int inside(Level *w,Vec p){return within(w,p.x>>16,p.y>>16,p.z>>16);}
static int space(Level *w,Vec p){
    return inside(w,p)&&!solid(block(w,p.x>>16,p.y>>16,p.z>>16));
}
int fly_item(Game *g,Vec at,Vec velocity,int type,Kind k,int power,int owner){
    if(!inside(g->world,at))return 0;
    for(int j=0;j<MAX_FLYING;j++){
        Flying *f=&g->flying[j];
        if(f->life)continue;
        *f=(Flying){.at=at,.vel=velocity,.life=type==FL_XP?1800:type==FL_SPARK?12:type==FL_TOSS&&rocket(k)?24+10*(k-ROCKET_FIRST):125,
                    .kind=k,.owner=owner,.value=power,.state=type};
        return j+1;
    }
    return 0;
}
void summon_xp(Game *g,Vec at,int amount){
    if(amount<=0||g->creative)return;
    for(int i=0;i<MAX_FLYING;i++){
        Flying *f=g->flying+i;
        if(f->life&&f->state==FL_XP&&separation(f->at,at)<ONE&&f->kind+amount<65536){
            f->kind+=amount;f->life=1800;return;
        }
    }
    if(!fly_item(g,at,(Vec){0,4800,0},FL_XP,(Kind)amount,0,0))xp_gain(g,amount);
}
static void orb(Game *g,Flying *f){
    Vec p=g->player.at;p.y-=ONE;
    Fx d=separation(f->at,p);
    if(d<ONE*3/4){
        xp_gain(g,f->kind);play_sfx(FX_POP);f->life=0;return;
    }
    if(d<UNIT(6)){
        f->at.x+=(p.x-f->at.x)>>3;
        f->at.z+=(p.z-f->at.z)>>3;
        f->at.y+=(p.y-f->at.y)>>3;
    }else{
        f->vel.y=limit(f->vel.y-1350,-16000,12000);
        Vec next=f->at;next.y+=f->vel.y;
        if(space(g->world,next))f->at=next;else f->vel.y=0;
    }
    f->life--;
}
int lob(Game *g,Vec a,Vec target,int type,int power,int owner){
    Fx d=separation(a,target);
    int ticks=limit((d+HALF)>>16,1,40);
    Vec v={(target.x-a.x)/ticks,(target.y-a.y)/ticks,(target.z-a.z)/ticks};
    if(type==FL_ARROW)v.y+=1250*(ticks-1);
    return fly_item(g,a,v,type,type==FL_ARROW?MCL_ARROW:0,power,owner);
}
static int launch(Game *g,int type,Kind k,Fx speed,int power){
    int yaw=g->player.yaw,pitch=g->player.pitch;
    Fx h=times(speed,cosq(pitch));
    Vec at=g->player.at,v={times(h,sinq(yaw)),times(speed,sinq(pitch)),times(h,cosq(yaw))};
    at.y-=3800;
    int n=fly_item(g,at,v,type,k,power,0);
    if(n){play_sfx(FX_POP);g->swing=5;g->auto_save=1;}
    return n;
}
static Stack *first_arrow(Game *g){
    if(ammo(g->extra.pack.offhand.kind))return &g->extra.pack.offhand;
    for(int i=0;i<BAG;i++)if(ammo(g->bag[i].kind))return g->bag+i;
    return NULL;
}
enum { BURN_SHOT=1, NO_PICKUP=8, THROUGH=16, THROUGH_MASK=112, PUSH=128 };
static int loose(Game *g,Stack bow,Stack s,int speed,int power,int copy){
    int id=launch(g,FL_ARROW,s.kind,speed,power);
    if(!id)return 0;
    Flying *f=g->flying+id-1;
    f->pad=(s.style<<1)|(bonus(bow,EN_FLAME)?BURN_SHOT:0)|
        (copy?NO_PICKUP:0)|(bonus(bow,EN_PIERCING)*THROUGH)|(bonus(bow,EN_PUNCH)?PUSH:0);
    if(bonus(bow,EN_MULTISHOT)){
        for(int a=-1;a<=1;a+=2){
            Vec v=f->vel;Fx x=times(v.x,cosq(a*114))+times(v.z,sinq(a*114));
            v.z=times(v.z,cosq(a*114))-times(v.x,sinq(a*114));v.x=x;
            int n=fly_item(g,f->at,v,FL_ARROW,s.kind,power,0);
            if(n)g->flying[n-1].pad=f->pad|NO_PICKUP;
        }
    }
    return 1;
}
int ranged_use(Game *g){
    Stack *s=selected(g);
    Kind k=base_kind(s->kind);
    if(throwable(k)){
        if(rocket(k)&&g->gliding){
            static const uint8_t duration[]={44,90,120};
            g->trail.boost=duration[k-ROCKET_FIRST];
            g->swing=5;g->auto_save=1;play_sfx(FX_SWIM);
        }else{
            if(k==WIND_CHARGE&&g->trail.delay)return 1;
            int id;
            if(rocket(k)){
                Vec p=g->player.at;p.y-=HALF;
                p.x+=sinq(g->player.yaw);p.z+=cosq(g->player.yaw);
                if(!space(g->world,p))return 1;
                id=fly_item(g,p,(Vec){0,23000,0},FL_TOSS,k,0,0);
                if(id){play_sfx(FX_POP);g->swing=5;g->auto_save=1;}
            }else id=launch(g,FL_TOSS,k,k==EXP_BOTTLE?45875:98304,0);
            if(!id)return 1;
            if(k==WIND_CHARGE)g->trail.delay=10;
        }
        if(!g->creative)take(s,1);
        return 1;
    }
    if(k==PEARL){
        if(launch(g,FL_PEARL,k,96000,0)&&!g->creative)take(s,1);
        return 1;
    }
    if(k==CROSS_LOADED){
        if(loose(g,*s,from_coating(s->style),196608,10,g->creative)){
            s->kind=rune(*s)?item[CROSSBOW].enchanted:CROSSBOW;s->style=0;
            wear_slot(g,s,bonus(*s,EN_MULTISHOT)?3:1);
        }
        return 1;
    }
    if(k!=BOW&&k!=CROSSBOW&&k!=TRIDENT)return 0;
    if(k!=TRIDENT&&!g->creative&&!first_arrow(g)){last_message(g,"No arrows");return 1;}
    if(!g->extra.bow_ticks){g->extra.bow_ticks=1;g->charge_slot=s->kind;}
    return 1;
}
void release_charge(Game *g){
    int t=g->extra.bow_ticks;g->extra.bow_ticks=0;
    Stack *s=selected(g);
    if(g->menu!=PLAY||t<3||g->charge_slot!=s->kind||net_online())return;
    Kind k=base_kind(s->kind);
    int duration=charge_duration(*s);
    if(k==TRIDENT){
        if(t<duration)return;
        for(int i=0;i<MAX_FLYING;i++)if(g->flying[i].life&&g->flying[i].state==FL_TRIDENT)return;
        int riptide=bonus(*s,EN_RIPTIDE);
        if(riptide){
            Vec p=g->player.at;
            if(!(g->underwater==1||water(block(g->world,p.x>>16,(p.y-EYE+HALF)>>16,p.z>>16))||
                 (wet_sky(g,p)==SKY_RAIN))){last_message(g,"Riptide needs water or rain");return;}
            Vitals *v=&g->vitals;
            int speed=UNIT(10+6*riptide);
            v->jet_yaw=g->player.yaw;v->jet=7;
            v->impulse=times(speed,cosq(g->player.pitch));
            v->vertical=limit(times(speed,sinq(g->player.pitch))+UNIT(3),-UNIT(18),UNIT(20));
            g->player.vel=v->vertical;g->player.ground=0;g->player.fall=0;
            wear_tool(g);play_sfx(FX_SWIM);return;
        }
        int n=launch(g,FL_TRIDENT,k,162000,9);
        if(n){
            g->flying[n-1].pad=bonus(*s,EN_IMPALING)|(bonus(*s,EN_LOYALTY)<<3)|
                (bonus(*s,EN_CHANNELING)?CHANNEL:0);
            wear_tool(g);
            if(!g->creative){g->thrown=*s;*s=(Stack){0};}
        }
        return;
    }
    Stack *src=first_arrow(g);
    if(!src&&!g->creative)return;
    Stack arrow=src?*src:(Stack){.kind=MCL_ARROW,.n=1};
    if(k==CROSSBOW){
        if(t<duration){last_message(g,"Hold longer to load");return;}
        if(!g->creative)take(src,1);
        s->kind=rune(*s)?item[CROSS_LOADED].enchanted:CROSS_LOADED;
        s->style=coating(arrow);
        play_sfx(FX_CLICK);g->auto_save=1;last_message(g,"Crossbow loaded");return;
    }
    if(k!=BOW)return;
    t=limit(t,0,duration);
    int q=t*t+t*40,damage=1+(q*8)/1200+bonus(*s,EN_POWER)*2;
    int copy=g->creative||(arrow.kind==MCL_ARROW&&bonus(*s,EN_INFINITY));
    if(!loose(g,*s,arrow,q*160,damage,copy))return;
    if(!copy)take(src,1);
    wear_tool(g);
}
void burst(Game *g,Vec at,int r){blast_except(g,at,r,NULL);}
void blast_except(Game *g,Vec at,int r,Mob *source){
    if(net_online()||r<1||r>7)return;
    Level *w=g->world;
    int a=at.x>>16,b=at.y>>16,c=at.z>>16;
    int wet=water(block(w,a,b,c));
    if(!wet)for(int x=-r;x<=r;x++)for(int y=-r;y<=r;y++)for(int z=-r;z<=r;z++){
        int d=x*x+y*y+z*z;
        if(d>r*r)continue;
        Kind k=block(w,x+a,y+b,z+c);
        if(!k||item[k].hardness<0||item[k].hardness>=700||liquid(k)||inventory_node(k)||k==DRAGON_EGG||k==BEACON)continue;
        if(d>r*r/2&&(dice((uint32_t)x+z*2077u+y*31u+g->ticks)&3)==1)continue;
        if(place(w,a+x,b+y,c+z,AIR)&&item[k].drop&&!(random_u(g)&7))
            spawn_drop(g,(Vec){UNIT(x+a)+HALF,UNIT(y+b)+HALF,UNIT(z+c)+HALF},(Stack){item[k].drop,1,.wear=0});
    }
    int d=separation(g->player.at,at)>>16;
    if(d<r*2)guard_hit(g,at,(2*r-d)*3,ATTACK_BURST,NULL);
    for(int i=0;i<MAX_MOBS;i++){
        Mob *m=g->mobs+i;if(!m->type)continue;
        int n=separation(m->at,at)>>16;
        if(m!=source&&n<r*2)harm_mob(g,m,(2*r-n)*3);
    }
    for(int i=0;i<9;i++){
        Vec v={sinq(i*455)>>3,(int)(random_u(g)&16383),cosq(i*455)>>3};
        fly_item(g,at,v,FL_SPARK,0,0,0);
    }
    g->auto_save=1;play_sfx(FX_STONE);
}
void return_gear(Game *g,Flying *f,int caught){
    /* Older saves left the item in the hand during its flight. Only
     * materialize gear that was actually removed from the inventory. */
    Stack s=g->thrown;
    if(s.kind){
        if(caught&&g->player.hp&&!selected(g)->kind)*selected(g)=s;
        else if(!caught||!g->player.hp||!add_stack(g->bag,BAG,s))
            spawn_drop(g,caught?g->player.at:f->at,s);
        if(caught)play_sfx(FX_POP);
        g->thrown=(Stack){0};g->auto_save=1;
    }
    f->life=0;
}
static void recall(Game *g,Flying *f){
    Vec a=g->player.at;a.y-=ONE/3;
    int far=separation(a,f->at);
    int speed=28000+((f->pad&LOYAL)>>3)*9000;
    if(far<=speed||f->life<=1||!g->player.hp){return_gear(g,f,g->player.hp>0);return;}
    int step=ratio(speed,far);
    f->vel=(Vec){times(a.x-f->at.x,step),times(a.y-f->at.y,step),times(a.z-f->at.z,step)};
    f->at.x+=f->vel.x;f->at.y+=f->vel.y;f->at.z+=f->vel.z;
}
static int strike(Game *g,Flying *f,Vec p){
    if(f->owner&&f->owner<=MAX_MOBS+2){
        Vec a=g->player.at;
        if(abs(a.x-p.x)>RADIUS||abs(a.z-p.z)>RADIUS||p.y<a.y-EYE||p.y>a.y-EYE+BODY){
            if(f->state==FL_SKULL){
                for(int i=0;i<MAX_MOBS;i++){
                    Mob *m=g->mobs+i;if(!m->type||i+1==f->owner||(traits[m->type]&UNDEAD))continue;
                    BodyBox box=mob_box(g,i,m->at);
                    if(p.x<box.lo.x-ONE/8||p.x>box.hi.x+ONE/8||p.z<box.lo.z-ONE/8||
                       p.z>box.hi.z+ONE/8||p.y<box.lo.y||p.y>box.hi.y)continue;
                    Vec spot=m->at;
                    harm_mob(g,m,8);
                    if(m->type)apply_status(g,m,EF_WITHERING,2,200);
                    else{
                        int x=spot.x>>16,y=spot.y>>16,z=spot.z>>16;
                        if(!block(g->world,x,y,z)&&solid(block(g->world,x,y-1,z)))
                            place(g->world,x,y,z,WITHER_ROSE);
                        else spawn_drop(g,spot,(Stack){.kind=WITHER_ROSE,.n=1});
                    }
                    return 1;
                }
                return 0;
            }
            if(f->owner!=MAX_MOBS+2){
                /* A stray skeleton arrow can collect a disc when a
                 * Creeper steps between the archer and the player. */
                if(f->state!=FL_ARROW||f->owner>MAX_MOBS)return 0;
                int type=g->mobs[f->owner-1].type;
                if(type!=SKELETON&&type!=BEAST_STRAY)return 0;
                for(int j=0;j<MAX_MOBS;j++){
                    Mob *m=g->mobs+j;if(m->type!=CREEPER)continue;
                    int width=mob_width(CREEPER)+2048;
                    if(abs(m->at.x-p.x)>width||abs(m->at.z-p.z)>width||
                       p.y<m->at.y-2048||p.y>m->at.y+mob_height(CREEPER)+2048)continue;
                    Vec at=m->at;harm_mob(g,m,f->value);
                    if(!g->creative&&!m->type)spawn_drop(g,at,(Stack){.kind=rare_record(g),.n=1});
                    return 1;
                }
                return 0;
            }
        }else{
        Vec from=p;from.x-=f->vel.x;from.z-=f->vel.z;
        Mob *from_mob=f->owner<=MAX_MOBS?g->mobs+f->owner-1:NULL;
        if(f->state!=FL_POTION&&(f->state!=FL_FIRE||(!g->extra.pack.fire&&!benefit(g,EF_FIRE_RESISTANCE)))){
            int before=g->player.hp;
            guard_hit(g,from,f->value,f->state==FL_FIRE?ATTACK_FIRE:ATTACK_RANGED,from_mob);
            if(f->state==FL_SKULL&&g->player.hp&&before>g->player.hp)apply_status(g,NULL,EF_WITHERING,2,200);
            if(f->state==FL_LIFT&&g->player.hp&&before>g->player.hp){
                g->extra.pack.lift_tag=0x5e;g->extra.pack.lift_ticks=200;
                g->player.fall=0;g->gliding=0;
                last_message(g,"Levitation");
            }else if(g->player.hp&&before>g->player.hp&&from_mob){
                if(from_mob->type==BEAST_STRAY)apply_status(g,NULL,EF_SLOWNESS,1,180);

                if(from_mob->type==BEAST_ILLUSIONER)g->vitals.nausea=120;
            }
        }
        return 1;
    }
    }
    if(f->state!=FL_TOSS&&f->state!=FL_POTION&&g->region==END&&end_strike(g,p,f->value,1))return 1;
    for(int j=0;j<MAX_MOBS;j++){
        Mob *m=g->mobs+j;if(!m->type)continue;
        BodyBox box=mob_box(g,j,m->at);
        if(p.x<box.lo.x-2048||p.x>box.hi.x+2048||p.z<box.lo.z-2048||
            p.z>box.hi.z+2048||p.y<box.lo.y-2048||p.y>box.hi.y+2048)continue;
        if(f->state==FL_POTION)return 1;
        if(f->state==FL_TOSS){
            if(f->kind==SNOWBALL&&m->type==BLAZE)harm_mob(g,m,3);
            else if(f->kind==HEN_EGG||f->kind==SNOWBALL)knockback(g,m,1,bearing(f->vel.x,f->vel.z));
            return 1;
        }
        if(f->owner==128+j)continue;
        if(m->type==BEAST_SHULKER&&!(m->state&PURSUE)&&(f->state==FL_ARROW||f->state==FL_TRIDENT))return 1;
        if(m->type==BEAST_WITHER&&(m->state&(W_SHELL|W_SPAWN))&&f->state==FL_ARROW)return 1;
        if(m->type==ENDERMAN&&blink_mob(g,m)){g->temper[j]=300;return 1;}
        int n=f->value;
        if(f->state==FL_ARROW){
            if(f->pad&BURN_SHOT)g->condition[j].burning=100;
            if(f->pad&PUSH)knockback(g,m,2,bearing(f->vel.x,f->vel.z));
            if(tipped(f->kind))bottle_effect(g,m,(Stack){.kind=f->kind,.n=1,.style=(f->pad>>1)&3},256);
        }else if(f->state==FL_TRIDENT){
            if(water(block(g->world,p.x>>16,p.y>>16,p.z>>16)))n+=5*(f->pad&7)/2;
            if((f->pad&CHANNEL)&&wet_sky(g,p)==SKY_RAIN){
                n+=5;g->flash=5;g->condition[j].burning=100;play_sfx(FX_STONE);
            }
        }
        harm_mob(g,m,n);
        if(f->state==FL_ARROW&&(f->pad&THROUGH_MASK)){
            f->pad-=THROUGH;f->owner=128+j;return 0;
        }
        return 1;
    }
    return 0;
}
static void hatch(Game *g,Vec p){
    if(random_u(g)&7)return;
    int n=(random_u(g)&31)?1:4;
    static const int8_t cells[][2]={{0,0},{1,0},{0,1},{-1,0},{0,-1},{1,1},{1,-1},{-1,-1},{-1,1}};
    for(int j=0;j<9&&n;j++){
        Vec q=p;q.x+=ONE*cells[j][0];q.z+=ONE*cells[j][1];
        Vec head=q;head.y+=mob_height(HEN)-1;
        if(!space(g->world,q)||!space(g->world,head))continue;
        int id=summon(g,HEN,q,random_u(g)&4095);
        if(!id)continue;
        g->animal[id-1]=(Animal){.flags=PERSIST,.growing=24000};n--;
    }
}
static void splash_item(Game *g,Flying *f){
    Vec p=f->at;
    Kind k=f->kind;
    if(k==HEN_EGG)hatch(g,p);
    if(k==WIND_CHARGE)gust(g,p);
    if(k==EXP_BOTTLE){int xp=3+random_u(g)%5;summon_xp(g,p,xp+random_u(g)%5);}
    if(rocket(k)||k==WIND_CHARGE){
        int count=rocket(k)?14:6;
        for(int j=0;j<count;j++){
            int a=j*1573;Vec v={sinq(a)>>3,(sinq(3*a)>>3)+4700,cosq(a)>>3};
            if(!fly_item(g,p,v,FL_SPARK,k,0,0))break;
        }
    }
    g->auto_save=1;play_sfx(FX_POP);
}
static void impact(Game *g,Flying *f,int hit){
    Vec p=f->at;
    if(f->state==FL_SKULL){
        Mob *owner=f->owner&&f->owner<=MAX_MOBS?g->mobs+f->owner-1:NULL;
        blast_except(g,p,1+f->pad,owner&&owner->type==BEAST_WITHER?owner:NULL);
    }else if(f->state==FL_TRIDENT){
        if(g->thrown.kind&&(f->pad&LOYAL)){
            f->pad|=RECALL;f->life=700;return;
        }
        return_gear(g,f,0);return;
    }else if(f->state==FL_TOSS){
        splash_item(g,f);
    }else if(f->state==FL_PEARL){
        p.y+=EYE;
        for(int i=0;i<3;i++){
            if(!collision(g->world,p)){
                g->player.at=p;g->player.vel=g->player.fall=0;
                g->extra.riding=0;hurt(g,5);play_sfx(FX_POP);break;
            }
            p.y+=ONE;
        }
    }else if(f->state==FL_MAGIC){
        f->state=FL_CLOUD;f->life=115;f->vel=(Vec){0};return;
    }else if(f->state==FL_POTION){
        if(potion(f->kind).form==LINGER){
            f->state=FL_MIST;f->life=240;f->vel=(Vec){0};
            mist(g,f);play_sfx(FX_POP);return;
        }
        mist(g,f);play_sfx(FX_POP);
    }else if(f->state==FL_ARROW&&!hit&&(!f->owner||f->owner>=128)&&!g->creative&&!(f->pad&NO_PICKUP)){
        spawn_drop(g,p,(Stack){.kind=f->kind,.n=1,.style=(f->pad>>1)&3});
    }
    f->life=0;
}
/* A shell orb changes axis on its way toward the player's torso.
 * Ease off its previous heading; the ordinary substeps still test every
 * block and cannot pass through a ceiling or wall. */
static void seek_player(const Game *g,Flying *f){
    Vec p=g->player.at;
    Fx x=p.x-f->at.x,y=p.y-3*ONE/4-f->at.y,z=p.z-f->at.z;
    int longest=larger(larger(abs(x),abs(z)),abs(y));
    Vec step={0};
    if(longest<UNIT(2)){
        step.x=limit(x/4,-12400,12400);
        step.y=limit(y/4,-12400,12400);
        step.z=limit(z/4,-12400,12400);
    }else if(abs(y)==longest)step.y=y<0?-13200:13200;
    else if(abs(x)==longest)step.x=x<0?-13200:13200;
    else step.z=z<0?-13200:13200;
    f->vel.x+=(step.x-f->vel.x)/3;
    f->vel.y+=(step.y-f->vel.y)/3;
    f->vel.z+=(step.z-f->vel.z)/3;
}
void flights(Game *g){
    Level *w=g->world;
    for(int i=0;i<MAX_FLYING;i++){
        Flying *f=g->flying+i;
        if(!f->life||f->state==FL_EYE)continue;
        if(f->state==FL_XP){orb(g,f);continue;}
        if(f->state==FL_LIFT)seek_player(g,f);
        if(f->state==FL_TRIDENT&&f->pad&RECALL){recall(g,f);if(f->life)f->life--;continue;}
        if((f->state==FL_TRIDENT||(f->state==FL_TOSS&&rocket(f->kind)))&&f->life==1){impact(g,f,0);continue;}
        if(!--f->life)continue;
        if(f->state==FL_MIST){if(!(f->life%20))mist(g,f);continue;}
        if(f->state==FL_CLOUD){
            if(separation(f->at,g->player.at)<UNIT(3)&&!(f->life%10))hurt(g,4);
            continue;
        }
        if(f->state==FL_SPARK){
            f->at.x+=f->vel.x;f->at.y+=f->vel.y;f->at.z+=f->vel.z;
            f->vel.y-=1420;continue;
        }
        /* No point travels more than a quarter block between tests. */
        int steps=1+(larger(abs(f->vel.y),larger(abs(f->vel.x),abs(f->vel.z)))>>14);
        Vec step={f->vel.x/steps,f->vel.y/steps,f->vel.z/steps};
        for(int n=0;n<steps;n++){
            Vec p={f->at.x+step.x,f->at.y+step.y,f->at.z+step.z};
            if(!inside(w,p)){
                if(f->state==FL_TRIDENT)impact(g,f,0);
                else f->life=0;
                break;
            }
            if(!space(w,p)){
                if(f->state==FL_ARROW&&block(w,p.x>>16,p.y>>16,p.z>>16)==3218){
                    int pos=address(w,p.x>>16,p.y>>16,p.z>>16);
                    Device *d=device_at(w,pos);
                    if(d){d->wait=20;place(w,p.x>>16,p.y>>16,p.z>>16,3219);}
                }
                impact(g,f,0);break;
            }
            f->at=p;
            if(f->state!=FL_PEARL&&strike(g,f,p)){impact(g,f,1);break;}
        }
        if(!f->life||f->state==FL_CLOUD||f->state==FL_MIST)continue;
        if(f->state==FL_TOSS&&f->kind!=WIND_CHARGE&&!rocket(f->kind))
            f->vel.y-=f->kind==EXP_BOTTLE?4587:1966;
        if(f->state==FL_POTION)f->vel.y-=3277;
        if(f->state==FL_ARROW||f->state==FL_TRIDENT||f->state==FL_PEARL)
            f->vel.y-=f->state==FL_PEARL?1966:2500;
        if(water(block(w,f->at.x>>16,f->at.y>>16,f->at.z>>16))){
            f->vel.x=times(f->vel.x,43254);f->vel.y=times(f->vel.y,43254);f->vel.z=times(f->vel.z,43254);
        }
    }
}
