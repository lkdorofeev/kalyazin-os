/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Survival interactions derived from the supplied mcl_copper, mcl_beehives,
 * mcl_campfires, mcl_cake, mcl_candles, mcl_cauldrons and mcl_beds modules.
 * Passive blocks never enter the 20 Hz device list. Copper weathering and
 * nectar share the sparse crop timer wheel and its SD column records. */
#include "play.h"
#include "patina.inc"
#include <stdio.h>
#include <string.h>
int external_signal(Kind k){return signals[k];}
Kind bulb_state(Kind k,int power){
    unsigned v=copper[k],on=((v>>3)-BULBS)&2;
    /* Power is a latch clock. Cutting it must not toggle the bulb. */
    return ages[BULBS+(on^(power<<1))+power][v&7];
}
static int hive(Kind k){return k>=NEST&&k<HIVE+6;}
static int honied(Kind k){return k==NEST+5||k==HIVE+5;}
static void action(Game *g,int effect){
    g->swing=6;g->auto_save=1;play_sfx(effect);
}
static void spend(Game *g){
    if(!g->creative)take(selected(g),1);
}
static void exchange(Game *g,Kind k){
    if(!g->creative){
        if(selected(g)->n==1)*selected(g)=(Stack){.kind=k,.n=1};
        else{spend(g);award(g,k,1,g->player.at);}
    }
    action(g,FX_SWIM);
}
int sponge_absorb(Game *g,int x,int y,int z,Kind replaced){
    Level *w=g->world;
    int normal=water(replaced)&&!river(replaced),streams=river(replaced),touch=normal+streams;
    for(int j=y-1;j<=y+1&&!touch;j++)for(int h=z-1;h<=z+1;h++)for(int i=x-1;i<=x+1;i++)
        touch+=water(block(w,i,j,h));
    if(!touch)return 0;
    for(int j=y-3;j<=y+3;j++)for(int h=z-3;h<=z+3;h++)for(int i=x-3;i<=x+3;i++){
        Kind k=block(w,i,j,h);
        if(!water(k)||!place(w,i,j,h,AIR))continue;
        if(river(k))streams++;else normal++;
        break_lily(g,i,j+1,h);
    }
    if(!normal&&!streams)return 0;
    place(w,x,y,z,SPONGE+1+(streams>normal));
    g->auto_save=1;
    return 1;
}
void home_schedule(Game *g,int x,int y,int z,Kind k){
    Level *w=g->world;
    if(k==SPONGE)sponge_absorb(g,x,y,z,0);
    else if((k==SPONGE+1||k==SPONGE+2)&&g->region==NETHER)place(w,x,y,z,SPONGE);
    else if(copper[k]){
        if(variant(k)>2&&shape_of(k)->type==JO_DOOR)return;
        int p=address(w,x,y,z);
        if((copper[k]&7)<3)plan_growth(g,p,10000);else cancel_growth(w,p);
    }else if(k>=HIVE&&hive(k)&&!honied(k))plan_growth(g,address(w,x,y,z),1500);
}
static int finish(Game *g,int x,int y,int z,int stage){
    Level *w=g->world;Kind k=block(w,x,y,z);
    if(!copper[k]||(unsigned)stage>7)return 0;
    int door=shape_of(k)->type==JO_DOOR;
    if(door&&variant(k)>2){y--;k=block(w,x,y,z);}
    Kind next=ages[copper[k]>>3][stage];
    if(!next||next==k)return 0;
    Kind top=AIR;
    if(door){
        const Family *f=shape_of(k);
        unsigned v=variant(k);
        if(f->type!=JO_DOOR||!v||v>2||block(w,x,y+1,z)!=f->part[v+2])return 0;
        top=shape_of(next)->part[v+2];
    }
    unsigned turn=heading(w,address(w,x,y,z));
    if(!place(w,x,y,z,next))return 0;
    if(turn)aim_shape(w,x,y,z,turn);
    if(door){
        if(!place(w,x,y+1,z,top)){
            place(w,x,y,z,k);if(turn)aim_shape(w,x,y,z,turn);
            return 0;
        }
        if(turn)aim_shape(w,x,y+1,z,turn);
    }
    home_schedule(g,x,y,z,next);g->auto_save=1;return 1;
}
int bee_flower(Kind k){return k<ITEMS&&blooms[k];}
static int has_flower(Level *w,int x,int y,int z){
    for(int j=y-5;j<=y+5;j++)for(int b=z-5;b<=z+5;b++)for(int a=x-5;a<=x+5;a++)
        if(blooms[block(w,a,j,b)])return 1;
    return 0;
}
int home_event(Game *g,int x,int y,int z,Kind k){
    Level *w=g->world;
    if(hive(k)){
        if(honied(k))return 1;
        /* Player hives on older farms keep the original background
         * cycle while no active colony is delivering to this cell. */
        if(k>=HIVE&&!g->night&&!g->region&&!precipitation_at(g,(Vec){UNIT(x),UNIT(y),UNIT(z)})&&has_flower(w,x,y,z)&&!active_colony(g,x,y,z)){
            int full=HIVE+5;
            Kind n=k+1+(k+1<full&&random_u(g)%100==0);
            if(place(w,x,y,z,n)){k=n;g->auto_save=1;}
        }
    }else if(copper[k]){
        if((copper[k]&7)<3&&random_u(g)%3==0&&finish(g,x,y,z,(copper[k]&7)+1))return 1;
    }else return 0;
    home_schedule(g,x,y,z,k);return 1;
}
static int harvest_hive(Game *g,Aim a,Kind tool){
    Level *w=g->world;
    if(!honied(a.kind)||!(tool==MCL_SHEARS||tool==BOTTLE))return 0;
    if(!place(w,a.x,a.y,a.z,a.kind-5))return 1;
    home_schedule(g,a.x,a.y,a.z,a.kind-5);
    if(tool==MCL_SHEARS){
        wear_tool(g);award(g,COMB,3,g->player.at);action(g,FX_GRASS);
    }else exchange(g,HONEY);
    for(int i=1;i<=5;i++){
        Kind b=block(w,a.x,a.y-i,a.z);if(b==CAMP+1||b==SOUL_CAMP+1)return 1;
    }
    if(!g->creative){
        if(g->card.difficulty!=PEACEFUL&&!disturb_bees(g,(Vec){UNIT(a.x)+HALF,UNIT(a.y),UNIT(a.z)+HALF})&&a.kind>=HIVE)
            take_hit(g,10,ATTACK_HIT,NULL);
        last_message(g,"A lit campfire calms the hive");
    }
    return 1;
}
/* One ordinary Store persists four independent 30-second timers. No
 * timer bits are written to food stacks, which stay portable on break. */
