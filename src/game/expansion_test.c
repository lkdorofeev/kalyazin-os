/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Regression scenarios use only the fresh temporary profile created in
 * game_test(). Every action uses the same gameplay & rendering paths. */
#include "hud.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#define CHECK(expr) do{if(!(expr)){fprintf(stderr,"Test failed %s:%d (%s)\n",__FILE__,__LINE__,#expr);return -1;}}while(0)
static int draw_check(Game *g){
    draw_actors(g);
    CHECK(!session_render(g)&&!scene->overflow&&g->stats.visible>0);
    return 0;
}
static int check_geology(void){
    Kind *a=malloc(2*COLUMN_SIZE*sizeof *a);
    CHECK(a);Kind *b=a+COLUMN_SIZE;
    int mask=0,cavities=0,magma=0,ore=0,veins=0,sea=0;
    int64_t start=ns();
    for(int i=0;i<64;i++){
        int x=(i-32)*3,z=((i*17)%64-31)*2;
        mask|=1<<biome_at(8505,x*16,z*16);
        terrain_column(a,8505,x,z);
        for(int j=0;j<COLUMN_SIZE;j++){
            CHECK(a[j]<ITEMS);
            if(j<256)CHECK(a[j]==BEDROCK);
            if(!a[j]&&(j>>8)<17)cavities++;
            if(a[j]==LAVA)magma++;
            if(a[j]==WATER)sea++;
            if(a[j]==IRON_ORE||a[j]==COAL_ORE||a[j]==DIAMOND_ORE){
                ore++;
                if(((j&15)&&a[j]==a[j-1])||a[j]==a[j-256])veins++;
            }
        }
        if((i&15)==0){
            terrain_column(b,8505,x,z);CHECK(!memcmp(a,b,COLUMN_SIZE*2));
            terrain_column(b,8506,x,z);CHECK(memcmp(a,b,COLUMN_SIZE*2));
        }
    }
    CHECK(mask==15&&cavities>5000&&magma&&sea&&ore>600&&veins>200);
    printf("PASS 4 biomes, caves=%d water=%d lava=%d ore=%d linked=%d column_us=%ld\n",
           cavities,sea,magma,ore,veins,(long)((ns()-start)/72000));
    free(a);return 0;
}
int frontier_test(Game *g){
    CHECK(!check_geology());
    int64_t start=ns();
    CHECK(!new_run(g,MAP_FRONTIER,1,8505));
    g->range=22;g->mode=RUN_TEST;
    Level *w=g->world;Land *l=w->land;CHECK(l&&l->loaded==36&&l->limit==52);
    long start_us=(ns()-start)/1000;
    CHECK(!draw_check(g));
    /* The eye and the block are in distinct physical columns, crossing
     * both 0 and a column boundary on the X axis. */
    g->player.at=(Vec){UNIT(78)+HALF,UNIT(47)+EYE,UNIT(80)+HALF};
    g->player.yaw=1024;g->player.pitch=0;g->player.fly=1;
    CHECK(place(w,81,48,80,STONE)&&place(w,79,47,80,GLASS));
    CHECK(place(w,80,47,80,GLASS)&&place(w,83,48,80,CHEST));
    int ip=address(w,83,48,80),st=store_at(w,ip,1);CHECK(st>=0);
    w->stores[st].cells[0]=(Stack){EMERALD,12,.wear=0};
    w->growth[0]=(Growth){ip+1,12345};
    w->devices[0]=(Device){ip+1,2,7,1,0};
    Aim hit=ray(g);
    CHECK(hit.valid&&hit.x==81&&hit.z==80&&hit.kind==STONE&&hit.px==80);
    CHECK(!draw_check(g));
    while(w->pending_count)CHECK(!draw_check(g));
    uint32_t frame=crc32_data(view,400*240*2);
    CHECK(!save_active(g)&&l->writes==2);
    CHECK(!save_active(g)&&l->writes==2);
    unsigned hits=l->hits;
    int64_t travel=ns();
    for(int i=0;i<23;i++){
        g->player.at.x+=UNIT(16);
        CHECK(!frontier_step(g,0));
        CHECK(g->player.at.x==UNIT(78)+HALF);
        CHECK(l->loaded<=52&&l->ox== -80+16*(i+1));
        if(i==8||i==17)CHECK(!draw_check(g));
    }
    CHECK(l->evictions>100&&l->hits>hits);
    int64_t period=ns()-travel;
    int ox=l->ox;
    CHECK(place(w,80,83,80,EMERALD_ORE));
    CHECK(!save_active(g));
    printf("PASS LRU travel blocks=368 start_us=%ld shift_us=%ld peak_columns=%d hits=%u evictions=%u writes=%u arena_KiB=%u\n",
        start_us,(long)(period/23000),l->loaded,l->hits,l->evictions,l->writes,l->loaded*48);
    CHECK(!load_or_create(g,MAP_FRONTIER,1,8505));
    l=w->land;
    CHECK(l&&l->ox==ox&&block(w,80,83,80)==EMERALD_ORE);
    CHECK(!frontier_return(g)&&l->ox== -80);
    g->player.at=(Vec){UNIT(78)+HALF,UNIT(47)+EYE,UNIT(80)+HALF};
    CHECK(block(w,79,47,80)==GLASS&&block(w,80,47,80)==GLASS);
    CHECK(block(w,83,48,80)==CHEST);
    ip=address(w,83,48,80);
    st=store_at(w,ip,0);
    CHECK(st>=0&&w->stores[st].cells[0].kind==EMERALD&&w->stores[st].cells[0].n==12);
    CHECK(w->growth[0].pos==ip+1&&w->growth[0].due==12345);
    CHECK(w->devices[0].pos==ip+1&&w->devices[0].signal==7);
    CHECK(!draw_check(g));
    /* Redraw without actors to check the mesh across eviction, because
     * mobs in unloaded columns can legitimately be out of range. */
    (void)frame;
    memset(g->mobs,0,sizeof g->mobs);
    CHECK(!draw_check(g));frame=crc32_data(view,400*240*2);
    unsigned reads=l->reads;
    CHECK(!frontier_center(g,-64,-80)&&!frontier_center(g,-80,-80));
    CHECK(l->reads==reads&&ray(g).kind==STONE);
    CHECK(!draw_check(g)&&frame==crc32_data(view,400*240*2));
    CHECK(!save_active(g));
    CHECK(!load_or_create(g,MAP_FRONTIER,1,8505));
    CHECK(!draw_check(g)&&frame==crc32_data(view,400*240*2));
    CHECK(!load_or_create(g,MAP_FRONTIER,0,8505)&&block(w,83,48,80)!=CHEST);
    CHECK(!load_or_create(g,MAP_FRONTIER,1,8506)&&block(w,83,48,80)!=CHEST);
    CHECK(!load_or_create(g,MAP_FRONTIER,1,8505)&&block(w,83,48,80)==CHEST);
    char path[PATH_MAX];CHECK(snprintf(path,sizeof path,"%s.0.0.mcc",w->land->path)<(int)sizeof path);
    int fd=open(path,O_WRONLY|O_CLOEXEC|O_NOFOLLOW);
    CHECK(fd>=0);uint32_t bad=42;
    CHECK(pwrite(fd,&bad,4,28)==4);
    close(fd);
    CHECK(load_or_create(g,MAP_FRONTIER,1,8505)<0);
    CHECK(!g->world_ready&&!g->save_ok);
    printf("PASS column CRC rejection, SD return, containers, device metadata, ARM picking, seed and mode isolation, frame=%08x\n",frame);
    return 0;
}

