/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Item actions exercised through the same entry points as the mouse,
 * circuit updates and simulation. World files live in a disposable profile. */
#include "play.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(t) do {if(!(t)){fprintf(stderr,"Item test %d failed %s\n",__LINE__,#t);return -1;}}while(0)
static void hold(Game *g,Kind k,int n){*selected(g)=(Stack){.kind=k,.n=n};}
static void reset_animals(Game *g){
    memset(g->flying,0,sizeof g->flying);memset(g->mobs,0,sizeof g->mobs);
    memset(g->animal,0,sizeof g->animal);
}
static void ground(Game *g){
    g->player.at=(Vec){UNIT(55)+HALF,UNIT(6)+EYE,UNIT(52)+HALF};
    g->player.pitch=-994;g->player.yaw=0;
}
int throwables_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));ground(g);reset_animals(g);
    hold(g,EXP_BOTTLE,2);CHECK(use_action(g,0)&&selected(g)->n==1);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(g->flying[0].kind==EXP_BOTTLE&&g->flying[0].state==FL_TOSS);
    int before=g->player.xp;
    for(int i=0;i<20;i++)flights(g);
    CHECK(g->player.xp>=before+3&&g->player.xp<=before+11);
    hold(g,WIND_CHARGE,2);CHECK(use_action(g,0)&&use_action(g,0)&&selected(g)->n==1);
    for(int i=0;i<10;i++){extra_tick(g);flights(g);}
    CHECK(!g->trail.delay&&g->player.vel>0);
    reset_animals(g);g->player.pitch=0;
    CHECK(add_mob(g,BLAZE,55,55,6,0));int hp=g->mobs[0].hp;
    hold(g,SNOWBALL,1);CHECK(use_action(g,0)&&!selected(g)->n);
    for(int i=0;i<6;i++)flights(g);
    CHECK(g->mobs[0].hp==hp-3);
    ground(g);
    unsigned seeds[3]={0};
    for(unsigned i=1;i<100000&&!(seeds[0]&&seeds[1]&&seeds[2]);i++){
        g->rng=i;
        if(random_u(g)&7)seeds[0]=i;
        else if(random_u(g)&31)seeds[1]=i;
        else seeds[2]=i;
    }
    for(int n=0;n<3;n++){
        reset_animals(g);CHECK(seeds[n]);g->rng=seeds[n];hold(g,HEN_EGG,1);
        CHECK(use_action(g,0));for(int i=0;i<5;i++)flights(g);
        int count=n==2?4:n;
        for(int j=0;j<count;j++)CHECK(g->mobs[j].type==HEN&&g->animal[j].growing==24000);
        CHECK(!g->mobs[count].type);
    }
    Level *w=g->world;reset_animals(g);
    CHECK(place(w,18,6,18,DISPENSER));
    int store=store_at(w,address(w,18,6,18),1);CHECK(store>=0);
    Stack *s=w->stores[store].cells;
    static const Kind kinds[]={SNOWBALL,WIND_CHARGE,EXP_BOTTLE,HEN_EGG,ROCKET_FIRST,ROCKET_FIRST+1,ROCKET_LAST};
    for(unsigned i=0;i<sizeof kinds/sizeof *kinds;i++){
        CHECK(place(w,18,6,17,LEVER));circuit_tick(g,1);
        reset_animals(g);
        *s=(Stack){.kind=kinds[i],.n=2};
        CHECK(place(w,18,6,17,LEVER_ON));circuit_tick(g,1);
        CHECK(s->n==1&&g->flying[0].kind==s->kind&&g->flying[0].state==FL_TOSS&&g->flying[0].vel.z>0);
    }
    reset_animals(g);ground(g);
    hold(g,ROCKET_FIRST,1);CHECK(use_action(g,0));
    for(int i=0;i<24;i++)flights(g);
    int sparks=0;for(int i=0;i<MAX_FLYING;i++)sparks+=g->flying[i].life&&g->flying[i].state==FL_SPARK;
    CHECK(sparks==14);
    reset_animals(g);g->armor[1]=(Stack){.kind=WINGS,.n=1};
    unsigned char keys[KEY_MAX+1]={0};keys[KEY_SPACE]=1;
    static const int duration[]={44,90,120};
    for(int j=0;j<3;j++){
        g->player.at.y=UNIT(12);g->player.pitch=327;g->player.vel=-ONE;g->player.ground=0;
        move_player(g,keys,ONE/20);CHECK(g->gliding);hold(g,ROCKET_FIRST+j,1);
        CHECK(use_action(g,0)&&!selected(g)->kind&&g->trail.boost==duration[j]);
        Vec old=g->player.at;
        move_player(g,keys,ONE/20);
        CHECK(g->player.at.z>old.z+ONE&&g->player.at.y>old.y&&g->gliding);
        for(int i=0;i<duration[j];i++)extra_tick(g);
        CHECK(!g->trail.boost);
    }
    puts("PASS thrown eggs (0/1/4 chicks), snow, XP on reload, wind cooldown, seven dispenser loads and three elytra boosts");
    return 0;
}