static int on_fire(Game *g,Aim a,Kind k){
    if(!prepare_item(SMOKER,k))return 0;
    Level *w=g->world;
    int p=address(w,a.x,a.y,a.z),slot=store_at(w,p,1);
    if(slot<0){last_message(g,"No cooking space left");return 1;}
    Store *c=w->stores+slot;
    for(int i=0;i<4;i++)if(!c->cells[i].kind){
        c->cells[i]=(Stack){.kind=k,.n=1};spend(g);mark_column(w,p);action(g,FX_WOOD);
        last_message(g,"Cooking over the fire");return 1;
    }
    last_message(g,"Four items already cooking");return 1;
}
void cook_fire(Game *g,Store *c){
    if(g->ticks%6)return;
    int x,y,z,active=0,p=c->pos-1;
    if(!located(g->world,p,&x,&y,&z))return;
    unsigned t[4]={c->heat&255,c->heat>>8,c->progress,c->recipe};
    for(int i=0;i<4;i++){
        Stack *s=c->cells+i;
        if(!s->kind){t[i]=0;continue;}
        if(++t[i]<100){active++;continue;}
        Kind cooked=prepare_item(SMOKER,s->kind);
        Vec at={UNIT(x)+HALF,UNIT(y+1),UNIT(z)+HALF};
        if(cooked)*s=(Stack){.kind=cooked,.n=1};
        spawn_drop(g,at,*s);*s=(Stack){0};t[i]=0;
        g->auto_save=1;
    }
    mark_column(g->world,p);
    if(!active){*c=(Store){0};return;}
    c->heat=t[0]|(t[1]<<8);c->progress=t[2];c->recipe=t[3];
}
static int fill(Game *g,Aim a,Kind k){
    static const Kind buckets[4]={WATER_BUCKET,LAVA_BUCKET,POWDER_BUCKET,RIVER_BUCKET};
    int d=a.kind-CAULDRON,level=(d+3)>>2,fluid=d?(d-1)&3:0;
    Kind out=0;
    if(k==BUCKET){
        if(level==3){out=buckets[fluid];level=0;}
    }else if(k==BOTTLE){
        if(level&&(fluid==0||fluid==3)){out=fluid?RIVER_FLASK:WATER_BOTTLE;level--;}
    }else if(k==WATER_BOTTLE||k==RIVER_FLASK){
        int type=k==RIVER_FLASK?3:0;
        if(level<3&&(!level||fluid==type)){out=BOTTLE;level++;fluid=type;}
    }else{
        int i=0;while(i<4&&buckets[i]!=k)i++;
        if(i==4)return 0;
        if(level<3&&(!level||i==fluid)){fluid=i;out=BUCKET;level=3;}
    }
    if(!out){last_message(g,"Check liquid type and level");return 1;}
    Kind next=CAULDRON+(level?1+(level-1)*4+fluid:0);
    if(place(g->world,a.x,a.y,a.z,next))exchange(g,out);
    return 1;
}
static int cake(Game *g,Aim a,Kind k){
    Level *w=g->world;Player *p=&g->player;
    if(k==CANDLE&&a.kind==CAKE){
        if(place(w,a.x,a.y,a.z,CANDLE_CAKE)){spend(g);action(g,FX_CLICK);}
        return 1;
    }
    if(p->hunger>=20){last_message(g,"Already full");return 1;}
    int decorated=a.kind==CANDLE_CAKE||a.kind==CANDLE_CAKE+1;
    int n=decorated||a.kind==CAKE?7:a.kind-CAKE;
    if(place(w,a.x,a.y,a.z,n==1?AIR:CAKE+n-1)){
        p->hunger=bound(p->hunger+2,0,20);
        int sat=bound(p->saturation*10+g->extra.pack.sat10+4,0,p->hunger*10);
        p->saturation=sat/10;g->extra.pack.sat10=sat%10;
        if(decorated&&!g->creative)award(g,CANDLE,1,p->at);
        action(g,FX_EAT);
    }
    return 1;
}
static int bind_anchor(Game *g,Aim a,Kind k){
    Level *w=g->world;
    if(k==LAMP&&a.kind<ANCHOR+4){
        if(place(w,a.x,a.y,a.z,a.kind+1)){
            spend(g);action(g,FX_POP);char msg[36];
            snprintf(msg,sizeof msg,"Respawn Anchor   %d / 4",a.kind+1-ANCHOR);last_message(g,msg);
        }
    }else if(a.kind==ANCHOR)last_message(g,"Charge with glowstone");
    else if(g->region!=NETHER)last_message(g,"Anchors work in the Nether");
    else{
        int x=w->land?g->extra.ox+a.x:a.x,z=w->land?g->extra.oz+a.z:a.z;
        w->personal.anchor=(Waypoint){x,z,a.y,NETHER,1};
        action(g,FX_CLICK);last_message(g,"Nether respawn point set");
    }
    return 1;
}
int anchor_return(Game *g,Vec *at){
    Level *w=g->world;Waypoint *a=&w->personal.anchor;
    if(!a->active||g->region!=NETHER)return 0;
    /* Streamed anchors use absolute X/Z, just like lodestones. Bring
     * the destination and all eight possible landings into memory before
     * inspecting the charge. A rejected landing must not move the player. */
    int ox=g->extra.ox,oz=g->extra.oz,ax=a->x,az=a->z,moved=0;
    Vec previous=g->player.at;
    if(w->land){
        int x=((ax+8)&~15)-8*LAND_WIDTH,z=((az+8)&~15)-8*LAND_WIDTH;
        moved=x!=ox||z!=oz;
        if(moved&&frontier_center(g,x,z))return 0;
        ax-=g->extra.ox;az-=g->extra.oz;
    }
    Kind b=block(w,ax,a->y,az);
    if(b>ANCHOR&&b<=ANCHOR+4){
        static const int8_t step[9][2]={{0,-1},{1,0},{0,1},{-1,0},{1,-1},{1,1},{-1,1},{-1,-1},{0,0}};
        for(int j=0;j<3;j++)for(int i=0;i<9;i++){
            int x=ax+step[i][0],z=az+step[i][1],y=a->y+(j==0?0:j==1?1:-1);
            if(!within(w,x,y+1,z)||y<1||!solid(block(w,x,y-1,z)))continue;
            if(block(w,x,y,z)!=AIR||block(w,x,y+1,z)!=AIR)continue;
            Vec v={UNIT(x)+HALF,UNIT(y)+EYE,UNIT(z)+HALF};
            if(collision(w,v)||!place(w,ax,a->y,az,b-1))continue;
            *at=v;action(g,FX_POP);return 1;
        }
    }
    if(moved){
        if(frontier_center(g,ox,oz))return 0;
        g->player.at=previous;
    }
    *a=(Waypoint){0};last_message(g,"Anchor empty, missing or blocked");return 0;
}
int home_use(Game *g,Aim a,int sneak){
    Level *w=g->world;
    Kind k=selected(g)->kind,tool=base_kind(k),b=a.kind;
    if(!a.valid||!b||b!=block(w,a.x,a.y,a.z))return 0;
    int dig=(item[tool].flags&TOOL)?item[tool].dig:0;
    if(copper[b]&&(tool==COMB||dig==DIG_AXE)){
        int stage=copper[b]&7,wax=tool==COMB;
        if(wax?stage<4:stage!=0){
            if(finish(g,a.x,a.y,a.z,wax?stage+4:stage>=4?stage-4:stage-1)){
                if(wax)spend(g);else wear_tool(g);
                action(g,FX_GRASS);
            }
            return 1;
        }
    }
    if(b>=CAULDRON&&b<=CAULDRON+12&&fill(g,a,k))return 1;
    if(hive(b)&&harvest_hive(g,a,tool))return 1;
    if(!sneak&&b>=ANCHOR&&b<=ANCHOR+4)return bind_anchor(g,a,k);
    int flame=tool==FIRESTART||tool==FIREBALL;
    int lit=b==CAMP+1||b==SOUL_CAMP+1;
    int candle=b>=CANDLE&&b<=CANDLE+3,glowing=b>=CANDLE_ON&&b<=CANDLE_ON+3;
    if(flame&&(candle||b==CANDLE_CAKE||b==CAMP||b==SOUL_CAMP)){
        if(place(w,a.x,a.y,a.z,b+(candle?CANDLE_ON-CANDLE:1))){
            if(tool==FIRESTART)wear_tool(g);else spend(g);
            action(g,FX_CLICK);
        }
        return 1;
    }
    if(!sneak&&k==CANDLE&&(candle||glowing)&&b!=CANDLE+3&&b!=CANDLE_ON+3){
        if(place(w,a.x,a.y,a.z,b+1)){spend(g);action(g,FX_CLICK);}
        return 1;
    }
    if((lit&&dig==DIG_SHOVEL)||(!sneak&&!k&&(glowing||b==CANDLE_CAKE+1))){
        if(place(w,a.x,a.y,a.z,b-(glowing?CANDLE_ON-CANDLE:1))){
            if(lit)wear_tool(g);
            action(g,FX_SWIM);
        }
        return 1;
    }
    if(!sneak&&lit&&on_fire(g,a,k))return 1;
    if(!sneak&&((b>=CAKE&&b<=CAKE+6)||b==CANDLE_CAKE||b==CANDLE_CAKE+1))return cake(g,a,k);
    return 0;
}
