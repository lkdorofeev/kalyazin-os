/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Disposable SDW1/SDW2 profiles only. The regular world and physical
 * panel surveys keep their original IDs, generators and cameras. */
#include "world_info.h"
static int wild_fixture(Game *g,uint32_t version,unsigned id,unsigned seed){
    WorldInfo info={.version=version,.id=id,.seed=seed,.title="Terrain test"};
    info.check=world_info_check(&info);
    int dir=world_dir(g);
    CHECK(dir>=0);
    char file[32];snprintf(file,sizeof file,"world-%08x.mcw",id);
    int fd=openat(dir,file,O_CREAT|O_EXCL|O_NOFOLLOW|O_WRONLY|O_CLOEXEC,0600);
    close(dir);
    CHECK(fd>=0);
    int ok=write(fd,&info,sizeof info)==sizeof info;
    CHECK(!close(fd)&&ok);
    snprintf(g->slot_prefix,sizeof g->slot_prefix,"w%08x-",id);
    g->world_seed=seed;
    return 0;
}
static int wild_legacy_test(Game *g,Kind *p){
    /* Reference values from the old ARM executable, including negative
     * columns, the village origin, mineral bands and remote coordinates. */
    static const int chunks[][2]={{0,0},{-1,-1},{4,4},{-3,5},{7,9},{-12,17},
        {52420,-93832},{-999990,999910}};
    static const unsigned seeds[]={0,1,24,8505,UINT32_MAX};
    for(int v=0;v<2;v++){
        unsigned crc=0;
        for(unsigned i=0;i<sizeof seeds/sizeof *seeds;i++)
            for(unsigned j=0;j<sizeof chunks/sizeof *chunks;j++){
                (v?natural_column:terrain_column)(p,seeds[i],chunks[j][0],chunks[j][1]);
                crc=crc32_add(crc,p,COLUMN_SIZE*sizeof *p);
            }
        CHECK(crc==(v?0xb52f3fe3u:0xe71e4512u));
    }
    g->world_ready=0;
    CHECK(!wild_fixture(g,WORLD_INFO,0x66000001,93));
    CHECK(!start_loaded(g,MAP_FRONTIER,0)&&g->world->land->natural==1);
    CHECK(g->world->base_crc==dice(93^0x917ca2e4u));
    Vec spawn=g->player.at;
    CHECK(place(g->world,81,83,82,GLASS)&&!keep_world(g));
    CHECK(!start_loaded(g,MAP_FRONTIER,0)&&block(g->world,81,83,82)==GLASS);
    CHECK(!keep_world(g));
    go_menu(g,WORLDS);paint_menu(g);worlds_edit(g,ACT_EDIT_WORLD,0);
    CHECK(g->menu==WORLD_DETAIL);worlds_edit(g,ACT_RECREATE,0);
    CHECK(g->menu==CREATE_WORLD);worlds_edit(g,ACT_MAKE_WORLD,0);
    CHECK(g->pending&&g->world_seed==93&&strcmp(g->slot_prefix,"w66000001-"));
    CHECK(!start_loaded(g,MAP_FRONTIER,0)&&g->world->land->natural==1);
    CHECK(!memcmp(&spawn,&g->player.at,sizeof spawn)&&!block(g->world,81,83,82));
    CHECK(!keep_world(g));
    puts("PASS 80 original Frontier and SDW1 columns, saved edits and SDW1 re-creation");
    return 0;
}
static int wild_boundaries(Kind *p){
    /* Negative seams through a pyramid, forest, igloo, ship and village.
     * Validate orientations as well as voxels in both generation orders. */
    static const int cases[][3]={{12,-4,-13},{36,-12,7},{43,-14,-12},
        {81,12,-7},{93,-2,-2},{48,-7,3},{7,10,10},{37,-5,11}};
    Orient a={0};
    for(unsigned i=0;i<sizeof cases/sizeof *cases;i++){
        unsigned crc[9];
        int chests=0,tree=0;
        for(int pass=0;pass<2;pass++)for(int n=0;n<9;n++){
            int q=pass?8-n:n,seed=cases[i][0],cx=cases[i][1]+q%3,cz=cases[i][2]+q/3;
            a.n=0;
            CHECK(!wild_column(p,&a,0,seed,cx,cz));
            /* The same sandstone floor crosses X=-49/-48 at Z=-194. */
            if(!i&&cz==-13&&(cx==-4||cx==-3))
                CHECK(p[(37<<8)+(14<<4)+(cx==-4?15:0)]==SANDSTONE);
            unsigned hash=crc32_data(p,COLUMN_SIZE*sizeof *p);
            hash=crc32_add(hash,a.v,a.n*sizeof *a.v);
            if(pass){CHECK(hash==crc[q]);continue;}
            crc[q]=hash;
            for(unsigned j=0;j<a.n;j++){
                unsigned at=a.v[j]>>4;
                CHECK(at<COLUMN_SIZE&&legal_shape(p[at]|((a.v[j]&15)<<12)));
            }
            for(int j=22*256;j<COLUMN_SIZE;j++){
                Kind k=p[j];
                if(item[k].flags&LEAF)tree++;
                if(!coffer(k))continue;
                Store first={0},second={0};
                int x=16*cx+(j&15),z=16*cz+((j>>4)&15),y=j>>8;
                CHECK(wild_supply(&first,seed,x,y,z)&&wild_supply(&second,seed,x,y,z));
                CHECK(!memcmp(&first,&second,sizeof first));
                int count=0;
                for(int h=0;h<27;h++){
                    CHECK(valid_stack(first.cells[h]));
                    count+=first.cells[h].n;
                }
                CHECK(count>0);chests++;
            }
        }
        if(i==1)CHECK(tree>400);
        else CHECK(chests>0);
    }
    free(a.v);
    puts("PASS SDW2 reverse-order seams, orientations, mixed canopy and repeatable landmark loot");
    return 0;
}
static int wild_schedule_test(Game *g,unsigned seed,int cx,int cz){
    CHECK(!wild_fixture(g,WORLD_WILD,0x66000100+seed,seed));
    CHECK(!start_loaded(g,MAP_FRONTIER,0)&&g->world->land->natural==2);
    CHECK(g->world->base_crc==dice(seed^0xc1de076bu)&&world_generation(g,seed+1)<0);
    Level *w=g->world;
    memset(g->mobs,0,sizeof g->mobs);memset(g->animal,0,sizeof g->animal);
    CHECK(!frontier_center(g,cx-80,cz-80));
    g->player.at=(Vec){UNIT(80)+HALF,UNIT(35)+EYE,UNIT(82)+HALF};
    CHECK(!collision(w,g->player.at));
    g->night=0;g->clock=7000;
    for(int i=0;i<600;i++){g->ticks=i;village_tick(g);}
    int people=0,guard=0,homes=0,jobs=0,worked=0,asleep=0;
    for(int i=0;i<MAX_MOBS;i++){
        people+=g->mobs[i].type==VILLAGER;guard+=g->mobs[i].type==GOLEM;
    }
    for(int i=0;i<MAX_CITIZENS;i++){
        homes+=!!g->villagers[i].bed;jobs+=!!g->villagers[i].work;
        worked+=!!g->villagers[i].stall;
    }
    CHECK(people==2&&guard==1&&homes==2&&jobs==2&&worked==2);
    g->night=1;g->clock=20500;
    for(int i=600;i<1200;i++){g->ticks=i;village_tick(g);}
    for(int i=0;i<MAX_MOBS;i++)asleep+=g->mobs[i].type==VILLAGER&&!!(g->mobs[i].state&SLEEPING);
    CHECK(asleep==2);
    return 0;
}
static int wild_community_test(Game *g){
    /* In seed 291 the northwest trial shaft used to leave a resident
     * standing on top of its lamp, too high to claim a bed or a job. */
    CHECK(!wild_schedule_test(g,291,80,-32));
    CHECK(block(g->world,69,34,80)==796&&block(g->world,71,35,82)==AIR);
    CHECK(!keep_world(g));
    CHECK(!wild_schedule_test(g,93,-16,-16));
    Level *w=g->world;
    int at=address(w,64,35,75);
    CHECK(at>=0&&coffer(w->blocks[at]));
    int box=store_at(w,at,1);
    CHECK(box>=0);
    Stack empty[27]={{0}};
    CHECK(memcmp(w->stores[box].cells,empty,sizeof empty));
    memcpy(w->stores[box].cells,empty,sizeof empty);
    CHECK(place(w,63,84,75,GLASS)&&place(w,64,84,75,BRICK));
    CHECK(!frontier_center(g,256,256)&&!frontier_center(g,-96,-96));
    CHECK(block(w,63,84,75)==GLASS&&block(w,64,84,75)==BRICK);
    box=store_at(w,address(w,64,35,75),1);
    CHECK(box>=0&&!memcmp(w->stores[box].cells,empty,sizeof empty));
    CHECK(!keep_world(g)&&!start_loaded(g,MAP_FRONTIER,0));
    CHECK(w->land->natural==2&&block(w,63,84,75)==GLASS&&block(w,64,84,75)==BRICK);
    box=store_at(w,address(w,64,35,75),1);
    CHECK(box>=0&&!memcmp(w->stores[box].cells,empty,sizeof empty));
    CHECK(!keep_world(g));g->slot_prefix[0]=0;
    puts("PASS SDW2 work and sleep in two villages, trial entrance, emptied chest and cross-seam edits after eviction and reload");
    return 0;
}
static int wilderness_test(Game *g){
    Kind *p=malloc(COLUMN_SIZE*sizeof *p);CHECK(p);
    int failed=wild_legacy_test(g,p)||wild_boundaries(p);
    free(p);
    return failed||wild_community_test(g);
}
static int wild_timings(void){
    /* Match all absolute samples across versions. Keep the clock out of
     * the normal test suite and allow measurement on the physical ARM. */
    Kind *p=malloc(COLUMN_SIZE*sizeof *p);CHECK(p);
    Orient a={0};
    for(int version=1;version<=2;version++){
        int64_t start=ns();
        for(int z=-8;z<8;z++)for(int x=-8;x<8;x++){
            if(version==1)natural_column(p,93,x,z);
            else {a.n=0;CHECK(!wild_column(p,&a,0,93,x,z));}
        }
        printf("SDW%d seed 93 terrain only, 256 columns, mean %lld us/column\n",
               version,(long long)((ns()-start)/256000));
    }
    free(p);free(a.v);return 0;
}
static int wilderness_preview(Game *g,const char *dir){
    static const struct {const char *name;int seed,x,feet,z,yaw,pitch;} route[]={
        {"village",93,-15,36,-18,-309,-40},{"workshop",93,-21,35,-13,-1600,-44},
        {"houses",117,-16,37,132,2010,-42},{"temple",12,-58,42,-197,890,-91},
        {"forest",65,48,40,115,0,24},{"cherry",437,17,41,-2,0,-10},
        {"taiga",16,-224,37,-192,0,0},{"wreck",81,185,36,-86,898,-11},
        {"tower",7,175,50,157,0,84},{"ruin",48,-95,43,74,2048,-68},
        {"igloo",43,-218,43,-191,36,-118},{"portal",37,-84,50,191,923,-34}
    };
    CHECK(snprintf(g->profile,sizeof g->profile,"%s/terrain-XXXXXX",dir)<(int)sizeof g->profile);
    CHECK(mkdtemp(g->profile));
    g->range=24;g->visuals=MOTION_DEFAULT;g->fov=NORMAL_LENS;
    for(unsigned i=0;i<sizeof route/sizeof *route;i++){
        unsigned id=0x77000000u+i;
        CHECK(!wild_fixture(g,WORLD_WILD,id,route[i].seed));
        CHECK(!new_run(g,MAP_FRONTIER,0,route[i].seed)&&!collision(g->world,g->player.at));
        memset(g->mobs,0,sizeof g->mobs);memset(g->animal,0,sizeof g->animal);
        int x=route[i].x,z=route[i].z;
        CHECK(!frontier_center(g,(x&~15)-80,(z&~15)-80));
        g->player.at=(Vec){UNIT(x-g->extra.ox)+HALF,UNIT(route[i].feet)+EYE,UNIT(z-g->extra.oz)+HALF};
        CHECK(!collision(g->world,g->player.at));
        g->player.yaw=route[i].yaw;g->player.pitch=route[i].pitch;
        g->menu=PLAY;g->info=g->hud=0;g->message_until=0;
        villagers_join(g);
        CHECK(!render_play(g)&&!scene->overflow);narrow_all();
        char path[PATH_MAX];
        CHECK(snprintf(path,sizeof path,"%s/%s.raw",dir,route[i].name)<PATH_MAX);
        CHECK(!dump_bytes(path,view,sizeof scene->surface));
        printf("SDW2 %s seed=%d x=%d y=%d z=%d pixel CRC=%08x\n",route[i].name,
               route[i].seed,x,route[i].feet,z,crc32_data(view,sizeof scene->surface));
        CHECK(snprintf(path,sizeof path,"%s/world-%08x.mcw",g->profile,id)<PATH_MAX);
        CHECK(!unlink(path));
    }
    CHECK(!rmdir(g->profile));g->profile[0]=g->slot_prefix[0]=0;
    return wild_timings();
}