static int map_copies(Game *g){
    int index=0;
    while(index<RECIPES&&recipes[index].product!=FILLED_MAP)index++;
    CHECK(index<RECIPES);
    Stack original=*selected(g),blank={.kind=EMPTY_MAP,.n=4};
    Chart *page=chart_for(g,original);CHECK(page);
    unsigned crc=crc32_data(page,sizeof *page);
    memset(g->bag,0,sizeof g->bag);memset(g->grid,0,sizeof g->grid);
    g->held=(Stack){0};g->menu=BACKPACK;g->extra.pack.offhand=(Stack){0};
    g->grid[4]=original;g->grid[0]=blank;
    CHECK(match_grid(g,2)==index&&g->result.n==1&&same_item(original,g->result));
    CHECK(activate_cell(g,CELL_OUTPUT,0,0,0)&&same_item(original,g->held));
    CHECK(g->grid[0].n==3&&same_item(original,g->grid[4]));
    CHECK(!activate_cell(g,CELL_OUTPUT,0,0,0)&&g->grid[0].n==3);
    g->bag[0]=g->held;g->held=(Stack){0};
    CHECK(shortcut(g,CELL_OUTPUT,0,-1)&&same_item(original,g->extra.pack.offhand));
    CHECK(craft(g,64)==2&&!g->grid[0].kind&&same_item(original,g->grid[4]));
    CHECK(tidy(g)&&!g->grid[4].kind);
    for(int j=0;j<4;j++)CHECK(g->bag[j].n==1&&same_item(original,g->bag[j]));
    /* No destination space: leave the exact same stacks untouched. */
    for(int j=4;j<BAG;j++)g->bag[j]=(Stack){.kind=STONE,.n=64};
    g->grid[1]=blank;g->grid[3]=original;
    CHECK(match_grid(g,2)==index&&!craft(g,64)&&g->grid[1].n==4&&same_item(original,g->grid[3]));
    g->grid[3].style=0;CHECK(match_grid(g,2)<0&&!g->result.kind);
    g->grid[3].style=MAX_CHARTS;CHECK(match_grid(g,2)<0&&!g->result.kind);
    memset(g->grid,0,sizeof g->grid);memset(g->bag,0,sizeof g->bag);
    g->bag[1]=blank;g->bag[2]=original;g->bag[2].style=0;
    RecipeView v;
    CHECK(!recipe_available(g,index,2)&&recipe_preview(g,index,2,&v)!=0&&!guided_craft(g,index));
    g->bag[3]=original;
    CHECK(recipe_available(g,index,2)&&!recipe_preview(g,index,2,&v)&&guided_craft(g,index));
    CHECK(same_item(original,g->bag[0])&&g->bag[1].n==3&&same_item(original,g->bag[3]));
    g->bag[2]=(Stack){0};
    g->menu=WORKBENCH;
    CHECK(recipe_place(g,index,0,0)&&recipe_place(g,index,0,0)&&recipe_place(g,index,0,0));
    CHECK(g->grid[1].n==3&&same_item(original,g->grid[0]));
    CHECK(!recipe_place(g,index,0,0)&&craft(g,64)==3&&tidy(g));
    CHECK(!g->result.kind);
    memset(g->bag,0,sizeof g->bag);
    g->bag[7]=blank;g->bag[8]=original;g->menu=BACKPACK;
    CHECK(recipe_place(g,index,1,1)==4&&tidy(g));
    for(int j=0;j<5;j++)CHECK(g->bag[j].n==1&&chart_for(g,g->bag[j])==page);
    CHECK(!g->bag[5].kind&&!g->world->personal.card[1]);
    g->menu=PLAY;g->player.slot=0;
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FRONTIER,0,9821));
    page=chart_for(g,g->extra.pack.offhand);
    CHECK(page&&crc==crc32_data(page,sizeof *page));
    for(int j=0;j<5;j++)CHECK(g->bag[j].n==1&&chart_for(g,g->bag[j])==page);
    CHECK(!g->world->personal.card[1]);
    puts("PASS map copies preserve survey and original across grid, cursor, offhand, recipe book, full bag, Shift and save reload");
    return 0;
}
static int table_maps(Game *g){
    int x=g->player.at.x>>16,z=g->player.at.z>>16,y=64;
    Level *l=g->world;
    CHECK(!g->creative&&valid_stack(g->bag[0])&&chart_for(g,g->bag[0]));
    CHECK(!strcmp(item[MAP_PAPER].title,"Paper"));
    CHECK(place(l,x,y,z,CARTOGRAPHY_TABLE));
    Aim table={x,y,z,x,y+1,z,1,CARTOGRAPHY_TABLE,ONE};
    g->player.slot=0;
    CHECK(open_station(g,table)&&g->menu==FORGE&&g->spell_slot==0);
    Stack first=g->bag[0];Chart *p=chart_for(g,first);Work w;
    /* Raise a colored banner in a resident column. Make linked copies,
     * snapshots and wider maps, then reopen the world and break the flag. */
    int bx=x+3,bz=z+4,by=l->h-4;
    int dx=g->extra.ox+bx-p->corner.x-64,dz=g->extra.oz+bz-p->corner.z-64;
    CHECK(chart_bytes(p)==CHART_BASE&&abs(dx)<64&&abs(dz)<64);
    CHECK(place(l,bx,by,bz,STONE));
    Stack keep=g->bag[0];
    hold(g,BANNER+12,1);
    CHECK(raise_banner(g,(Aim){bx,by,bz,bx,by+1,bz,1,STONE,ONE}));
    Aim flag={bx,by+1,bz,bx,by+2,bz,1,STANDING_FLAG,ONE};
    g->bag[0]=keep;
    CHECK(board_use(g,flag,0)&&p->pins[0].dye==13&&p->pins[0].x==dx&&p->pins[0].z==dz);
    CHECK(chart_bytes(p)==CHART_BASE+8&&p->pins[0].y==by+1&&p->pins[1].dye==0);
    CHECK(board_use(g,flag,0)&&chart_bytes(p)==CHART_BASE);
    Stack other=g->extra.pack.offhand;
    g->extra.pack.offhand=keep;g->bag[0]=(Stack){0};
    CHECK(board_use(g,flag,0)&&p->pins[0].dye==13);
    g->extra.pack.offhand=other;g->bag[0]=keep;
    station_preview(g,&w,0);CHECK(!w.out.kind&&w.hint);
    g->bag[5]=(Stack){.kind=EMPTY_MAP,.n=2};
    g->bag[6]=(Stack){.kind=MAP_PAPER,.n=6};
    g->bag[7]=(Stack){.kind=CLEAR_PANE,.n=2};
    g->bag[8]=(Stack){.kind=STONE,.n=1};
    station_select(g,8,0);CHECK(g->second==-1&&!station_apply(g,0));
    for(int j=9;j<BAG;j++)g->bag[j]=(Stack){.kind=STONE,.n=64};
    station_select(g,5,0);station_preview(g,&w,0);
    CHECK(!w.hint&&same_item(w.out,first)&&!station_apply(g,0)&&g->bag[5].n==2);
    g->bag[5].n=1;
    CHECK(station_apply(g,0)&&same_item(g->bag[5],first)&&same_item(g->bag[0],first));
    station_select(g,7,1);station_preview(g,&w,0);
    CHECK(!w.hint&&w.out.style==2&&!l->personal.card[1]);
    CHECK(station_apply(g,0)&&g->bag[7].n==1&&g->bag[0].style==2);
    Chart *locked=chart_for(g,g->bag[0]);CHECK(locked&&locked!=p&&chart_locked(locked));
    CHECK(!memcmp(p->ink,locked->ink,sizeof p->ink));
    CHECK(board_use(g,flag,0)&&locked->pins[0].dye==13&&p->pins[0].dye==13);
    unsigned old=crc32_data(locked,sizeof *locked);
    station_select(g,6,0);CHECK(!station_apply(g,0)&&g->bag[6].n==6);
    station_select(g,7,0);CHECK(!station_apply(g,0)&&g->bag[7].n==1);
    station_select(g,1,0);
    CHECK(g->spell_slot==1&&chart_for(g,g->bag[1])==p&&!chart_locked(p));
    g->extra.pack.offhand=(Stack){0};
    memset(p->ink,0,sizeof p->ink);
    unsigned blank=crc32_data(p->ink,sizeof p->ink);
    for(int i=0;i<32;i++)update_chart(g);
    CHECK(old==crc32_data(locked,sizeof *locked));
    g->player.slot=1;
    for(int i=0;i<32;i++)update_chart(g);
    CHECK(crc32_data(p->ink,sizeof p->ink)!=blank);
    for(int level=1;level<=4;level++){
        station_select(g,6,0);
        station_preview(g,&w,0);
        CHECK(!w.hint&&w.out.style==level+2);
        CHECK(station_apply(g,0)&&g->bag[6].n==6-level);
        Chart *next=chart_for(g,g->bag[1]);CHECK(next&&chart_scale(next)==(unsigned)level);
        CHECK(next->corner.x==p->corner.x&&!chart_locked(next)&&!next->ink[0][0]);
        CHECK(next->pins[0].dye==13&&next->pins[0].x==dx&&next->pins[0].z==dz);
        for(int row=0;row<64;row++)for(int col=0;col<64;col++)
            CHECK(next->ink[32+row][32+col]==chart_patch(p,col,row));
        CHECK(chart_position(next,p->corner.x+64,p->corner.x)==64);
        CHECK(chart_position(next,p->corner.x+63,p->corner.x)==63);
        CHECK(chart_position(next,p->corner.x+64+(64<<level),p->corner.x)==128);
        memset(next->ink,0,sizeof next->ink);
        for(int i=0;i<32;i++)update_chart(g);
        int n=0;
        for(int row=0;row<128;row++)for(int col=0;col<128;col++)n+=next->ink[row][col]!=0;
        CHECK(n>0);p=next;
    }
    station_select(g,6,0);CHECK(!station_apply(g,0)&&g->bag[6].n==2);
    station_select(g,7,0);
    CHECK(place(l,x,y,z,AIR)&&!station_apply(g,0)&&g->bag[7].n==1);
    g->menu=PLAY;
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FRONTIER,0,9821));
    p=chart_for(g,g->bag[1]);locked=chart_for(g,g->bag[0]);
    CHECK(p&&locked&&chart_scale(p)==4&&chart_locked(locked)&&crc32_data(locked,sizeof *locked)==old);
    CHECK(g->bag[1].style==6&&g->bag[5].style==1&&g->bag[0].style==2);
    CHECK(p->pins[0].dye==13&&chart_bytes(p)==CHART_BASE+8);
    CHECK(chart_for(g,g->bag[5])->pins[0].dye==13);
    CHECK(take_banner(g,p->corner.x+64+dx-g->extra.ox,by+1,p->corner.z+64+dz-g->extra.oz));
    CHECK(chart_bytes(p)==CHART_BASE&&chart_bytes(chart_for(g,g->bag[5]))==CHART_BASE);
    CHECK(crc32_data(locked,sizeof *locked)==old);
    puts("PASS banner dye, offhand and main toggle, linked copies, zoom, locked snapshot, reload and removal");
    puts("PASS cartography copy, frozen terrain, four survey scales, atomic backpack charges, removed table and SD reload");
    return 0;
}
static int cuts_test(Game *g){
    int x=g->player.at.x>>16,z=g->player.at.z>>16,y=64;
    Level *l=g->world;
    CHECK(!g->creative);
    memset(g->bag,0,sizeof g->bag);memset(g->grid,0,sizeof g->grid);
    g->player.slot=0;
    go_menu(g,WORKBENCH);
    g->grid[4]=(Stack){.kind=IRON,.n=1};
    for(int i=6;i<9;i++)g->grid[i]=(Stack){.kind=STONE,.n=1};
    CHECK(match_grid(g,2)<0&&match_grid(g,3)>=0&&g->result.kind==STONECUTTER);
    CHECK(craft(g,64)==1&&selected(g)->kind==STONECUTTER);
    for(int i=0;i<9;i++)CHECK(!g->grid[i].kind);
    g->menu=PLAY;
    for(int j=y;j<=y+3;j++)if(block(l,x,j,z)!=AIR)CHECK(place(l,x,j,z,AIR));
    if(block(l,x,y-1,z)!=STONE)CHECK(place(l,x,y-1,z,STONE));
    g->player.at=(Vec){UNIT(x)+HALF,UNIT(y+1)+EYE,UNIT(z)+HALF};
    g->player.pitch=-994;g->player.yaw=0;
    CHECK(ray(g).kind==STONE&&use_action(g,0)&&!selected(g)->kind);
    CHECK(block(l,x,y,z)==STONECUTTER&&item[STONECUTTER].count==1);
    CHECK(boxes[item[STONECUTTER].box].hi[1]==9);
    CHECK(ray(g).kind==STONECUTTER&&use_action(g,0)&&g->menu==FORGE);
    g->menu=PLAY;
    CHECK(!heading(l,address(l,x,y,z))&&place(l,x,y,z,AIR));
    hold(g,STONECUTTER,1);g->player.yaw=1024;
    CHECK(ray(g).kind==STONE&&use_action(g,0)&&!selected(g)->kind);
    CHECK(heading(l,address(l,x,y,z))==1&&legal_shape(packed_node(l,address(l,x,y,z))));
    CHECK(!legal_shape(STONECUTTER|(2<<12)));
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FRONTIER,0,9821));
    CHECK(block(l,x,y,z)==STONECUTTER&&heading(l,address(l,x,y,z))==1);
    CHECK(!g->creative);
    puts("PASS craft a stonecutter with iron and stone, place with Use, aim at the low base and open");
    Aim a={x,y,z,x,y+1,z,1,STONECUTTER,ONE};
    Stack options[STONE_OPTIONS],saved[BAG],slab={0};
    int materials=0,paths=0,largest=0,doubled=0,quad=0;
    Kind copper=AIR;
    g->player.slot=0;
    CHECK(open_station(g,a)&&g->spell_slot==-1);
    for(Kind k=1;k<ITEMS;k++){
        int n=cut_list(k,options);
        if(!n)continue;
        materials++;if(n>largest)largest=n;
        for(int j=0;j<n;j++){
            Stack out=options[j];
            CHECK(valid_stack(out)&&out.kind!=k&&(!j||out.kind>options[j-1].kind));
            if(out.n==2){doubled++;if(k==STONE)slab=out;}
            if(out.n==4){quad++;copper=k;}
            paths++;
            memset(g->bag,0,sizeof g->bag);
            g->bag[0]=(Stack){.kind=k,.n=1};
            station_select(g,0,0);
            CHECK(g->spell_slot==0&&cut_action(g,out.kind,0));
            Work w;station_preview(g,&w,0);
            CHECK(!w.hint&&same_item(out,w.out)&&w.out.n==out.n&&g->bag[0].kind==k);
            CHECK(station_apply(g,0)&&g->spell_slot==-1&&g->bag[0].n==out.n&&same_item(g->bag[0],out));
            CHECK(!cut_action(g,0,0));
        }
    }
    CHECK(materials==90&&paths==349&&largest==17&&doubled==114&&quad==16&&slab.kind);
    for(int j=0;j<BAG;j++)g->bag[j]=(Stack){.kind=PLANK,.n=64};
    g->bag[0]=(Stack){.kind=STONE,.n=8};
    CHECK(open_station(g,a)&&!cut_action(g,PLANK,0)&&cut_action(g,slab.kind,0));
    memcpy(saved,g->bag,sizeof saved);
    CHECK(!cut_action(g,0,0)&&!memcmp(saved,g->bag,sizeof saved));
    /* Reclaim the emptied input square if the entire batch fits there. */
    CHECK(cut_action(g,0,1)&&same_item(g->bag[0],slab)&&g->bag[0].n==16);
    g->bag[0]=(Stack){.kind=STONE,.n=64};
    g->bag[1]=slab;g->bag[1].n=59;
    station_select(g,0,0);
    CHECK(cut_action(g,slab.kind,0)&&cut_action(g,0,1));
    CHECK(g->bag[0].n==62&&g->bag[1].n==63&&!cut_action(g,0,1));
    g->bag[0].kind=PLANK;
    CHECK(!cut_action(g,0,0)&&!cut_action(g,slab.kind,0));
    memset(g->bag,0,sizeof g->bag);
    g->bag[0]=(Stack){.kind=copper,.n=64};
    int n=cut_list(copper,options),t=0;
    while(t<n&&options[t].n!=4)t++;
    CHECK(t<n&&open_station(g,a)&&cut_action(g,options[t].kind,0));
    g->creative=1;
    CHECK(cut_action(g,0,1)&&g->bag[0].n==64&&g->bag[1].n==64);
    g->creative=0;g->bag[1]=(Stack){0};
    CHECK(place(l,x,y,z,AIR)&&!heading(l,address(l,x,y,z))&&!cut_action(g,0,1)&&g->bag[0].n==64);
    CHECK(place(l,x,y,z,STONECUTTER)&&open_station(g,a)&&cut_action(g,options[t].kind,0));
    CHECK(cut_action(g,0,1));
    for(int j=0;j<4;j++)CHECK(g->bag[j].kind==options[t].kind&&g->bag[j].n==64);
    memcpy(saved,g->bag,sizeof saved);g->menu=PLAY;
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FRONTIER,0,9821)&&!memcmp(saved,g->bag,sizeof saved));
    puts("PASS stonecutter 90 materials, 349 conversions, 17 choices, partial and full bags, 256 output, removed station and reload");
    return 0;
}
int navigation_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));
    Level *w=g->world;ground(g);reset_animals(g);
    g->player.yaw=0;
    g->spawn[0].x=g->player.at.x;g->spawn[0].z=g->player.at.z+UNIT(16);
    Stack compass_stack={.kind=SPAWN_COMPASS,.n=1};
    CHECK(instrument_frame(g,compass_stack)==64+16);
    g->player.yaw=1024;CHECK(instrument_frame(g,compass_stack)==64+8);
    g->player.yaw=2048;CHECK(instrument_frame(g,compass_stack)==64);
    g->player.yaw=3072;CHECK(instrument_frame(g,compass_stack)==64+24);g->player.yaw=0;
    g->clock=12000;CHECK(instrument_frame(g,(Stack){.kind=SUN_CLOCK,.n=1})==63);
    CHECK(place(w,60,6,52,LODESTONE));
    Aim stone={.x=60,.y=6,.z=52,.valid=1,.kind=LODESTONE};
    hold(g,SPAWN_COMPASS,1);CHECK(navigation_use(g,stone)&&selected(g)->style==1);
    CHECK(selected(g)->kind==STONE_COMPASS&&instrument_frame(g,*selected(g))==64+24);
    Stack bound=*selected(g);g->bag[18]=bound;
    hold(g,EMPTY_MAP,1);CHECK(use_action(g,0)&&selected(g)->kind==FILLED_MAP);
    CHECK(w->personal.card[0]&&!w->personal.card[1]);
    for(int i=0;i<32;i++)update_chart(g);
    Chart *card=w->personal.card[0];
    int u=55-card->corner.x,v=127-52+card->corner.z;
    CHECK(card->ink[v][u]&&card->ink[v][u+5]!=card->ink[v][u]);
    Stack map=*selected(g),off=g->extra.pack.offhand;
    CHECK(!w->personal.card[1]);
    Chart *second=w->personal.card[1]=calloc(1,sizeof *second);
    CHECK(second);
    second->corner=card->corner;
    second->corner.x+=1;
    g->map_line=126;
    g->extra.pack.offhand=(Stack){.kind=FILLED_MAP,.n=1,.style=2};
    update_chart(g);CHECK(g->map_line==0);
    for(int j=1;j<64;j++)update_chart(g);
    CHECK(second->ink[v][u-1]==card->ink[v][u]);
    CHECK(second->ink[v][u+4]==card->ink[v][u+5]);
    CHECK(g->map_line==126);
    g->extra.pack.offhand=map;update_chart(g);CHECK(g->map_line==2);
    g->extra.pack.offhand=(Stack){.kind=FILLED_MAP,.n=1,.style=2};
    second->corner.realm=NETHER;update_chart(g);CHECK(g->map_line==6);
    second->corner.realm=OVERWORLD;
    *selected(g)=(Stack){.kind=FILLED_MAP,.n=1,.style=MAX_CHARTS};
    g->map_line=u-1;
    second->ink[v][u-1]=0;update_chart(g);
    CHECK(second->ink[v][u-1]==card->ink[v][u]);
    *selected(g)=map;
    g->extra.pack.offhand=(Stack){.kind=SHIELD,.n=1};
    CHECK(use_action(g,0)&&g->blocking==GUARD_USE);
    g->blocking=0;
    CHECK(use_action(g,1)&&!g->blocking&&strstr(g->message,"Map #"));
    CHECK(!memcmp(selected(g),&map,sizeof map));
    g->extra.pack.offhand=off;
    unsigned second_crc=crc32_data(second,sizeof *second);
    unsigned crc=crc32_data(card,sizeof *card);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(w->personal.card[0]&&crc==crc32_data(w->personal.card[0],sizeof *card));
    CHECK(w->personal.card[1]&&second_crc==crc32_data(w->personal.card[1],sizeof *second));
    puts("PASS two independent maps, one four-column survey budget, duplicate and unavailable maps, map with shield and atlas reload");
    CHECK(instrument_frame(g,g->bag[18])==64+24);
    CHECK(!switch_region(g,NETHER));
    CHECK(w->personal.card[0]&&crc==crc32_data(w->personal.card[0],sizeof *card));
    CHECK(!switch_region(g,OVERWORLD));
    CHECK(w->personal.card[0]&&crc==crc32_data(w->personal.card[0],sizeof *card));
    CHECK(place(w,60,6,52,AIR));
    *selected(g)=bound;CHECK(navigation_use(g,(Aim){0})&&strstr(g->message,"missing"));
    ground(g);g->player.recovery=0;magic_damage(g,200);CHECK(g->menu==DEAD&&g->trail.grave.active);
    respawn_player(g);hold(g,RECOVERY_COMPASS,1);
    CHECK(g->trail.grave.x==55&&g->trail.grave.z==52&&g->trail.grave.y==6);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(g->trail.grave.active&&navigation_use(g,(Aim){0})&&strstr(g->message,"X 55"));
    CHECK(!new_run(g,MAP_FRONTIER,0,9821));
    hold(g,EMPTY_MAP,1);
    CHECK(navigation_use(g,(Aim){0}));card=w->personal.card[0];CHECK(card);
    int x=card->corner.x,z=card->corner.z;
    for(int j=0;j<32;j++)update_chart(g);
    CHECK(card->ink[63][64]);
    CHECK(!frontier_center(g,g->extra.ox+32,g->extra.oz+16));update_chart(g);
    CHECK(card->corner.x==x&&card->corner.z==z);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FRONTIER,0,9821));
    card=w->personal.card[0];CHECK(card&&card->ink[63][64]&&card->corner.x==x&&card->corner.z==z);
    CHECK(!map_copies(g));
    CHECK(!table_maps(g));
    CHECK(!cuts_test(g));
    puts("PASS 4 bearings, clock, lodestone link and break, death compass, 128x128 chart after SD streaming and realm trips");
    return 0;
}


