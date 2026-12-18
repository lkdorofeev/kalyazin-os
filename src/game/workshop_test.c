/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Round trips through the same inputs, ghost slots and atomic exchanges as
 * the live client. These worlds exist only inside --self-test profiles. */
#include "hud.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"Workshop %d (%s)\n",__LINE__,#x);return -1;}}while(0)
static void push(Game *g,int code){
    game_input(g,EV_KEY,code,1);game_input(g,EV_KEY,code,0);
}
static int at_station(Game *g,Kind k){
    if(g->menu!=PLAY)go_menu(g,PLAY);
    Level *l=g->world;
    int x=64,y=6,z=68;
    if(block(l,x,y,z)!=k)CHECK(place(l,x,y,z,k));
    g->player.at=(Vec){UNIT(x)+HALF,UNIT(y+1)+EYE+20,UNIT(z)+HALF};
    g->player.pitch=-1000;g->player.yaw=0;g->aim=ray(g);
    CHECK(g->aim.kind==k&&use_action(g,0)&&station_at(g)==k);
    paint_menu(g);CHECK(widget_count>=37);return 0;
}
static int all_spells(Game *g){
    unsigned n=0,conflicts=0;
    for(int i=1;i<EN_COUNT;i++){
        const Spell *d=spells+i;
        for(int rank=1;rank<=d->cap;rank++){
            Stack s={.kind=BOOK,.n=1};
            CHECK(add_charm(&s,i,rank)&&valid_stack(s)&&s.kind==BOOK_MAGIC);
            CHECK(bonus(s,i)==rank&&rank_of(s)==rank&&magic(s)==i);
            CHECK(!add_charm(&s,i,rank)&&!add_charm(&s,i,d->cap+1));
            for(int j=1;j<EN_COUNT;j++)if(d->conflict&effect_bit(j)){
                CHECK(!add_charm(&s,j,1));conflicts++;
            }
            n++;
        }
    }
    CHECK(n==CHARM_COUNT-1&&conflicts);
    Stack bad={.kind=BOOK_MAGIC,.n=1,.ench={255}};CHECK(!valid_stack(bad));
    Stack gear={.kind=GOLD_BOOTS,.n=1,.wear=20};
    int pair[]={EN_PROTECTION,EN_FEATHER_FALLING,EN_DEPTH_STRIDER,EN_THORNS,
        EN_SOUL_SPEED,EN_UNBREAKING,EN_MENDING,EN_CURSE_OF_BINDING,EN_CURSE_OF_VANISHING};
    for(int j=0;j<MAX_CHARMS;j++)CHECK(add_charm(&gear,pair[j],spells[pair[j]].cap));
    CHECK(valid_stack(gear)&&!add_charm(&gear,EN_FROST_WALKER,1)&&!add_charm(&gear,EN_FIRE_PROTECTION,1));
    CHECK(add_stack(g->bag,BAG,gear)&&same_item(gear,g->bag[0]));
    CHECK(activate_cell(g,CELL_BAG,0,0,0)&&same_item(g->held,gear));
    CHECK(activate_cell(g,CELL_ARMOR,3,0,0)&&same_item(g->armor[3],gear));
    CHECK(!activate_cell(g,CELL_ARMOR,3,0,1));
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674)&&same_item(g->armor[3],gear));
    g->armor[3]=(Stack){0};
    printf("PASS %d enchantments, %u levels, %u conflict checks, nine spells together through bag, armor and SD\n",EN_COUNT-1,n,conflicts);
    return 0;
}
static int table_test(Game *g){
    Level *l=g->world;
    for(int x=-2;x<=2;x++)for(int z=-2;z<=2;z++){
        if(x*x>=4||z*z>=4)CHECK(place(l,64+x,6,68+z,BOOKS));
    }
    Stack *bag=g->bag;
    bag[0]=(Stack){.kind=PICK_DIAMOND,.n=1,.wear=421};g->player.slot=0;
    CHECK(!at_station(g,ENCHANT)&&g->menu==ARCANA&&g->spell_slot==0);
    Work w;station_preview(g,&w,2);
    CHECK(w.shelves==15&&w.required==30&&w.lapis==3&&w.hint&&w.out.kind);
    CHECK(!station_apply(g,2)&&bag[0].kind==PICK_DIAMOND&&!g->player.xp);
    g->player.xp=experience(30);
    CHECK(!station_apply(g,2)&&!rune(bag[0])&&xp_level(g->player.xp)==30);
    CHECK(gain(g,LAPIS,4));
    push(g,KEY_ESC);CHECK(!at_station(g,ENCHANT));
    Work again;station_preview(g,&again,2);
    CHECK(!again.hint&&same_item(again.out,w.out));
    int initial=0;
    for(int j=0;j<2;j++)push(g,KEY_DOWN);
    CHECK((unsigned)g->selected<(unsigned)widget_count);
    initial=widgets[g->selected].value;
    CHECK(widgets[g->selected].act==ACT_WORK&&initial==2);
    push(g,KEY_ENTER);
    CHECK(rune(bag[0])&&same_item(w.out,bag[0])&&used(bag[0])==421);
    CHECK(possessions(g,LAPIS)==1&&xp_level(g->player.xp)==27);
    CHECK(!station_apply(g,2));
    for(int x=-1;x<=1;x++)for(int z=-1;z<=1;z++)if(x||z)CHECK(place(l,64+x,6,68+z,STONE));
    g->spell_slot=0;station_preview(g,&w,0);CHECK(!w.shelves&&w.hint);
    puts("PASS blocked shelves, table level 30, zero cost on failed enchant, stable offer, keyboard purchase, lapis and XP");
    return 0;
}
static int anvil_test(Game *g){
    Stack *b=g->bag;
    memset(b,0,sizeof g->bag);
    b[0]=(Stack){.kind=PICK_IRON,.n=1,.wear=189};b[1]=(Stack){.kind=IRON,.n=2};
    CHECK(add_charm(b,EN_EFFICIENCY,3));
    CHECK(!at_station(g,ANVIL));
    station_select(g,1,0);
    Work w;station_preview(g,&w,0);
    CHECK(w.n==2&&w.levels==2&&!w.hint&&w.out.wear==63&&station_apply(g,0));
    CHECK(used(*b)==63&&bonus(*b,EN_EFFICIENCY)==3&&!b[1].kind&&xp_level(g->player.xp)==25);
    b[1]=(Stack){.kind=PICK_IRON,.n=1,.wear=230};
    CHECK(add_charm(b+1,EN_EFFICIENCY,3));
    station_select(g,0,0);station_select(g,1,0);
    CHECK(station_apply(g,0)&&bonus(*b,EN_EFFICIENCY)==4&&b[0].wear==12&&!b[1].kind);
    b[1]=(Stack){.kind=BOOK,.n=1};CHECK(add_charm(b+1,EN_MENDING,1));
    station_select(g,0,0);station_select(g,1,0);
    CHECK(station_apply(g,0)&&bonus(*b,EN_MENDING)&&bonus(*b,EN_EFFICIENCY)==4);
    CHECK(!at_station(g,GRIND)&&station_apply(g,0)&&b[0].kind==PICK_IRON&&!rune(*b)&&b[0].wear==12);
    xp_gain(g,1);CHECK(b[0].wear==12);
    CHECK(gain(g,BOOK,1)&&add_charm(b+1,EN_FORTUNE,3));
    CHECK(add_charm(b,EN_SILK_TOUCH,1)&&!at_station(g,ANVIL));
    station_select(g,1,0);
    int xp=g->player.xp;
    CHECK(!station_apply(g,0)&&b[1].kind&&xp==g->player.xp&&bonus(*b,EN_SILK_TOUCH));
    puts("PASS anvil material repair, same gear +12%, merging equal ranks, book, grinding, incompatible book keeps XP");
    return 0;
}


