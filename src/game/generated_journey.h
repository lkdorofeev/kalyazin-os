/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Only built for --generated-journey. A private profile and the game's own
 * New World, save list, chunk generator, crafting and travel paths. Navigation
 * is scripted by positioning the camera. Mining uses the production ray and
 * edit functions without delays. Mob defeats and boss hits are simulated. */
#include "world_info.h"
static int journey_reopen(Game *g){
    if(g->world_id==MAP_FLAT)return load_or_create(g,MAP_FLAT,0,2674);
    CHECK(g->world_id==MAP_FRONTIER&&*g->slot_prefix);
    unsigned id=g->card.id,seed=g->seed,goals=g->extra.pack.goals;
    int region=g->region,ox=g->extra.ox,oz=g->extra.oz;
    int hx=g->extra.home_x,hz=g->extra.home_z;Vec at=g->player.at;
    Stack bag[BAG],armor[4];memcpy(bag,g->bag,sizeof bag);memcpy(armor,g->armor,sizeof armor);
    CHECK(g->mode==RUN_TEST&&g->save_ok&&g->world_ready&&id&&!keep_world(g));
    unsigned rev=g->revision;
    CHECK(rev&&!g->card_dirty);
    go_menu(g,WORLDS);
    CHECK(!*g->slot_prefix);
    worlds_edit(g,ACT_RECENT,0);
    CHECK(g->pending==MAP_FRONTIER+1&&!g->preferred&&g->world_seed==seed);
    CHECK(!start_loaded(g,MAP_FRONTIER,0));
    CHECK(g->region==region&&g->card.id==id&&g->seed==seed&&g->world->seed==seed&&g->revision==rev);
    CHECK(!g->creative&&g->extra.pack.goals==goals&&!memcmp(&g->player.at,&at,sizeof at));
    CHECK(g->extra.ox==ox&&g->extra.oz==oz&&g->extra.home_x==hx&&g->extra.home_z==hz);
    CHECK(!memcmp(bag,g->bag,sizeof bag)&&!memcmp(armor,g->armor,sizeof armor));
    printf("PASS save list resumed region=%d revision=%u goals=%05x inventory=exact\n",region,rev,goals);
    return 0;
}
static int observed(Game *g,unsigned goal){
    g->ticks=(g->ticks+7)&~7u;
    adventure_tick(g);
    return (g->extra.pack.goals&goal)==goal;
}
/* In the new mountains a straight-down camera misses most ores. Work
 * from an open two-block pocket against a floor, ceiling or wall. Only
 * the real pickaxe may remove intervening stone, within normal reach. */