static Aim land(Level *w,int x,int y,int z){
    return (Aim){x,y,z,x,y+1,z,1,block(w,x,y,z),ONE};
}
static void seasons(Game *g,int n){while(n--){g->ticks+=360;garden_tick(g);}}
static int find_fruit(Game *g,int x,int z,Kind k){
    for(int i=-1;i<=1;i++)for(int j=-1;j<=1;j++){
        if((i==0)==(j==0)||block(g->world,x+i,6,z+j)!=k)continue;
        if(!place(g->world,x+i,6,z+j,AIR))return 0;
        uproot(g,x+i,6,z+j,k);return 1;
    }
    return 0;
}
int garden_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));ground(g);reset_animals(g);
    Level *w=g->world;
    int n=0;for(int i=0;i<ITEMS;i++)n+=!!compost_rate[i];
    CHECK(n==411&&compost_rate[SEEDS]==30&&compost_rate[POTATO]==65);
    /* Test real input. Right click a block while hungry and holding food. */
    CHECK(place(w,55,5,52,FARM));
    g->player.hunger=13;hold(g,CARROT,2);CHECK(use_action(g,0));
    CHECK(g->player.hunger==13&&block(w,55,6,52)==CARROTS+1&&selected(g)->n==1);
    CHECK(place(w,51,5,52,WATER));seasons(g,1);
    CHECK(block(w,55,5,52)==WET&&block(w,55,6,52)==CARROTS+2);
    hold(g,MEAL,4);CHECK(garden_use(g,land(w,55,6,52),0)&&selected(g)->n==3);
    const Kind seeds[]={SEEDS,BEET_SEED,POTATO,MELON_SEED,PUMPKIN_SEED,SWEET,NETHER_WART};
    const Kind mature[]={WHEAT,BEET_CROP,POTATOES,MELON_BLOCK,PUMPKIN,BUSH_0+3,WART_CROP};
    for(int j=0;j<7;j++){
        int x=16+5*j;
        if(j!=5)CHECK(place(w,x,5,50,j==6?SOUL_SAND:FARM));
        hold(g,seeds[j],1);CHECK(garden_use(g,land(w,x,5,50),0)&&!selected(g)->n);
        if(j==6)CHECK(!enrich(g,x,6,50));
    }
    CHECK(place(w,18,6,65,JUNGLE_TRUNK));
    Aim a=land(w,18,6,65);a.px++;a.py--;hold(g,COCOA_BEAN,1);
    CHECK(garden_use(g,a,0)&&block(w,19,6,65)==COCOA_FIRST);
    seasons(g,3);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    seasons(g,8);
    CHECK(block(w,55,6,52)==CARROTS&&block(w,19,6,65)==COCOA_LAST);
    for(int i=0;i<7;i++){
        int x=16+5*i;
        if(i==3||i==4)CHECK(find_fruit(g,x,50,mature[i]));
        else CHECK(block(w,x,6,50)==mature[i]);
    }
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    seasons(g,2);
    CHECK(find_fruit(g,31,50,MELON_BLOCK)&&find_fruit(g,36,50,PUMPKIN));
    CHECK(garden_use(g,land(w,41,6,50),0)&&possessions(g,SWEET)>=2&&block(w,41,6,50)==BUSH_0+1);
    CHECK(place(w,18,6,65,AIR));uproot(g,18,6,65,JUNGLE_TRUNK);
    CHECK(!block(w,19,6,65)&&possessions(g,COCOA_BEAN)==3);
    CHECK(place(w,16,5,50,AIR));uproot(g,16,5,50,FARM);
    CHECK(!block(w,16,6,50)&&possessions(g,GRAIN)==1&&possessions(g,SEEDS)>0);
    CHECK(place(w,60,6,60,COMPOST));
    hold(g,SEEDS,64);
    for(int j=0;j<64&&block(w,60,6,60)<FULL_BIN;j++)CHECK(garden_use(g,land(w,60,6,60),0));
    CHECK(block(w,60,6,60)==FULL_BIN);
    g->ticks+=20;garden_tick(g);
    CHECK(block(w,60,6,60)==READY_BIN&&garden_use(g,land(w,60,6,60),0)&&possessions(g,MEAL)==1);
    CHECK(block(w,60,6,60)==COMPOST);
    CHECK(place(w,26,6,60,DISPENSER)&&place(w,26,6,59,LEVER_ON));
    CHECK(place(w,26,5,61,WET)&&place(w,26,6,61,WHEAT1));
    int ix=store_at(w,address(w,26,6,60),1);CHECK(ix>=0);
    w->stores[ix].cells[0]=(Stack){.kind=MEAL,.n=2};
    for(int j=0;j<5;j++)circuit_tick(g,1);
    CHECK(w->stores[ix].cells[0].n==1&&block(w,26,6,61)>WHEAT1);
    static const Kind trees[]={SAP_ACACIA,SAP_BIRCH,SAP_CHERRY_BLOSSOM,SAP_DARK_OAK,SAP_JUNGLE,SAP_OAK,
        SAP_PALE_OAK,SAP_SPRUCE,MANGROVE_SEED,AZALEA,AZALEA_BLOOM,CRIMSON_FUNGUS,WARP_FUNGUS};
    for(int i=0;i<13;i++){
        int x=12+(i%7)*12,z=12+12*(i/7);
        if(i>=11)CHECK(place(w,x,5,z,i==11?RED_SOIL:WARP_SOIL));
        hold(g,trees[i],1);CHECK(garden_use(g,land(w,x,5,z),0)&&!selected(g)->kind);
        CHECK(enrich(g,x,6,z));
        CHECK(block(w,x,6,z)!=trees[i]&&block(w,x,6,z)==block(w,x,9,z));
        int any=0;for(int h=8;h<14;h++)if(block(w,x+1,h,z))any=1;
        CHECK(any);
    }
    Kind columns[]={CACTUS,CANE,BAMBOO,CHORUS_FLOWER,KELP};
    for(int i=0;i<5;i++){
        int x=28+i*8;
        if(i==0||i==1||i==4)CHECK(place(w,x,5,81,SAND));
        if(i==1)CHECK(place(w,x-1,5,81,WATER));
        if(i==3)CHECK(place(w,x,5,81,END_STONE));
        if(i==4)for(int y=6;y<10;y++)CHECK(place(w,x,y,81,WATER));
        hold(g,columns[i],1);CHECK(garden_use(g,land(w,x,5,81),0)&&!selected(g)->kind);
    }
    seasons(g,14);
    CHECK(block(w,28,8,81)==CACTUS&&!block(w,28,9,81));
    CHECK(block(w,36,8,81)==CANE&&!block(w,36,9,81));
    CHECK(block(w,44,11,81)==BAMBOO_TALL&&block(w,52,6,81)==CHORUS_STEM&&block(w,60,9,81)==KELP_BED);
    CHECK(place(w,36,6,81,AIR));uproot(g,36,6,81,CANE);CHECK(!block(w,36,8,81));
    CHECK(!save_active(g));
    /* A hopper feeds seven guaranteed layers. Hold output with
     * redstone until the comparator reads 8, then drain exactly once. */
    CHECK(place(w,85,7,60,HOPPER)&&place(w,85,6,60,COMPOST)&&
          place(w,85,5,60,HOPPER)&&place(w,85,4,60,CHEST));
    CHECK(place(w,86,5,60,RED_BLOCK)&&place(w,85,6,61,COMPARE));
    int feeder=store_at(w,address(w,85,7,60),1),sink=store_at(w,address(w,85,4,60),1);
    CHECK(feeder>=0&&sink>=0);
    for(int i=0;i<7;i++){
        w->stores[feeder].cells[0]=(Stack){.kind=CAKE,.n=1};
        for(int j=0;j<9;j++){g->ticks++;circuit_tick(g,1);}
        CHECK(!w->stores[feeder].cells[0].kind&&block(w,85,6,60)==COMPOST+i+1);
    }
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    for(int j=0;j<33;j++){g->ticks++;garden_tick(g);circuit_tick(g,1);}
    Device *gauge=device_at(w,address(w,85,6,61));
    CHECK(block(w,85,6,60)==READY_BIN&&gauge&&gauge->signal==8&&!w->stores[sink].cells[0].n);
    CHECK(place(w,86,5,60,AIR));
    for(int j=0;j<32;j++){g->ticks++;circuit_tick(g,1);}
    CHECK(w->stores[sink].cells[0].kind==MEAL&&w->stores[sink].cells[0].n==1&&
          block(w,85,6,60)==COMPOST&&!gauge->signal);
    puts("PASS hopper composter after reload, comparator output 8, redstone lock, exactly one bone meal in chest");
    puts("PASS edible seeds, crop reload, two fruit cycles, cocoa, berries, all 13 tree types, 5 columns, 411 compost rates and dispenser feeding");
    return 0;
}


static int pick_variants(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));reset_animals(g);
    g->player.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(63)+HALF};
    g->player.yaw=0;g->player.pitch=-180;
    Kind upper=shape_of(OAK_HALF)->part[1];
    CHECK(place(g->world,64,6,66,upper)&&ray(g).kind==upper);
    g->bag[3]=(Stack){.kind=OAK_HALF,.n=31};set_slot(g,1);pick(g);
    CHECK(g->player.slot==3&&selected(g)->kind==OAK_HALF&&selected(g)->n==31);
    g->bag[23]=*selected(g);hold(g,armor_sets[1][0],1);selected(g)->wear=3;
    Stack old=*selected(g);g->dig_index=66;g->dig_time=4;g->auto_save=0;
    pick(g);
    CHECK(g->player.slot==3&&selected(g)->kind==OAK_HALF&&selected(g)->n==31);
    CHECK(same_item(g->bag[23],old)&&g->bag[23].n==1&&g->auto_save&&g->dig_index==-1&&!g->dig_time);
    hold(g,0,0);pick(g);CHECK(!selected(g)->kind);
    g->creative=1;pick(g);CHECK(selected(g)->kind==OAK_HALF&&selected(g)->n==1);
    CHECK(place(g->world,64,6,66,IRON_ORE)&&ray(g).kind==IRON_ORE);
    pick(g);CHECK(selected(g)->kind==IRON_ORE);
    CHECK(place(g->world,64,6,66,LEVER_ON)&&ray(g).kind==LEVER_ON);
    pick(g);CHECK(selected(g)->kind==LEVER);
    return 0;
}
int joinery_test(Game *g){
    CHECK(!pick_variants(g));
    CHECK(!new_run(g,MAP_FLAT,0,2674));ground(g);reset_animals(g);
    Level *w=g->world;
    int n=0,iron=0;
    for(Kind k=1;k<ITEMS;k++){
        if(!shape_id[k]||variant(k))continue;
        const Family *f=shape_of(k);CHECK(f->part[0]==k);
        n++;
        for(int j=0;j<4;j++){
            const int dx[]={0,1,0,-1},dz[]={1,0,-1,0};
            int x=54,z=58,u=x,b=6,h=z;
            g->player.yaw=j*1024;hold(g,k,2);
            if(f->type==JO_BED){u+=dx[j];h+=dz[j];}
            if(f->type==JO_DOOR)b++;
            Aim hit=land(w,x,5,z);int v=f->type==JO_DOOR;
            if((f->type==JO_STAIR||f->type==JO_HATCH||f->type==JO_SLAB)&&(j&1)){
                hit.py=6;hit.y=7;hit.kind=STONE;
                if(f->type==JO_SLAB)v=1;
            }
            CHECK(joinery_put(g,hit,x,6,z)&&selected(g)->n==1&&block(w,x,6,z)==f->part[v]);
            unsigned rot=f->type==JO_SLAB?0:j;
            if((f->type==JO_STAIR||f->type==JO_HATCH)&&(j&1))rot|=FLIPPED;
            CHECK(heading(w,address(w,x,6,z))==rot);
            CHECK(legal_shape(packed_node(w,address(w,x,6,z))));
            if(f->type==JO_DOOR||f->type==JO_HATCH||f->type==JO_GATE){
                CHECK(joinery_use(g,land(w,u,b,h),0));
                if(f->locked){
                    CHECK(block(w,x,6,z)==f->part[v]&&place(w,x+1,6,z,RED_BLOCK));
                    circuit_tick(g,1);iron++;
                }
                CHECK(block(w,x,6,z)==f->part[v+1]);
                if(f->locked){
                    CHECK(place(w,x+1,6,z,AIR));circuit_tick(g,1);
                }else CHECK(joinery_use(g,land(w,x,6,z),0));
                CHECK(block(w,x,6,z)==f->part[v]);
            }else if(f->type==JO_SLAB){
                Aim face=land(w,x,6,z);if(j&1)face.py-=2;
                CHECK(joinery_use(g,face,0)&&!selected(g)->kind&&block(w,x,6,z)==f->part[2]);
            }
            Kind other=block(w,u,b,h);
            CHECK(other&&heading(w,address(w,u,b,h))==rot);
            CHECK(place(w,u,b,h,AIR));unjoin(g,u,b,h,other,rot);
            CHECK(!block(w,x,6,z)&&!w->orient.n);
        }
    }
    CHECK(n==328&&iron==8);
    /* A jammed upper half doesn't consume the item or leave a ghost lower half. */
    hold(g,DOOR,2);g->player.yaw=1024;
    CHECK(place(w,55,7,60,STONE)&&!joinery_put(g,land(w,55,5,60),55,6,60));
    CHECK(selected(g)->n==2&&!block(w,55,6,60)&&place(w,55,7,60,AIR));
    CHECK(joinery_put(g,land(w,55,5,60),55,6,60));
    Vec center={UNIT(55),UNIT(6)+EYE,UNIT(60)+HALF};
    CHECK(collision(w,center)&&joinery_use(g,land(w,55,7,60),0)&&!collision(w,center));
    hold(g,DRIVER,1);CHECK(joinery_use(g,land(w,55,6,60),1));
    CHECK(heading(w,address(w,55,7,60))==(1|HINGE_RIGHT));
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(block(w,55,7,60)==OAK_TOP_OPEN&&heading(w,address(w,55,6,60))==(1|HINGE_RIGHT));
    CHECK(!new_run(g,MAP_FRONTIER,0,76142));reset_animals(g);
    int x=w->w/2+5,z=w->l/2+9,y=w->h-5,ox=g->extra.ox,oz=g->extra.oz;
    CHECK(place(w,x,y-1,z,STONE));g->player.yaw=3072;hold(g,DOOR,1);
    CHECK(joinery_put(g,land(w,x,y-1,z),x,y,z));
    int first=address(w,x,y,z);
    for(int j=1;j<=12;j++)CHECK(!frontier_center(g,ox+j*16,oz));
    CHECK(!heading(w,first)&&!heading(w,first+256));
    /* All remaining headings are generated trial stairs/doors at depth.
     * Neither index of the old door may leak into a replacement column. */
    for(unsigned k=0;k<w->orient.n;k++){
        unsigned pos=w->orient.v[k]>>4;
        CHECK((pos%COLUMN_SIZE)/256<=25&&legal_shape(packed_node(w,pos)));
    }
    for(int j=11;j>=0;j--)CHECK(!frontier_center(g,ox+j*16,oz));
    CHECK(block(w,x,y,z)==OAK_BOTTOM&&heading(w,address(w,x,y,z))==3);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FRONTIER,0,76142));
    CHECK(heading(w,address(w,x,y+1,z))==3&&joinery_use(g,land(w,x,y,z),0));
    CHECK(!new_run(g,MAP_FLAT,0,2674));reset_animals(g);ground(g);
    g->player.pitch=0;hold(g,DOOR,1);CHECK(joinery_put(g,land(w,55,5,54),55,6,54));
    CHECK(place(w,55,7,56,COBBLE));
    Aim shot=ray(g);CHECK(shot.kind==OAK_TOP);
    CHECK(use_action(g,0)&&ray(g).kind==COBBLE&&ray(g).pz==55);
    g->player.at.x=UNIT(55)+4096;CHECK(ray(g).kind==OAK_TOP_OPEN);
    CHECK(use_action(g,0)&&block(w,55,6,54)==OAK_BOTTOM);
    g->player.at.x=UNIT(55)+HALF;
    CHECK(edit(g,0)&&!block(w,55,6,54)&&!block(w,55,7,54));
    CHECK(place(w,55,7,54,OAK_HALF));CHECK(ray(g).kind==COBBLE);
    g->player.at.y-=HALF;CHECK(ray(g).kind==OAK_HALF);
    g->player.at.y+=HALF;g->player.pitch=-45;
    CHECK(ray(g).kind==OAK_HALF&&ray(g).py==8);
    hold(g,OAK_HALF,1);CHECK(use_action(g,0)&&variant(block(w,55,7,54))==2);
    CHECK(place(w,57,6,60,OAK_STEP)&&place(w,57,6,61,STONE_STEP)&&aim_shape(w,57,6,61,1));
    Shape s;form_at(w,57,6,60,OAK_STEP,&s);
    CHECK(s.n==2&&s.box[1].lo[0]==8&&s.box[1].lo[2]==8);
    CHECK(place(w,57,6,61,0)&&place(w,57,6,59,STONE_STEP)&&aim_shape(w,57,6,59,3));
    form_at(w,57,6,60,OAK_STEP,&s);
    CHECK(s.n==3&&s.box[2].hi[0]==8&&s.box[2].hi[2]==8);
    CHECK(aim_shape(w,57,6,60,FLIPPED));
    form_at(w,57,6,60,OAK_STEP,&s);CHECK(s.n==2&&s.box[0].lo[1]==8);
    CHECK(place(w,56,6,58,OAK_RAILING)&&place(w,57,6,58,OAK_RAILING)&&place(w,58,6,58,OAK_GATE));
    form_at(w,57,6,58,OAK_RAILING,&s);
    CHECK(s.n==3&&s.box[1].lo[0]==0&&s.box[1].hi[0]==16);
    CHECK(collision(w,(Vec){UNIT(57),UNIT(7)+EYE,UNIT(58)+HALF}));
    CHECK(!collision(w,(Vec){UNIT(57),UNIT(7)+EYE+HALF,UNIT(58)+HALF}));
    CHECK(place(w,58,6,57,CLEAR_PANE)&&place(w,59,6,57,CLEAR_PANE)&&place(w,58,6,56,CLEAR_PANE));
    form_at(w,58,6,57,CLEAR_PANE,&s);CHECK(s.n==2&&s.box[1].lo[2]==0&&s.box[0].hi[0]==16);
    CHECK(!new_run(g,MAP_VILLAGE,0,8942)&&w->orient.n>=275);
    int saved=w->orient.n;unsigned pos=w->orient.v[0]>>4,last=w->orient.v[saved-1];
    int i,j,e;coords(w,pos,&i,&j,&e);CHECK(aim_shape(w,i,j,e,0));
    CHECK(!save_active(g)&&!load_or_create(g,MAP_VILLAGE,0,8942));
    CHECK(w->orient.n==(unsigned)saved-1&&!heading(w,pos)&&heading(w,last>>4)==(last&15));
    puts("PASS selection through open door and slab, joined stair corners, fence jump height, glass, saved roof rotation overrides");
    puts("PASS 328 door, hatch, gate, bed, slab and stair families x4 headings, iron power, pair checks, collision, streamed orientation");
    return 0;
}