static int smith_test(Game *g){
    Stack *b=g->bag;
    memset(b,0,sizeof g->bag);
    CHECK(!at_station(g,SMITH));
    int count=0,armor=0;
    for(int k=1;k<ITEMS;k++)if(base_kind(k)==k&&item[k].upgrade){
        int cap=item[k].uses,h=item[k].upgrade;
        CHECK(cap&&item[h].uses);
        b[0]=(Stack){.kind=k,.n=1,.wear=cap/2};
        CHECK(add_charm(b,EN_MENDING,1));
        b[1]=(Stack){.kind=UPGRADE,.n=1};
        b[2]=(Stack){.kind=NETHER_INGOT,.n=1};
        station_select(g,0,0);station_select(g,1,0);
        CHECK(!station_apply(g,0)&&b[1].kind==UPGRADE);
        station_select(g,2,0);
        CHECK(station_apply(g,0)&&base_kind(b->kind)==h&&b->wear==cap/2*item[h].uses/cap);
        CHECK(bonus(*b,EN_MENDING)&&!b[1].kind&&!b[2].kind&&valid_stack(*b));
        if(item[k].armor)armor=k;
        count++;
    }
    CHECK(count==9&&armor);
    for(int i=0;i<TEMPLATE_COUNT;i++)for(int j=0;j<MINERAL_COUNT;j++){
        b[0]=(Stack){.kind=armor,.n=1,.wear=77};
        b[1]=(Stack){.kind=templates[i],.n=1};
        b[2]=(Stack){.kind=minerals[j],.n=1};
        station_select(g,0,0);station_select(g,1,0);station_select(g,2,0);
        CHECK(station_apply(g,0)&&b->style==i*MINERAL_COUNT+j+1&&b->wear==77);
    }
    Stack last=*b;
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674)&&same_item(*b,last));
    printf("PASS %d netherite upgrades and %d armor trims, exact wear ratios, enchantments and SD persistence\n",
        count,TEMPLATE_COUNT*MINERAL_COUNT);
    return 0;
}
static int curses_test(Game *g){
    go_menu(g,BACKPACK);
    g->grid[0]=(Stack){.kind=GOLD_BOOTS,.n=1,.wear=67};
    g->grid[1]=(Stack){.kind=GOLD_BOOTS,.n=1,.wear=52};
    CHECK(add_charm(g->grid,EN_CURSE_OF_BINDING,1)&&add_charm(g->grid,EN_MENDING,1));
    CHECK(add_charm(g->grid+1,EN_CURSE_OF_VANISHING,1));
    CHECK(match_grid(g,2)==RECIPES&&valid_stack(g->result));
    CHECK(bonus(g->result,EN_CURSE_OF_BINDING)&&bonus(g->result,EN_CURSE_OF_VANISHING));
    CHECK(!bonus(g->result,EN_MENDING)&&craft(g,1));
    CHECK(bonus(g->bag[0],EN_CURSE_OF_BINDING)&&bonus(g->bag[0],EN_CURSE_OF_VANISHING));
    memset(g->bag,0,sizeof g->bag);go_menu(g,PLAY);
    puts("PASS repair combines curses and removes ordinary enchantments");
    return 0;
}
int station_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));memset(g->mobs,0,sizeof g->mobs);
    CHECK(!curses_test(g)&&!all_spells(g)&&!table_test(g)&&!anvil_test(g)&&!smith_test(g));
    return 0;
}
int brew_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));memset(g->mobs,0,sizeof g->mobs);
    for(int i=0;i<BREW_COUNT;i++){
        const Brew *r=transformations+i;
        Stack src={.kind=r->source,.n=1};
        Stack dest=mix_bottle(src,r->agent);
        CHECK(dest.kind==r->result&&dest.style==r->modifier&&valid_stack(dest));
        CHECK(brew_slot(r->agent,3)&&brew_slot(src.kind,1));
        if(r->modifier)CHECK(!mix_bottle(dest,r->agent).kind);
    }
    CHECK(gain(g,WATER_BOTTLE,3)&&gain(g,BLAZE_DUST,1)&&gain(g,NETHER_WART,1));
    CHECK(!at_station(g,BREWER)&&g->menu==BREW);
    int index=g->active_store;
    Store *b=g->world->stores+index;
    for(int i=0;i<5;i++)CHECK(activate_cell(g,CELL_BAG,i,0,1));
    for(int i=0;i<118;i++)furnaces(g);
    CHECK(b->progress==118&&b->heat==20&&!b->cells[4].kind&&b->cells[3].kind==NETHER_WART);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(b->progress==118&&b->heat==20);
    for(int i=0;i<81;i++)furnaces(g);
    CHECK(b->progress==199&&b->cells[0].kind==WATER_BOTTLE);
    furnaces(g);CHECK(!b->progress&&b->heat==19&&!b->cells[3].kind);
    for(int i=0;i<3;i++)CHECK(b->cells[i].kind==AWKWARD);
    b->cells[3]=(Stack){.kind=SUGAR,.n=1};
    for(int i=0;i<200;i++)furnaces(g);
    CHECK(b->heat==18);
    for(int i=0;i<3;i++)CHECK(b->cells[i].kind==HASTE);
    b->cells[3]=(Stack){.kind=DUST,.n=1};
    for(int i=0;i<200;i++)furnaces(g);
    CHECK(b->cells[1].style==EXTENDED&&valid_stack(b->cells[1])&&b->heat==17);
    CHECK(!at_station(g,BREWER)&&activate_cell(g,CELL_STORE,1,0,1));
    CHECK(g->bag[0].style==EXTENDED&&g->bag[0].kind==HASTE);
    printf("PASS %d native brews, 3 bottles, fuel for 20 batches, tick 118 save, tick 200 completion and extended duration\n",BREW_COUNT);
    return 0;
}