static int chip_seam(Game *g,int x,int y,int z,Kind k,int reach){
    static const int8_t step[][3]={{0,1,0},{0,-1,0},{0,0,-1},{-1,0,0},{0,0,1},{1,0,0}};
    Level *w=g->world;
    enum { DEEP_STONE=880 };
    for(int i=0;i<(k==LAVA?1:6);i++){
        int dx=step[i][0],dy=step[i][1],dz=step[i][2];
        int u=x+dx*reach,v=y+dy*reach,b=z+dz*reach,feet=v-(i!=0);
        if(!within(w,u,feet,b)||address(w,u,feet,b)<0||block(w,u,feet,b)||block(w,u,feet+1,b))continue;
        int j=1;
        for(;j<reach;j++){
            Kind rock=block(w,x+j*dx,y+j*dy,z+j*dz);
            if(rock&&rock!=STONE&&rock!=DEEP_STONE)break;
        }
        if(j!=reach)continue;
        Player *p=&g->player;
        p->at=(Vec){UNIT(u)+HALF,UNIT(feet)+EYE,UNIT(b)+HALF};
        p->vel=p->fall=0;p->yaw=i<2?0:(i-2)*1024;p->pitch=!i?-1024:i==1?1024:0;
        if(collision(w,p->at))continue;
        if(k==LAVA){
            CHECK(bucket_use(g)&&selected(g)->kind==LAVA_BUCKET&&!block(w,x,y,z));
            return 1;
        }
        for(j=reach-1;j>=0;j--){
            int a=x+j*dx,c=y+j*dy,d=z+j*dz;
            if(!block(w,a,c,d))continue;
            g->aim=ray(g);
            CHECK(g->aim.valid&&g->aim.x==a&&g->aim.y==c&&g->aim.z==d&&edit(g,0));
        }
        return 1;
    }
    return 0;
}
static int excavate(Game *g,Kind k,int count){
    Level *w=g->world;
    /* Match both members of each ore family without converting the
     * mined node or its drops. The generated IDs match ore_check.h. */
    Kind deep=k==COAL_ORE?889:k==IRON_ORE?894:k==GOLD_ORE?893:k==DIAMOND_ORE?891:k;
    int lo=k==WOOD||k==GRAVEL?SURFACE_SEA-24:2;
    int hi=k==WOOD||k==GRAVEL?SURFACE_TOWN+40:SURFACE_SEA-1;
    int ox=g->extra.ox,oz=g->extra.oz;
    Vec origin=g->player.at;
    /* The smallest resident square spans 96 blocks. Search its nine
     * nearest windows in order, stopping as soon as enough is collected. */
    static const int8_t area[][2]={{0,0},{1,0},{-1,0},{0,-1},{0,1},{1,1},{1,-1},{-1,1},{-1,-1}};
    int reach=k==deep?1:3;
    for(unsigned a=0;a<sizeof area/sizeof *area&&count;a++){
        if(a)CHECK(!frontier_center(g,ox+96*area[a][0],oz+96*area[a][1]));
        for(int r=1;r<=reach&&count;r++)for(int cell=0;cell<36&&count;cell++){
            int x=32+16*(cell%6),z=32+16*(cell/6);
            int p=address(w,x,0,z);CHECK(p>=0);
            for(int y=hi;y>=lo&&count;y--){
                const Kind *row=w->blocks+p+256*y;
                for(int j=0;j<256&&count;j++)if(row[j]==k||row[j]==deep){
                    int mined=chip_seam(g,x+(j&15),y,z+(j>>4),k,r);
                    CHECK(mined>=0);count-=mined;
                }
            }
        }
    }
    if(g->extra.ox!=ox||g->extra.oz!=oz){CHECK(!frontier_center(g,ox,oz));g->player.at=origin;}
    if(count)fprintf(stderr,"Unlocated %s (%d remaining)\n",item[k].title,count);
    return count?-1:0;
}
/* Find an exposed deposit first. Only remove a short overburden if needed.
 * No synthetic ores, inventory additions or block writes in the test. */
