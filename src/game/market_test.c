/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A real payment goes through the same path as Enter, including capacity,
 * price modifiers, enchantments and both stacks of the transaction. */
#include "hud.h"
#include <stdio.h>
#include <string.h>
#define CHECK(v) do{if(!(v)){fprintf(stderr,"Trade test %d failed %s\n",__LINE__,#v);return -1;}}while(0)
static int pay_once(Game *g,int slot,const Offer *o){
    memset(g->bag,0,sizeof g->bag);
    CHECK(valid_stack(o->cost)&&valid_stack(o->bonus)&&valid_stack(o->out));
    if(plain_kind(o->out.kind)!=o->out.kind)CHECK(rune(o->out));
    CHECK(o->stock);
    CHECK(gain(g,o->cost.kind,o->cost.n));
    if(o->bonus.kind){
        CHECK(!market_use(g,slot)&&possessions(g,o->cost.kind)==o->cost.n);
        CHECK(gain(g,o->bonus.kind,o->bonus.n));
    }
    CHECK(market_use(g,slot)&&!memcmp(g->bag,&o->out,sizeof(Stack)));
    for(int j=1;j<BAG;j++)CHECK(!g->bag[j].kind);
    return 0;
}
static int sell_out(Game *g,int slot){
    Offer o;
    int n=0;
    while(market_offer(g,slot,&o)&&o.stock){
        CHECK(!pay_once(g,slot,&o));
        CHECK(++n<=32);
    }
    CHECK(n&&!market_use(g,slot));
    return 0;
}
int market_test(Game *g){
    CHECK(!new_run(g,MAP_SEEDED,0,360054));
    Level *w=g->world;
    memset(g->mobs,0,sizeof g->mobs);memset(g->villagers,0,sizeof g->villagers);
    g->mobs[0]=(Mob){.at=g->player.at,.hp=20,.type=VILLAGER};
    g->menu=TRADE;g->vendor=0;
    const Kind work[]={COMPOST,SMITH,LECTERN,BLAST,SMOKER,CARTOGRAPHY_TABLE,BREWER,
        BARREL,FLETCHING_TABLE,CAULDRON,STONECUTTER,LOOM,GRIND};
    const int xp[]={0,10,70,150,250};
    int checked=0,two=0,ench=0;
    Offer o;
    CHECK(!market_job(STONE)&&market_job(BARREL+1)==JOB_FISHERMAN+1);
    for(int j=0;j<JOB_WANDERER;j++){
        CHECK(market_job(work[j])==j+1);
        market_forget(w,0);
        g->villagers[0]=(Citizen){.owner=1,.profession=j};
        CHECK(market_count(g)>0);
        Merchant *m=market_find(w,0);CHECK(m&&m->job==j);
        int prev=0;
        for(int rank=0;rank<5;rank++){
            m->xp=xp[rank];
            int n=market_count(g);CHECK(n>=prev&&n<=OFFER_SLOTS&&!market_offer(g,n,&o));
            for(int i=prev;i<n;i++){
                CHECK(market_offer(g,i,&o)&&o.code==checked&&o.tier==rank);
                uint32_t seed=g->rng;Offer again;
                CHECK(market_offer(g,i,&again)&&!memcmp(&o,&again,sizeof o)&&seed==g->rng);
                if(o.out.kind==BOOK_MAGIC)CHECK(magic(o.out)!=EN_SOUL_SPEED);
                two+=!!o.bonus.kind;ench+=!!rune(o.out);
                if(o.cost.kind==QUILL){
                    memset(g->bag,0,sizeof g->bag);
                    g->bag[0]=(Stack){.kind=QUILL,.n=1,.style=1};
                    CHECK(!market_use(g,i)&&g->bag[0].style);
                }
                CHECK(!pay_once(g,i,&o));
                CHECK(market_offer(g,i,&again)&&again.stock+1==o.stock);
                CHECK(valid_market(m,VILLAGER));
                checked++;
            }
            prev=n;
        }
        market_switch(g,0,(j+1)%JOB_WANDERER);CHECK(m->job==j);
    }
    CHECK(checked==297&&two>4&&ench>15);
    market_forget(w,0);g->villagers[0].profession=FARMER;
    CHECK(market_count(g)==5);Merchant *m=market_find(w,0);
    CHECK(m&&m->xp==0);
    g->clock=7000;g->ticks=32000;
    CHECK(!sell_out(g,0)&&m->xp==32&&market_count(g)==8);
    CHECK(market_offer(g,4,&o)&&o.stock==16);
    market_tick(g,0,0);CHECK(m->used[0]==16);
    market_tick(g,0,1);CHECK(m->stocks==1&&m->used[0]==0&&m->demand[0]==16);
    CHECK(market_offer(g,0,&o)&&o.cost.n>20);
    CHECK(!sell_out(g,0));g->ticks+=2399;market_tick(g,0,1);
    CHECK(m->used[0]==16);g->ticks++;market_tick(g,0,1);
    CHECK(m->stocks==2&&!m->used[0]);
    CHECK(!sell_out(g,0));g->ticks+=2400;market_tick(g,0,1);
    CHECK(m->stocks==2&&m->used[0]==16);
    g->clock=5500;market_tick(g,0,1);CHECK(m->stocks==1&&!m->used[0]);
    CHECK(market_count(g)==10);browse_page(g,1);CHECK(g->first==5);
    paint_menu(g);CHECK(widgets[0].act==ACT_OFFER&&widgets[0].value==5);
    browse_page(g,-1);CHECK(!g->first);
    int player_xp=g->player.xp;
    market_forget(w,0);g->mobs[0].type=BEAST_WANDERING_TRADER;
    CHECK(market_count(g)==9);m=market_find(w,0);
    int visited[49]={0},seen=0;
    for(int j=1;j<=1024&&seen<49;j++){
        m->seed=j;m->dirty=0;memset(m->used,0,sizeof m->used);
        int sold[49]={0};
        for(int i=0;i<9;i++){
            CHECK(market_offer(g,i,&o));
            int k=o.code-297;
            CHECK(k>=0&&k<49&&!sold[k]);sold[k]=1;
            if(!visited[k]){
                CHECK(!pay_once(g,i,&o));
                visited[k]=1;seen++;
            }
        }
        CHECK(valid_market(m,BEAST_WANDERING_TRADER));
    }
    CHECK(seen==49&&player_xp==g->player.xp);
    printf("PASS 13 jobs, 5 ranks, %d resident offers, %d enchanted, %d double costs, %d wandering offers, demand and two restocks\n",checked,ench,two,seen);
    return 0;
}