static int count_flights(Game *g,int state){
    int n=0;for(int j=0;j<MAX_FLYING;j++)if(g->flying[j].life&&g->flying[j].state==state)n++;
    return n;
}
static int recipes_with_metadata(Game *g){
    int ok=0;
    for(int index=0;index<RECIPES;index++){
        const Recipe *r=recipes+index;
        if(!tipped(r->product)&&r->product!=CAKE)continue;
        CHECK(r->width==3);g->menu=WORKBENCH;
        memset(g->bag,0,sizeof g->bag);memset(g->grid,0,sizeof g->grid);
        for(int j=0;j<9;j++){
            Kind k=r->in[j];
            CHECK(k>0&&k<ITEMS);
            Stack v={.kind=k,.n=1};
            if(potion(k).form==LINGER)v.style=EXTENDED;
            CHECK(add_stack(g->bag,BAG,v));g->grid[j]=v;
        }
        CHECK(guided_craft(g,index)&&possessions(g,r->product)==r->n);
        if(r->product==CAKE)CHECK(possessions(g,BUCKET)==3);
        else CHECK(g->bag[0].style==EXTENDED);
        memset(g->bag,0,sizeof g->bag);
        CHECK(match_grid(g,3)==index&&craft(g,1)==1&&g->bag[0].kind==r->product);
        if(r->product==CAKE){
            for(int j=0;j<3;j++)CHECK(g->grid[j].kind==BUCKET);
        }else{CHECK(g->bag[0].style==EXTENDED&&g->bag[0].n==8);ok++;}
    }
    CHECK(ok>18);
    printf("PASS %d tipped recipes in grid and guide preserve metadata. Cake returns three buckets\n",ok);
    return 0;
}
int potion_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    CHECK(!recipes_with_metadata(g));
    CHECK(!new_run(g,MAP_FLAT,0,2674));memset(g->mobs,0,sizeof g->mobs);
    Player *p=&g->player;Stack *bag=g->bag;
    p->at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(64)+HALF};p->pitch=p->yaw=0;
    g->aim=ray(g);p->hp=7;
    bag[0]=(Stack){.kind=HEALING,.n=1,.style=POTENT};
    CHECK(use_action(g,0)&&g->meal.left==32&&p->hp==7);
    for(int i=0;i<32;i++)meal_tick(g);
    CHECK(p->hp==15&&bag[0].kind==BOTTLE);
    bag[0]=(Stack){.kind=HASTE,.n=1,.style=EXTENDED};
    Status *timer=&g->extra.pack.effect[EF_SWIFTNESS];
    CHECK(use_action(g,0)&&g->meal.left==32&&!timer->time);
    for(int i=0;i<32;i++)meal_tick(g);
    CHECK(timer->time==9600&&timer->rank==1);
    for(int j=0;j<47;j++)conditions(g);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674)&&timer->time==9553);
    bag[0]=(Stack){.kind=MILK,.n=1};
    CHECK(use_action(g,0)&&g->meal.left==32&&timer->time==9553);
    for(int i=0;i<32;i++)meal_tick(g);
    CHECK(!timer->time&&!timer->rank&&bag[0].kind==BUCKET);
    const Elixir *e=liquids+POT_SWIFTNESS;
    Stack dose={.kind=e->item[DRINK],.n=1};
    bottle_effect(g,NULL,dose,256);CHECK(timer->time==3600);
    *timer=(Status){0};dose.kind=e->item[SPLASH];
    bottle_effect(g,NULL,dose,128);CHECK(timer->time==1800);
    *timer=(Status){0};dose.kind=e->item[LINGER];
    bottle_effect(g,NULL,dose,256);CHECK(timer->time==900);
    *timer=(Status){0};dose.kind=e->item[TIPPED];
    bottle_effect(g,NULL,dose,256);CHECK(timer->time==450);
    for(int j=0;j<450;j++)conditions(g);
    CHECK(!timer->time&&!timer->rank);
    bag[0]=(Stack){.kind=e->item[LINGER],.n=1};p->pitch=-1000;
    CHECK(use_action(g,0)&&count_flights(g,FL_POTION)==1&&!bag->kind);
    for(int j=0;j<8;j++)flights(g);
    CHECK(count_flights(g,FL_MIST)==1&&timer->time==900);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674)&&count_flights(g,FL_MIST)==1);
    memset(g->flying,0,sizeof g->flying);
    CHECK(fly_item(g,p->at,(Vec){0},FL_CLOUD,0,4,MAX_MOBS+1));
    bag[0]=(Stack){.kind=BOTTLE,.n=1};
    CHECK(use_action(g,0)&&possessions(g,DRAGON_BREATH)==1);
    memset(g->flying,0,sizeof g->flying);
    p->pitch=0;
    CHECK(add_mob(g,COW,64,72,6,2048));
    bag[0]=(Stack){.kind=CROSSBOW,.n=1};CHECK(add_charm(bag,EN_QUICK_CHARGE,3));
    g->extra.pack.offhand=(Stack){.kind=e->item[TIPPED],.n=1,.style=EXTENDED};
    p->pitch=-50;
    g->action_cd=0;game_input(g,EV_KEY,KEY_K,1);
    for(int i=0;i<10;i++)gear_tick(g,keys_now());
    game_input(g,EV_KEY,KEY_K,0);
    CHECK(base_kind(bag[0].kind)==CROSS_LOADED&&bag[0].style&&!g->extra.pack.offhand.kind);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674)&&bag[0].style);
    g->action_cd=0;push(g,KEY_K);CHECK(count_flights(g,FL_ARROW)==1);
    for(int j=0;j<5;j++)flights(g);
    CHECK(g->condition[0].status[EF_SWIFTNESS].time==1200&&bag[0].wear==1&&!bag[0].style);
    bag[0]=(Stack){.kind=BOW,.n=1};CHECK(add_charm(bag,EN_INFINITY,1));
    CHECK(gain(g,MCL_ARROW,1));g->action_cd=0;game_input(g,EV_KEY,KEY_K,1);
    for(int i=0;i<20;i++)gear_tick(g,keys_now());
    game_input(g,EV_KEY,KEY_K,0);
    CHECK(count_flights(g,FL_ARROW)==1&&possessions(g,MCL_ARROW)==1&&used(bag[0])==1);
    puts("PASS instant, strong, extended, saved effect, milk, splash, cloud, tipped impact, dragon breath, quick charge and infinity");
    return 0;
}