/* The same seven items travel through player, cursor, hotbar and stand.
 * Each placement uses one and moving a full stack back out is lossless. */
static int wearable_stacks(Game *g,Stack *display){
    Stack heads={.kind=WITHER_HEAD,.n=7};CHECK(valid_stack(heads));
    go_menu(g,BACKPACK);g->bag[20]=heads;
    CHECK(activate_cell(g,CELL_BAG,20,0,1)&&g->armor[0].n==1&&g->bag[20].n==6);
    CHECK(activate_cell(g,CELL_ARMOR,0,0,0)&&activate_cell(g,CELL_BAG,20,0,0));
    CHECK(g->bag[20].n==7&&!g->held.kind&&!g->armor[0].kind);
    CHECK(activate_cell(g,CELL_BAG,20,0,0)&&activate_cell(g,CELL_ARMOR,0,0,0));
    CHECK(!activate_cell(g,CELL_ARMOR,0,1,0)&&g->armor[0].n==1&&g->held.n==6);
    CHECK(activate_cell(g,CELL_BAG,1,0,0)&&!shortcut(g,CELL_ARMOR,0,1));
    CHECK(activate_cell(g,CELL_ARMOR,0,0,0)&&activate_cell(g,CELL_BAG,1,0,0));
    CHECK(shortcut(g,CELL_ARMOR,0,1)&&g->armor[0].n==1&&g->bag[1].n==6);
    CHECK(shortcut(g,CELL_ARMOR,0,2)&&!g->armor[0].kind&&g->bag[2].n==1);
    go_menu(g,PLAY);set_slot(g,1);
    CHECK(use_action(g,0)&&display->n==1&&selected(g)->n==5);
    CHECK(use_action(g,0)&&display->n==1&&selected(g)->n==5);
    set_slot(g,3);CHECK(use_action(g,1)&&g->menu==CONTAINER);
    CHECK(activate_cell(g,CELL_STORE,0,0,0)&&activate_cell(g,CELL_BAG,1,0,0));
    CHECK(activate_cell(g,CELL_BAG,1,0,1)&&display->n==1&&g->bag[1].n==5);
    CHECK(shortcut(g,CELL_STORE,0,3)&&!display->kind&&g->bag[3].n==1);
    CHECK(g->bag[1].n+g->bag[2].n+g->bag[3].n==7);
    go_menu(g,PLAY);set_slot(g,0);
    g->bag[1]=g->bag[2]=g->bag[3]=(Stack){0};
    return 0;
}
int display_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));ground(g);reset_animals(g);
    Level *w=g->world;
    hold(g,ARMOR_STAND,2);
    CHECK(place(w,55,7,55,STONE)&&!set_rack(g,55,6,55)&&selected(g)->n==2);
    CHECK(place(w,55,7,55,0)&&set_rack(g,55,6,55)&&selected(g)->n==1);
    int i=store_at(w,address(w,55,6,55),0);CHECK(i>=0);
    g->player.pitch=0;g->player.yaw=0;
    CHECK(ray(g).kind==ARMOR_STAND&&ray(g).y==6);
    CHECK(!wearable_stacks(g,w->stores[i].cells));
    for(int j=0;j<7;j++)for(int p=0;p<4;p++){
        hold(g,armor_sets[j][p],1);
        selected(g)->wear=13;selected(g)->style=(j*4+p)*5+1;
        CHECK(add_charm(selected(g),EN_UNBREAKING,3)&&valid_stack(*selected(g)));
        Stack shown=*selected(g),was=w->stores[i].cells[p];
        CHECK(use_action(g,0)&&same_item(w->stores[i].cells[p],shown)&&same_item(was,*selected(g)));
    }
    Stack old=w->stores[i].cells[0];
    hold(g,DRIVER,1);CHECK(use_action(g,0)&&w->stores[i].heat==1);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(w->stores[i].heat==1&&same_item(w->stores[i].cells[0],old)&&valid_stack(old));
    hold(g,0,0);CHECK(use_action(g,0)&&same_item(*selected(g),old)&&!w->stores[i].cells[0].kind);
    CHECK(use_action(g,0)&&!selected(g)->kind);
    CHECK(use_action(g,1)&&g->menu==CONTAINER&&g->active_store==i);
    CHECK(activate_cell(g,CELL_STORE,1,0,0));
    CHECK(!activate_cell(g,CELL_STORE,2,0,0));
    CHECK(activate_cell(g,CELL_BAG,27,0,0));
    g->bag[26]=(Stack){.kind=ELYTRA_ITEM,.n=1,.wear=207};
    CHECK(activate_cell(g,CELL_BAG,26,0,1)&&w->stores[i].cells[1].wear==207);
    CHECK(!activate_cell(g,CELL_BAG,27,0,1));
    go_menu(g,PLAY);ground(g);g->player.pitch=0;
    CHECK(edit(g,0)&&!w->stores[i].pos&&!block(w,55,6,55));
    int found=0,n=0;
    for(int j=0;j<MAX_DROPS;j++){
        Stack a=g->drops[j].stack;
        if(a.kind){found+=same_item(a,old);n+=!!item[a.kind].slot;}
    }
    CHECK(found==1&&n==4);
    CHECK(!new_run(g,MAP_FRONTIER,0,76142));
    int x=w->w/2+5,z=w->l/2+9,y=w->h-5,ox=g->extra.ox,oz=g->extra.oz;
    CHECK(place(w,x,y-1,z,STONE));hold(g,ARMOR_STAND,1);CHECK(set_rack(g,x,y,z));
    *selected(g)=old;CHECK(use_rack(g,land(w,x,y,z),0));
    for(int j=1;j<=12;j++)CHECK(!frontier_center(g,ox+j*16,oz));
    find_displays(w);CHECK(!w->displays.n);
    for(int j=11;j>=0;j--)CHECK(!frontier_center(g,ox+j*16,oz));
    find_displays(w);CHECK(w->displays.n==1);
    CHECK(same_item(w->stores[w->displays.index[0]].cells[0],old));
    puts("PASS 28 worn, trimmed and enchanted armor pieces, elytra, precise selection, slot guards, four intact drops, SD eviction and return");
    return 0;
}


static Store *make_storage(Level *w,int x,int y,int z,Kind k){
    if(!place(w,x,y,z,k))return NULL;
    int j=store_at(w,address(w,x,y,z),1);
    return j<0?NULL:w->stores+j;
}
static Stack *lookfor(Game *g,Kind k){
    for(int i=0;i<BAG;i++)if(g->bag[i].kind==k)return g->bag+i;
    return NULL;
}
/* Check the quick presence filter against the exact placement planner
 * for every supplied recipe. Repeated alternatives share one book icon. */
