/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Exercise actual input, simulation and compositing. The preview uses
 * these same deterministic scenes and never opens the live profile. */
#include "display.h"
#include <stdio.h>
#include <string.h>
#define CHECK(e) do{if(!(e)){fprintf(stderr,"Feedback %d: %s\n",__LINE__,#e);return -1;}}while(0)
static void key(Game *g,int code,int down){game_input(g,EV_KEY,code,down);}
static void steps(Game *g,int n){while(n-->0)tick(g,keys_now());}
static int frame(Game *g,const char *dir,int id){
    CHECK(!render_play(g)&&!scene->overflow);
    narrow_all();overlay(g);
    if(dir){
        char path[PATH_MAX];
        CHECK(snprintf(path,sizeof path,"%s/%d.raw",dir,id)<PATH_MAX);
        CHECK(!dump_bytes(path,view,sizeof scene->surface));
    }
    return 0;
}
static int settle(Game *g){
    int budget=12;
    do{CHECK(budget-->0&&!frame(g,NULL,0));}while(g->world->pending_count);
    CHECK(!frame(g,NULL,0)&&!frame(g,NULL,0));
    return 0;
}
static uint32_t pixels(int x,int y,int w,int h){
    uint32_t sum=0;
    for(int j=0;j<h;j++)sum=crc32_add(sum,view+(y+j)*400+x,w*sizeof(Pixel));
    return sum;
}
static uint32_t screen(void){return crc32_data(view,sizeof scene->surface);}
static int field(Game *g,int creative_mode){
    controls_reset();
    CHECK(!new_run(g,MAP_FLAT,creative_mode,2674));
    memset(g->mobs,0,sizeof g->mobs);
    g->menu=PLAY;g->day_mode=1;g->clock=7000;g->light=15;g->info=0;
    g->visuals=0;g->hud=0;g->fov=NORMAL_LENS;
    g->player.at=(Vec){UNIT(64)+HALF,UNIT(6)+EYE,UNIT(63)+HALF};
    g->player.yaw=0;g->player.pitch=-256;
    return 0;
}
static int mining(Game *g,const char *dir){
    CHECK(!field(g,0));
    Level *w=g->world;
    *selected(g)=(Stack){.kind=PICK_IRON,.n=1};
    CHECK(!settle(g));uint32_t empty=screen();
    CHECK(place(w,64,6,66,STONE)&&!settle(g));
    CHECK(g->aim.valid&&g->aim.kind==STONE&&g->aim.pz==65);
    uint32_t stone=screen();
    if(dir){g->hud=1;g->visuals=SHOW_SKY;}
    CHECK(!frame(g,dir,0));
    key(g,KEY_J,1);steps(g,2);
    CHECK(!g->chips&&g->dig_goal>5&&!frame(g,dir,1));
    steps(g,1);
    CHECK(g->chips==3&&g->swing==3&&block(w,64,6,66)==STONE);
    for(unsigned i=0;i<3;i++){
        Chip c=g->chip[i];
        CHECK(c.tile+1==node_tile(STONE,4)&&c.at.z<UNIT(66)&&c.step.z<0);
    }
    CHECK(!frame(g,dir,2)&&g->actor_spans);
    uint32_t hit=screen();
    g->subtick=HALF;CHECK(!frame(g,NULL,0)&&screen()!=hit);
    steps(g,2);CHECK(!frame(g,dir,3));
    g->subtick=0;
    if(!dir){
        key(g,KEY_J,0);CHECK(!g->attack);
        steps(g,17);CHECK(!g->chips&&!frame(g,NULL,0)&&screen()==stone);
        CHECK(!selected(g)->wear&&!possessions(g,COBBLE));
        key(g,BTN_LEFT,1);steps(g,3);
        CHECK(g->chips==3);
    }
    steps(g,g->dig_goal-g->dig_time-1);
    CHECK(block(w,64,6,66)==STONE&&!frame(g,dir,4));
    steps(g,1);key(g,dir?KEY_J:BTN_LEFT,0);
    CHECK(!block(w,64,6,66)&&selected(g)->wear==1&&possessions(g,COBBLE)==1);
    CHECK(g->chips>=26&&g->chips<=MAX_CHIPS);
    for(unsigned i=g->chips-26;i<g->chips;i++){
        Vec at=g->chip[i].at;
        CHECK((at.x>>16)==64&&(at.y>>16)==6&&(at.z>>16)==66);
    }
    CHECK(!frame(g,dir,5)&&g->actor_spans&&g->actor_spans<=MAX_CHIPS*24);
    unsigned clicked=index3(w,64>>4,6>>4,66>>4);
    CHECK(!(w->pending[clicked>>5]&(1u<<(clicked&31))));
    steps(g,3);CHECK(!frame(g,dir,6));
    steps(g,3);CHECK(!frame(g,dir,7));
    if(!dir)CHECK(g->chips&&!save_active(g));
    steps(g,15);CHECK(!g->chips&&!frame(g,dir,8));
    if(!dir){
        CHECK(screen()==empty&&(worker.disabled||scene->retain==2));
        /* Reload a mid-burst save over a new active burst. Neither
         * set of fragments may survive the switch. */
        g->creative=1;
        CHECK(place(w,64,6,66,STONE)&&edit(g,0)&&g->chips);
        CHECK(!load_or_create(g,MAP_FLAT,0,2674)&&!g->chips);
        CHECK(selected(g)->wear==1&&possessions(g,COBBLE)==1&&!block(w,64,6,66));
    }
    return 0;
}
static int materials(Game *g,const char *dir){
    static const Kind kind[]={WOOD,LEAVES,GLASS,GRASS,SNOW_DUST,OAK_HALF};
    for(unsigned i=0;i<sizeof kind/sizeof *kind;i++){
        CHECK(!field(g,1));
        Kind k=kind[i];
        if(k==OAK_HALF||k==SNOW_DUST)g->player.pitch=-330;
        CHECK(place(g->world,64,6,66,k)&&!settle(g));
        CHECK(g->aim.kind==k);
        uint32_t rng=g->rng;
        key(g,BTN_LEFT,1);key(g,BTN_LEFT,0);
        CHECK(!block(g->world,64,6,66)&&g->chips&&g->chips<=MAX_CHIPS&&rng==g->rng);
        for(unsigned j=0;j<g->chips;j++){
            const Chip *c=g->chip+j;
            CHECK((c->uv&15)<=12&&(c->uv>>4)<=12);
            int live=0;
            for(int p=0;p<16;p++)live|=scene->textures[c->tile][c->uv+(p&3)+16*(p>>2)];
            CHECK(live);
            if(k==WOOD)CHECK((c->size>>4)<(c->size&15));
            if(k==LEAVES)CHECK(c->gravity<8);
            if(k==SNOW_DUST)CHECK(c->at.y<UNIT(6)+8192);
            if(k==OAK_HALF)CHECK(c->at.y<UNIT(6)+HALF);
        }
        if(dir)g->visuals=SHOW_SKY;
        steps(g,3);g->subtick=HALF;
        CHECK(!frame(g,dir,10+i)&&g->actor_spans);
    }
    return 0;
}
static int partial_surfaces(Game *g){
    CHECK(!field(g,0));
    Level *w=g->world;
    g->player.pitch=-242;
    CHECK(place(w,64,6,66,OAK_HALF)&&!settle(g)&&g->aim.kind==OAK_HALF&&g->aim.py==7);
    key(g,KEY_J,1);steps(g,3);key(g,KEY_J,0);
    CHECK(g->chips==3);
    for(unsigned j=0;j<g->chips;j++){
        const Chip *c=g->chip+j;
        CHECK(c->at.y>UNIT(6)+HALF&&c->at.y<UNIT(7)&&c->step.y>0);
    }
    for(int turn=0;turn<8;turn++){
        g->creative=1;g->chips=0;
        g->player.pitch=turn&FLIPPED?-200:-330;
        CHECK(place(w,64,6,66,OAK_STEP)&&aim_shape(w,64,6,66,turn));
        Shape s;form_at(w,64,6,66,OAK_STEP,&s);
        CHECK(s.n==2&&ray(g).kind==OAK_STEP&&edit(g,0)&&g->chips==26);
        int used=0;
        for(unsigned j=0;j<g->chips;j++){
            Vec p=g->chip[j].at;
            int x=(p.x>>12)-64*16,y=(p.y>>12)-6*16,z=(p.z>>12)-66*16,hit=0;
            for(int i=0;i<s.n;i++){
                Box b=s.box[i];
                if(x>=b.lo[0]&&x<b.hi[0]&&y>=b.lo[1]&&y<b.hi[1]&&z>=b.lo[2]&&z<b.hi[2])hit|=1<<i;
            }
            CHECK(hit);used|=hit;
        }
        CHECK(used==3);
    }
    return 0;
}
/* The camera and target share voxel row 7. At x=190 the reticle cannot
 * cover the rear edge. Check both the facing plane and the hidden one
 * at normal and widest FOV, including a full-cube control. */