int flow_test(Game *g){
    CHECK(!new_run(g,MAP_FLAT,0,2674));Level *w=g->world;
    memset(g->mobs,0,sizeof g->mobs);
    CHECK(place(w,64,10,64,WATER));
    for(int i=0;i<200;i++)flow_tick(g);
    CHECK(block(w,64,9,64)==FLOW_WATER&&block(w,64,6,64)==FLOW_WATER);
    CHECK(block(w,71,6,64)==FLOW_WATER&&block(w,72,6,64)==AIR&&w->flow_count==0);
    CHECK(place(w,64,10,64,0));
    for(int i=0;i<240;i++)flow_tick(g);
    for(int x=57;x<=71;x++)for(int z=57;z<=71;z++)CHECK(!liquid(block(w,x,6,z)));
    CHECK(place(w,61,6,62,LAVA)&&place(w,62,6,62,WATER));
    for(int i=0;i<90;i++)flow_tick(g);
    CHECK(block(w,61,6,62)==OBSIDIAN);
    CHECK(place(w,90,6,90,LAVA));
    for(int i=0;i<100;i++)flow_tick(g);
    CHECK(magma(block(w,93,6,90))&&!magma(block(w,94,6,90)));
    CHECK(place(w,94,6,90,WATER));
    for(int i=0;i<50;i++)flow_tick(g);
    CHECK(block(w,93,6,90)==COBBLE);
    g->player.at=(Vec){UNIT(40)+HALF,UNIT(6)+EYE,UNIT(40)+HALF};
    g->player.yaw=0;g->player.pitch=-320;g->player.slot=0;
    g->bag[0]=(Stack){WATER_BUCKET,1,.wear=0};
    CHECK(use_action(g,0)&&g->bag[0].kind==BUCKET);
    CHECK(use_action(g,0)&&g->bag[0].kind==WATER_BUCKET);
    CHECK(!draw_check(g));
    puts("PASS finite waterfalls and drainage, 7/3-block spread, lava cooling and bucket input");
    g->bag[0]=(Stack){RIVER_BUCKET,1,.wear=0};
    CHECK(use_action(g,0)&&g->bag[0].kind==BUCKET);
    Aim hit=liquid_hit(g,1);CHECK(hit.kind==RIVER);
    g->bag[0]=(Stack){BOTTLE,1,.wear=0};
    CHECK(use_action(g,0)&&selected(g)->kind==RIVER_FLASK);
    g->bag[0]=(Stack){BUCKET,1,.wear=0};
    CHECK(use_action(g,0)&&selected(g)->kind==RIVER_BUCKET);
    CHECK(use_action(g,0));
    g->bag[0]=(Stack){WATERLILY,2,.wear=0};
    int x=hit.x,y=hit.y,z=hit.z;
    CHECK(use_action(g,0)&&block(w,x,y+1,z)==WATERLILY&&selected(g)->n==1);
    CHECK(item[WATERLILY].count==1&&boxes[item[WATERLILY].box].hi[1]==1);
    Vec feet={UNIT(x)+HALF,UNIT(y+1)+EYE+4096,UNIT(z)+HALF};
    CHECK(!collision(w,feet));feet.y-=1;CHECK(collision(w,feet));
    CHECK(place(w,x+2,y,z,SPONGE)&&place(w,x+1,y,z,RIVER));
    home_schedule(g,x+2,y,z,SPONGE);
    CHECK(block(w,x+2,y,z)==SPONGE+2&&!block(w,x,y,z)&&!block(w,x,y+1,z));
    CHECK(place(w,x+2,y+1,z,FURNACE));
    int index=store_at(w,address(w,x+2,y+1,z),1);CHECK(index>=0);
    Store *f=&w->stores[index];
    f->cells[0]=(Stack){SPONGE+2,1,.wear=0};f->cells[1]=(Stack){LAVA_BUCKET,1,.wear=0};
    for(int t=0;t<200;t++)furnaces(g);
    CHECK(f->cells[1].kind==RIVER_BUCKET&&f->cells[2].kind==SPONGE&&!f->cells[0].kind);
    CHECK(place(w,82,8,80,SPONGE)&&place(w,81,8,80,WATER));
    for(int t=0;t<40;t++)flow_tick(g);
    CHECK(block(w,82,8,80)==SPONGE+1&&!block(w,81,8,80));
    puts("PASS thin lily support, river bottles and buckets, contact sponge and furnace water recovery");
    return 0;
}