static int catalog_parity(Game *g){
    unsigned char shown[ITEMS]={0};
    catalog_search(g);
    for(int i=0;i<g->match_count;i++){
        int ix=g->matches[i];Kind kind=recipes[ix].product;
        CHECK(!shown[kind]);shown[kind]=1;
        RecipeView v;
        CHECK(!recipe_preview(g,ix,g->menu==WORKBENCH?3:2,&v));
    }
    for(int i=0;i<RECIPES;i++){
        RecipeView v;
        if(!recipe_preview(g,i,g->menu==WORKBENCH?3:2,&v))CHECK(shown[recipes[i].product]);
    }
    return 0;
}
static int craft_icon(Game *g,Kind kind){
    catalog_search(g);
    for(int i=0;i<g->match_count;i++){
        int recipe=g->matches[i];
        if(recipes[recipe].product==kind)return recipe_place(g,recipe,0,1);
    }
    return 0;
}
static int progression_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2676));ground(g);reset_animals(g);
    memset(g->bag,0,sizeof g->bag);
    CHECK(gain(g,WOOD,5));
    go_menu(g,BACKPACK);g->guide=1;
    for(int i=0;i<5;i++)CHECK(craft_icon(g,PLANK));
    CHECK(possessions(g,PLANK)==20&&craft_icon(g,TABLE)&&craft_icon(g,STICK)&&craft_icon(g,STICK));
    CHECK(possessions(g,PLANK)==12&&possessions(g,STICK)==8&&!craft_icon(g,PICK_WOOD));
    CHECK(!catalog_parity(g));
    go_menu(g,WORKBENCH);g->guide=1;
    CHECK(craft_icon(g,PICK_WOOD)&&gain(g,COBBLE,11));
    CHECK(!catalog_parity(g)&&craft_icon(g,PICK_STONE)&&craft_icon(g,FURNACE));
    CHECK(!possessions(g,COBBLE)&&possessions(g,STICK)==4&&!craft_icon(g,PICK_IRON));
    go_menu(g,PLAY);
    Level *w=g->world;Store *c=make_storage(w,29,6,33,FURNACE);
    CHECK(c&&open_box(g,29,6,33,FURNACE));
    CHECK(gain(g,RAW_IRON,3)&&gain(g,COAL,1));
    CHECK(activate_cell(g,CELL_BAG,lookfor(g,RAW_IRON)-g->bag,0,1));
    CHECK(activate_cell(g,CELL_BAG,lookfor(g,COAL)-g->bag,0,1));
    for(int i=0;i<599;i++)furnaces(g);
    CHECK(c->cells[2].n==2&&c->progress==199&&!g->player.xp);
    furnaces(g);CHECK(c->cells[2].n==3&&activate_cell(g,CELL_STORE,2,0,1));
    CHECK(possessions(g,IRON)==3&&!c->has_xp);
    go_menu(g,WORKBENCH);g->guide=1;
    CHECK(craft_icon(g,PICK_IRON)&&possessions(g,PICK_IRON)==1&&!possessions(g,IRON));
    CHECK(possessions(g,STICK)==2&&possessions(g,PLANK)==9);
    go_menu(g,PLAY);
    puts("PASS recipe filter parity, logs to planks, workbench, sticks, wood and stone picks, furnace and iron pick");
    return 0;
}
static int furnace_collection_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2675));ground(g);reset_animals(g);
    Level *w=g->world;
    int x=34,y=7,z=33;
    Store *c=make_storage(w,x,y,z,FURNACE);
    CHECK(c&&sizeof(*c)==444&&offsetof(Store,xp_twentieths)==442);
    /* A legacy tail containing arbitrary bytes must award nothing. */
    c->recipe_word=RAW_IRON;c->xp_twentieths=64000;
    CHECK(c->recipe==RAW_IRON&&!c->has_xp);
    furnace_collect(g,c);CHECK(g->player.xp==0);
    c->cells[0]=(Stack){.kind=RAW_IRON,.n=10};
    c->cells[1]=(Stack){.kind=COAL,.n=2};
    for(int i=0;i<2000;i++)furnaces(g);
    CHECK(!c->cells[0].n&&c->cells[2].n==10&&c->has_xp&&c->xp_twentieths==140&&!g->player.xp);
    CHECK(c->recipe_word==(RAW_IRON|0x8000u));
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2675));
    c=w->stores+store_at(w,address(w,x,y,z),0);
    CHECK(c->has_xp&&c->xp_twentieths==140&&!g->player.xp);
    CHECK(open_box(g,x,y,z,block(w,x,y,z))&&g->menu==OVEN);
    g->held=(Stack){.kind=COAL,.n=1};
    CHECK(!activate_cell(g,CELL_STORE,2,0,0)&&c->xp_twentieths==140);
    g->held=(Stack){.kind=IRON,.n=62};
    CHECK(activate_cell(g,CELL_STORE,2,0,0)&&g->held.n==64&&c->cells[2].n==8);
    CHECK(g->player.xp==7&&!c->has_xp&&!c->xp_twentieths);
    CHECK(!activate_cell(g,CELL_STORE,2,0,0)&&c->cells[2].n==8);
    g->held=(Stack){0};CHECK(activate_cell(g,CELL_STORE,2,1,0));
    CHECK(g->held.n==4&&c->cells[2].n==4&&g->player.xp==7);
    g->held=(Stack){0};CHECK(shortcut(g,CELL_STORE,2,0));
    CHECK(g->bag[0].kind==IRON&&g->bag[0].n==4&&!c->cells[2].kind&&g->player.xp==7);
    /* The fuel slot accepts just one empty bucket, including a drag.
     * Smelting a river sponge produces the matching water bucket. */
    c->cells[1]=(Stack){0};g->held=(Stack){.kind=BUCKET,.n=3};
    CHECK(bag_click(g,CELL_STORE,1,BTN_LEFT,0)&&bag_finish(g,BTN_LEFT));
    CHECK(c->cells[1].kind==BUCKET&&c->cells[1].n==1&&g->held.n==2);
    CHECK(!activate_cell(g,CELL_STORE,1,0,0));
    g->held=(Stack){0};
    c->cells[0]=(Stack){.kind=SPONGE+2,.n=1};
    for(int i=0;i<200;i++)furnaces(g);
    CHECK(c->cells[1].kind==RIVER_BUCKET&&c->cells[2].kind==SPONGE&&c->xp_twentieths==3);
    go_menu(g,PLAY);
    Store *h=make_storage(w,x,y-1,z,HOPPER);CHECK(h);
    for(int j=0;j<21;j++){g->ticks++;circuit_tick(g,1);}
    CHECK(!c->cells[1].n&&!c->cells[2].n&&h->cells[0].kind==SPONGE&&h->cells[1].kind==RIVER_BUCKET);
    CHECK(c->has_xp&&c->xp_twentieths==3&&g->player.xp==7);
    c->cells[1]=(Stack){.kind=COAL,.n=1};
    for(int j=0;j<12;j++){g->ticks++;circuit_tick(g,1);}
    CHECK(c->cells[1].kind==COAL);
    /* Hopper output retains credit until a manual withdrawal or break. */
    c->xp_twentieths=MAX_FURNACE_CREDIT-1;c->cells[0]=(Stack){.kind=COBBLE,.n=1};
    for(int i=0;i<200;i++)furnaces(g);
    CHECK(c->xp_twentieths==MAX_FURNACE_CREDIT);
    furnace_collect(g,c);
    CHECK(g->player.xp==3207&&!c->has_xp);
    CHECK(open_box(g,x,y,z,block(w,x,y,z)));
    c->cells[0]=(Stack){.kind=COBBLE,.n=62};
    g->bag[0]=(Stack){.kind=COBBLE,.n=11};
    CHECK(activate_cell(g,CELL_BAG,0,0,1)&&g->bag[0].n==9&&c->cells[0].n==64);
    for(int i=0;i<BAG;i++)g->bag[i]=(Stack){.kind=STONE,.n=64};
    c->cells[2]=(Stack){.kind=STONE,.n=7};c->xp_twentieths=20;c->has_xp=1;
    CHECK(!activate_cell(g,CELL_STORE,2,0,1)&&c->cells[2].n==7&&c->has_xp);
    g->bag[6].n=62;CHECK(activate_cell(g,CELL_STORE,2,0,1)&&g->bag[6].n==64);
    CHECK(c->cells[2].n==5&&!c->has_xp&&g->player.xp==3208);
    go_menu(g,PLAY);
    puts("PASS furnace XP on collection, old padding, save and reload, partial stacks, dry sponge, bucket hopper and cap");
    return 0;
}
int freight_test(Game *g){
    CHECK(!progression_test(g)&&!furnace_collection_test(g));
    CHECK(!new_run(g,MAP_FLAT,0,2674));ground(g);reset_animals(g);
    Level *w=g->world;
    int ores=0,foods=0,colors=0;
    for(int i=1;i<ITEMS;i++){
        if(prepare_item(BLAST,i))ores++;
        if(prepare_item(SMOKER,i))foods++;
        if(crate_base[i]==i)colors++;
    }
    CHECK(colors==16&&foods==9&&ores>=56);
    CHECK(prepare_item(BLAST,RAW_IRON)==IRON&&!prepare_item(SMOKER,RAW_IRON));
    CHECK(!prepare_item(BLAST,RAW_COD)&&prepare_item(SMOKER,RAW_COD)==item[RAW_COD].smelt);
    CHECK(!prepare_item(BLAST,COBBLE)&&prepare_item(FURNACE,COBBLE)==STONE);
    Store *blast=make_storage(w,30,6,25,BLAST),*smoke=make_storage(w,31,6,25,SMOKER);
    Store *standard=make_storage(w,33,6,25,FURNACE);
    CHECK(blast&&smoke&&standard&&open_box(g,30,6,25,BLAST)&&g->menu==OVEN);
    memset(g->bag,0,sizeof g->bag);
    hold(g,RAW_COD,1);CHECK(!activate_cell(g,CELL_BAG,0,0,1));
    hold(g,RAW_IRON,2);CHECK(activate_cell(g,CELL_BAG,0,0,1)&&blast->cells[0].n==2);
    hold(g,COAL,1);CHECK(activate_cell(g,CELL_BAG,0,0,1));go_menu(g,PLAY);
    standard->cells[0]=blast->cells[0];standard->cells[1]=blast->cells[1];
    Store *hopper=make_storage(w,31,7,25,HOPPER);
    CHECK(hopper);hopper->cells[0]=(Stack){.kind=RAW_IRON,.n=1};
    for(int j=0;j<10;j++){g->ticks++;circuit_tick(g,1);}
    CHECK(hopper->cells[0].n&&!smoke->cells[0].kind);
    hopper->cells[0]=(Stack){.kind=RAW_COD,.n=1};
    for(int j=0;j<10;j++){g->ticks++;circuit_tick(g,1);}
    CHECK(!hopper->cells[0].n&&smoke->cells[0].kind==RAW_COD);
    smoke->cells[1]=(Stack){.kind=LAVA_BUCKET,.n=1};
    for(int i=0;i<99;i++)furnaces(g);
    CHECK(!blast->cells[2].n&&!smoke->cells[2].n&&smoke->cells[1].kind==BUCKET);
    CHECK(block(w,30,6,25)==BLAST+1&&block(w,31,6,25)==SMOKER+1&&block(w,33,6,25)==FURNACE+1);
    int fuel=blast->heat;CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    blast=w->stores+store_at(w,address(w,30,6,25),0);smoke=w->stores+store_at(w,address(w,31,6,25),0);
    standard=w->stores+store_at(w,address(w,33,6,25),0);
    furnaces(g);CHECK(blast->heat==fuel-2&&blast->cells[2].kind==IRON&&smoke->cells[2].kind==item[RAW_COD].smelt);
    CHECK(!standard->cells[2].n&&standard->progress==100);
    for(int i=0;i<100;i++)furnaces(g);
    CHECK(standard->cells[2].n==1&&blast->cells[2].n==2);
    CHECK(item[COAL].fuel*20-blast->heat==398&&item[COAL].fuel*20-standard->heat==199);
    printf("PASS %d blast and %d smoker inputs, routing, saves at tick 99, 2x fuel rate and throughput\n",ores,foods);
    /* Craft the base box from two drops and a chest. Only the vertical
     * arrangement works. Dye it before packing the first 27 stacks. */
    memset(g->bag,0,sizeof g->bag);g->player.slot=0;
    go_menu(g,WORKBENCH);
    memset(g->grid,0,sizeof g->grid);
    g->grid[0]=g->grid[2]=(Stack){.kind=SHULKER_SHELL,.n=1};
    g->grid[1]=(Stack){.kind=CHEST,.n=1};
    CHECK(match_grid(g,3)<0);
    g->grid[7]=g->grid[2];g->grid[4]=g->grid[1];g->grid[1]=g->grid[0];
    g->grid[0]=g->grid[2]=(Stack){0};
    CHECK(match_grid(g,3)>=0&&g->result.kind==VIOLET_BOX&&craft(g,1));
    CHECK(!g->grid[1].kind&&!g->grid[4].kind&&!g->grid[7].kind&&g->bag[0].kind==VIOLET_BOX);
    g->grid[0]=g->bag[0];g->bag[0]=(Stack){0};
    g->grid[1]=(Stack){.kind=BLACK_DYE+1,.n=1};
    CHECK(match_grid(g,3)>=0&&g->result.kind==BLUE_BOX&&craft(g,1));
    go_menu(g,PLAY);
    CHECK(selected(g)->kind==BLUE_BOX&&place_box(g,55,6,55,BLUE_BOX)&&!selected(g)->kind);
    CHECK(open_box(g,55,6,55,BLUE_BOX));
    Stack pick={.kind=PICK_IRON,.n=1,.wear=123};CHECK(add_charm(&pick,EN_EFFICIENCY,4));
    *selected(g)=pick;CHECK(activate_cell(g,CELL_BAG,0,0,1));
    hold(g,RED_BOX,1);CHECK(!activate_cell(g,CELL_BAG,0,0,1));
    CHECK(activate_cell(g,CELL_BAG,0,0,0)&&!activate_cell(g,CELL_STORE,4,0,0));
    CHECK(activate_cell(g,CELL_BAG,0,0,0));hold(g,0,0);
    for(int j=1;j<27;j++)active_container(g)->cells[j]=(Stack){.kind=GOLD,.n=j};
    go_menu(g,PLAY);
    CHECK(seal_box(g,BLUE_BOX,55,6,55)&&!block(w,55,6,55));
    Stack *blue=lookfor(g,BLUE_BOX);CHECK(blue&&blue->style&&valid_stack(*blue));
    int id=blue->style;
    g->grid[0]=*blue;*blue=(Stack){0};g->grid[1]=(Stack){.kind=RED_DYE,.n=1};
    go_menu(g,BACKPACK);CHECK(match_grid(g,2)>=0&&g->result.kind==RED_BOX&&g->result.style==id&&craft(g,1));
    go_menu(g,PLAY);CHECK(lookfor(g,RED_BOX)&&!lookfor(g,BLUE_BOX));
    CHECK(place(w,54,6,55,ENDER_STORE)&&open_box(g,54,6,55,ENDER_STORE));
    CHECK(!funnel_allowed(ENDER_STORE)&&activate_cell(g,CELL_BAG,lookfor(g,RED_BOX)-g->bag,0,1));
    CHECK(w->personal.ender.cells[0].style==id&&!lookfor(g,RED_BOX));
    go_menu(g,PLAY);CHECK(!switch_region(g,NETHER));
    CHECK(w->personal.ender.cells[0].style==id&&w->personal.sealed[id-1]);
    CHECK(!switch_region(g,OVERWORLD));
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(place(w,53,6,55,ENDER_STORE)&&open_box(g,53,6,55,ENDER_STORE));
    CHECK(activate_cell(g,CELL_STORE,0,0,1)&&!active_container(g)->cells[0].kind);
    go_menu(g,PLAY);CHECK(selected(g)->kind==RED_BOX&&selected(g)->style==id);
    CHECK(place_box(g,55,6,55,RED_BOX)&&!w->personal.sealed[id-1]);
    CHECK(open_box(g,55,6,55,RED_BOX));
    Store *red=active_container(g);CHECK(red&&same_item(red->cells[0],pick));
    for(int j=1;j<27;j++)CHECK(red->cells[j].kind==GOLD&&red->cells[j].n==j);
    go_menu(g,PLAY);
    CHECK(seal_box(g,RED_BOX,55,6,55)&&w->personal.sealed[id-1]);
    for(int j=0;j<RECIPES;j++)if(recipes[j].product==BLUE_BOX){
        g->bag[10]=(Stack){.kind=BLACK_DYE+1,.n=1};
        if(guided_craft(g,j))break;
    }
    CHECK(lookfor(g,BLUE_BOX)&&lookfor(g,BLUE_BOX)->style==id);
    puts("PASS 16 portable box colors, 27 slots, no nesting, both dye recipes, Ender chest, Nether trip and worn Efficiency IV pick");
    return 0;
}