static int extract_material(Game *g,Kind k,int count){
    if(g->world->h==LAND_TALL)return excavate(g,k,count);
    Level *w=g->world;
    for(int roof=0;roof<=6;roof++)for(int z=34;z<126;z++)for(int x=34;x<126;x++){
        int hi=k==WOOD?57:k==GRAVEL?34:k==LAVA?5:29,lo=k==WOOD?35:k==LAVA?1:2;
        for(int y=hi;y>=lo;y--){
            if(block(w,x,y,z)!=k)continue;
            int t=y+roof;
            if(block(w,x,t+1,z)||block(w,x,t+2,z))continue;
            int n=t;
            for(;n>y;n--){
                Kind cover=block(w,x,n,z);
                if(k==LAVA||(cover&&cover!=STONE&&cover!=WOOD&&cover!=PLANK&&
                      !(item[cover].flags&LEAF)&&!shape_id[cover]))break;
            }
            if(n!=y)continue;
            for(int j=t;j>=y;j--){
                Kind b=block(w,x,j,z);if(!b)continue;
                above(g,x,j,z);CHECK(!collision(w,g->player.at));
                if(k==LAVA){CHECK(bucket_use(g)&&selected(g)->kind==LAVA_BUCKET);return 0;}
                CHECK(g->aim.kind==b&&g->aim.y==j&&edit(g,0));
                if(b==k&&!--count)return 0;
            }
        }
    }
    fprintf(stderr,"Unlocated %s (%d remaining)\n",item[k].title,count);return -1;
}
/* Flat, grass-covered site on the edge of a generated village. */
static int campsite(const Level *w,int *x,int *z,int deck){
    for(int b=63;b<97;b++)for(int a=62;a<=92;a++){
        int clear=1;
        for(int j=-2;j<=0&&clear;j++)for(int i=0;i<7&&clear;i++){
            if(block(w,a+i,deck,b+j)!=GRASS||block(w,a+i,deck-1,b+j)!=SOIL)clear=0;
            for(int y=deck+1;y<=deck+7;y++)if(block(w,a+i,y,b+j))clear=0;
        }
        if(clear){*x=a;*z=b;return 1;}
    }
    return 0;
}
static int cool_stone(Game *g,int x,int z,int deck){
    Level *w=g->world;
    for(int i=0;i<=1;i++){above(g,x+i,deck,z);CHECK(g->aim.kind==GRASS&&edit(g,0));}
    CHECK(choose(g,BUCKET));
    above(g,96,deck,90);CHECK(bucket_use(g)&&selected(g)->kind==WATER_BUCKET);
    above(g,x,deck,z);CHECK(bucket_use(g)&&block(w,x,deck,z)==WATER);
    for(int i=0;i<14;i++){
        CHECK(choose(g,BUCKET)&&!extract_material(g,LAVA,1));
        above(g,x+1,deck,z);
        CHECK(bucket_use(g)&&block(w,x+1,deck,z)==LAVA);
        for(int t=0;t<128&&block(w,x+1,deck,z)==LAVA;t++)flow_tick(g);
        CHECK(block(w,x+1,deck,z)==OBSIDIAN);
        CHECK(choose(g,PICK_DIAMOND)&&edit(g,0)&&possessions(g,OBSIDIAN)==i+1);
    }
    CHECK(used(*selected(g))==14&&observed(g,MOLTEN));
    return 0;
}
static int raise_frame(Game *g,int x,int z,int deck){
    for(int i=0;i<4;i++)CHECK(!build(g,x+i,deck+1,z,OBSIDIAN));
    for(int j=0;j<2;j++)for(int y=deck+2;y<=deck+5;y++)CHECK(!build(g,x+3*j,y,z,OBSIDIAN));
    for(int j=1;j<=2;j++){
        for(int y=deck+2;y<=deck+4;y++)CHECK(!build(g,x+j,y,z,COBBLE));
        CHECK(!build(g,x+j,deck+5,z,OBSIDIAN));
    }
    CHECK(choose(g,PICK_STONE));
    for(int j=1;j<=2;j++)for(int y=deck+2;y<=deck+4;y++){
        g->player.at=(Vec){UNIT(x+j)+HALF,UNIT(y)+HALF,UNIT(z-2)+HALF};
        g->player.pitch=g->player.yaw=0;
        CHECK(edit(g,0)&&!block(g->world,x+j,y,z));
    }
    CHECK(choose(g,FIRESTART));
    g->player.at=(Vec){UNIT(x)+HALF,UNIT(deck+1)+EYE,UNIT(z-2)+HALF};
    CHECK(use_action(g,0)&&block(g->world,x+1,deck+2,z)==PORTAL&&used(*selected(g))==1);
    g->player.at.x+=ONE;
    CHECK(use_action(g,0)&&g->teleport==NETHER+1);
    CHECK(!switch_region(g,g->teleport-1)&&g->region==NETHER);
    CHECK(!collision(g->world,g->player.at)&&g->world->seed==g->seed);
    return 0;
}
static int prepare_trip(Game *g,int x,int z,int deck){
    CHECK(!extract_material(g,WOOD,5)&&possessions(g,WOOD)>=5&&observed(g,FIRST_LOG));
    go_menu(g,BACKPACK);
    for(int i=0;i<5;i++)CHECK(base_craft(g,PLANK));
    CHECK(base_craft(g,TABLE)&&observed(g,MAKE_TABLE));
    for(int i=0;i<4;i++)CHECK(base_craft(g,STICK));
    CHECK(!base_craft(g,PICK_WOOD));go_menu(g,PLAY);
    CHECK(!build(g,x,deck+1,z,TABLE));above(g,x,deck+1,z);
    CHECK(use_action(g,0)&&g->menu==WORKBENCH&&base_craft(g,PICK_WOOD));
    go_menu(g,PLAY);CHECK(choose(g,PICK_WOOD));
    CHECK(!extract_material(g,STONE,17)&&possessions(g,COBBLE)>=17&&observed(g,STONE_AGE));
    above(g,x,deck+1,z);CHECK(use_action(g,0)&&g->menu==WORKBENCH);
    CHECK(base_craft(g,PICK_STONE)&&base_craft(g,FURNACE));go_menu(g,PLAY);
    CHECK(!build(g,x+1,deck+1,z,FURNACE));
    CHECK(choose(g,PICK_STONE)&&!extract_material(g,COAL_ORE,3)&&!extract_material(g,IRON_ORE,13));
    CHECK(!extract_material(g,GRAVEL,1));
    for(int i=0;i<256&&!possessions(g,FLINT);i++){
        CHECK(!build(g,x+2,deck+1,z,GRAVEL));
        above(g,x+2,deck+1,z);CHECK(edit(g,0));
    }
    CHECK(possessions(g,FLINT)&&choose(g,PICK_STONE));
    above(g,x+1,deck+1,z);CHECK(use_action(g,0)&&g->menu==OVEN&&g->active_store>=0);
    Store *s=&g->world->stores[g->active_store];
    CHECK(collect_cost(g->bag,COAL,3));s->cells[1]=(Stack){.kind=COAL,.n=3};
    CHECK(!batch_smelt(g,s,RAW_IRON,IRON,13)&&observed(g,IRON_AGE));go_menu(g,PLAY);
    above(g,x,deck+1,z);CHECK(use_action(g,0)&&g->menu==WORKBENCH);
    CHECK(base_craft(g,PICK_IRON)&&base_craft(g,FIRESTART)&&base_craft(g,BUCKET));
    /* The drop count is random. A single blade wears out early on
     * seeds including 1, so take spares crafted from the same vein. */
    for(int i=0;i<3;i++)CHECK(base_craft(g,BLADE));
    go_menu(g,PLAY);CHECK(choose(g,PICK_IRON));
    CHECK(!extract_material(g,GOLD_ORE,5)&&!extract_material(g,DIAMOND_ORE,3)&&observed(g,SHINE));
    /* A longer expedition can evict the camp column. Resolve its oven
     * again instead of retaining a slot that may belong to another cell. */
    int oven=store_at(g->world,address(g->world,x+1,deck+1,z),0);
    CHECK(oven>=0);s=g->world->stores+oven;
    CHECK(!batch_smelt(g,s,RAW_GOLD,INGOT_GOLD,5));
    above(g,x,deck+1,z);CHECK(use_action(g,0)&&g->menu==WORKBENCH);
    CHECK(base_craft(g,GOLD_BOOTS)&&base_craft(g,PICK_DIAMOND));go_menu(g,PLAY);
    CHECK(choose(g,GOLD_BOOTS)&&use_action(g,0)&&gold_worn(g));
    unsigned heat=s->heat;
    CHECK(heat&&!cool_stone(g,x,z-2,deck)&&!journey_reopen(g));
    CHECK(block(g->world,x,deck+1,z)==TABLE&&hearth(block(g->world,x+1,deck+1,z))==FURNACE);
    int slot=store_at(g->world,address(g->world,x+1,deck+1,z),0);
    CHECK(slot>=0&&g->world->stores[slot].heat==heat);
    CHECK(!raise_frame(g,x+3,z,deck));
    puts("PASS generated logs, ores, furnace, gold armor, 14 cooled sources, tool wear and lit portal");
    return 0;
}
int generated_journey(Game *g){
    CHECK(g->mode==RUN_TEST&&*g->profile&&!g->world_ready);
    const char *s=getenv("MCL_JOURNEY_SEED"),*legacy=getenv("MCL_JOURNEY_SDW2");
    int old=legacy&&!strcmp(legacy,"1");
    if(s&&*s)CHECK(strlen(s)<=10&&strspn(s,"0123456789")==strlen(s)&&strtoull(s,NULL,10)<=UINT32_MAX);
    if(old){
        /* An earlier descriptor opened through the regular world list.
         * Only the disposable profile can receive this exclusive file. */
        WorldInfo info={.version=WORLD_WILD,.id=WORLD_WILD,.title="SDW2 expedition",
                         .seed=s&&*s?(unsigned)strtoul(s,NULL,10):418307093u};
        info.check=world_info_check(&info);
        char file[32];snprintf(file,sizeof file,"world-%08x.mcw",info.id);
        int dir=world_dir(g);CHECK(dir>=0);
        int fd=openat(dir,file,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);close(dir);
        CHECK(fd>=0);int ok=write(fd,&info,sizeof info)==sizeof info;CHECK(!close(fd)&&ok);
        go_menu(g,WORLDS);worlds_edit(g,ACT_RECENT,0);
    }else{
        go_menu(g,WORLDS);CHECK(worlds_key(g,KEY_N,0)&&g->menu==CREATE_WORLD);
        if(s&&*s){
            CHECK(worlds_key(g,KEY_TAB,0));
            for(const char *p=s;*p;p++)CHECK(worlds_key(g,*p=='0'?KEY_0:KEY_1+*p-'1',0));
        }
        g->preferred=0;worlds_edit(g,ACT_MAKE_WORLD,0);
    }
    CHECK(g->pending==MAP_FRONTIER+1&&*g->slot_prefix);
    uint32_t seed=g->world_seed;
    if(s&&*s)CHECK(seed==strtoul(s,NULL,10));
    printf("Generated journey seed=%u source=%s SDW%d motion=scripted combat=simulated\n",
        seed,s&&*s?"replay":old?"fixture":"random",old?2:5);fflush(stdout);
    CHECK(!start_loaded(g,MAP_FRONTIER,0)&&g->world->land);
    CHECK(g->world->land->natural==(old?LAND_WILD:LAND_CLIMATE));
    CHECK(g->world->h==(old?LAND_HEIGHT:LAND_TALL));
    CHECK(!g->creative&&!memcmp(g->bag,(Stack[BAG]){{0}},sizeof g->bag));
    CHECK(!collision(g->world,g->player.at)&&!(g->card.flags&CARD_START));
    int hx=g->extra.ox,hz=g->extra.oz;Vec spawn=g->player.at;
    CHECK(!journey_reopen(g));
    int dx,dz;settlement(seed,0,0,&dx,&dz);
    int ox=-dx-80,oz=-dz-80;
    CHECK(!frontier_center(g,ox,oz));
    int x,z,deck=old?34:SURFACE_TOWN;CHECK(campsite(g->world,&x,&z,deck));
    CHECK(!prepare_trip(g,x,z,deck));
    CHECK(old?!g->world->land:(g->world->land&&g->world->h==256));
    CHECK(!barter_test(g)&&observed(g,BARTERED));
    puts("PASS saved offer after 40 ticks, single reward at tick 120");
    CHECK(!gather(g,BLAZE,BLAZE_ROD,7)&&observed(g,FIERY));
    CHECK(!gather(g,ENDERMAN,PEARL,13)&&observed(g,GOT_PEARL));
    go_menu(g,BACKPACK);
    for(int i=0;i<7;i++)CHECK(base_craft(g,BLAZE_DUST));
    for(int i=0;i<13;i++)CHECK(base_craft(g,END_EYE));
    go_menu(g,PLAY);CHECK(observed(g,EYES));
    g->player.at=(Vec){UNIT(95-g->extra.ox)+HALF,UNIT(40)+EYE,UNIT(96-g->extra.oz)+HALF};
    g->player.yaw=3072;g->player.pitch=0;
    CHECK(choose(g,PICK_DIAMOND)&&use_action(g,0)&&g->teleport==OVERWORLD+1);
    CHECK(!switch_region(g,g->teleport-1)&&g->region==OVERWORLD);
    CHECK(g->extra.ox==ox&&g->extra.oz==oz&&block(g->world,x+4,deck+2,z)==PORTAL);
    int mx,my,mz;gate_location(g,&mx,&my,&mz);
    int gate_x=ox+mx,gate_z=oz+mz;
    g->player.pitch=900;
    CHECK(choose(g,END_EYE)&&use_action(g,0)&&g->gate_time==64&&possessions(g,END_EYE)==12);
    CHECK(g->gate_bearing==bearing(UNIT(mx)+HALF-g->player.at.x,UNIT(mz)+HALF-g->player.at.z));
    for(int i=0;i<64;i++)adventure_tick(g);
    CHECK(!frontier_center(g,gate_x-88,gate_z-88));
    g->player.at=(Vec){UNIT(88)+HALF,UNIT(12)+EYE,UNIT(83)+HALF};
    CHECK(!collision(g->world,g->player.at)&&observed(g,FOUND_GATE));
    CHECK(!sockets(g));
    CHECK(old?!g->world->land:(g->world->land&&g->world->h==256));
    CHECK(!end_test(g));
    CHECK(g->region==OVERWORLD&&g->extra.ox==hx&&g->extra.oz==hz);
    CHECK(!memcmp(&g->player.at,&spawn,sizeof spawn)&&!collision(g->world,g->player.at));
    CHECK((g->extra.pack.goals&((HOME_AGAIN<<1)-1))==(HOME_AGAIN<<1)-1);
    CHECK(!frontier_center(g,ox,oz)&&block(g->world,x+4,deck+2,z)==PORTAL&&block(g->world,x,deck+1,z)==TABLE);
    CHECK(!frontier_center(g,gate_x-88,gate_z-88)&&block(g->world,88,12,88)==END_PORTAL);
    /* Enter the existing portal a second time through its centre. The
     * first clear must persist, without spawning another boss or reward. */
    g->player.at=(Vec){UNIT(88)+HALF,UNIT(12)+EYE,UNIT(88)+HALF};g->portal=0;
    tick(g,keys_now());CHECK(g->teleport==END+1&&!switch_region(g,g->teleport-1));
    Dragon *d=&g->extra.dragon;
    CHECK(g->region==END&&d->phase==D_CLEAR&&!d->hp&&!d->crystals);
    int fx=96-g->extra.ox,fz=96-g->extra.oz;
    CHECK(block(g->world,fx,76,fz)==DRAGON_EGG&&block(g->world,fx+1,72,fz)==END_PORTAL);
    unsigned xp=0;
    for(int i=0;i<MAX_FLYING;i++)if(g->flying[i].life&&g->flying[i].state==FL_XP)xp+=g->flying[i].kind;
    CHECK(xp==12000);
    g->player.at=(Vec){UNIT(fx+1)+HALF,UNIT(72)+EYE,UNIT(fz)+HALF};g->portal=0;
    tick(g,keys_now());CHECK(g->teleport==OVERWORLD+1&&!switch_region(g,g->teleport-1));
    CHECK(g->region==OVERWORLD&&g->extra.ox==hx&&g->extra.oz==hz);
    CHECK(!memcmp(&g->player.at,&spawn,sizeof spawn)&&!collision(g->world,g->player.at));
    puts("PASS End revisit, defeated dragon, egg, 12000 XP once, repeated return");
    printf("PASS generated Survival seed=%u home=%d,%d village=%d,%d gate=%d,%d goals=17/17 return=exact\n",
        seed,hx+80,hz+80,ox+80,oz+80,gate_x,gate_z);
    return 0;
}