static int how_many(const Game *g,int type){
    int n=0;for(int i=0;i<MAX_MOBS;i++)n+=g->mobs[i].type==type;
    return n;
}
static void input_key(Game *g,int k){
    game_input(g,EV_KEY,k,1);game_input(g,EV_KEY,k,0);
}
int village_test(Game *g){
    CHECK(!new_run(g,MAP_FRONTIER,0,73121));
    Level *w=g->world;g->mode=RUN_TEST;
    memset(g->mobs,0,sizeof g->mobs);
    int opened=0,closed=0;int64_t t0=ns(),worst=0;
    unsigned char keys[KEY_CNT]={0};
    for(int n=0;n<240;n++){
        int64_t a=ns();
        tick(g,keys);
        int64_t cost=ns()-a;if(cost>worst)worst=cost;
        int k=block(w,71,35,85);
        if(k==OAK_BOTTOM_OPEN)opened=1;
        else if(opened&&k==OAK_BOTTOM)closed=1;
    }
    long mean_us=(long)((ns()-t0)/240000);
    CHECK(how_many(g,VILLAGER)==2&&how_many(g,GOLEM)==1);
    Citizen *a=g->villagers,*b=a+1;
    CHECK(a->owner&&b->owner&&a->bed&&b->bed&&a->bed!=b->bed&&
        a->work&&b->work&&a->work!=b->work);
    CHECK(opened&&closed);
    CHECK(a->stall&&b->stall);
    CHECK(!draw_check(g));
    g->clock=20700;
    for(int i=0;i<220;i++)tick(g,keys);
    CHECK((g->mobs[a->owner-1].state&SLEEPING)&&(g->mobs[b->owner-1].state&SLEEPING));
    CHECK(!draw_check(g));
    g->clock=6200;
    for(int i=0;i<175;i++)tick(g,keys);
    CHECK(!(g->mobs[a->owner-1].state&SLEEPING));
    int idx=(a->profession==FARMER?a:b)->owner-1;
    CHECK(idx>=0&&village_role(g,idx)==FARMER);
    Mob *merchant=g->mobs+idx;
    merchant->at=(Vec){UNIT(80)+HALF,UNIT(35),UNIT(83)+HALF};merchant->yaw=2048;
    g->player.at=(Vec){UNIT(80)+HALF,UNIT(35)+EYE,UNIT(80)+HALF};
    g->player.yaw=0;g->player.pitch=-109;g->action_cd=0;
    CHECK(!draw_check(g));
    CHECK(gain(g,GRAIN,24));input_key(g,KEY_K);
    CHECK(g->menu==TRADE&&g->vendor==idx);
    paint_menu(g);CHECK(widget_count==7+BAG);
    CHECK(!check_arrow_routes(g,0));
    /* A diagonal path from the last offer crosses a different row.
     * Neither hovering it nor picking up a bag stack spends anything. */
    g->pointer=1;g->mouse_x=51;g->mouse_y=141;paint_menu(g);
    input_key(g,BTN_LEFT);CHECK(g->tab==4&&possessions(g,GRAIN)==24);
    g->mouse_y=65;paint_menu(g);CHECK(g->tab==4&&!g->extra.traded);
    int grain=0;
    while(grain<widget_count&&(widgets[grain].act!=ACT_CELL||
          g->bag[widgets[grain].data].kind!=GRAIN))grain++;
    CHECK(grain<widget_count);
    Rect payment=widgets[grain].r;
    g->mouse_x=payment.x+10;g->mouse_y=payment.y+10;paint_menu(g);input_key(g,BTN_LEFT);
    CHECK(g->held.kind==GRAIN&&g->held.n==24&&!possessions(g,GRAIN));
    g->mouse_x=305;g->mouse_y=57;paint_menu(g);input_key(g,BTN_LEFT);
    CHECK(g->held.kind==GRAIN&&g->held.n==24&&!g->extra.traded);
    g->mouse_x=payment.x+10;g->mouse_y=payment.y+10;paint_menu(g);input_key(g,BTN_LEFT);
    CHECK(!g->held.kind&&possessions(g,GRAIN)==24);
    g->pointer=0;g->selected=0;paint_menu(g);
    input_key(g,KEY_ENTER);CHECK(possessions(g,GRAIN)==4&&possessions(g,EMERALD)==1);
    for(int j=0;j<4;j++)input_key(g,KEY_DOWN);
    CHECK(g->selected==4);
    input_key(g,KEY_ENTER);
    CHECK(!possessions(g,EMERALD)&&possessions(g,BREAD)==6&&g->extra.traded==2);
    Stack full[BAG];for(int i=0;i<BAG;i++)full[i]=(Stack){GRAIN,64,.wear=0};
    memcpy(g->bag,full,sizeof full);
    CHECK(!market_use(g,0)&&!memcmp(g->bag,full,sizeof full));
    memset(g->bag,0,sizeof g->bag);
    input_key(g,KEY_ESC);CHECK(g->menu==PLAY);
    merchant->timer=4;
    CHECK(!save_active(g));
    CHECK(!load_or_create(g,MAP_FRONTIER,0,73121));
    CHECK(g->extra.traded==2&&g->mobs[idx].type==VILLAGER&&g->mobs[idx].timer==4);
    memset(g->mobs,0,sizeof g->mobs);
    CHECK(add_mob(g,GOLEM,80,83,35,0));
    CHECK(add_mob(g,ZOMBIE,81,83,35,0));
    g->mobs[0].timer=0;village_tick(g);
    CHECK(g->mobs[1].hp==8&&g->mobs[1].vy>0);
    printf("PASS two villagers, unique beds/jobs, doors, sleep, keyboard trade and full bag, golem guard, mean_us=%ld worst_us=%ld\n",
        mean_us,(long)(worst/1000));
    return 0;
}