static int touch_house(Game *g,int x,int y,int z){
    return home_use(g,land(g->world,x,y,z),0);
}
int home_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));ground(g);reset_animals(g);
    Level *w=g->world;
    g->player.yaw=1024;hold(g,COPPER_DOOR,1);
    CHECK(joinery_put(g,land(w,30,5,26),30,6,26));
    CHECK(hinge_set(g,30,6,26,1,0));
    Kind orig=block(w,30,6,26);CHECK(variant(orig)==2);
    hold(g,COMB,2);
    CHECK(touch_house(g,30,7,26)&&selected(g)->n==1);
    Kind waxed=block(w,30,6,26);
    CHECK(waxed!=orig&&shape_of(waxed)->part[4]==block(w,30,7,26));
    CHECK(!touch_house(g,30,6,26)&&selected(g)->n==1);
    CHECK(heading(w,address(w,30,7,26))==1&&heading(w,address(w,30,6,26))==1);
    for(int i=0;i<25;i++){g->ticks+=10001;garden_tick(g);}
    CHECK(waxed==block(w,30,6,26));
    hold(g,AXE_WOOD,1);CHECK(touch_house(g,30,6,26)&&block(w,30,6,26)==orig&&selected(g)->wear==1);
    for(int i=0;i<40;i++){g->ticks+=10001;garden_tick(g);}
    Kind oxidized=block(w,30,6,26);
    CHECK(oxidized!=orig&&variant(oxidized)==2&&shape_of(oxidized)->part[4]==block(w,30,7,26));
    for(int i=0;i<3;i++)CHECK(touch_house(g,30,7,26));
    CHECK(block(w,30,6,26)==orig&&selected(g)->wear==4);
    CHECK(place(w,33,6,26,BULB)&&place(w,33,6,27,COMPARE));
    CHECK(place(w,32,6,26,RED_BLOCK));for(int i=0;i<4;i++)circuit_tick(g,1);
    CHECK(external_signal(block(w,33,6,26))==15&&block(w,33,6,27)==COMPARE_ON);
    CHECK(place(w,32,6,26,AIR));circuit_tick(g,1);
    CHECK(external_signal(block(w,33,6,26))==15);
    hold(g,COMB,1);CHECK(touch_house(g,33,6,26)&&external_signal(block(w,33,6,26))==15);
    CHECK(place(w,32,6,26,RED_BLOCK));for(int i=0;i<5;i++)circuit_tick(g,1);
    CHECK(!external_signal(block(w,33,6,26))&&block(w,33,6,27)==COMPARE);
    puts("PASS rising-edge bulbs, comparator feedback, three copper stages, wax, paired open door and axe wear");

    CHECK(place(w,39,6,26,CAULDRON));
    Kind pails[4]={WATER_BUCKET,LAVA_BUCKET,POWDER_BUCKET,RIVER_BUCKET};
    for(int i=0;i<4;i++){
        hold(g,pails[i],1);CHECK(touch_house(g,39,6,26)&&selected(g)->kind==BUCKET);
        CHECK(external_signal(block(w,39,6,26))==3);
        if(!i||i==3){
            hold(g,BOTTLE,1);CHECK(touch_house(g,39,6,26)&&selected(g)->kind==(i?RIVER_FLASK:WATER_BOTTLE));
            CHECK(external_signal(block(w,39,6,26))==2);
            CHECK(touch_house(g,39,6,26)&&selected(g)->kind==BOTTLE);hold(g,BUCKET,1);
        }
        CHECK(touch_house(g,39,6,26)&&selected(g)->kind==pails[i]&&block(w,39,6,26)==CAULDRON);
    }
    CHECK(place(w,37,6,25,CAKE));hold(g,CANDLE,1);
    CHECK(touch_house(g,37,6,25)&&block(w,37,6,25)==CANDLE_CAKE);
    hold(g,FIRESTART,1);CHECK(touch_house(g,37,6,25)&&selected(g)->wear==1);
    CHECK(block(w,37,6,25)==CANDLE_CAKE+1);
    hold(g,0,0);CHECK(touch_house(g,37,6,25)&&block(w,37,6,25)==CANDLE_CAKE);
    g->player.hunger=6;g->player.saturation=g->extra.pack.sat10=0;
    for(int i=6;i>=0;i--){
        CHECK(touch_house(g,37,6,25));
        CHECK(external_signal(block(w,37,6,25))==i*2);
    }
    CHECK(g->player.hunger==20&&g->player.saturation==2&&g->extra.pack.sat10==8&&lookfor(g,CANDLE));
    CHECK(place(w,39,6,25,CANDLE));hold(g,CANDLE,3);
    for(int i=0;i<3;i++)CHECK(touch_house(g,39,6,25));
    hold(g,FIRESTART,1);CHECK(touch_house(g,39,6,25)&&block(w,39,6,25)==CANDLE_ON+3);
    CHECK(place(w,42,6,25,SPONGE)&&place(w,45,6,25,WATER)&&place(w,46,6,25,WATER));
    home_schedule(g,42,6,25,SPONGE);
    CHECK(block(w,42,6,25)==SPONGE&&block(w,45,6,25)==WATER);
    CHECK(place(w,42,6,26,WATER));
    home_schedule(g,42,6,25,SPONGE);
    CHECK(block(w,42,6,25)==SPONGE+1&&!block(w,45,6,25)&&block(w,46,6,25)==WATER);
    puts("PASS seven cake slices, candle stacking and relighting, four cauldron liquids and 7x7x7 sponge boundary");

    CHECK(place(w,46,6,30,CAMP+1)&&place(w,46,9,30,HIVE));
    home_schedule(g,46,9,30,HIVE);g->night=0;g->day_mode=1;
    g->ticks+=1500;garden_tick(g);CHECK(block(w,46,9,30)==HIVE);
    CHECK(place(w,45,6,30,POPPY));
    for(int i=0;i<5;i++){g->ticks+=1500;garden_tick(g);}
    hold(g,MCL_SHEARS,1);int hp=g->player.hp;
    CHECK(touch_house(g,46,9,30)&&selected(g)->wear==1&&g->player.hp==hp);
    CHECK(lookfor(g,COMB)&&lookfor(g,COMB)->n==3);
    for(int i=0;i<5;i++){g->ticks+=1500;garden_tick(g);}
    hold(g,RAW_COD,5);
    for(int i=0;i<5;i++)CHECK(touch_house(g,46,6,30));
    CHECK(selected(g)->n==1);
    for(int i=0;i<300;i++){g->ticks++;furnaces(g);}
    hold(g,SHOVEL,1);CHECK(touch_house(g,46,6,30)&&selected(g)->wear==1);
    for(int i=0;i<360;i++){g->ticks++;furnaces(g);}
    g->player.recovery=0;hold(g,BOTTLE,1);
    CHECK(touch_house(g,46,9,30)&&selected(g)->kind==HONEY&&g->player.hp==hp-10);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    hold(g,FIRESTART,1);CHECK(touch_house(g,46,6,30)&&selected(g)->wear==1);
    for(int i=0;i<294;i++){g->ticks++;furnaces(g);}
    CHECK(store_at(w,address(w,46,6,30),0)>=0);
    for(int i=0;i<6;i++){g->ticks++;furnaces(g);}
    int fish=0;
    for(int i=0;i<MAX_DROPS;i++)if(g->drops[i].stack.kind==item[RAW_COD].smelt)fish+=g->drops[i].stack.n;
    CHECK(fish==4&&store_at(w,address(w,46,6,30),0)<0);
    puts("PASS flowers feed a hive, smoke prevents stings, honey bottles, shearing, four campfire recipes pause and reload");

    CHECK(!switch_region(g,NETHER));w=g->world;
    for(int i=-1;i<=1;i++)for(int j=-1;j<=1;j++){
        place(w,50+i,28,40+j,STONE);
        for(int y=29;y<=31;y++)place(w,50+i,y,40+j,AIR);
    }
    CHECK(place(w,50,29,40,ANCHOR));hold(g,LAMP,2);
    for(int i=0;i<3;i++)CHECK(touch_house(g,50,29,40));
    CHECK(w->personal.anchor.active&&block(w,50,29,40)==ANCHOR+2);
    CHECK(!switch_region(g,OVERWORLD)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(w->personal.anchor.active);
    g->player.hp=0;respawn_player(g);
    CHECK(g->region==NETHER&&g->player.hp==20&&g->player.at.x==UNIT(50)+HALF&&block(w,50,29,40)==ANCHOR+1);
    g->player.hp=0;respawn_player(g);CHECK(g->region==NETHER&&block(w,50,29,40)==ANCHOR);
    g->player.hp=0;respawn_player(g);CHECK(g->region==OVERWORLD&&!w->personal.anchor.active&&g->player.hp==20);
    puts("PASS charged Nether respawn, cross-realm return and empty-anchor fallback");
    return 0;
}

#include "hud.h"
static void type_key(Game *g,int code){
    game_input(g,EV_KEY,code,1);game_input(g,EV_KEY,code,0);
}
int library_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));ground(g);reset_animals(g);
    Level *w=g->world;
    hold(g,QUILL,1);type_key(g,KEY_K);
    CHECK(g->menu==READING&&!g->reading.readonly);
    int id=g->reading.volume;
    CHECK(id==0&&selected(g)->style==1);
    type_key(g,KEY_A);type_key(g,KEY_C);type_key(g,KEY_LEFT);type_key(g,KEY_B);
    type_key(g,KEY_END);type_key(g,KEY_D);type_key(g,KEY_BACKSPACE);
    Volume *v=w->personal.volumes[id];
    CHECK(!strcmp(v->text,"abc")&&v->len==3);
    for(int i=0;i<12;i++){type_key(g,KEY_ENTER);type_key(g,KEY_Z);}
    paint_menu(g);CHECK(g->reading.page==1);
    type_key(g,KEY_PAGEUP);CHECK(!g->reading.page&&!g->reading.cursor);
    type_key(g,KEY_DELETE);CHECK(!strncmp(v->text,"bc\n",3));
    type_key(g,KEY_ESC);CHECK(g->menu==PLAY);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(edition(w,*selected(g))->len==26);
    CHECK(book_use(g,(Aim){0},0));
    game_input(g,EV_KEY,KEY_LEFTCTRL,1);type_key(g,KEY_S);game_input(g,EV_KEY,KEY_LEFTCTRL,0);
    type_key(g,KEY_ENTER);CHECK(g->reading.signing&&g->menu==READING);
    type_key(g,KEY_ESC);CHECK(!g->reading.signing);
    page_action(g,PAGE_SIGN);type_key(g,KEY_A);type_key(g,KEY_B);type_key(g,KEY_ENTER);
    CHECK(selected(g)->kind==WRITTEN&&g->menu==PLAY);
    const Volume *saved=edition(w,*selected(g));
    CHECK(saved&&!strcmp(saved->title,"ab")&&saved->signed_text&&saved->author[0]);
    CHECK(book_use(g,(Aim){0},0)&&g->reading.readonly);
    type_key(g,KEY_DELETE);type_key(g,KEY_BACKSPACE);type_key(g,KEY_S);type_key(g,KEY_ESC);
    saved=edition(w,*selected(g));
    CHECK(saved&&saved->len==26&&!strncmp(saved->text,"bc\n",3));
    Stack src=*selected(g);hold(g,0,0);go_menu(g,WORKBENCH);
    g->grid[0]=src;g->grid[2]=g->grid[7]=(Stack){.kind=QUILL,.n=1};
    CHECK(match_grid(g,3)>=0&&g->result.n==2&&g->result.style==65);
    CHECK(craft(g,1)&&g->grid[0].kind==WRITTEN&&!g->grid[7].n);
    CHECK(lookfor(g,WRITTEN)&&lookfor(g,WRITTEN)->style==65&&lookfor(g,WRITTEN)->n==2);
    Stack copy=*lookfor(g,WRITTEN);
    int idx=-1;
    for(int i=0;i<RECIPES;i++)if(recipes[i].product==WRITTEN&&recipes[i].n==1)idx=i;
    CHECK(idx>=0&&gain(g,QUILL,1)&&guided_craft(g,idx));
    int count=0;
    for(int i=0;i<BAG;i++)if(g->bag[i].kind==WRITTEN&&g->bag[i].style==129)count+=g->bag[i].n;
    CHECK(count==1&&copy.n==2);
    g->grid[0]=(Stack){.kind=WRITTEN,.n=1,.style=129};
    g->grid[1]=(Stack){.kind=QUILL,.n=1};CHECK(match_grid(g,3)<0);
    g->grid[0]=src;g->grid[1].style=2;CHECK(match_grid(g,3)<0);
    memset(g->grid,0,sizeof g->grid);memset(g->bag,0,sizeof g->bag);go_menu(g,PLAY);
    CHECK(place(w,28,6,31,CARVED_SHELF));
    for(int i=0;i<6;i++){
        hold(g,BOOK,1);if(i==2)*selected(g)=src;
        CHECK(shelf_slot(g,land(w,28,6,31),i));
        CHECK(!selected(g)->n&&library_signal(w,address(w,28,6,31))==i+1);
    }
    CHECK(block(w,28,6,31)==CARVED_SHELF+63);
    CHECK(!switch_region(g,NETHER)&&!switch_region(g,OVERWORLD)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(shelf_slot(g,land(w,28,6,31),2)&&selected(g)->style==1);
    CHECK(block(w,28,6,31)==CARVED_SHELF+59);
    CHECK(!strcmp(edition(w,*selected(g))->title,"ab"));
    CHECK(place(w,28,7,31,HOPPER));int slot=store_at(w,address(w,28,7,31),1);CHECK(slot>=0);
    Store *hopper=w->stores+slot;
    hopper->cells[0]=(Stack){.kind=STONE,.n=1};hopper->cells[1]=(Stack){.kind=BOOK,.n=3};
    for(int j=0;j<10;j++){g->ticks++;circuit_tick(g,1);}
    CHECK(hopper->cells[0].n==1&&hopper->cells[1].n==2&&block(w,28,6,31)==CARVED_SHELF+63);
    CHECK(library_signal(w,address(w,28,6,31))==3);
    CHECK(place(w,32,6,31,LECTERN)&&book_use(g,land(w,32,6,31),0));
    CHECK(!selected(g)->n&&block(w,32,6,31)==LECTERN+1);
    CHECK(book_use(g,land(w,32,6,31),0));paint_menu(g);
    CHECK(g->reading.readonly&&library_signal(w,address(w,32,6,31))==1);
    type_key(g,KEY_PAGEDOWN);CHECK(library_signal(w,address(w,32,6,31))==15);
    type_key(g,KEY_ESC);CHECK(book_use(g,land(w,32,6,31),0)&&g->reading.page==1);
    type_key(g,KEY_T);CHECK(g->menu==PLAY&&selected(g)->kind==WRITTEN&&block(w,32,6,31)==LECTERN);
    puts("PASS keyboard edits, two pages, immutable signatures, two copy generations, shelf, hopper, lectern signal and realm travel");
    hold(g,QUILL,1);CHECK(book_use(g,(Aim){0},0));
    id=g->reading.volume;v=w->personal.volumes[id];
    memset(v->text,'\n',MAX_PAGES_TEXT);v->len=MAX_PAGES_TEXT;
    g->reading.cursor=MAX_PAGES_TEXT;
    type_key(g,KEY_B);paint_menu(g);CHECK(v->len==MAX_PAGES_TEXT);
    type_key(g,KEY_BACKSPACE);type_key(g,KEY_B);type_key(g,KEY_ESC);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(edition(w,*selected(g))->text[MAX_PAGES_TEXT-1]=='b');
    CHECK(book_use(g,(Aim){0},0));
    for(int j=0;j<BOOK_TITLE+4;j++){
        if(!j)page_action(g,PAGE_SIGN);
        type_key(g,KEY_W);
    }
    paint_menu(g);type_key(g,KEY_ENTER);
    CHECK(strlen(edition(w,*selected(g))->title)==BOOK_TITLE);
    puts("PASS 12800-character book, last blank line, last-byte edit, 64-character title, save and reopen");
    return 0;
}

