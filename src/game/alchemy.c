/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* 20 Hz brewing. Slots 0..2 are bottles, 3 is the ingredient and 4 is
 * blaze powder. A stand is just a Store, so it survives leaving a column. */
#include "play.h"
#include <stdlib.h>
#include <string.h>
static int lookup(unsigned kind,Kind agent){
    int lo=0,hi=BREW_COUNT;
    unsigned want=(kind<<16)|agent;
    while(lo<hi){
        int i=(lo+hi)>>1;
        const Brew *b=transformations+i;
        unsigned key=((unsigned)b->source<<16)|b->agent;
        if(key<want)lo=i+1;else hi=i;
    }
    return lo;
}
Stack mix_bottle(Stack s,Kind k){
    int ix=lookup(s.kind,k);
    if(!s.kind||!s.n||!k||ix==BREW_COUNT)return (Stack){0};
    const Brew *b=transformations+ix;
    if(b->source!=s.kind||b->agent!=k)return (Stack){0};
    if(s.kind==b->result&&s.style==b->modifier)return (Stack){0};
    s.kind=b->result;
    if(b->modifier)s.style=b->modifier;
    return s;
}
int brew_slot(Kind k,int i){
    if(i==4)return k==BLAZE_DUST;
    if(i==3){
        for(int j=0;j<BREW_COUNT;j++)if(transformations[j].agent==k)return 1;
        return 0;
    }
    Drink d=potion(k);
    return (unsigned)i<3&&d.id&&d.form!=TIPPED;
}
void brew_tick(Game *g,Store *b){
    Stack *a=b->cells;Kind k=a[3].kind;
    if(b->recipe!=k){b->recipe=k;b->progress=0;}
    if(!k||(!b->heat&&a[4].kind!=BLAZE_DUST))return;
    Stack out[3];int count=0;
    for(int i=0;i<3;i++){
        out[i]=mix_bottle(a[i],k);count+=!!out[i].kind;
    }
    if(!count){b->progress=0;return;}
    if(!b->heat){
        if(!take(a+4,1))return;
        b->heat=20;
    }
    mark_column(g->world,b->pos-1);g->auto_save=1;
    if(++b->progress<200)return;
    for(int i=0;i<3;i++)if(out[i].kind)a[i]=out[i];
    take(a+3,1);b->heat--;b->progress=0;
    if(g->menu==BREW&&g->station==b->pos)play_sfx(FX_POP);
}


const char *const condition_title[EF_COUNT]={
    "", "Bad Luck","Fire Resistance","Infested","Invisibility","Jump Boost","Luck",
    "Night Vision","Oozing","Poison","Regeneration","Resistance","Slow Falling",
    "Slowness","Strength","Swiftness","Water Breathing","Weakness","Weaving",
    "Wind Charged","Wither"
};
void apply_status(Game *g,Mob *m,int type,int rank,int time){
    if(!time||!rank||!type||type>=EF_COUNT)return;
    Status *s;
    if(m){
        int i=m-g->mobs;
        if(m->type==BEAST_WITHER)return;
        if((type==EF_POISON||type==EF_REGENERATION)&&(traits[m->type]&UNDEAD))return;
        if(type==EF_POISON&&(m->type==SPIDER||m->type==BEAST_CAVE_SPIDER))return;
        s=g->condition[i].status+type;
        g->condition[i].mask|=1u<<type;
    }else s=g->extra.pack.effect+type;
    if(s->rank>rank||(s->rank==rank&&s->time>time))return;
    *s=(Status){.time=time,.rank=rank};
    g->auto_save=1;
}
Stack from_coating(int code){
    if(code>0&&code<=3*(POT_COUNT-1)){
        Kind k=liquids[1+(code-1)/3].item[TIPPED];
        if(k)return (Stack){.kind=k,.n=1,.style=(code-1)%3};
    }
    return (Stack){.kind=MCL_ARROW,.n=1};
}
static void health_change(Game *g,Mob *m,int amount){
    if(m){
        if(m->type==BEAST_WITHER&&amount>0){
            wither_set(m,limit(wither_health(m)+amount,1,WITHER_HP));return;
        }
        if(amount>0)m->hp=limit(m->hp+amount,1,creature_max_hp(g,m-g->mobs));
        else if(amount<0)harm_mob(g,m,-amount);
    }else if(g->player.hp>0){
        if(amount>0)g->player.hp=limit(g->player.hp+amount,1,20);
        else if(amount<0)magic_damage(g,-amount);
    }
}
/* Scale in 256ths. Splash distance, tipped arrows (1/8) and lingering
 * clouds (1/4) attenuate time. Instant effects are independent of time. */