static Kind lookup_item(const char *name){
    for(int j=1;j<ITEMS;j++)if(!strcmp(item[j].id,name))return j;
    return 0;
}
int base_craft(Game *g,Kind k){
    for(int i=0;i<RECIPES;i++)if(recipes[i].product==k&&guided_craft(g,i))return 1;
    return 0;
}
int gear_test(Game *g){
    CHECK(!new_run(g,MAP_SEEDED,0,987651));
    CHECK(experience(0)==0&&experience(1)==7&&experience(16)==352&&
        experience(30)==1395&&experience(31)==1507&&experience(32)==1628);
    for(int l=0;l<250;l++){
        CHECK(xp_level(experience(l))==l&&xp_level(experience(l+1)-1)==l);
    }
    int tools=0,durable=0,variants=0;
    for(int i=0;i<PALETTE_SIZE;i++){
        Kind k=creative[i];
        CHECK(k&&k<ITEMS&&item[k].title[0]&&(icon_tile(k)||node_tile(k,4)));
        if(!(item[k].flags&TOOL))continue;
        tools++;CHECK(icon_tile(k));
        int cap=item[k].uses;
        if(!cap){CHECK(k==ZOOM_GLASS||k==INSPECTOR);continue;}
        durable++;
        CHECK(cap<=2047&&item[k].stack==1);
        Stack s={k,1,.wear=0};
        for(int hit=1;hit<cap;hit++){
            CHECK(!wear_slot(g,&s,1)&&s.wear==hit&&valid_stack(s));
        }
        CHECK(!valid_stack((Stack){k,1,.wear=cap}));
        if(k==WINGS){CHECK(!wear_slot(g,&s,1)&&used(s)==cap-1);continue;}
        CHECK(wear_slot(g,&s,1)&&!s.kind&&!s.wear);
        if(item[k].enchanted){
            Kind e=item[k].enchanted;
            CHECK(base_kind(e)==k&&item[e].uses==cap&&valid_stack((Stack){e,1,.wear=0}));
            variants++;
        }
    }
    CHECK(tools==78&&durable==76&&item[BLADE].uses==251&&item[BOW].uses==385&&
        item[MCL_SHEARS].uses==238&&item[FIRESTART].uses==65&&item[SHIELD].uses==336);
    static const char *const families[]={"wood","gold","stone","copper","iron","diamond","netherite"};
    static const char *const action[]={"pick","axe","shovel","sword","hoe"};
    static const int cap[]={60,33,132,191,251,1562,2031};
    char key[100];
    for(int i=0;i<7;i++)for(int j=0;j<5;j++){
        snprintf(key,sizeof key,"mcl_%s:%s_%s",j==4?"farming":"tools",action[j],families[i]);
        Kind k=lookup_item(key);CHECK(k&&item[k].dig==j+1&&item[k].uses==cap[i]);
    }
    static const char *const suit[]={"chain","gold","leather","copper","iron","diamond","netherite"};
    static const char *const slot[]={"helmet","chestplate","leggings","boots"};
    for(int i=0;i<7;i++){
        for(int j=0;j<4;j++){
            snprintf(key,sizeof key,"mcl_armor:%s_%s",slot[j],suit[i]);
            Kind k=lookup_item(key);CHECK(k&&item[k].slot==j+1&&item[k].uses&&item[k].armor);
            g->bag[0]=(Stack){k,1,.wear=0};CHECK(activate_cell(g,CELL_BAG,0,0,1));
            CHECK(g->armor[j].kind==k&&!g->bag[0].n);
        }
        int hit=effective_armor(g,12);
        CHECK(hit>0&&hit<12);
        for(int j=0;j<4;j++)CHECK(g->armor[j].wear==3);
        if(i!=6)memset(g->armor,0,sizeof g->armor);
    }
    g->menu=BACKPACK;
    g->grid[0]=(Stack){PICK_IRON,1,.wear=221};g->grid[4]=(Stack){PICK_IRON,1,.wear=210};
    CHECK(match_grid(g,2)==RECIPES&&used(g->result)==168&&craft(g,1));
    CHECK(g->bag[0].kind==PICK_IRON&&used(g->bag[0])==168);
    g->bag[1]=(Stack){SHIELD,1,.wear=0};
    CHECK(activate_cell(g,CELL_BAG,1,0,1)&&g->extra.pack.offhand.kind==SHIELD);
    g->blocking=1;g->player.yaw=0;Vec from=g->player.at;from.z+=ONE;
    CHECK(defend(g,from,5)&&g->player.hp==20&&g->extra.pack.offhand.wear==6);
    from.z-=2*ONE;CHECK(!defend(g,from,5)&&g->player.hp<20);
    g->bag[0]=(Stack){PICK_IRON,1,.wear=180};CHECK(add_charm(g->bag,EN_MENDING,1));
    xp_gain(g,14);CHECK(used(g->bag[0])==152&&magic(g->bag[0])==EN_MENDING&&g->player.xp==0);
    g->player.xp=experience(20);
    CHECK(xp_spend(g,3)&&g->player.xp==experience(17));
    CHECK(!xp_spend(g,18)&&g->player.xp==experience(17));
    g->menu=PLAY;
    CHECK(!switch_region(g,NETHER)&&g->extra.pack.offhand.wear==6);
    CHECK(!load_or_create(g,MAP_SEEDED,0,987651)&&g->region==NETHER&&g->extra.pack.offhand.wear==6);
    CHECK(!switch_region(g,OVERWORLD)&&magic(g->bag[0])==EN_MENDING&&used(g->bag[0])==152);
    printf("PASS catalog=%d creative=%d equipment=%d wear_to_break=%d variants=%d tools=5x7 armor=4x7 XP, grid repair, shield, saves\n",
        ITEMS,PALETTE_SIZE,tools,durable,variants);
    return 0;
}