static int partial_outlines(Game *g){
    CHECK(!field(g,1));
    Level *w=g->world;
    CHECK(place(w,64,6,66,STONE));
    const struct {Kind k;int pitch;Fx drop;int seen[2],hidden[2];} cases[]={
        {OAK_HALF,-26,0,{120,120},{144,132}},
        {shape_of(OAK_HALF)->part[1],50,UNIT(35)/100,{122,121},{98,110}},
        {RAIL,-120,0,{116,118},{119,120}},
        {STONE,0,0,{94,108},{102,111}}
    };
    narrow_all();
    g->hud=1;
    for(unsigned i=0;i<sizeof cases/sizeof *cases;i++){
        CHECK(cases[i].k&&place(w,64,7,66,cases[i].k));
        g->player.pitch=cases[i].pitch;g->eye_drop=cases[i].drop;
        for(int wide=0;wide<2;wide++){
            g->fov=wide?LENS_COUNT-1:NORMAL_LENS;
            g->aim=ray(g);
            CHECK(g->aim.valid&&g->aim.kind==cases[i].k&&g->aim.y==7);
            int y=cases[i].seen[wide],back=cases[i].hidden[wide];
            view[400*y+190]=view[400*back+190]=0xa5a5;
            scene->retain=2;scene->dirty[y]=0;
            overlay(g);
            CHECK(view[400*y+190]==RGB(0x353338)&&view[400*back+190]==0xa5a5);
            CHECK(scene->dirty[y]&(0x80000000u>>(190>>4)));
        }
    }
    worker.cached=0;worker.last.rev=0;scene->retain=0;
    puts("PASS same-row slab tops, undersides, rail and cube outlines at 70 and 110 degrees");
    return 0;
}
static int protected_views(Game *g){
    CHECK(!field(g,1));
    Level *w=g->world;
    CHECK(place(w,64,6,66,BEDROCK)&&!edit(g,0)&&!g->chips);
    CHECK(place(w,64,6,66,STONE)&&edit(g,0)&&g->chips==26);
    Chip first[26];memcpy(first,g->chip,sizeof first);
    for(int i=0;i<5;i++){
        CHECK(place(w,64,6,66,STONE)&&edit(g,0)&&g->chips==MAX_CHIPS);
        CHECK(!memcmp(first,g->chip+MAX_CHIPS-26,sizeof first));
    }
    /* Retained foreground depth must hide the entire far burst. */
    CHECK(place(w,64,6,65,STONE)&&place(w,64,7,65,STONE)&&!settle(g)&&g->actor_spans);
    uint32_t covered=screen();g->chips=0;
    CHECK(!frame(g,NULL,0)&&screen()==covered);
    CHECK(!new_run(g,MAP_FRONTIER,1,40893));
    int x=g->extra.ox,z=g->extra.oz;
    g->player.at=(Vec){UNIT(80)+HALF,UNIT(80)+EYE,UNIT(80)+HALF};
    g->player.yaw=g->player.pitch=0;
    CHECK(place(w,80,81,83,STONE)&&edit(g,0)&&g->chips==26);
    memcpy(first,g->chip,sizeof first);
    CHECK(!frontier_center(g,x+16,z-16)&&g->chips==26);
    for(unsigned i=0;i<g->chips;i++){
        CHECK(g->chip[i].at.x==first[i].at.x-UNIT(16)&&g->chip[i].at.z==first[i].at.z+UNIT(16));
    }
    CHECK(!frontier_center(g,1000000,-1000000)&&!g->chips);
    return 0;
}
static int charges(Game *g,const char *dir){
    const Kind items[]={BOW,CROSSBOW,TRIDENT};
    const int lengths[]={20,10,10};
    for(int i=0;i<3;i++){
        CHECK(!field(g,1));
        g->player.pitch=-86;g->hud=1;
        if(dir)g->visuals=SHOW_SKY;
        Stack gear={.kind=items[i],.n=1,.wear=i==1?140:0};
        if(i==1)CHECK(add_charm(&gear,EN_QUICK_CHARGE,3));
        g->bag[0]=g->bag[1]=gear;
        int id=20+4*i,button=i==1?BTN_RIGHT:KEY_K;
        CHECK(!settle(g)&&!frame(g,dir,id));
        uint32_t other=pixels(132,220,16,16),held=pixels(112,220,16,16);
        uint32_t wear=pixels(113,233,14,2);
        key(g,button,1);
        CHECK(g->extra.bow_ticks==1&&g->charge_slot==gear.kind);
        for(int stage=0;stage<3;stage++){
            int t=stage==0?2:stage==1?lengths[i]/2:lengths[i];
            if(stage==2){
                steps(g,t-1-g->extra.bow_ticks);g->subtick=ONE-1;
                ChargePose last=charge_pose(g);
                CHECK(last.pull==ONE-1&&(i==2||last.icon==items[i]+3+!!rune(gear)));
                CHECK(!frame(g,NULL,0)&&view[129*400+213]==WHITE&&view[129*400+214]==BLACK);
                g->subtick=0;
            }
            steps(g,t-g->extra.bow_ticks);
            CHECK(g->extra.bow_ticks==t&&!memcmp(&gear,selected(g),sizeof gear));
            g->subtick=0;
            ChargePose p=charge_pose(g);
            CHECK(p.pull==UNIT(t)/lengths[i]);
            if(i<2)CHECK(p.icon==items[i]+1+2*stage+!!rune(gear));
            else CHECK(p.icon==gear.kind);
            if(rune(gear)){
                /* The glint moves with the simulation. Contrast the
                 * active and idle poses at the exact same tick. */
                int draw=g->extra.bow_ticks;g->extra.bow_ticks=0;
                CHECK(!frame(g,NULL,0));
                other=pixels(132,220,16,16);
                CHECK(pixels(113,233,14,2)==wear);
                g->extra.bow_ticks=draw;
            }
            CHECK(!frame(g,dir,id+stage+1)&&pixels(132,220,16,16)==other);
            if(i==1)CHECK(pixels(113,233,14,2)==wear);
            uint32_t icon=pixels(112,220,16,16);
            CHECK(i==2?icon==held:icon!=held);held=icon;
            uint32_t hand=pixels(223,65,177,148);
            g->subtick=HALF;
            CHECK(!frame(g,NULL,0));
            if(stage<2){
                CHECK(charge_pose(g).pull>p.pull&&charge_pose(g).pull<ONE);
                CHECK(pixels(223,65,177,148)!=hand);
            }else CHECK(charge_pose(g).pull==ONE&&pixels(223,65,177,148)==hand&&view[129*400+214]==MINT);
        }
        key(g,KEY_F5,1);key(g,KEY_F5,0);
        CHECK(!frame(g,NULL,0)&&g->view_active==1&&view[227*400+324]==MINT);
        key(g,KEY_F5,1);key(g,KEY_F5,0);
        CHECK(!frame(g,dir,32+i)&&g->view_active==2&&view[227*400+324]==MINT);
        key(g,KEY_F5,1);key(g,KEY_F5,0);
        if(i==1){
            key(g,button,0);
            CHECK(base_kind(selected(g)->kind)==CROSS_LOADED&&selected(g)->wear==gear.wear);
        }else{
            /* Two equal items in different slots cannot inherit a draw. */
            key(g,KEY_2,1);key(g,KEY_2,0);key(g,button,0);
            CHECK(g->player.slot==1&&!g->extra.bow_ticks&&!g->using_item&&!g->flying[0].life);
            CHECK(!memcmp(&g->bag[0],&gear,sizeof gear)&&!memcmp(&g->bag[1],&gear,sizeof gear));
        }
    }
    return 0;
}
static int interrupted(Game *g){
    for(int quick=0;quick<=3;quick++){
        CHECK(!field(g,1));
        Stack gear={.kind=CROSSBOW,.n=1,.wear=46};
        if(quick)CHECK(add_charm(&gear,EN_QUICK_CHARGE,quick));
        *selected(g)=gear;
        int duration=25-5*quick;
        key(g,KEY_K,1);steps(g,duration-2);
        CHECK(g->extra.bow_ticks==duration-1&&charge_pose(g).pull<ONE);
        key(g,KEY_K,0);
        CHECK(!charge_pose(g).pull&&!memcmp(&gear,selected(g),sizeof gear));
        key(g,BTN_RIGHT,1);steps(g,duration-1);
        CHECK(charge_pose(g).pull==ONE);
        key(g,KEY_1,1);key(g,KEY_1,0);
        CHECK(charge_pose(g).pull==ONE);
        key(g,KEY_Q,1);key(g,KEY_Q,0);key(g,BTN_RIGHT,0);
        CHECK(!g->using_item&&!g->extra.bow_ticks&&!selected(g)->kind);
        CHECK(!memcmp(&gear,&g->drops[0].stack,sizeof gear));
    }
    return 0;
}
/* The turn and the click can share a single input batch. The previous
 * picture then has the wrong occluder, in either direction. */