static int make_sign(Game *g,int x,int y,int z,int face,Kind kind){
    Level *w=g->world;
    static const int px[]={0,1,0,-1,0,0},pz[]={1,0,-1,0,0,0},py[]={0,0,0,0,-1,1};
    int a=x+px[face],b=y+py[face],c=z+pz[face];
    place(w,a,b,c,STONE);
    hold(g,kind,1);
    return hang_board(g,land(w,a,b,c),x,y,z);
}
int lettering_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));ground(g);reset_animals(g);
    Level *w=g->world;
    for(int x=0;x<12;x++){
        int hanging=-1;
        for(Kind k=HANG_SIGN;k<POST_SIGN;k++)if(k==sign_item(k)&&sign_wood(k)==x)hanging=k;
        CHECK(hanging>=0);
        for(int f=0;f<4;f++){
            int u=12+3*x,v=18+f*4;
            Kind id=f<2?WALL_SIGN+x:hanging;
            CHECK(make_sign(g,u,7,v,f==0?0:f==1?4:f==2?1:5,id));
            CHECK(g->menu==SIGN_EDIT&&sign_item(block(w,u,7,v))==id);
            CHECK(!selected(g)->kind);
            CHECK(block(w,u,7,v)==(f==0?WALL_SIGN+x:f==1?POST_SIGN+x:f==2?HANG_SIDE+x:hanging));
            type_key(g,KEY_ESC);CHECK(g->menu==PLAY);
        }
    }
    CHECK(make_sign(g,55,7,55,4,WALL_SIGN+8)&&g->menu==SIGN_EDIT);
    int index=address(w,55,7,55),si=store_at(w,index,0);CHECK(si>=0);
    Store *s=w->stores+si;Plaque *p=sign_text(w,s);CHECK(p);
    type_key(g,KEY_A);type_key(g,KEY_C);type_key(g,KEY_LEFT);type_key(g,KEY_B);
    type_key(g,KEY_ENTER);
    for(int j=0;j<46;j++)type_key(g,KEY_F);
    paint_menu(g);type_key(g,KEY_ENTER);
    CHECK(g->menu==PLAY&&!strcmp(p->side[0].line[0],"abc")&&strlen(p->side[0].line[3])==15);
    Aim post=land(w,55,7,55);
    CHECK(board_use(g,post,0));type_key(g,KEY_BACKSPACE);type_key(g,KEY_ESC);
    CHECK(!strcmp(p->side[0].line[0],"abc"));
    for(int i=1;i<16;i++){
        hold(g,BLACK_DYE+i,1);CHECK(board_use(g,post,0)&&p->side[0].tint==(i==14?0:i)&&!selected(g)->kind);
    }
    hold(g,GLOW_INK,1);CHECK(board_use(g,post,0)&&p->side[0].glow);
    hold(g,INK_SAC,1);CHECK(board_use(g,post,0)&&!p->side[0].glow);
    g->player.at.z=UNIT(59);
    CHECK(board_use(g,post,0)&&g->writing.side==1);
    type_key(g,KEY_Z);type_key(g,KEY_KPENTER);
    CHECK(!strcmp(p->side[1].line[0],"z"));
    hold(g,COMB,1);CHECK(board_use(g,post,0)&&p->wax);
    CHECK(board_use(g,post,0)&&g->menu==PLAY);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    p=sign_text(w,w->stores+si);CHECK(p&&p->wax&&p->side[0].tint==15&&!strcmp(p->side[1].line[0],"z"));
    int token=w->stores[si].heat-1;
    CHECK(place(w,55,7,55,AIR)&&!w->personal.signs[token]&&!w->stores[si].pos);
    for(int f=0;f<6;f++){
        int x=13+4*f;
        CHECK(make_sign(g,x,8,42,f,FRAME_ITEM+(f&1)));
        int h=address(w,x,8,42);
        CHECK(heading(w,h)==(unsigned)f);
        Aim a=land(w,x,8,42);
        hold(g,PICK_DIAMOND,1);selected(g)->wear=248;
        CHECK(board_use(g,a,0)&&frame_signal(w,h)==1&&!selected(g)->kind);
        for(int t=1;t<=8;t++)CHECK(board_use(g,a,0)&&frame_signal(w,h)==1+(t&7));
        CHECK(board_use(g,a,1)&&frame_signal(w,h)==0);
        CHECK(lookfor(g,PICK_DIAMOND)&&lookfor(g,PICK_DIAMOND)->wear==248);
    }
    memset(g->bag,0,sizeof g->bag);
    Aim a=land(w,13,8,42);int pos=address(w,13,8,42);
    hold(g,QUILL,1);CHECK(book_use(g,(Aim){0},0));
    type_key(g,KEY_F);type_key(g,KEY_ESC);g->creative=1;
    CHECK(board_use(g,a,0)&&!selected(g)->kind&&drop_art(g,pos,g->player.at));
    CHECK(edition(w,*selected(g))&&!strcmp(edition(w,*selected(g))->text,"f"));
    Kind crate=403;g->creative=0;
    hold(g,crate,1);CHECK(place_box(g,42,8,42,crate));
    int slot=store_at(w,address(w,42,8,42),0);CHECK(slot>=0);
    w->stores[slot].cells[3]=(Stack){.kind=DIAMOND,.n=33};
    CHECK(seal_box(g,crate,42,8,42));
    CHECK(selected(g)->kind==crate&&selected(g)->style);
    g->creative=1;
    CHECK(board_use(g,a,0)&&!selected(g)->kind);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,1,2674));
    CHECK(drop_art(g,pos,g->player.at)&&selected(g)->style&&place_box(g,42,8,42,crate));
    slot=store_at(w,address(w,42,8,42),0);CHECK(slot>=0&&w->stores[slot].cells[3].n==33);
    puts("PASS 12 wood sets, wall/post/hanging signs, two sides, wax, glow, six mounts, eight rotations, draft and filled shulker in frames");
    return 0;
}


static int wall_target(Game *g,int x,int y,int z,int turn,int art){
    int u=x+(turn==1)-(turn==3),v=z+(turn==0)-(turn==2);
    static const int ox[]={1,0,-1,0},oz[]={0,-1,0,1};
    for(int i=-2;i<=2;i++)for(int h=-1;h<=2;h++)place(g->world,u+ox[turn]*i,y+h,v+oz[turn]*i,SP_WOOD);
    hold(g,PAINTING,1);
    if(!open_gallery(g,land(g->world,u,y,v),x,y,z)||g->menu!=GALLERY||
        g->gallery.space!=(1u<<PICTURES)-1)return 0;
    g->selected=art;paint_menu(g);
    type_key(g,KEY_ENTER);
    return g->menu==PLAY&&picture_at(g->world,x,y,z,NULL)==art;
}
int paintings_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));ground(g);reset_animals(g);
    Level *w=g->world;
    memset(g->bag,0,sizeof g->bag);
    int seen=0;
    for(int d=0;d<4;d++)for(int n=0;n<PICTURES;n++){
        int x=16+10*d,z=32,y=8;
        CHECK(wall_target(g,x,y,z,d,n)&&!selected(g)->kind);
        int slot;CHECK(picture_at(w,x,y,z,&slot)==n);
        int a,b,c;coords(w,w->stores[slot].pos-1,&a,&b,&c);
        int r=collection[n].width-1;
        int u=a+(d==0?r:d==2?-r:0),v=c+(d==1?-r:d==3?r:0);
        CHECK(picture_at(w,u,b+collection[n].height-1,v,NULL)==n);
        CHECK(remove_picture(g,u,b+collection[n].height-1,v));
        CHECK(!block(w,x,y,z)&&!block(w,a,b,c)&&selected(g)->kind==PAINTING&&selected(g)->n==1);
        CHECK(!w->stores[slot].pos);seen++;
    }
    CHECK(place(w,60,6,18,PLANK));
    CHECK(open_gallery(g,land(w,60,6,18),60,6,17)&&g->gallery.space==127);
    CHECK(!install_picture(g,26)&&selected(g)->kind==PAINTING);
    type_key(g,KEY_ESC);
    CHECK(wall_target(g,24,8,23,2,26));
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    CHECK(picture_at(w,26,7,23,NULL)==26&&picture_at(w,22,9,23,NULL)==26);
    CHECK(place(w,22,7,22,AIR));check_support(g,22,7,22);
    CHECK(!block(w,26,7,23)&&!block(w,22,9,23)&&lookfor(g,PAINTING)&&lookfor(g,PAINTING)->n==1);
    CHECK(!new_run(g,MAP_FRONTIER,0,76316));reset_animals(g);
    int x=80,y=w->h-6,z=80,ox=g->extra.ox,oz=g->extra.oz;
    CHECK(wall_target(g,x,y,z,0,26));
    CHECK(make_sign(g,78,y,76,0,WALL_SIGN+10));
    type_key(g,KEY_T);type_key(g,KEY_KPENTER);
    for(int i=1;i<=12;i++)CHECK(!frontier_center(g,ox+i*16,oz));
    for(int i=11;i>=0;i--)CHECK(!frontier_center(g,ox+i*16,oz));
    CHECK(picture_at(w,x-2,y-1,z,NULL)==26&&picture_at(w,x+2,y+1,z,NULL)==26);
    int si=store_at(w,address(w,78,y,76),0);CHECK(si>=0);
    Plaque *p=sign_text(w,w->stores+si);CHECK(p&&p->side[0].line[0][0]=='t');
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FRONTIER,0,76316));
    si=store_at(w,address(w,78,y,76),0);CHECK(si>=0);
    p=sign_text(w,w->stores+si);CHECK(p&&p->side[0].line[0][0]=='t');
    CHECK(picture_at(w,x,y,z,NULL)==26);
    printf("PASS %d paintings on four orientations, 1x1 size limit, single return, support loss, two-column mural and sign on SD reload\n",seen);
    return 0;
}


static void pulse_box(Game *g,int ticks){
    for(int i=0;i<ticks;i++){g->ticks++;circuit_tick(g,1);}
}
int coffer_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));ground(g);reset_animals(g);
    Level *w=g->world;
    const int dx[]={1,0,-1,0},dz[]={0,-1,0,1};
    memset(g->bag,0,sizeof g->bag);
    for(int r=0;r<4;r++){
        g->player.yaw=r*1024;
        int x=31+r*8,z=48,X=x+dx[r],Z=z+dz[r];
        hold(g,CHEST,3);
        CHECK(place_chest(g,X,6,Z,CHEST)&&place_chest(g,x,6,z,CHEST));
        int a=address(w,x,6,z),b=address(w,X,6,Z);
        CHECK(w->blocks[a]==CHEST+1&&w->blocks[b]==CHEST+2);
        CHECK(chest_neighbour(w,a)==b&&chest_neighbour(w,b)==a);
        CHECK(heading(w,a)==(unsigned)r&&heading(w,b)==(unsigned)r);
        CHECK(place_chest(g,X+dx[r],6,Z+dz[r],CHEST)&&!selected(g)->n);
        CHECK(block(w,X+dx[r],6,Z+dz[r])==CHEST);
        CHECK(open_box(g,X,6,Z,CHEST+2));
        Store *left=active_container(g),*right=second_container(g,left);
        CHECK(left&&right&&left->pos-1==a&&right->pos-1==b);
        for(int j=0;j<27;j++)left->cells[j]=(Stack){.kind=GOLD,.n=64};
        left->cells[2].n=61;
        hold(g,GOLD,64);CHECK(activate_cell(g,CELL_BAG,g->player.slot,0,1));
        CHECK(!selected(g)->n&&left->cells[2].n==64&&right->cells[0].n==61);
        CHECK(activate_cell(g,CELL_STORE,27,1,0)&&g->held.n==31&&right->cells[0].n==30);
        CHECK(activate_cell(g,CELL_STORE,53,0,0)&&right->cells[26].n==31);
        CHECK(!activate_cell(g,CELL_STORE,54,0,0));
        go_menu(g,PLAY);
        CHECK(place(w,X,7,Z,STONE)&&!open_box(g,x,6,z,CHEST+1)&&g->menu==PLAY);
        CHECK(place(w,X,7,Z,AIR));
    }
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,2674));
    for(int r=0;r<4;r++){
        int x=31+r*8,z=48,X=x+dx[r],Z=z+dz[r];
        CHECK(open_box(g,x,6,z,CHEST+1));
        Store *a=active_container(g),*b=second_container(g,a);
        CHECK(a&&b&&b->cells[26].n==31&&b->cells[0].n==30&&a->cells[2].n==64);
        for(int j=0;j<27;j++)b->cells[j]=(Stack){.kind=GOLD,.n=64};
        a->cells[0].n=63;b->cells[0].n=63;
        hold(g,GOLD,3);
        CHECK(!activate_cell(g,CELL_BAG,g->player.slot,0,1));
        CHECK(a->cells[0].n==63&&b->cells[0].n==63&&selected(g)->n==3);
        hold(g,GOLD,2);CHECK(activate_cell(g,CELL_BAG,g->player.slot,0,1));
        CHECK(a->cells[0].n==64&&b->cells[0].n==64);
        memset(b->cells,0,sizeof b->cells);go_menu(g,PLAY);
        if(!r){
            CHECK(place(w,X,6,Z+1,COMPARE));pulse_box(g,6);
            Device *cmp=device_at(w,address(w,X,6,Z+1));CHECK(cmp&&cmp->signal==8);
            Store *hopper=make_storage(w,X,5,Z,HOPPER);CHECK(hopper);
            pulse_box(g,1);CHECK(hopper->cells[0].kind==GOLD&&a->cells[0].n==63);
            a->cells[0].n=64;
            Store *in=make_storage(w,x,7,z,HOPPER);CHECK(in);
            in->cells[0]=(Stack){.kind=APPLE,.n=1};pulse_box(g,1);
            CHECK(!in->cells[0].n&&b->cells[0].kind==APPLE);
        }
        CHECK(place(w,x,6,z,AIR)&&block(w,X,6,Z)==CHEST);
        CHECK(heading(w,address(w,X,6,Z))==(unsigned)r);
        if(!r)CHECK(b->cells[0].kind==APPLE);
    }
    g->player.yaw=0;hold(g,TRAPPED,2);
    CHECK(place_chest(g,41,6,35,TRAPPED)&&place_chest(g,42,6,35,TRAPPED));
    CHECK(place(w,43,6,35,RED_LAMP)&&place(w,40,6,35,RED_LAMP));
    CHECK(open_box(g,41,6,35,TRAPPED+1));
    CHECK(block(w,40,6,35)==RED_LIT&&block(w,43,6,35)==RED_LIT);
    go_menu(g,PLAY);
    CHECK(block(w,40,6,35)==RED_LAMP&&block(w,43,6,35)==RED_LAMP);
    puts("PASS four chest headings and split, 54 slots across reload, blocked lid, atomic capacity, two-sided hoppers, comparator 8 and trapped redstone");
    return 0;
}