void bottle_effect(Game *g,Mob *m,Stack s,int scale){
    Drink d=potion(s.kind);
    if(!d.id||s.style>EXTENDED||scale<1)return;
    int form=d.form;
    if(d.id==POT_HEALING||d.id==POT_HARMING){
        int v=d.id==POT_HEALING?4:-6;
        if(s.style==POTENT)v*=2;
        if(m&&(traits[m->type]&UNDEAD))v=-v;
        if(form==LINGER)v/=2;
        int n=(abs(v)*scale+128)>>8;
        health_change(g,m,v<0?-n:n);return;
    }
    if(d.id==POT_WATER&&m&&(m->type==BLAZE||m->type==ENDERMAN))harm_mob(g,m,1);
    if(d.id==POT_WATER&&m)g->condition[m-g->mobs].burning=0;
    if(form==LINGER)scale>>=2;
    if(form==TIPPED)scale>>=3;
    const Elixir *r=liquids+d.id;
    for(int i=0;i<2;i++){
        const Dose *v=r->effect+i;
        if(v->type)apply_status(g,m,v->type,v->level[s.style],(v->ticks[s.style]*scale+128)>>8);
    }
}
static int intensity(Vec a,Vec b,int distance){
    int x=abs(a.x-b.x)>>8,y=abs(a.y-b.y)>>8,z=abs(a.z-b.z)>>8;
    if(x>=distance||y>=distance||z>=distance)return 0;
    int n=x*x+y*y+z*z;
    if(n>=distance*distance)return 0;
    int h=0;
    for(int j=10;j>=0;j--){
        int t=h+(1<<j);if(t*t<=n)h=t;
    }
    return 256-256*h/distance;
}
void mist(Game *g,Flying *f){
    int linger=potion(f->kind).form==LINGER;
    int distance=linger?256+(f->life*2):1024;
    Stack s={.kind=f->kind,.n=1,.style=f->pad};
    for(int i=-1;i<MAX_MOBS;i++){
        Mob *m=i<0?NULL:g->mobs+i;
        if(m&&!m->type)continue;
        Vec p=m?m->at:g->player.at;
        p.y+=m?mob_height(m->type)/2:-HALF;
        int scale=intensity(p,f->at,distance);
        if(scale>0)bottle_effect(g,m,s,linger?256:scale);
    }
}
int use_elixir(Game *g,Kind k){return drink_from(g,selected(g),k);}
int drink_from(Game *g,Stack *hand,Kind k){
    Drink d=potion(k);
    Stack s=*hand;
    if(hand!=selected(g)&&k!=MILK&&(!d.id||d.form!=DRINK))return 0;
    if(k==BOTTLE){
        for(int i=0;i<MAX_FLYING;i++){
            Flying *f=g->flying+i;if(!f->life||f->state!=FL_CLOUD)continue;
            if(!intensity(f->at,g->player.at,1024))continue;
            f->life=f->life<=20?0:f->life-20;
            if(!g->creative)take(selected(g),1);
            award(g,DRAGON_BREATH,1,g->player.at);return 1;
        }
        return 0;
    }
    if(!d.id&&k!=MILK)return 0;
    if(d.form==TIPPED)return 0;
    if(d.form==DRINK){
        finish_serving(g,hand,k==MILK?BUCKET:BOTTLE);
        if(k==BAD_OMEN){
            g->trials.omen=6000;g->trials.bad=s.style?s.style:1;
            last_message(g,"Bad Omen - approach a trial spawner");
        }else if(k==MILK){
            g->trials.omen=g->trials.bad=0;
            g->vitals.absorption=g->vitals.expires=g->vitals.hunger=g->vitals.nausea=0;
            memset(g->extra.pack.effect,0,sizeof g->extra.pack.effect);
            g->extra.pack.lift_tag=g->extra.pack.lift_ticks=0;
            g->extra.pack.haste=g->extra.pack.fire=g->extra.pack.regen=g->extra.strength=g->extra.speed=0;
            last_message(g,"Effects cleared");
        }else bottle_effect(g,NULL,s,256);
        sound_event(g,FX_EAT,SUB_DRINK,NULL);
    }else{
        Player *p=&g->player;
        int pitch=p->pitch+195;Fx h=cosq(pitch)>>1;
        Vec vel={times(h,sinq(p->yaw)),sinq(pitch)>>1,times(h,cosq(p->yaw))};
        int id=fly_item(g,p->at,vel,FL_POTION,k,0,0);
        if(!id)return 1;
        g->flying[id-1].pad=s.style;
        if(!g->creative)take(selected(g),1);
        play_sfx(FX_POP);
    }
    g->auto_save=1;if(hand==selected(g))g->swing=7;return 1;
}
static void periodic(Game *g,Mob *m,Status *s,int type){
    int hp=m?m->hp:g->player.hp;
    int delay=type==EF_REGENERATION?50:type==EF_POISON?25:type==EF_WITHERING?40:0;
    if(delay){
        delay=limit(delay>>(s->rank-1),1,50);
        if(!(s->time%delay)&&(type!=EF_POISON||hp>1))health_change(g,m,type==EF_REGENERATION?1:-1);
    }
    if(s->time&&!--s->time)s->rank=0;
}
void conditions(Game *g){
    if(lift_left(&g->extra.pack)&&!--g->extra.pack.lift_ticks)g->extra.pack.lift_tag=0;
    Status *s=g->extra.pack.effect;
    if(s[0].time&&!--s[0].time)s[0]=(Status){0};
    for(int n=1;n<EF_COUNT;n++)if(s[n].time)periodic(g,NULL,s+n,n);
    for(int j=0;j<MAX_MOBS;j++){
        Condition *c=g->condition+j;Mob *m=g->mobs+j;
        if(!m->type||!(c->mask|c->burning|c->slow))continue;
        if(c->slow)c->slow--;
        if(c->burning){
            if(c->status[EF_FIRE_RESISTANCE].time||(traits[m->type]&FIREPROOF)||water(block(g->world,
               m->at.x>>16,m->at.y>>16,m->at.z>>16))||wet_sky(g,m->at)==SKY_RAIN)c->burning=0;
            else if(!(--c->burning%20))harm_mob(g,m,1);
        }
        unsigned bits=c->mask;
        while(bits&&m->type){
            int type=__builtin_ctz(bits);bits&=bits-1;
            periodic(g,m,c->status+type,type);
            if(!c->status[type].time)c->mask&=~(1u<<type);
        }
    }
}