static int turning_click(Game *g){
    CHECK(!field(g,1));
    int speed=g->look_speed;
    g->look_speed=8;
    g->player.yaw=1024;g->player.pitch=-173;
    CHECK(add_mob(g,COW,64,66,6,2048)&&place(g->world,64,7,65,STONE));
    *selected(g)=(Stack){0};
    CHECK(!settle(g)&&!g->aim.valid);
    int hp=g->mobs[0].hp;
    game_input(g,EV_REL,REL_X,-128);
    CHECK(!g->player.yaw&&ray(g).kind==STONE);
    key(g,BTN_LEFT,1);key(g,BTN_LEFT,0);
    CHECK(g->mobs[0].hp==hp&&!block(g->world,64,7,65));
    key(g,KEY_J,1);key(g,KEY_J,0);
    CHECK(g->mobs[0].hp==hp-1);
    g->look_speed=speed;
    CHECK(!field(g,0));
    g->look_speed=8;g->player.yaw=1024;g->player.pitch=-173;
    CHECK(add_mob(g,COW,64,66,6,2048)&&place(g->world,64,7,65,STONE));
    memset(g->bag,0,sizeof g->bag);
    *selected(g)=(Stack){.kind=BUCKET,.n=1};
    CHECK(!settle(g)&&!g->aim.valid);
    game_input(g,EV_REL,REL_X,-128);
    key(g,BTN_RIGHT,1);key(g,BTN_RIGHT,0);
    CHECK(!possessions(g,MILK)&&possessions(g,BUCKET)==1);
    CHECK(place(g->world,64,7,65,AIR));g->action_cd=0;
    key(g,KEY_K,1);key(g,KEY_K,0);
    CHECK(possessions(g,MILK)==1&&!possessions(g,BUCKET));
    g->look_speed=speed;
    puts("PASS same-frame turn, occluded attack and use, immediate target after clearing a wall");
    return 0;
}
static int held_changes(Game *g){
    CHECK(!field(g,0));Level *w=g->world;
    CHECK(place(w,64,6,66,STONE)&&ray(g).kind==STONE);
    g->extra.pack.offhand=(Stack){.kind=SHIELD,.n=1};
    *selected(g)=(Stack){.kind=PICK_IRON,.n=1};
    key(g,BTN_RIGHT,1);steps(g,1);
    CHECK(g->blocking==GUARD_USE);
    /* Holding guard must not open a crafting screen when the target
     * changes. A fresh click must still reach the block first. */
    CHECK(place(w,64,6,66,TABLE));steps(g,7);
    CHECK(g->menu==PLAY&&g->blocking);
    key(g,BTN_RIGHT,0);CHECK(!g->blocking);
    key(g,KEY_K,1);key(g,KEY_K,0);CHECK(g->menu==WORKBENCH);
    go_menu(g,PLAY);steps(g,7);
    CHECK(place(w,64,6,66,STONE));
    key(g,KEY_LEFTSHIFT,1);steps(g,1);CHECK(g->blocking==GUARD_CROUCH);
    key(g,KEY_LEFTSHIFT,0);steps(g,1);CHECK(!g->blocking);
    g->extra.pack.offhand.wear=item[SHIELD].uses-1;
    key(g,KEY_K,1);Vec from=g->player.at;from.z+=ONE;
    CHECK(defend(g,from,5)&&!g->extra.pack.offhand.kind&&!g->blocking&&!g->using_item);
    key(g,KEY_K,0);steps(g,7);
    *selected(g)=(Stack){.kind=ZOOM_GLASS,.n=1};g->bag[1]=(Stack){.kind=STONE,.n=5};
    key(g,KEY_K,1);steps(g,2);CHECK(g->telescope);
    key(g,KEY_2,1);key(g,KEY_2,0);steps(g,6);
    CHECK(!g->telescope&&!g->using_item&&selected(g)->n==5&&!block(w,64,6,65));
    key(g,KEY_K,0);
    *selected(g)=(Stack){.kind=PICK_IRON,.n=1};
    key(g,KEY_J,1);steps(g,3);int iron=g->dig_goal;
    CHECK(g->dig_time==3&&iron>3);
    key(g,KEY_Q,1);key(g,KEY_Q,0);steps(g,1);
    int bare=g->dig_goal;
    CHECK(!selected(g)->kind&&g->dig_time==1&&bare>iron);
    key(g,KEY_J,0);key(g,KEY_J,1);steps(g,1);CHECK(g->dig_goal==bare);
    key(g,KEY_J,0);
    *selected(g)=(Stack){.kind=PICK_IRON,.n=1};
    key(g,KEY_J,1);steps(g,3);
    CHECK(place(w,64,6,66,OBSIDIAN));steps(g,1);int hard=g->dig_goal;
    CHECK(g->dig_time==1&&hard>iron);
    key(g,KEY_J,0);key(g,KEY_J,1);steps(g,1);CHECK(g->dig_goal==hard);
    key(g,KEY_J,0);
    puts("PASS offhand guard, crafting priority, shield break, zoom cancellation, tool drop and block substitution");
    return 0;
}
static int falling(Game *g,const char *dir){
    CHECK(!field(g,1));
    g->player.pitch=-173;
    *selected(g)=(Stack){0};
    if(dir){g->visuals=SHOW_SKY;g->hud=1;}
    CHECK(!settle(g));
    uint32_t bare=screen();
    CHECK(add_mob(g,COW,64,66,6,2048)&&!frame(g,dir,40));
    int life=g->mobs[0].hp;
    key(g,KEY_J,1);key(g,KEY_J,0);
    CHECK(g->mobs[0].hp==life-1&&g->impacts[0].flash&&!frame(g,dir,41));
    harm_mob(g,g->mobs,life);
    CHECK(!g->mobs[0].type&&g->fallen[0].body.type==COW&&!interact_mob(g,0));
    int id=42;
    for(int i=0;i<FALL_TIME;i++){
        const Fallen *f=g->fallen;
        CHECK(f->body.type==COW&&f->age==i);
        if(i==2||i==6||i==12||i==17){
            CHECK(!frame(g,dir,id++)&&g->actor_spans&&screen()!=bare);
            if(i!=12){
                uint32_t zero=screen();
                g->subtick=HALF;CHECK(!frame(g,NULL,0)&&screen()!=zero);g->subtick=0;
            }
        }
        gear_tick(g,keys_now());
    }
    CHECK(!g->fallen[0].body.type&&!frame(g,dir,46)&&screen()==bare);
    /* A resident's work schedule owns its AI timer. A brief colour
     * change must still expire, even if the resident remains still. */
    CHECK(add_mob(g,VILLAGER,64,66,6,2048));
    harm_mob(g,g->mobs,1);
    CHECK(g->impacts[0].flash&&!frame(g,NULL,0));
    uint32_t red=screen();
    for(int i=0;i<4;i++)gear_tick(g,keys_now());
    CHECK(!g->impacts[0].flash&&!frame(g,NULL,0)&&screen()!=red);
    return 0;
}
static int hearts(Game *g,const char *dir){
    CHECK(!field(g,0));g->hud=1;
    if(dir)g->visuals=SHOW_SKY;
    /* Separate the damage fade from fast post-meal healing. */
    g->player.saturation=g->extra.pack.sat10=0;
    g->player.hp=13;g->vitals.absorption=2;g->vitals.expires=100;
    CHECK(!settle(g)&&!frame(g,dir,50));
    uint32_t before=pixels(109,199,81,9);
    hurt(g,2);
    CHECK(g->player.hp==13&&!g->vitals.absorption&&!frame(g,dir,51));
    CHECK(pixels(109,199,81,9)==before);
    uint32_t still_full=pixels(109,199,37,9);
    g->player.recovery=0;hurt(g,4);
    CHECK(g->player.hp==9&&g->previous_hp==13&&!frame(g,dir,52));
    uint32_t lost=pixels(146,199,16,9);
    CHECK(pixels(109,199,37,9)==still_full);
    steps(g,5);CHECK(!frame(g,dir,53)&&pixels(146,199,16,9)!=lost);
    steps(g,5);CHECK(!frame(g,dir,54)&&!g->damage&&g->player.hp==9);
    uint32_t clear=screen();g->previous_hp=0;
    CHECK(!frame(g,NULL,0)&&screen()==clear);
    /* Status tints change the filled half only. Wither takes precedence,
     * and the last affected frame must give way to an unmodified row. */
    uint32_t row=pixels(109,199,81,9),hollow=pixels(146,199,44,9);
    CHECK(view[199*400+111]==BLACK&&view[202*400+145]==0xf8a3);
    apply_status(g,NULL,EF_POISON,1,2);
    CHECK(!frame(g,dir,55)&&view[202*400+145]==RGB(0x9eaf19));
    CHECK(pixels(146,199,44,9)==hollow);
    apply_status(g,NULL,EF_WITHERING,1,1);
    CHECK(!frame(g,dir,56)&&view[202*400+145]==RGB(0x201722));
    CHECK(pixels(146,199,44,9)==hollow);
    conditions(g);
    CHECK(!frame(g,NULL,0)&&view[202*400+145]==RGB(0x9eaf19));
    conditions(g);
    CHECK(!frame(g,NULL,0)&&pixels(109,199,81,9)==row);
    g->ticks=4;apply_status(g,NULL,EF_REGENERATION,1,1);
    uint32_t before_pulse=pixels(109,197,81,11);
    CHECK(!frame(g,dir,57)&&view[197*400+127]==BLACK&&view[200*400+129]==0xf8a3);
    conditions(g);
    CHECK(!frame(g,NULL,0)&&pixels(109,197,81,11)==before_pulse);
    /* Refilling the last half restores the right-hand fill at tick
     * ten. Already-full slots and the following hollow stay put. */
    g->player.hp=9;g->player.hunger=20;g->player.saturation=5;
    g->vitals.meal_timer=0;g->food_tick=0;
    steps(g,9);
    CHECK(!frame(g,NULL,0)&&g->player.hp==9&&pixels(109,199,81,9)==row);
    steps(g,1);
    CHECK(!frame(g,NULL,0)&&g->player.hp==10&&pixels(109,199,37,9)==still_full);
    CHECK(view[202*400+146]==0xf8a3&&view[202*400+150]==RGB(0x393939));
    return 0;
}
/* Subtitles are deliberately independent of the PCM device. Drive the
 * settings widget and compare a retained frame with the clean HUD. */