static void paint_grid(Game *g,Stack flag,int color,int k){
    memset(g->grid,0,sizeof g->grid);
    const Motif *m=motifs+k;
    Stack dye={.kind=BLACK_DYE+color,.n=1};
    if(m->card){
        g->grid[0]=flag;g->grid[1]=dye;g->grid[2]=(Stack){.kind=m->source,.n=1};
        return;
    }
    int first=-1;
    for(int j=0;j<9;j++){
        if(m->shape>>j&1)g->grid[j]=dye;
        else if(first<0)first=j;
    }
    if(first>=0)g->grid[first]=flag;
}
int silk_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,3724));ground(g);reset_animals(g);
    Level *w=g->world;
    CHECK(place(w,39,6,40,LOOM));
    Aim a={.x=39,.y=6,.z=40,.kind=LOOM,.valid=1};
    Stack black={.kind=BANNER,.n=1};
    for(int k=0;k<MOTIFS;k++){
        int color=(k+3)&15;
        memset(g->bag,0,sizeof g->bag);g->bag[0]=black;
        g->bag[1]=(Stack){.kind=BLACK_DYE+color,.n=1};
        if(motifs[k].card)g->bag[2]=(Stack){.kind=motifs[k].card,.n=1};
        CHECK(open_station(g,a)&&g->menu==WEAVING);
        if(k<BASIC_MOTIFS)g->loom.motif=k;
        else CHECK(loom_select(g,2)&&g->loom.motif==k);
        CHECK(weave_take(g)&&!g->bag[1].kind&&g->bag[2].kind==motifs[k].card);
        Stack flag=g->bag[0];const Silk *s=silk_of(w,flag);
        CHECK(s&&layer_count(s)==1&&s->layer[0]==((k+1)<<4|color)&&valid_stack(flag));
        go_menu(g,WORKBENCH);paint_grid(g,black,color,k);
        CHECK(match_grid(g,3)>=0&&same_item(g->result,flag));
        CHECK(craft(g,1)&&g->bag[0].n==2&&w->personal.fabric.n==(unsigned)k+1);
        go_menu(g,PLAY);
    }
    memset(g->bag,0,sizeof g->bag);g->bag[0]=black;
    g->bag[1]=(Stack){.kind=RED_DYE,.n=13};CHECK(open_station(g,a));
    for(int j=0;j<SILK_LAYERS;j++){
        g->loom.motif=31-j;
        CHECK(weave_take(g)&&layer_count(silk_of(w,g->bag[0]))==j+1);
    }
    CHECK(!weave_take(g)&&g->bag[1].n==1);
    Stack full=g->bag[0];go_menu(g,WORKBENCH);memset(g->bag,0,sizeof g->bag);
    g->grid[0]=black;g->grid[1]=full;
    CHECK(match_grid(g,3)>=0&&g->result.style==full.style&&craft(g,64)==1);
    CHECK(g->grid[1].style==full.style&&g->bag[0].style==full.style);
    g->grid[0]=(Stack){.kind=SHIELD,.n=1,.wear=31};
    CHECK(add_charm(&g->grid[0],EN_UNBREAKING,2));
    CHECK(match_grid(g,3)>=0&&fabric_color(g->result.kind)==0&&craft(g,1));
    Stack decorated=g->bag[1];
    CHECK(valid_stack(decorated)&&decorated.style==full.style&&decorated.wear==31&&bonus(decorated,EN_UNBREAKING)==2);
    go_menu(g,PLAY);g->player.slot=0;
    CHECK(place(w,44,6,40,CAULDRON+9));
    CHECK(wash_banner(g,(Aim){.kind=CAULDRON+9,.x=44,.y=6,.z=40,.valid=1}));
    CHECK(block(w,44,6,40)==CAULDRON+5&&layer_count(silk_of(w,g->bag[0]))==11);
    CHECK(layer_count(silk_of(w,g->bag[1]))==SILK_LAYERS);
    Aim ground_hit={41,5,40,41,6,40,1,block(w,41,5,40),ONE};
    CHECK(raise_banner(g,ground_hit)&&block(w,41,6,40)==STANDING_FLAG);
    g->player.at=(Vec){UNIT(41)+HALF,UNIT(7)+HALF,UNIT(38)};
    g->player.yaw=g->player.pitch=0;
    CHECK(display_aim(g,(Aim){0}).kind==STANDING_FLAG);ground(g);
    CHECK(place(w,40,7,41,PLANK));g->bag[0]=full;
    Aim wall={40,7,41,40,7,40,1,PLANK,ONE};
    CHECK(raise_banner(g,wall)&&block(w,40,7,40)==HANGING_FLAG);
    CHECK(!switch_region(g,NETHER)&&layer_count(silk_of(w,g->bag[1]))==12);
    CHECK(!switch_region(g,OVERWORLD)&&!save_active(g)&&!load_or_create(g,MAP_FLAT,0,3724));
    CHECK(same_item(g->bag[1],decorated)&&layer_count(silk_of(w,decorated))==12);
    CHECK(take_banner(g,41,6,40)&&layer_count(silk_of(w,g->bag[0]))==11);
    CHECK(place(w,40,7,41,AIR));check_support(g,40,7,41);
    CHECK(!block(w,40,7,40)&&same_item(g->bag[2],full));
    go_menu(g,WORKBENCH);
    g->grid[0]=black;g->grid[1]=(Stack){.kind=RED_DYE,.n=1};g->grid[2]=(Stack){.kind=BLACK_DYE,.n=1};
    CHECK(match_grid(g,3)<0);
    g->grid[0]=g->grid[1]=g->grid[2]=(Stack){0};
    go_menu(g,PLAY);
    for(int j=0;j<BAG;j++)g->bag[j]=(Stack){.kind=STONE,.n=64};
    g->bag[0]=(Stack){.kind=BANNER+2,.n=2};g->bag[1]=(Stack){.kind=RED_DYE,.n=2};
    unsigned count=w->personal.fabric.n;
    CHECK(open_station(g,a)&&!weave_take(g)&&w->personal.fabric.n==count);
    CHECK(g->bag[0].n==2&&g->bag[1].n==2);
    puts("PASS 42 loom and crafting motifs, 16 dyes, 12 layers, non-destructive copy, washing, shield wear, placement, Nether and reload");
    return 0;
}


int pottery_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,511));ground(g);reset_animals(g);
    Level *w=g->world;g->player.slot=0;
    memset(g->bag,0,sizeof g->bag);
    Aim a={.valid=1,.x=55,.y=6,.z=55,.kind=FLOWER_POT};
    hold(g,FLOWER_POT,1);CHECK(put_ceramic(g,55,6,55)&&!selected(g)->n);
    for(int j=1;j<=POTTED;j++){
        hold(g,potted[j],1);
        CHECK(use_ceramic(g,a)&&!selected(g)->n&&block(w,55,6,55)==FLOWER_POT+j);
        CHECK(plant_tile(FLOWER_POT+j));
        Aim b=a;b.kind+=j;
        CHECK(use_ceramic(g,b)&&selected(g)->kind==potted[j]&&block(w,55,6,55)==FLOWER_POT);
    }
    hold(g,POPPY,1);CHECK(use_ceramic(g,a));
    CHECK(place(w,55,5,55,AIR));check_support(g,55,5,55);
    CHECK(!block(w,55,6,55)&&lookfor(g,FLOWER_POT)&&lookfor(g,POPPY));
    CHECK(place(w,55,5,55,GRASS));
    go_menu(g,WORKBENCH);
    int recipe=-1;
    for(int j=0;j<=SHERDS;j++){
        for(int k=0;k<4;k++)g->grid[2*k+1]=(Stack){.kind=clay_piece((j+k)%24),.n=1};
        recipe=match_grid(g,3);
        CHECK(recipe>=0&&recipe<RECIPES&&g->result.kind==DECORATED_POT&&valid_stack(g->result));
        unsigned v=pottery(g->result);
        CHECK((v&31)==(unsigned)j&&((v>>5)&31)==(j+2u)%24&&((v>>10)&31)==(j+3u)%24&&(v>>15)==(j+1u)%24);
        if(j&&scene&&(scene->detail&1))CHECK(pot_tile(j)!=pot_tile(0));
    }
    CHECK(!valid_stack((Stack){.kind=DECORATED_POT,.n=1,.wear=24}));
    CHECK(!valid_stack((Stack){.kind=DECORATED_POT,.n=1,.style=16}));
    memset(g->bag,0,sizeof g->bag);
    Stack chosen=g->result;CHECK(craft(g,1)&&same_item(g->bag[0],chosen));
    for(int i=0;i<4;i++)g->bag[1+i]=(Stack){.kind=clay_piece((i+23)%24),.n=1};
    CHECK(guided_craft(g,recipe)&&g->bag[0].n==2&&same_item(g->bag[0],chosen));
    go_menu(g,PLAY);g->player.pitch=-206;
    CHECK(put_ceramic(g,55,6,55));
    a.kind=DECORATED_POT;
    int pos=address(w,55,6,55),slot=store_at(w,pos,0);
    CHECK(slot>=0&&w->stores[slot].heat==chosen.wear&&w->stores[slot].progress==chosen.style);
    g->player.slot=1;hold(g,EMERALD,64);
    for(int i=0;i<64;i++)CHECK(use_ceramic(g,a));
    CHECK(!selected(g)->kind&&w->stores[slot].cells[0].n==64);
    hold(g,LAPIS,1);CHECK(use_ceramic(g,a)&&selected(g)->kind==LAPIS);
    CHECK(place(w,55,6,56,COMPARE));
    for(int i=0;i<8;i++){g->ticks++;circuit_tick(g,1);}
    Device *d=device_at(w,address(w,55,6,56));
    CHECK(d&&d->signal==15);
    CHECK(place(w,55,5,55,HOPPER));
    for(int i=0;i<9;i++){g->ticks++;circuit_tick(g,1);}
    int hop=store_at(w,address(w,55,5,55),0);
    CHECK(hop>=0&&w->stores[hop].cells[0].kind==EMERALD&&w->stores[slot].cells[0].n<64);
    g->player.slot=0;g->player.yaw=1024;CHECK(put_ceramic(g,54,6,55));
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,511));
    int turn=address(w,54,6,55);
    int reload=store_at(w,turn,0);
    CHECK(reload>=0&&heading(w,turn)==1&&w->stores[reload].heat==chosen.wear);
    ground(g);g->player.pitch=-206;
    hold(g,PICK_DIAMOND,1);CHECK(add_charm(selected(g),EN_SILK_TOUCH,1));
    CHECK(ray(g).kind==DECORATED_POT&&edit(g,0));
    Stack *intact=lookfor(g,DECORATED_POT);
    CHECK(intact&&same_item(*intact,chosen)&&store_at(w,pos,0)<0);
    g->player.at.x-=ONE;hold(g,PICK_DIAMOND,1);
    CHECK(edit(g,0)&&lookfor(g,BRICK_ITEM)&&lookfor(g,clay_piece(23))&&lookfor(g,clay_piece(1))&&lookfor(g,clay_piece(2)));
    for(int n=0;n<2;n++){
        Kind base=n?SUSP_SAND:SUSP_GRAVEL;
        hold(g,BRUSH,1);a.kind=base;CHECK(place(w,55,6,55,a.kind));
        for(int i=0;i<4;i++){
            CHECK(gear_use(g,a,0));a.kind++;
            CHECK(block(w,55,6,55)==(i>=3?(n?SAND:GRAVEL):a.kind));
        }
        CHECK(used(*selected(g))==1);
    }
    puts("PASS 23 sherds, 36 potted plants, decorated pot facing, one-slot hopper, comparator 15, silk and ordinary drops, brush wear and SD reload");
    return 0;
}


int jukebox_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,732));ground(g);reset_animals(g);
    Level *w=g->world;
    Aim a={.valid=1,.x=55,.y=6,.z=55,.kind=JUKEBOX};
    CHECK(place(w,55,6,55,JUKEBOX)&&place(w,55,6,56,COMPARE));
    int p=address(w,55,6,55),slot=store_at(w,p,1);CHECK(slot>=0);
    Store *s=w->stores+slot;memset(g->bag,0,sizeof g->bag);
    hold(g,BRICK_ITEM,1);CHECK(play_record(g,a)&&selected(g)->kind==BRICK_ITEM&&!disc_signal(s));
    for(int i=0;i<SONGS;i++){
        Kind k=FIRST_DISC+i;hold(g,k,1);CHECK(play_record(g,a)&&!selected(g)->kind);
        for(int j=0;j<32;j++){g->ticks++;circuit_tick(g,1);furnaces(g);}
        CHECK(g->turntable==slot+1&&g->volume==256&&s->heat==32);
        Device *d=device_at(w,address(w,55,6,56));CHECK(d&&d->signal==records[i].signal);
        CHECK(!insert_record(w,s,(Stack){.kind=k,.n=1}));
        if(i==4){
            CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,732));
            slot=store_at(w,p,0);CHECK(slot>=0);s=w->stores+slot;
            CHECK(s->heat==32&&s->progress&&s->recipe==k);
            g->player.at.x=UNIT(5);furnaces(g);CHECK(g->volume<150&&g->volume>0&&g->turntable);
            g->player.at.z=UNIT(5);furnaces(g);CHECK(!g->turntable);
            ground(g);
        }
        CHECK(play_record(g,a)&&!s->progress&&!disc_signal(s)&&lookfor(g,k));
    }
    CHECK(place(w,55,5,55,HOPPER)&&place(w,55,7,55,HOPPER));
    int src=store_at(w,address(w,55,7,55),1),dest=store_at(w,address(w,55,5,55),1);
    CHECK(src>=0&&dest>=0);
    w->stores[src].cells[0]=(Stack){.kind=FIRST_DISC+6,.n=1};
    w->stores[src].cells[1]=(Stack){.kind=BRICK_ITEM,.n=1};
    for(int j=0;j<40;j++){g->ticks++;circuit_tick(g,1);furnaces(g);}
    CHECK(s->progress&&s->cells[0].kind==FIRST_DISC+6&&!w->stores[dest].cells[0].kind);
    s->heat=(records[6].frames+1199)/1200;
    for(int j=0;j<20;j++){g->ticks++;circuit_tick(g,1);furnaces(g);}
    CHECK(!s->progress&&!s->cells[0].kind&&w->stores[dest].cells[0].kind==FIRST_DISC+6);
    CHECK(w->stores[src].cells[1].kind==BRICK_ITEM);
    reset_animals(g);memset(g->drops,0,sizeof g->drops);
    CHECK(add_mob(g,SKELETON,23,21,6,0)&&add_mob(g,CREEPER,23,23,6,0));
    CHECK(g->mobs[0].type==SKELETON&&g->mobs[1].type==CREEPER);
    g->mobs[1].hp=1;
    Vec from=g->mobs[0].at;from.y+=HALF;
    CHECK(fly_item(g,from,(Vec){0,0,ONE},FL_ARROW,MCL_ARROW,3,1));
    for(int i=0;i<4;i++)flights(g);
    int found=0;
    for(int i=0;i<MAX_DROPS;i++)if(song(g->drops[i].stack.kind)){
        CHECK(song(g->drops[i].stack.kind)->creeper);found++;
    }
    CHECK(found==1&&!g->mobs[1].type);
    puts("PASS eight jukebox signals and saves, distance attenuation, hopper insert and release after playback, skeleton and Creeper music drop");
    int x=47,z=46;
    CHECK(place(w,x,6,z,NOTE_BLOCK));Device *d=device_at(w,address(w,x,6,z));CHECK(d);
    Aim tone={.valid=1,.x=x,.y=6,.z=z,.kind=NOTE_BLOCK};
    Kind bases[]={GRASS,787,CLAY,820,674,795,1702,698,1091,LAMP,WOOL,PUMPKIN,GLASS,PLANK,SAND,STONE};
    for(int note=0;note<25;note++){
        CHECK(machine_use(g,tone,0)&&d->flags==(note+1)%25);
        CHECK(g->tones[(g->note_count-1)%TONES].pitch==d->flags);
    }
    for(int i=0;i<16;i++){
        place(w,x,5,z,bases[i]);
        CHECK(ring_note(g,d,0)&&g->tones[(g->note_count-1)%TONES].instrument==i);
    }
    CHECK(place(w,x,7,z,STONE)&&!ring_note(g,d,0));
    for(int j=0;j<5;j++){
        CHECK(place(w,x,7,z,(int[]){1314,1317,1320,1323,1332}[j]));
        CHECK(ring_note(g,d,0)&&g->tones[(g->note_count-1)%TONES].instrument==16+j);
    }
    CHECK(place(w,x,7,z,AIR));
    unsigned drawn=g->note_count;
    CHECK(place(w,x,6,z+1,RED_BLOCK));
    for(int j=0;j<8;j++)circuit_tick(g,1);
    CHECK(g->note_count==drawn+1);d->flags=24;
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FLAT,0,732));
    d=device_at(w,address(w,x,6,z));CHECK(d&&d->flags==24&&d->signal);
    puts("PASS 25 semitones, 16 support instruments, 5 calls, blocked notes, single redstone edge and saved pitch");
    return 0;
}