static int subtitles(Game *g,const char *dir){
    CHECK(!field(g,0));
    int original_sound=g->sound;
    g->sound=0;g->hud=1;g->visuals=SHOW_SKY;
    subtitle_event(g,SUB_LAND,NULL);CHECK(!g->subtitles[0].id);
    go_menu(g,OPTIONS);paint_menu(g);
    int pos=-1;
    for(int i=0;i<widget_count;i++)if(widgets[i].act==ACT_SET&&widgets[i].value==2)pos=i;
    CHECK(pos>=0);g->selected=pos;g->pointer=0;
    key(g,KEY_RIGHT,1);key(g,KEY_RIGHT,0);
    CHECK(g->selected>=0&&g->selected<widget_count&&widgets[g->selected].act==ACT_SET&&
          widgets[g->selected].value==11);
    key(g,KEY_UP,1);key(g,KEY_UP,0);CHECK(widgets[g->selected].r.y==65);
    key(g,KEY_DOWN,1);key(g,KEY_DOWN,0);CHECK(widgets[g->selected].value==2);
    key(g,KEY_RIGHT,1);key(g,KEY_RIGHT,0);
    key(g,KEY_RIGHT,1);key(g,KEY_RIGHT,0);CHECK(widgets[g->selected].value==3);
    key(g,KEY_LEFT,1);key(g,KEY_LEFT,0);CHECK(widgets[g->selected].value==11);
    key(g,KEY_ENTER,1);key(g,KEY_ENTER,0);
    CHECK(!g->sound&&g->visuals==(SHOW_SKY|SHOW_SUBTITLES));
    if(dir){
        char path[PATH_MAX];paint_menu(g);
        CHECK(snprintf(path,sizeof path,"%s/60.raw",dir)<PATH_MAX&&!dump_bytes(path,view,sizeof scene->surface));
    }
    /* Moving clouds also use the tick counter. Compare the entire
     * retained frame with a clean render at the same sky phase. */
    const uint32_t when=0xfffffff0u;
    go_menu(g,PLAY);g->ticks=when+34u+SUB_TICKS;
    CHECK(!settle(g)&&!frame(g,dir,61));
    uint32_t bare=screen(),background=pixels(280,170,119,45);
    g->ticks=when;
    Vec left=g->player.at;left.x-=UNIT(4);
    Vec right=g->player.at;right.x+=UNIT(3);right.z+=ONE;
    Vec distant=right;distant.y+=UNIT(17);
    subtitle_event(g,SUB_OPEN,&distant);CHECK(!g->subtitles[0].id);
    subtitle_event(g,SUB_STEPS,NULL);
    subtitle_event(g,SUB_STEPS,NULL);
    CHECK(g->subtitles[0].id==SUB_STEPS&&!g->subtitles[1].id);
    subtitle_event(g,SUB_OPEN,&left);subtitle_event(g,SUB_NOTE,&right);
    CHECK(subtitle_side(g,g->subtitles)==1&&subtitle_side(g,g->subtitles+1)==-1&&
          !subtitle_side(g,g->subtitles+2));
    CHECK(!frame(g,dir,62)&&pixels(280,170,119,45)!=background);
    CHECK(!frame(g,NULL,0)&&screen()!=bare);
    g->player.yaw=2048;
    CHECK(subtitle_side(g,g->subtitles)==-1&&subtitle_side(g,g->subtitles+1)==1);
    g->player.yaw=1024;CHECK(!subtitle_side(g,g->subtitles+1));
    g->player.yaw=0;
    g->extra.ox+=16;g->player.at.x-=UNIT(16);
    CHECK(subtitle_side(g,g->subtitles)==1&&subtitle_side(g,g->subtitles+1)==-1);
    g->extra.ox-=16;g->player.at.x+=UNIT(16);
    g->ticks+=34;
    subtitle_event(g,SUB_ALERT,&left);
    CHECK(g->subtitles[0].id==SUB_ALERT&&g->subtitles[2].id==SUB_OPEN);
    CHECK(!frame(g,dir,63));
    g->ticks+=SUB_TICKS;
    CHECK(!frame(g,dir,64)&&screen()==bare);
    subtitle_event(g,SUB_EAT,NULL);
    CHECK(!frame(g,NULL,0)&&screen()!=bare);
    action(g,(Widget){.act=ACT_SET,.value=11},0,0);
    CHECK(!g->sound&&g->visuals==SHOW_SKY&&!g->subtitles[0].id);
    CHECK(!frame(g,NULL,0)&&screen()==bare);
    g->visuals|=SHOW_SUBTITLES;
    /* Exercise real game actions as well as the event buffer. */
    Level *w=g->world;
    *selected(g)=(Stack){.kind=COPPER_DOOR,.n=1};
    Aim base={60,5,64,60,6,64,1,block(w,60,5,64),ONE};
    CHECK(joinery_put(g,base,60,6,64)&&hinge_set(g,60,6,64,1,0));
    CHECK(g->subtitles[0].id==SUB_OPEN&&subtitle_side(g,g->subtitles)==-1);
    CHECK(hinge_set(g,60,6,64,0,0)&&g->subtitles[0].id==SUB_CLOSE);
    CHECK(place(w,67,6,64,NOTE_BLOCK)&&ring_note(g,device_at(w,address(w,67,6,64)),0));
    CHECK(g->subtitles[0].id==SUB_NOTE&&subtitle_side(g,g->subtitles)==1);
    CHECK(add_mob(g,CREEPER,64,66,6,2048));int hostile=1;
    new_behavior(g,g->mobs,0,UNIT(2),&hostile);
    CHECK(g->fuse[0]==1&&g->subtitles[0].id==SUB_ALERT);
    g->player.at.z-=UNIT(9);
    new_behavior(g,g->mobs,0,UNIT(11),&hostile);
    CHECK(!g->fuse[0]);
    unsigned char walk[KEY_CNT]={0};
    walk[KEY_W]=1;g->player.distance=UNIT(2)-1;
    move_player(g,walk,ONE/20);
    CHECK(g->subtitles[0].id==SUB_STEPS);
    hurt(g,1);CHECK(g->subtitles[0].id==SUB_HURT);
    CHECK(!new_run(g,MAP_FLAT,0,2674)&&!g->subtitles[0].id&&(g->visuals&SHOW_SUBTITLES));
    g->sound=original_sound;g->visuals=MOTION_DEFAULT;
    return 0;
}
int feedback_test(Game *g){
    if(!(scene->detail&1))return 0;
    CHECK(!turning_click(g)&&!held_changes(g));
    CHECK(!mining(g,NULL)&&!materials(g,NULL)&&!partial_surfaces(g)&&!partial_outlines(g)&&!protected_views(g));
    puts("PASS textured mining, first frame on a seam, release, wear, drop, retained depth, occlusion, 40-chip limit, RNG, rebase and reload");
    CHECK(!charges(g,NULL)&&!interrupted(g)&&!falling(g,NULL)&&!hearts(g,NULL));
    CHECK(!subtitles(g,NULL));
    puts("PASS silent cues, keyboard switch, direction, range, rebase, wrap, expiration, retained HUD and world changes");
    puts("PASS held icons, charge interpolation, Quick Charge, identical slot cancellation, fall, dispersal, flash expiry, half-hearts, poison, wither, regeneration and cleanup");
    return 0;
}
/* Diagnostic frames of one normal Survival tap, using the real camera,
 * input bindings, ticks, actor spans, renderer and overlay. */
int contact_preview(Game *g,const char *dir){
    CHECK(!field(g,0));
    memset(g->bag,0,sizeof g->bag);
    g->player.pitch=-200;g->player.ground=1;
    g->visuals=SHOW_SKY;g->hud=1;g->message_until=0;
    CHECK(!settle(g)&&add_mob(g,COW,64,66,6,1024));
    Mob *cow=g->mobs;
    int life=cow->hp;
    CHECK(!frame(g,dir,70));
    key(g,BTN_LEFT,1);key(g,BTN_LEFT,0);
    for(int i=0;i<=5;i++){
        if(i)steps(g,1);
        CHECK(cow->type==COW&&cow->hp==life-1);
        CHECK(!frame(g,dir,71+i)&&g->actor_spans);
        printf("contact tick=%d hp=%d/%d spans=%d block=%d target=%d\n",i,cow->hp,life,g->actor_spans,
               g->aim.valid,aimed_mob(g)==cow);
    }
    return 0;
}
int feedback_preview(Game *g,const char *dir){
    CHECK(!mining(g,dir)&&!materials(g,dir)&&!charges(g,dir)&&!falling(g,dir)&&!hearts(g,dir)&&!subtitles(g,dir));
    return 0;
}
