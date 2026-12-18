/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* On-board display tests. Each run owns a disposable world and invokes the
 * same simulation, input, HUD, renderer, VDMA and page-flip code as play. */
#include "display.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
enum { SHORT_RUN=120, LONG_RUN=1200 };
static int shot(Display *d,const char *dir,const char *id){
    char path[PATH_MAX];
    int r=snprintf(path,sizeof path,"%s/%s.xrgb",dir,id);
    if(r<1||r>=(int)sizeof path||capture(d,path))return -1;
    printf("image=%s rgb565_crc=%08x\n",id,crc32_data(view,sizeof scene->surface));
    return 0;
}
static void memory(const char *tag){
    FILE *f=fopen("/proc/meminfo","r");char line[160];
    if(!f)return;
    int total=0,available=0,freek=0,cache=0,buffers=0;
    while(fgets(line,sizeof line,f)){
        if(sscanf(line,"MemTotal: %d",&total)==1)continue;
        if(sscanf(line,"MemFree: %d",&freek)==1)continue;
        if(sscanf(line,"MemAvailable: %d",&available)==1)continue;
        if(sscanf(line,"Buffers: %d",&buffers)==1)continue;
        if(sscanf(line,"Cached: %d",&cache)==1)break;
    }
    fclose(f);
    printf("%s_KiB available=%d used_excl_cache_buffers=%d\n",tag,available,total-freek-cache-buffers);
}
static int frame(Game *g,Display *d){
    draw_actors(g);
    if(session_render(g)||scene->overflow)return -1;
    overlay(g);return present(d);
}
/* A busy farm on the regular streaming map. No camera cuts, fixed
 * screenshots or benchmark-only rendering. Keep the first row clear of
 * the normal villagers' route to the houses. */
static int paddock(Game *g){
    static const struct {uint8_t type;int8_t x,z;int16_t angle;} herd[]={
        {BEAST_HORSE,-2,0,1670},{BEAST_HORSE,2,1,2310},{SHEEP,0,-1,2210},
        {BEAST_WOLF,3,-1,2410},{BEAST_CAT,-3,-1,1420},{BEAST_DONKEY,5,3,2310},
        {BEAST_RABBIT,1,-2,1980},{BEAST_MULE,-5,2,1540},{BEAST_LLAMA,3,5,2220},
        {BEAST_MOOSHROOM,-3,4,1840},{BEAST_TRADER_LLAMA,-6,3,1200},
        {BEAST_OCELOT,6,1,2430},{BEAST_WANDERING_TRADER,0,4,2120},
        {BEAST_PARROT,-1,1,1530},{BEAST_PARROT,4,0,2870},{BEAST_CAT,-8,1,800},
        {BEAST_HORSE,7,2,2670},{BEAST_HORSE,-7,3,1820},{BEAST_HORSE,9,2,2470},
        {BEAST_ZOMBIE_HORSE,-10,1,2220},{BEAST_SKELETON_HORSE,11,1,2400},
        {BEAST_WOLF,9,-1,1890},{BEAST_RABBIT,-8,0,1020},{BEAST_PARROT,-9,3,1450}
    };
    static const Kind cloth[]={BARDING_DIAMOND,BARDING_GOLD,BARDING_IRON,BARDING_COPPER,BARDING_LEATHER};
    int number=0;
    memset(g->mobs,0,sizeof g->mobs);memset(g->animal,0,sizeof g->animal);
    g->player.at=(Vec){UNIT(80)+HALF,UNIT(35)+EYE,UNIT(75)+HALF};
    g->player.pitch=-102;g->player.yaw=0;g->range=22;
    for(unsigned j=0;j<sizeof herd/sizeof *herd;j++){
        int t=herd[j].type;
        if(!add_mob(g,t,80+herd[j].x,80+herd[j].z,35,herd[j].angle))return -1;
        Mob *m=g->mobs+j;m->state=0;m->timer=18+3*j;
        if(traits[t]&EQUINE)m->state|=SHORN;
        if(t==BEAST_HORSE)g->animal[j].barding=cloth[number++];
        if(t==SHEEP)g->animal[j].fleece=7;
        if(t==BEAST_MULE)g->animal[j].growing=1000;
        if(t==BEAST_PARROT)m->at.y+=2*ONE;
    }
    Kind keys[]={GRAIN,GOLD_CARROT,BARDING_DIAMOND,SADDLE,WARP_STICK,BUCKET_AXOLOTL,NAMETAG,MCL_SHEARS,BLACK_DYE+6};
    for(int j=0;j<HOT_COUNT;j++)g->bag[j]=(Stack){.kind=keys[j],.n=1};
    g->player.slot=1;g->message_until=0;
    return number!=5;
}
/* Harvest and replant the actual field in a disposable copy of the
 * streaming village. Exercise live chart sampling rather than a fixture. */
static int orchard(Game *g){
    Level *w=g->world;
    g->player.at=(Vec){UNIT(70)+HALF,UNIT(37)+EYE,UNIT(65)+HALF};
    g->player.pitch=-310;g->player.yaw=0;g->player.fly=1;
    static const Kind seeds[]={CARROT,BEET_SEED,SEEDS,POTATO,SEEDS,CARROT,BEET_SEED,POTATO};
    for(int i=0;i<8;i++)if(i!=3)for(int j=0;j<6;j++){
        int x=67+i,z=69+j;
        if(block(w,x,35,z)!=WHEAT||!place(w,x,35,z,AIR))return -1;
        *selected(g)=(Stack){.kind=seeds[i],.n=1};
        if(!garden_use(g,(Aim){x,34,z,x,35,z,1,WET,ONE},0))return -1;
        if((i+j)%3==0)enrich(g,x,35,z);
    }
    for(int z=70;z<74;z++){
        if(!place(w,64,35,z,SAP_CHERRY_BLOSSOM)||!enrich(g,64,35,z))break;
    }
    *selected(g)=(Stack){.kind=EMPTY_MAP,.n=1};
    if(!navigation_use(g,(Aim){0}))return -1;
    g->extra.pack.offhand=*selected(g);
    Kind tools[]={SUN_CLOCK,SPAWN_COMPASS,CARROT,POTATO,BEET_SEED,SEEDS,GRAIN,MEAL,COMPOST};
    for(int i=0;i<9;i++)g->bag[i]=(Stack){.kind=tools[i],.n=1};
    g->player.slot=0;
    for(int j=0;j<32;j++)update_chart(g);
    g->message_until=0;return 0;
}
/* Walk through a furnished porch after opening both sides of a door.
 * Built on a private Frontier save at the live demonstration village. */
static int cabin_place(Game *g,int x,int y,int z,Kind k,int dir){
    g->player.yaw=dir*1024;*selected(g)=(Stack){.kind=k,.n=1};
    Aim a={x,y-1,z,x,y,z,1,block(g->world,x,y-1,z),ONE};
    return joinery_put(g,a,x,y,z);
}
static int bungalow(Game *g){
    Level *w=g->world;memset(g->mobs,0,sizeof g->mobs);memset(g->animal,0,sizeof g->animal);
    g->player.at=(Vec){UNIT(81),UNIT(35)+EYE,UNIT(73)};
    g->player.fly=1;g->player.pitch=93;
    for(int x=74;x<=87;x++)for(int z=73;z<=89;z++){
        place(w,x,34,z,GRASS);
        for(int y=35;y<46;y++)place(w,x,y,z,AIR);
        if(x>=76&&x<=85&&z>=79&&z<=87)place(w,x,35,z,z<81?SP_WOOD:PLANK);
    }
    for(int x=76;x<=85;x++)for(int z=81;z<=87;z++){
        int end=x==76||x==85;
        place(w,x,40,z,SP_WOOD);
        if(!end&&z!=81&&z!=87)continue;
        int post=(x==76||x==79||x==82||x==85)&&(z==81||z==87);
        for(int y=36;y<=39;y++){
            int window=(y==37||y==38)&&(z==81||z==87||(z>=83&&z<=85));
            Kind k=post?SP_LOG:y==36?COBBLE:window?CLEAR_PANE:PLANK;
            if(!((x==80||x==81)&&z==81&&y<38))place(w,x,y,z,k);
        }
    }
    for(int x=75;x<=86;x++){
        for(int i=0;i<4;i++){
            if(!cabin_place(g,x,40+i,80+i,OAK_STEP,0)||!cabin_place(g,x,40+i,88-i,OAK_STEP,2))return -1;
        }
        place(w,x,44,84,OAK_HALF);
    }
    for(int x=76;x<=85;x++){
        if(x==80||x==81){
            if(!cabin_place(g,x,36,81,DOOR,0)||!cabin_place(g,x,35,78,STONE_STEP,0))return -1;
        }else place(w,x,36,79,OAK_RAILING);
        if(x==76||x==85){
            place(w,x,36,80,OAK_RAILING);place(w,x,37,79,TORCH);
        }
        if(x==79||x==82)place(w,x,38,80,LAMP);
    }
    if(!cabin_place(g,79,36,85,BED_RED,0)||!cabin_place(g,80,36,85,BLUE_BED,0))return -1;
    place(w,78,36,86,PLANK);place(w,78,37,86,TORCH);
    place(w,81,36,86,BOOKS);place(w,81,37,86,LAMP);
    place(w,82,36,86,CHEST);place(w,83,36,86,TABLE);place(w,84,36,86,FURNACE);
    if(!cabin_place(g,84,36,84,COPPER_HATCH,1))return -1;
    static const Kind slots[]={DOOR,COPPER_HATCH,STONE_STEP,PLANK,OAK_HALF,BLUE_BED,OAK_RAILING,CLEAR_PANE,DRIVER};
    for(int j=0;j<HOT_COUNT;j++)g->bag[j]=(Stack){.kind=slots[j],.n=1};
    g->player.slot=0;g->player.yaw=0;g->message_until=0;
    return 0;
}
static int through_door(Game *g,int i,int count){
    if(i==count/4||i==count/4+1){
        int x=i==count/4?80:81;
        if(!hinge_set(g,x,36,81,1,0))return -1;
        g->player.slot=5;
    }
    int j=i*4;
    g->player.at.z=UNIT(73)+(int64_t)UNIT(10)*i/(count-1);
    g->player.at.y=UNIT(35)+EYE+(int64_t)ONE*limit(j-count,0,count)/count;
    g->player.pitch=93-((int64_t)359*i/(count-1));
    if(collision(g->world,g->player.at))return -1;
    return 0;
}
static int armory(Game *g){
    Level *w=g->world;memset(g->mobs,0,sizeof g->mobs);memset(g->animal,0,sizeof g->animal);
    g->player.at=(Vec){UNIT(80)+HALF,UNIT(35)+EYE,UNIT(76)+HALF};
    g->player.pitch=-102;g->player.yaw=0;g->player.fly=1;
    for(int x=75;x<=85;x++)for(int z=76;z<83;z++){
        place(w,x,34,z,SP_WOOD);for(int y=35;y<40;y++)place(w,x,y,z,AIR);
        if(z==82){
            place(w,x,35,z,COBBLE);
            for(int y=36;y<=38;y++)place(w,x,y,z,(x==75||x==85)?SP_LOG:y==38?SP_WOOD:y==37&&((x&3)==0)?LAMP:PLANK);
        }
    }
    for(int j=0;j<7;j++){
        int x=77+j,z=81;
        *selected(g)=(Stack){.kind=ARMOR_STAND,.n=1};
        if(!set_rack(g,x,35,z))return -1;
        for(int p=0;p<4;p++){
            Stack a={.kind=armor_sets[j][p],.n=1,.wear=3};
            if(j>=3)a.style=(uint8_t)(1+((j*3)%15)*MINERAL_COUNT+((j*3+4)%MINERAL_COUNT));
            if(j==5&&!add_charm(&a,EN_PROTECTION,3))return -1;
            *selected(g)=a;
            if(!use_rack(g,(Aim){.x=x,.y=35,.z=z,.kind=ARMOR_STAND,.valid=1},0))return -1;
        }
    }
    for(int j=0;j<7;j++)g->bag[j]=(Stack){.kind=armor_sets[j][1],.n=1};
    g->bag[7]=(Stack){.kind=ELYTRA_ITEM,.n=1};g->bag[8]=(Stack){.kind=DRIVER,.n=1};
    g->player.slot=5;g->swing=0;g->message_until=0;return 0;
}
static int see_armor(Game *g,int i,int count){
    int a=i*2048/(count-1);
    g->player.at.z=UNIT(76)+HALF+2*sinq(a);
    g->player.at.x=UNIT(80)+HALF-sinq(2*a);
    g->player.pitch=-102-(sinq(a)>>10);
    if(i==count/4){
        *selected(g)=(Stack){.kind=ELYTRA_ITEM,.n=1};
        if(!use_rack(g,(Aim){.x=80,.y=35,.z=81,.kind=ARMOR_STAND,.valid=1},0))return -1;
    }
    if(i==count/2||i==count*3/4){
        for(int x=77;x<=83;x++){
            *selected(g)=(Stack){.kind=DRIVER,.n=1};
            if(!use_rack(g,(Aim){.x=x,.y=35,.z=81,.kind=ARMOR_STAND,.valid=1},0))return -1;
        }
        *selected(g)=(Stack){.kind=armor_sets[5][1],.n=1};
    }
    return 0;
}
/* Drive the actual keyboard path, including modifier press and release. */
static void press(Game *g,unsigned code){
    game_input(g,EV_KEY,code,1);game_input(g,EV_KEY,code,0);
}
static int typing(Game *g,const char *text){
    for(;*text;text++){
        if(*text=='\n'){press(g,KEY_ENTER);continue;}
        int key=0;
        for(int c=1;c<=KEY_SPACE&&!key;c++){
            if(key_ascii(c,0)==*text)key=c;
            else if(key_ascii(c,1)==*text)key=c|256;
        }
        if(!key)return -1;
        if(key>255)game_input(g,EV_KEY,KEY_LEFTSHIFT,1);
        press(g,key&255);
        if(key>255)game_input(g,EV_KEY,KEY_LEFTSHIFT,0);
    }
    return 0;
}
static int study(Game *g){
    Level *w=g->world;memset(g->mobs,0,sizeof g->mobs);memset(g->animal,0,sizeof g->animal);
    g->player.at=(Vec){UNIT(80)+HALF,UNIT(35)+EYE,UNIT(77)+HALF};
    g->player.pitch=-202;g->player.yaw=0;g->player.fly=1;
    for(int x=75;x<=85;x++)for(int z=75;z<=82;z++){
        place(w,x,34,z,x<79||x>81?SP_WOOD:PLANK);
        for(int y=35;y<=39;y++){
            int beam=x==75||x==85||x==78||x==82;
            Kind b=y==39?(beam?SP_LOG:BIRCH_PLANK):AIR;
            if(y<39&&(x==75||x==85||z==82)){
                if(z==82&&beam)b=y==37?LAMP:SP_LOG;
                else if(y==35||y==38)b=SP_WOOD;
                else if(z==82&&x>=79&&x<=81)b=GLASS;
                else b=BOOKS;
            }
            place(w,x,y,z,b);
        }
    }
    for(int k=-1;k<2;k+=2){
        int x=80+k*2;
        place(w,x,35,81,CARVED_SHELF);
        for(int j=0;j<6;j++)if((j+3*k+7)%5){
            *selected(g)=(Stack){.kind=BOOK,.n=1};
            Aim a={.x=x,.y=35,.z=81,.kind=block(w,x,35,81),.valid=1};
            if(!shelf_slot(g,a,j))return -1;
        }
        place(w,x,36,81,TORCH);
        place(w,80+k*4,35,81,k>0?TABLE:CHEST);
    }
    if(!place(w,80,35,80,LECTERN)||store_at(w,address(w,80,35,80),1)<0)return -1;
    Kind row[]={QUILL,BOOKS,CARVED_SHELF,LECTERN,BOOK,MCL_FEATHER,DRIVER,LAMP,TABLE};
    for(int j=0;j<HOT_COUNT;j++)g->bag[j]=(Stack){.kind=row[j],.n=1};
    g->player.slot=0;g->swing=0;g->message_until=0;return 0;
}
static int write_story(Game *g,Display *d,const char *dir){
    g->action_cd=0;
    game_input(g,EV_KEY,KEY_LEFTSHIFT,1);press(g,KEY_K);game_input(g,EV_KEY,KEY_LEFTSHIFT,0);
    if(g->menu!=READING||g->reading.readonly)return -1;
    const char *msg="Snow Village\n\nDay 1\n\nFollow the path by the\nwell. Look for a dark\nspruce roof and a pair\nof lanterns.\n\nThere is a map in the\nchest by the stairs.\n\nDay 2\n\nI found the portal.\nIt needs twelve eyes.\n\nSee you on the\nother side!";
    if(typing(g,msg))return -1;
    game_input(g,EV_KEY,KEY_LEFTCTRL,1);press(g,KEY_S);game_input(g,EV_KEY,KEY_LEFTCTRL,0);
    if(!g->reading.signing||typing(g,"Notes from the North"))return -1;
    press(g,KEY_ENTER);
    const Volume *v=edition(g->world,*selected(g));
    if(!v||!v->signed_text||strcmp(v->text,msg)||selected(g)->kind!=WRITTEN||g->menu!=PLAY)return -1;
    int p=address(g->world,80,35,80);
    g->action_cd=0;press(g,KEY_K);
    if(g->world->blocks[p]!=LECTERN+1||selected(g)->kind)return -1;
    g->swing=0;g->message_until=0;
    if(frame(g,d)||wait_present(d))return -1;
    g->action_cd=0;press(g,KEY_K);
    if(g->menu!=READING||!g->reading.readonly)return -1;
    paint_menu(g);
    if(library_signal(g->world,p)!=1||present(d)||wait_present(d)||shot(d,dir,"journal"))return -1;
    press(g,KEY_PAGEDOWN);paint_menu(g);
    if(library_signal(g->world,p)!=15||present(d)||wait_present(d)||shot(d,dir,"second"))return -1;
    press(g,KEY_ESC);g->message_until=0;
    printf("journal=%u characters pages=2 signed=1 comparator=1,15\n",v->len);return 0;
}
static int exhibit(Game *g){
    if(study(g))return -1;
    Level *w=g->world;
    int p=address(w,80,35,80);
    int slot=store_at(w,p,0);if(slot<0)return -1;
    w->stores[slot]=(Store){0};place(w,80,35,80,AIR);
    g->player.at.z=UNIT(77)+HALF;g->player.pitch=-23;
    for(int x=77;x<=83;x++)for(int y=35;y<=38;y++){
        Kind b=y==35?BOOKS:y>37?SP_WOOD:x==77||x==83?SP_LOG:x==80?SP_LOG:PLANK;
        if(y==37&&(x==78||x==82))b=LAMP;
        place(w,x,y,81,b);
    }
    for(int x=78;x<=82;x++){
        int label=x==80||x==78||x==82;
        Kind item_type=x==80?WALL_SIGN+8:x==78?WALL_SIGN+2:x==82?WALL_SIGN+10:x==79?FRAME_ITEM:GLOW_FRAME;
        *selected(g)=(Stack){.kind=item_type,.n=1};
        Aim a={x,36,81,x,36,80,1,block(w,x,36,81),UNIT(3)};
        if(!hang_board(g,a,x,36,80))return -1;
        Aim b={x,36,80,x,36,79,1,block(w,x,36,80),UNIT(2)};
        if(label){
            const char *line=x==80?"Oakwater\n\nSnow Village\n   120 m  ->":x==78?"\nTools\n----":"\nArmor\n----";
            if(g->menu!=SIGN_EDIT||typing(g,line))return -1;
            press(g,KEY_KPENTER);
            if(x==82){
                *selected(g)=(Stack){.kind=YELLOW_DYE,.n=1};if(!board_use(g,b,0))return -1;
                *selected(g)=(Stack){.kind=GLOW_INK,.n=1};if(!board_use(g,b,0))return -1;
            }
        }else{
            *selected(g)=(Stack){.kind=x<80?PICK_DIAMOND:armor_sets[6][1],.n=1};
            if(!board_use(g,b,0))return -1;
        }
    }
    Kind row[]={WALL_SIGN+8,HANG_SIGN,FRAME_ITEM,GLOW_FRAME,COMB,GLOW_INK,INK_SAC,RED_DYE,YELLOW_DYE};
    for(int j=0;j<HOT_COUNT;j++)g->bag[j]=(Stack){.kind=row[j],.n=1};
    g->player.slot=6;g->swing=0;g->message_until=0;
    return 0;
}
static int check_label(Game *g,Display *d,const char *dir){
    g->player.slot=0;
    *selected(g)=(Stack){0};
    g->action_cd=0;press(g,KEY_K);
    if(g->menu!=SIGN_EDIT||strcmp(g->writing.draft.line[2],"Snow Village"))return -1;
    paint_menu(g);
    if(present(d)||wait_present(d)||shot(d,dir,"editor"))return -1;
    press(g,KEY_ESC);g->message_until=0;
    return 0;
}
static int hall(Game *g){
    if(study(g))return -1;
    Level *w=g->world;
    for(int x=75;x<=85;x++)for(int y=35;y<=39;y++)for(int z=80;z<=81;z++){
        int p=address(w,x,y,z),n=store_at(w,p,0);
        if(n>=0)w->stores[n]=(Store){0};
        Kind k=z==81?SP_WOOD:AIR;
        if(z==81&&(x==77||x==83))k=y==36?LAMP:SP_LOG;
        if(z==81&&(x<77||x>83))k=y==37||y==36?BOOKS:PLANK;
        if(z==80&&(x==76||x==84))k=y==35?COBBLE:y==36?POPPY:AIR;
        place(w,x,y,z,k);
    }
    g->player.at=(Vec){UNIT(80)+HALF,UNIT(35)+EYE,UNIT(76)+HALF};
    g->player.pitch=-16;g->player.yaw=0;
    Kind row[]={PAINTING,FRAME_ITEM,GLOW_FRAME,QUILL,LECTERN,BOOKS,CARVED_SHELF,SP_LOG,LAMP};
    for(int j=0;j<HOT_COUNT;j++)g->bag[j]=(Stack){.kind=row[j],.n=1};
    g->player.slot=0;g->swing=0;g->message_until=0;return 0;
}
static int hang_rt64(Game *g,Display *d,const char *dir){
    g->action_cd=0;press(g,KEY_K);
    if(g->menu!=GALLERY||g->gallery.space!=(1u<<PICTURES)-1)return -1;
    paint_menu(g);
    for(int i=0;i<8;i++)press(g,KEY_RIGHT);
    press(g,KEY_DOWN);press(g,KEY_DOWN);
    paint_menu(g);
    if(g->selected!=PICTURES-1||present(d)||wait_present(d)||shot(d,dir,"catalog"))return -1;
    press(g,KEY_ENTER);g->swing=0;g->message_until=0;
    if(g->menu!=PLAY||picture_at(g->world,80,36,80,NULL)!=PICTURES-1)return -1;
    g->player.slot=8;
    if(frame(g,d)||wait_present(d)||shot(d,dir,"telescope"))return -1;
    printf("gallery=%d selected=%s cells=15\n",PICTURES,collection[PICTURES-1].title);
    return 0;
}
/* A storage room crossing the x=80 Frontier cell boundary. The complete
 * creative tool collection is laid out like a survival inventory. */
static int treasury(Game *g){
    if(hall(g))return -1;
    Level *w=g->world;
    for(int x=76;x<=84;x++){
        if(x>=78&&x<=81)continue;
        if(x==77||x==82||x==83)continue;
        place(w,x,35,80,AIR);place(w,x,36,80,AIR);
    }
    g->player.yaw=0;g->player.pitch=-205;
    g->player.at.x=UNIT(80)+ONE/5;
    for(int i=0;i<6;i++){
        Kind k=(Kind[]){TRAPPED,ENDER_STORE,CHEST,CHEST,RED_BOX,BLUE_BOX}[i];
        int x=i+77;
        if(crate_base[k]){
            *selected(g)=(Stack){.kind=k,.n=1};
            if(!place_box(g,x,35,80,k))return -1;
        }else if(!place_chest(g,x,35,80,k))return -1;
    }
    int slot=store_at(w,address(w,79,35,80),0),slot2=store_at(w,address(w,80,35,80),0);
    if(slot<0||slot2<0||chest_neighbour(w,w->stores[slot].pos-1)!=w->stores[slot2].pos-1)return -1;
    const int first[]={3241,3224,3257,1092,3271},order[]={6,5,0,3,2,1,4};
    const Kind unique[]={MCL_SHEARS,FIRESTART,ROD,CARROT_STICK,WARP_STICK,BRUSH,DRIVER,ZOOM_GLASS,
        BOW,CROSSBOW,MACE,TRIDENT,SHIELD,WINGS,INSPECTOR,ENDER_STORE,CHEST,BLUE_BOX,TRAPPED};
    for(int j=0;j<54;j++){
        int x=j%9,y=j/9;
        Kind k=x<7&&y<5?first[y]+2*order[x]:unique[y==5?10+x:2*y+x-7];
        Stack s={.kind=k,.n=1};
        if(j==5||j==12||j==29)s.wear=item[k].uses*(1+j%4)/5;
        if(j==5)add_charm(&s,EN_EFFICIENCY,4);
        w->stores[j<27?slot:slot2].cells[j%27]=s;
    }
    memset(g->bag,0,sizeof g->bag);
    for(int j=0;j<4;j++)for(int i=0;i<7;i++){
        int index=(j==3?0:9+j*9)+i;
        g->bag[index]=(Stack){.kind=armor_sets[i][j],.n=1};
    }
    g->player.slot=8;g->message_until=0;g->swing=0;
    return 0;
}
static int inspect_treasury(Game *g,Display *d,const char *dir){
    g->action_cd=0;press(g,KEY_K);paint_menu(g);
    if(g->menu!=CONTAINER||!second_container(g,active_container(g))||widget_count!=91)return -1;
    if(present(d)||wait_present(d)||shot(d,dir,"equipment"))return -1;
    press(g,KEY_DOWN);paint_menu(g);
    int id=-1;
    for(int i=0;i<widget_count;i++)
        if(widgets[i].act==ACT_CELL&&widgets[i].value==CELL_STORE&&widgets[i].data==5)id=i;
    if(id<0)return -1;
    g->selected=id;paint_menu(g);
    if(base_kind(g->picked)!=PICK_DIAMOND||present(d)||wait_present(d)||shot(d,dir,"durability"))return -1;
    game_input(g,EV_KEY,KEY_LEFTSHIFT,1);press(g,KEY_ENTER);game_input(g,EV_KEY,KEY_LEFTSHIFT,0);
    if(base_kind(g->bag[7].kind)!=PICK_DIAMOND||!g->bag[7].wear||!bonus(g->bag[7],EN_EFFICIENCY))return -1;
    press(g,KEY_ESC);g->player.slot=7;g->message_until=0;
    if(g->menu!=PLAY)return -1;
    printf("chest=54 widgets=91 tools=35 armor=28 wear=%u charm=Efficiency_IV\n",g->bag[7].wear);
    return 0;
}
/* Loom workshop with hanging and standing examples. Move through
 * the real menu with Page Down, arrows and Enter. */
static int bunting(Game *g){
    if(hall(g))return -1;
    Level *w=g->world;
    int motif[]={18,33,35,15,36,39,37},cloth[]={1,0,6,1,4,12,11},ink[]={15,7,14,6,15,15,14};
    for(int i=0;i<7;i++){
        int standing=i==0||i==6;
        Silk s={.layer={((motif[i]+1)<<4)|ink[i],(31<<4)|(i==1?7:14)}};
        if(!silk_store(w,&s,i+1))return -1;
        int x=77+i;
        *selected(g)=(Stack){.kind=BANNER+cloth[i],.n=1,.style=i+1};
        Aim a={x,standing?34:37,standing?80:81,x,standing?35:37,80,1,standing?PLANK:SP_WOOD,ONE};
        if(!raise_banner(g,a))return -1;
    }
    if(!place(w,80,35,80,LOOM))return -1;
    place(w,78,35,80,TABLE);place(w,82,35,80,CHEST);
    g->player.pitch=-193;
    memset(g->bag,0,sizeof g->bag);
    g->bag[0]=(Stack){.kind=BANNER+1,.n=1,.style=4};
    for(int j=1;j<7;j++)g->bag[j]=(Stack){.kind=BANNER+cloth[j],.n=1,.style=j+1};
    g->bag[7]=(Stack){.kind=YELLOW_DYE,.n=12};
    for(int i=0;i<16;i++)g->bag[9+i]=(Stack){.kind=BLACK_DYE+i,.n=16};
    for(int i=0;i<10;i++)g->bag[25+i]=(Stack){.kind=PATTERN_CARD+i,.n=1};
    g->extra.pack.offhand=(Stack){.kind=cloth_colors[1].shield,.n=1,.style=1};
    g->player.slot=0;g->swing=0;g->message_until=0;return 0;
}
static int weave_scene(Game *g,Display *d,const char *dir){
    g->action_cd=0;press(g,KEY_K);
    if(g->menu!=WEAVING)return -1;
    paint_menu(g);press(g,KEY_PAGEDOWN);paint_menu(g);
    press(g,KEY_RIGHT);press(g,KEY_ENTER);paint_menu(g);
    if(g->loom.motif!=17||present(d)||wait_present(d)||shot(d,dir,"loom"))return -1;
    int idx=-1;
    for(int i=0;i<widget_count;i++)if(widgets[i].act==ACT_WEAVE&&widgets[i].value==90)idx=i;
    if(idx<0)return -1;
    g->selected=idx;press(g,KEY_ENTER);
    if(layer_count(silk_of(g->world,g->bag[8]))!=3)return -1;
    press(g,KEY_ESC);
    if(g->menu!=PLAY)return -1;
    g->player.slot=8;g->swing=0;g->blocking=1;g->message_until=0;
    if(frame(g,d)||wait_present(d)||shot(d,dir,"shield"))return -1;
    g->blocking=0;
    printf("flag_layers=3 name=%s wall=5 floor=2 shield=blue\n",motifs[17].name);return 0;
}
static Stack make_vessel(int glyph){
    Stack s={.kind=DECORATED_POT,.n=1};
    for(int j=0;j<4;j++)pot_grid(&s,(int[]){1,5,7,3}[j],clay_piece(1+(glyph+20+j)%SHERDS));
    return s;
}
static int studio(Game *g){
    if(hall(g))return -1;
    Level *w=g->world;g->creative=1;
    int plants[]={6,20,18,11,7,3,31};
    int glyphs[]={8,14,1,12,22,9,11};
    for(int i=0;i<7;i++){
        int x=77+i;
        place(w,x,37,80,x==77||x==83?SP_LOG:SP_WOOD);
        place(w,x,38,80,FLOWER_POT+plants[i]);
        place(w,x,35,80,i&1?BRICK:SP_WOOD);
        place(w,x,36,80,i==3?TABLE:i&1?LAMP:BOOKS);
        *selected(g)=make_vessel(glyphs[i]);
        if(!put_ceramic(g,x,35,79))return -1;
    }
    g->player.at.z=UNIT(75)+HALF;
    Kind row[]={CLAY,BRICK_ITEM,SHERD,SHERD+11,SHERD+21,FLOWER_POT,POPPY,BRUSH,EMERALD};
    for(int i=0;i<HOT_COUNT;i++)g->bag[i]=(Stack){.kind=row[i],.n=1};
    g->bag[0]=make_vessel(12);g->player.slot=7;
    g->player.pitch=-35;g->swing=0;g->message_until=0;return 0;
}
static int studio_scene(Game *g,Display *d,const char *dir){
    g->creative=0;g->player.slot=8;g->bag[8].n=4;g->player.at.z=UNIT(77);
    g->player.pitch=-231;g->action_cd=0;
    if(frame(g,d)||wait_present(d))return -1;
    press(g,KEY_K);g->swing=0;
    if(selected(g)->n!=3||frame(g,d)||wait_present(d)||shot(d,dir,"storage"))return -1;
    g->message_until=0;g->player.slot=0;
    for(int j=0;j<4;j++)g->grid[2*j+1]=(Stack){.kind=clay_piece((int[]){10,3,22,12}[j]),.n=1};
    go_menu(g,WORKBENCH);match_grid(g,3);paint_menu(g);press(g,KEY_DOWN);paint_menu(g);
    int idx=-1;
    for(int i=0;i<widget_count;i++)if(widgets[i].act==ACT_CELL&&widgets[i].value==CELL_OUTPUT)idx=i;
    if(idx<0||g->result.kind!=DECORATED_POT)return -1;
    g->selected=idx;paint_menu(g);
    if(present(d)||wait_present(d)||shot(d,dir,"kiln"))return -1;
    press(g,KEY_ENTER);press(g,KEY_ESC);g->message_until=0;
    if(g->menu!=PLAY)return -1;
    printf("pottery=7 flowers=7 emerald_inserted=1 sherds=4\n");return 0;
}
static int lounge(Game *g){
    if(hall(g))return -1;
    Level *w=g->world;g->player.slot=0;
    for(int i=0;i<8;i++){
        int x=78+(i%4)+(i%4>=2),y=36+i/4;
        *selected(g)=(Stack){.kind=GLOW_FRAME,.n=1};
        Aim a={x,y,81,x,y,80,1,block(w,x,y,81),UNIT(3)};
        if(!hang_board(g,a,x,y,80))return -1;
        *selected(g)=(Stack){.kind=FIRST_DISC+i,.n=1};
        Aim b={x,y,80,x,y,79,1,GLOW_FRAME,UNIT(2)};
        if(!board_use(g,b,0))return -1;
    }
    place(w,80,37,81,LAMP);place(w,80,36,81,SP_LOG);
    for(int j=0;j<5;j++){
        int x=78+j;
        if(j!=2){
            if(!place(w,x,35,79,NOTE_BLOCK))return -1;
            place(w,x,34,79,(Kind[]){PLANK,CLAY,0,787,WOOL}[j]);
        }else if(!place(w,x,35,79,JUKEBOX))return -1;
    }
    for(int i=0;i<8;i++)g->bag[i]=(Stack){.kind=FIRST_DISC+i,.n=1};
    g->bag[8]=(Stack){.kind=NOTE_BLOCK,.n=1};
    g->player.at.z-=ONE;
    g->player.slot=6;g->player.pitch=-168;g->swing=0;g->message_until=0;return 0;
}
static void chord(Game *g,int first){
    for(int j=0;j<5;j++)if(j!=2){
        Device *d=device_at(g->world,address(g->world,78+j,35,79));
        if(d){d->flags=(first+3*j)%25;ring_note(g,d,0);}
    }
}
static int lounge_scene(Game *g,Display *d,const char *dir){
    g->action_cd=0;press(g,KEY_K);
    if(selected(g)->kind||!g->turntable)return -1;
    g->swing=0;chord(g,3);
    if(g->note_count<4||frame(g,d)||wait_present(d)||shot(d,dir,"record"))return -1;
    go_menu(g,BACKPACK);paint_menu(g);press(g,KEY_DOWN);paint_menu(g);
    for(int i=0;i<widget_count;i++)if(widgets[i].act==ACT_CELL&&widgets[i].value==CELL_BAG&&widgets[i].data==3)g->selected=i;
    paint_menu(g);
    if(present(d)||wait_present(d)||shot(d,dir,"disc"))return -1;
    press(g,KEY_ESC);g->message_until=0;
    if(g->menu!=PLAY)return -1;
    if(!d->sim)silent_session(1);
    return 0;
}
/* A fully sealed, mixed-length greedy mesh. With no outside surface
 * visible any daytime sky in the framebuffer is a rasterization defect. */
static int join_room(Game *g){
    if(hall(g))return -1;
    Level *w=g->world;g->hud=0;
    for(int x=75;x<=85;x++)for(int z=73;z<=82;z++)for(int y=34;y<=40;y++){
        unsigned a=x*7+y*5+z;
        Kind k=y==34?(x<79||x>81?SP_WOOD:PLANK):
            y==40?(z%3==0?SP_LOG:BIRCH_PLANK):
            (x==75||x==85||z==73||z==82)?y==35||y==39?BRICK:
            a%8==0?LAMP:(x+z)%4==0?SP_LOG:BOOKS:AIR;
        place(w,x,y,z,k);
    }
    g->player.at=(Vec){UNIT(80)+HALF,UNIT(35)+EYE,UNIT(75)+HALF};
    g->player.pitch=-168;return 0;
}
/* A disposable survival encounter with a normal summon. Use the same
 * projectiles, terrain edits, HUD and steering as the playable game. */
static int sanctum(Game *g){
    Level *w=g->world;
    memset(g->mobs,0,sizeof g->mobs);memset(g->animal,0,sizeof g->animal);
    for(int x=69;x<=91;x++)for(int z=74;z<=99;z++)for(int y=34;y<=46;y++){
        Kind k=y==34?((x+z)%6==0?BLACKSTONE:NETHER_BRICKS):AIR;
        int post=abs(80-x)==8&&(z==78||z==87||z==96);
        if((z==98||abs(x-80)==10)&&y<=41)k=y==41||y==35?BLACKSTONE:NETHER_BRICKS;
        if((z==98||abs(x-80)==10)&&y==42&&((x+z)&1))k=BLACKSTONE;
        if(z==98&&y>=36&&y<=39&&x%3==0)k=y==39?LAMP:AIR;
        if(post&&y<=43)k=y==42||y==36?LAMP:y==39?CRYING:BLACKSTONE;
        if(y==43&&x>=72&&x<=88&&(z==78||z==87||z==96))k=BLACKSTONE;
        if(y==42&&abs(x-80)==7&&(z==78||z==87||z==96))k=NETHER_BRICKS;
        if(k!=block(w,x,y,z))place(w,x,y,z,k);
    }
    place(w,80,35,88,SOUL_SAND);
    for(int j=79;j<=81;j++){
        place(w,j,36,88,SOUL_SAND);place(w,j,37,88,WITHER_HEAD);
    }
    wither_shape(g,81,37,88);
    if(wither_visible(g)!=0)return -1;
    for(int i=0;i<154;i++)wither_ai(g,g->mobs,0);
    g->creative=0;g->player.fly=0;g->player.at=(Vec){UNIT(80)+HALF,UNIT(35)+EYE,UNIT(80)+HALF};
    g->player.pitch=102;g->player.yaw=0;g->player.hp=g->player.hunger=20;
    g->mobs[0].yaw=2048;g->advance_time=0;g->message_until=0;
    g->extra.pack.goals|=MOLTEN;g->residents=1;
    apply_status(g,NULL,EF_RESISTANCE,5,1400);
    Kind row[]={3273,BOW,MCL_ARROW,WITHER_HEAD,SOUL_SAND,OBSIDIAN,GOLD_APPLE,ENDER_STORE,TOTEM};
    for(int j=0;j<HOT_COUNT;j++)g->bag[j]=(Stack){.kind=row[j],.n=j==2?21:1};
    g->player.slot=0;
    return 0;
}
static int terrace(Game *g){
    Level *w=g->world;
    for(int x=73;x<=87;x++)for(int z=74;z<=88;z++)for(int y=34;y<=47;y++){
        int a=abs(x-80),b=abs(z-81),h=39-y;
        Kind k=y==34?GRASS:AIR;
        if(h>0&&h<=4&&a<=h&&b<=h)k=beacon_base[4-h];
        if(y==35&&a==5&&(b==5||!b))k=LAMP;
        if(y==39&&a+b==0)k=BEACON;
        if(k!=block(w,x,y,z))place(w,x,y,z,k);
    }
    int p=address(w,80,39,81);
    if(p<0||store_at(w,p,1)<0||pyramid(w,80,39,81)!=4)return -1;
    place(w,80,42,81,GLASS+4);
    g->player.at=(Vec){UNIT(80)+HALF,UNIT(39)+EYE,UNIT(78)+HALF};
    g->player.yaw=0;g->player.pitch=-223;g->player.slot=0;
    g->creative=0;g->player.hp=g->player.hunger=20;
    memset(g->bag,0,sizeof g->bag);
    for(int i=0;i<5;i++){
        g->bag[i]=(Stack){.kind=beacon_cost[i],.n=2+i};
        g->bag[9+i]=(Stack){.kind=beacon_base[i],.n=9+2*i};
    }
    for(int i=0;i<16;i++)g->bag[18+i]=(Stack){.kind=GLASS+1+i,.n=4};
    g->bag[6]=(Stack){.kind=NETHER_STAR,.n=1};
    g->bag[7]=(Stack){.kind=BEACON,.n=1};
    g->extra.pack.goals=SHINE|IRON_AGE|STAR_FOUND;
    g->message_until=0;
    return 0;
}
static int illuminate(Game *g,Display *d,const char *dir){
    g->action_cd=0;press(g,KEY_K);
    if(g->menu!=BEACON_MENU)return -1;
    paint_menu(g);press(g,KEY_RIGHT);press(g,KEY_ENTER);paint_menu(g);
    if(g->beacon.first!=2)return -1;
    press(g,KEY_RIGHT);press(g,KEY_ENTER);paint_menu(g);
    if(g->beacon.second!=1||present(d)||wait_present(d)||shot(d,dir,"powers"))return -1;
    press(g,KEY_ESC);
    if(g->menu!=PLAY||g->bag[0].n!=2)return -1;
    g->action_cd=0;press(g,KEY_K);
    if(g->menu!=BEACON_MENU)return -1;
    paint_menu(g);press(g,KEY_RIGHT);press(g,KEY_ENTER);paint_menu(g);
    press(g,KEY_RIGHT);press(g,KEY_ENTER);paint_menu(g);
    for(int i=0;i<widget_count;i++)
        if(widgets[i].act==ACT_BEACON&&widgets[i].value==9)g->selected=i;
    press(g,KEY_ENTER);
    if(g->menu!=PLAY||g->bag[0].n!=1||haste_level(g)!=2)return -1;
    g->advance_time=0;
    printf("beacon_levels=4 payment=1 haste=2 glass=cyan\n");
    return 0;
}
static int conservatory(Game *g){
    Level *w=g->world;
    memset(g->mobs,0,sizeof g->mobs);memset(g->animal,0,sizeof g->animal);
    int colors[]={12,9,15,7,4,3,6,1,11,8,10,2,14,13,5,0};
    for(int z=72;z<87;z++)for(int x=70;x<=90;x++)for(int y=34;y<=41;y++){
        Kind k=y==34?GRASS:AIR;
        if(z==81){
            if(x==71||x==80||x==89)k=y==40?LAMP:WOOD;
            else if(x>71&&x<89){
                int c=colors[x-72-(x>80)];
                if(y==34||y==40||y==37)k=PLANK;
                if(y==35||y==36)k=1956+2*c+2*(c>=9);
                if(y==38||y==39)k=GLASS+1+c;
            }
        }
        if(k!=block(w,x,y,z))place(w,x,y,z,k);
    }
    for(int i=0;i<6;i++){
        if(!add_mob(g,i<4?SHEEP:i==4?PIG:BEAST_WOLF,74+i%4*4,i<4?83:79,35,1920))return -1;
        g->mobs[i].timer=40+i*23;
    }
    g->player.at=(Vec){UNIT(80)+HALF,UNIT(37)+HALF,UNIT(72)};
    g->player.fly=1;g->player.yaw=g->player.pitch=0;
    for(int j=0;j<HOT_COUNT;j++)g->bag[j]=(Stack){.kind=GLASS+1+colors[j],.n=1};
    g->player.slot=5;g->message_until=0;
    Kind loot[]={3273,DIAMOND,NETHER_STAR,GOLD_APPLE,BOW,BEACON};
    for(int i=0;i<6;i++)spawn_drop(g,(Vec){UNIT(78+i),UNIT(35)+ONE/4,UNIT(78)},
                                (Stack){.kind=loot[i],.n=1});
    return 0;
}
static Vec chamber_at(Game *g,int x,int y,int z){
    return (Vec){UNIT(x-64-g->extra.ox)+HALF,UNIT(y)+EYE,UNIT(z-48-g->extra.oz)+HALF};
}
static int gallery_trial(Game *g){
    if(frontier_center(g,-144,-112))return -1;
    memset(g->mobs,0,sizeof g->mobs);memset(g->animal,0,sizeof g->animal);
    g->player.at=chamber_at(g,-2,12,23);
    g->player.pitch=47;g->player.yaw=273;
    g->player.slot=0;g->message_until=0;
    Kind row[]={TRIAL_KEY,BAD_OMEN,MACE,WIND_CHARGE,BOW,SHIELD,BREAD,DARK_KEY,BREEZE_ROD};
    for(int i=0;i<9;i++)g->bag[i]=(Stack){.kind=row[i],.n=i==3?6:i==6?4:1};
    for(int i=0;i<4;i++)g->armor[i]=(Stack){.kind=armor_sets[5][i],.n=1};
    return collision(g->world,g->player.at)?-1:0;
}
static int vault_shots(Game *g,Display *d,const char *dir){
    g->player.at=chamber_at(g,6,8,16);g->player.pitch=-325;g->player.yaw=1024;
    g->extra.pack.goals|=MACE_MADE;
    if(!use_action(g,0)||!g->trials.vault.n)return -1;
    for(int i=0;i<9;i++)tick(g,keys_now());
    if(frame(g,d)||wait_present(d)||shot(d,dir,"vault"))return -1;
    for(int i=0;i<50;i++)tick(g,keys_now());
    if(g->trials.vault.n)return -1;
    if(frontier_center(g,-144,-80))return -1;
    g->player.at=chamber_at(g,4,8,43);g->player.yaw=2048;g->player.pitch=-248;
    if(collision(g->world,g->player.at))return -1;
    set_slot(g,1);
    if(!use_elixir(g,BAD_OMEN))return -1;
    set_slot(g,2);g->message_until=0;
    for(int j=0;j<45;j++)tick(g,keys_now());
    g->advance_time=0;g->message_until=0;
    int dark,n,goal;
    if(!trial_focus(g,&dark,&n,&goal)||!dark)return -1;
    if(frame(g,d)||wait_present(d)||shot(d,dir,"omen"))return -1;
    printf("trial_omen=%u cages=%d focus_total=%d\n",g->trials.omen,g->trials.count,goal);
    return 0;
}
static int prime(Game *g,int mode){
    if(new_run(g,MAP_FRONTIER,mode!=0&&mode!=21,8505))return -1;
    g->mode=RUN_TEST;g->range=22;
    g->player.at=(Vec){UNIT(80)+HALF,UNIT(35)+EYE,UNIT(80)+HALF};
    g->player.yaw=0;g->player.pitch=-70;
    if(mode==21&&gallery_trial(g))return -1;
    if(mode==20&&conservatory(g))return -1;
    if(mode==19&&terrace(g))return -1;
    if(mode==18&&sanctum(g))return -1;
    if(mode==17&&join_room(g))return -1;
    if(mode==16&&lounge(g))return -1;
    if(mode==15&&studio(g))return -1;
    if(mode==14&&bunting(g))return -1;
    if(mode==13&&treasury(g))return -1;
    if(mode==12&&hall(g))return -1;
    if(mode==11&&exhibit(g))return -1;
    if(mode==10&&study(g))return -1;
    if(mode==9&&armory(g))return -1;
    if(mode==8&&bungalow(g))return -1;
    if(mode==6&&paddock(g))return -1;
    if(mode==7&&orchard(g))return -1;
    if(mode==1){g->player.fly=1;g->player.at.y=UNIT(49);g->player.pitch=-480;}
    if(mode==0){
        g->player.at.x=UNIT(71)+HALF;g->player.at.z=UNIT(78)+HALF;
        gain(g,GRAIN,24);gain(g,EMERALD,2);
    }
    if(mode==5){
        if(new_run(g,MAP_DEPOT,1,8505))return -1;
        g->player.pitch=-237;g->player.yaw=213;
        g->range=22;g->message_until=0;
    }
    if(mode>=2&&mode<=4){
        if(mode==2){
            if(new_run(g,MAP_VILLAGE,1,2674))return -1;
            int x,y,z;gate_location(g,&x,&y,&z);
            g->player.at=(Vec){UNIT(x)+HALF,UNIT(y)+EYE,UNIT(z-5)+HALF};
            g->player.yaw=0;g->player.pitch=-125;equip(g,END_EYE);
        }else if(switch_region(g,mode==3?NETHER:END))return -1;
        g->range=22;g->message_until=0;
        if(collision(g->world,g->player.at))return -1;
    }
    tick(g,keys_now());
    return 0;
}
static int sample(Game *g,Display *d,int mode,int count,const char *dir,FILE *frames){
    if(prime(g,mode)||frame(g,d)||wait_present(d)||shot(d,dir,"opening"))return -1;
    if(mode==21&&vault_shots(g,d,dir))return -1;
    if(mode==19&&illuminate(g,d,dir))return -1;
    if(mode==16&&lounge_scene(g,d,dir))return -1;
    if(mode==15&&studio_scene(g,d,dir))return -1;
    if(mode==14&&weave_scene(g,d,dir))return -1;
    if(mode==13&&inspect_treasury(g,d,dir))return -1;
    if(mode==12&&hang_rt64(g,d,dir))return -1;
    if(mode==11&&check_label(g,d,dir))return -1;
    if(mode==10&&write_story(g,d,dir))return -1;
    if(mode==0){
        g->vendor=0;
        while(g->vendor<MAX_MOBS&&g->mobs[g->vendor].type!=VILLAGER)g->vendor++;
        if(g->vendor==MAX_MOBS)return -1;
        go_menu(g,TRADE);paint_menu(g);
        if(present(d)||wait_present(d)||shot(d,dir,"trading"))return -1;
        game_input(g,EV_KEY,KEY_ENTER,1);game_input(g,EV_KEY,KEY_ENTER,0);
        if(g->extra.traded!=1)return -1;
        menu_back(g);
        if(frontier_center(g,-80,-80))return -1;
        g->player.at.x=UNIT(80)+HALF;g->player.at.z=UNIT(80)+HALF;
    }
    if(mode==5){
        if(!use_action(g,0)||g->extra.riding!=1){
            fprintf(stderr,"Boarding failed, menu=%d rail=%d at %d,%d,%d distance=%d seat=%d\n",
                g->menu,g->aim.kind,g->aim.x,g->aim.y,g->aim.z,g->aim.distance,g->extra.riding);
            return -1;
        }
        g->message_until=0;
    }
    for(int i=0;i<3;i++)if(frame(g,d))return -1;
    if(wait_present(d))return -1;
    memory("active");
    int64_t drawn=d->w.when,first=drawn,start=ns(),logic=0,actors=0,render=0;
    int64_t old=worker.mesh_us;
    int elapsed[LONG_RUN]={0},n=0,prior=d->flips,last=d->sparse;
    unsigned fresh=worker.cold,initial_reuse=worker.reused,high=0;unsigned char keys[KEY_CNT]={0};
    int moved=0,actors_peak=0,span_peak=0;
    int sky_count=0,holes=0,first_hole=-1,worst_hole=0,worst_frame=-1;
    int sweep=mode==17&&count==1024,timed=!!getenv("MCL_FIELD_TIMING");
    int offset=sweep&&getenv("MCL_PHASE")?atoi(getenv("MCL_PHASE"))&3:0;
    if(mode==5)keys[KEY_W]=1;
    if(mode==1)keys[KEY_W]=keys[KEY_LEFTCTRL]=1;
    for(int i=0;i<count;i++){
        int64_t a=ns();
        if(mode==21){
            int turn=i*4096/(count-1);
            g->player.at=chamber_at(g,1,8,43);
            g->player.at.x+=sinq(turn*2);
            g->player.yaw=1310+(sinq(turn)>>8);
            g->player.pitch=-127+(cosq(turn)>>9);
            if(!(i%20))g->player.hp=20;
            if(i%40==25){
                for(int k=0;k<MAX_MOBS;k++)if(g->trials.owner[k]){harm_mob(g,g->mobs+k,128);break;}
            }
        }
        if(mode==20){
            int t=i*4096/(count-1);
            g->player.at.x=UNIT(-g->extra.ox)+HALF+5*sinq(t);
            g->player.at.z=UNIT(-g->extra.oz-8)+3*(ONE-cosq(t));
            g->player.at.y=UNIT(37)+HALF+sinq(t*3);
            g->player.yaw=(-(sinq(t)>>8))&4095;
            g->player.pitch=-(sinq(t*3)>>9);
        }
        if(mode==19){
            int angle=i*4096/count;
            g->player.at.x=UNIT(-g->extra.ox)+HALF-9*sinq(angle);
            g->player.at.z=UNIT(1-g->extra.oz)+HALF-9*cosq(angle);
            g->player.at.y=UNIT(40)+sinq(2*angle);
            g->player.yaw=angle;g->player.pitch=-105+(cosq(2*angle)>>10);
        }
        if(mode==18){
            Mob *m=g->mobs;
            if(m->type!=BEAST_WITHER)return -1;
            if(i==count/2)harm_mob(g,m,230);
            Vec p=m->at;
            g->player.at.x=UNIT(80)+HALF+times(sinq(i*4096/count),UNIT(3));
            if(i>=count/2)g->player.at.z=limit(p.z-UNIT(7),UNIT(66),UNIT(81));
            g->player.yaw=bearing(p.x-g->player.at.x,p.z-g->player.at.z);
            g->player.pitch=limit((p.y+UNIT(2)-g->player.at.y)>>10,-470,470);
        }
        if(mode==17){
            int t=sweep?i*4+offset:i*4096/(count-1);
            g->player.at.x=UNIT(80)+HALF+3*sinq(2*t);
            g->player.at.z=UNIT(77)+HALF-2*cosq(t);
            g->player.yaw=(t*3)&4095;
            g->player.pitch=limit((sinq(4*t)>>6)-168,-990,990);
        }
        if(mode==16&&!(i%11))chord(g,i/11);
        if(mode==13||mode==15||mode==16){
            int t=i*4096/(count-1);
            g->player.at.x=UNIT(80)+ONE/5+2*sinq(t);
            g->player.at.z=UNIT(76)+HALF+((ONE-cosq(t))>>1);
            g->player.yaw=(-sinq(t)>>8)&4095;
            g->player.pitch=mode==15?-180+((ONE-cosq(t))>>9):-205-((ONE-cosq(t))>>10);
        }
        if(mode==12||mode==14){
            if(mode==14)g->player.pitch=-193+((ONE-cosq(i*4096/(count-1)))>>9);
            int t=i*4096/(count-1);
            g->player.at.x=UNIT(80)+HALF+2*sinq(t);
            g->player.at.z=UNIT(76)+HALF+((ONE-cosq(t))>>1);
            g->player.yaw=(-sinq(t)>>8)&4095;
        }
        if(mode==11){
            int t=i*2048/(count-1);
            g->player.at.x=UNIT(80)+HALF+2*sinq(2*t);
            g->player.at.z=UNIT(77)+HALF+(sinq(t)>>2)+(3*(ONE-cosq(t))>>2);
            g->player.pitch=-23-((ONE-cosq(t))>>13);
            if(i%(count/8)==0){
                Aim aim={79,36,80,79,36,79,1,FRAME_ITEM,UNIT(2)};
                if(!board_use(g,aim,0))return -1;
                g->swing=0;
            }
        }
        if(mode==10){
            int turn=i*4096/(count-1);
            g->player.at.x=UNIT(80)+HALF+sinq(turn);
            g->player.at.z=UNIT(77)+HALF+((ONE-cosq(turn))>>1)+(i*HALF/(count-1));
            g->player.yaw=(-sinq(turn)>>8)&4095;
            g->player.pitch=-202-((ONE-cosq(turn))>>10);
        }
        if(mode==9&&see_armor(g,i,count))return -1;
        if(mode==8&&through_door(g,i,count))return -1;
        if(mode==0)g->player.yaw=i*4096/count;
        if(mode==1){
            /* Follow the actual terrain with a short look-ahead. Reject
             * a stalled flight instead of benchmarking a stationary wall. */
            Fx before=g->player.at.z;
            Fx ground=0;
            int x=g->player.at.x>>16,z=g->player.at.z>>16;
            for(int k=0;k<5;k++){
                Fx q=ground_at(g->world,x,z+k);
                if(q>ground)ground=q;
            }
            Fx y=ground+UNIT(11);
            g->player.at.y+=limit(y-g->player.at.y,-HALF,ONE);
            if(g->player.at.y<ground+UNIT(4))g->player.at.y=ground+UNIT(4);
            move_player(g,keys,3277);moved+=g->player.at.z>before;
        }
        if(mode==6){
            g->player.yaw=(sinq(i*4096/count)>>7)&4095;
            g->player.at.x=UNIT(80)+HALF+3*sinq(i*4096/count);
        }
        if(mode==7){
            g->player.yaw=(sinq(i*4096/count)>>8)&4095;
            if(i==count/3){g->extra.pack.offhand=(Stack){0};g->player.slot=1;}
            if(i==count*2/3)g->player.slot=2;
            if(i%5==0){
                int j=(i/5)%48;
                enrich(g,-13+j/6-g->extra.ox,35,-11+j%6-g->extra.oz);
            }
        }
        if(mode==2)g->player.yaw=((sinq(i*4096/count)>>8))&4095;
        if(mode==3){
            g->player.at.x=UNIT(96)+HALF+(int64_t)i*UNIT(23)/count;
            g->player.yaw=1024+(cosq(i*4096/count)>>8);
            if(collision(g->world,g->player.at))return -1;
        }
        if(mode==4){
            g->player.yaw=(3072+(sinq(i*4096/count)>>7))&4095;
            g->player.pitch=115+(cosq(i*4096/count)>>9);
        }
        if(mode==5){
            Ride *r=g->extra.rides;
            if(!g->extra.riding)return -1;
            int delta=((r->yaw-g->player.yaw+2048)&4095)-2048;
            g->player.yaw=(g->player.yaw+limit(delta,-160,160))&4095;
            g->player.pitch=-156;
            moved+=block(g->world,63,36,48)==RED_LIT;
        }
        tick(g,keys);
        if(mode==16&&!d->sim){audio_follow(g);audio_pump();}
        int64_t b=ns();logic+=b-a;
        draw_actors(g);int64_t c=ns();actors+=c-b;
        if(g->drawn>actors_peak)actors_peak=g->drawn;
        if(g->actor_spans>span_peak)span_peak=g->actor_spans;
        unsigned before=worker.rebuilds;
        if(session_render(g)||scene->overflow||g->menu!=PLAY)return -1;
        if(mode==20&&!scene->panes)return -1;
        if(worker.rebuilds-before>high)high=worker.rebuilds-before;
        render+=ns()-c;overlay(g);
        if(frames||mode==17)narrow_all();
        if(mode==17){
            int empty=0;
            for(int p=0;p<400*240;p++){
                unsigned v=view[p];
                if((v&31)!=31)continue;
                unsigned shade=(v>>11)-11;
                if(shade<=15&&((v>>5)&63)==37+shade)empty++;
            }
            if(empty){
                holes++;
                if(first_hole<0)first_hole=i;
                if(empty>worst_hole){worst_hole=empty;worst_frame=i;}
                sky_count+=empty;
            }
        }
        if(frames&&fwrite(view,sizeof scene->surface,1,frames)!=1)return -1;
        if(present(d))return -1;
        if(mode==18&&(i==count/3||i==count*3/4)&&!timed){
            /* present() retires the previous page, then capture drains
             * the new page. Account for both VBlank events separately. */
            if(d->w.when!=drawn&&n<count){elapsed[n++]=d->w.when-drawn;drawn=d->w.when;}
            if(wait_present(d)||shot(d,dir,i==count/3?"volley":"armor"))return -1;
        }
        if(d->w.when!=drawn&&n<count){elapsed[n++]=d->w.when-drawn;drawn=d->w.when;}
    }
    if(wait_present(d))return -1;
    if(d->w.when!=drawn&&n<count){elapsed[n++]=d->w.when-drawn;drawn=d->w.when;}
    int64_t delta=n==count?drawn-first:(ns()-start)/1000;
    if(delta<=0||(!d->sim&&(n!=count||d->failed||d->flips-prior!=count))){
        fprintf(stderr,"field %d expected %d pages, flips %d, timestamps %d, driver error %d\n",
                mode,count,d->flips-prior,n,d->failed);
        return -1;
    }
    for(int i=1;i<n;i++){
        int j=i,v=elapsed[i];
        while(j&&elapsed[j-1]<v){elapsed[j]=elapsed[j-1];j--;}
        elapsed[j]=v;
    }
    int lows=(count+99)/100;int64_t slow=0;
    for(int i=0;i<lows;i++)slow+=elapsed[i];
    long fps=(long)(100000000LL*count/delta);
    printf("field=%d ticks=%d display_samples=%d mean_us=%ld fps=%ld.%02ld worst1_us=%ld peak_us=%d dma=%d sparse=%d\n",
        mode,count,n,(long)(delta/count),fps/100,fps%100,(long)(slow/lows),elapsed[0],d->dma,d->sparse-last);
    Land *l=g->world->land;
    printf("cost_us logic=%ld actors=%ld render=%ld selection=%ld peak_rebuilds=%u cold=%u new_columns=%u evicted=%u resident=%u\n",
        (long)(logic/1000/count),(long)(actors/1000/count),(long)(render/1000/count),
        (long)((worker.mesh_us-old)/count),high,worker.cold-fresh,l?l->created:0,l?l->evictions:0,l?l->loaded:0);
    if(mode==7){
        int ripe=0;
        for(int x=67;x<=74;x++)for(int z=69;z<=74;z++){
            Kind k=block(g->world,x-80-g->extra.ox,35,z-80-g->extra.oz);
            ripe+=k==WHEAT||k==CARROTS||k==BEET_CROP||k==POTATOES;
        }
        printf("mature_plants=%d/42 chart=%d\n",ripe,g->world->personal.card[0]!=NULL);
        if((count>=300&&ripe!=42)||!g->world->personal.card[0])return -1;
    }
    if(mode==6){
        printf("farm_visible=%d peak_actor_spans=%d capacity=%d\n",actors_peak,span_peak,MAX_ACTOR);
        if(actors_peak<12||span_peak>=MAX_ACTOR-1)return -1;
    }
    if(mode==1){
        printf("travel_moved=%d/%d distance_blocks=%d\n",moved,count,g->extra.oz+(g->player.at.z>>16));
        if(moved!=count||worker.reused!=initial_reuse)return -1;
    }
    if(mode==5){
        Ride *r=g->extra.rides;
        printf("rail_signal_ticks=%d position=%d,%d speed_q16=%d\n",moved,r->at.x>>16,r->at.z>>16,r->speed);
        if(!moved||!r->speed)return -1;
    }
    memory("last");
    if(mode==19){
        int x=-g->extra.ox,z=1-g->extra.oz;
        if(!haste_level(g)||pyramid(g->world,x,39,z)!=4)return -1;
        printf("beacon_return shift=%d,%d height=4 haste=%d\n",x,z,haste_level(g));
    }
    if(mode==18){
        printf("wither_hp=%d shell=%d spans=%d\n",wither_health(g->mobs),!!(g->mobs[0].state&W_SHELL),span_peak);
        if(count>=120&&!(g->mobs[0].state&W_SHELL))return -1;
    }
    if(mode==17)printf("closed_room phase=%d pixels=%d sky=%d affected=%d first=%d worst=%d at=%d\n",
                       offset,count*96000,sky_count,holes,first_hole,worst_hole,worst_frame);
    if(mode==17&&sky_count&&!getenv("MCL_DIAGNOSE_SEAMS"))return -1;
    if(mode==16&&!d->sim&&!mixer_ok())return -1;
    if(high>1||shot(d,dir,"ending"))return -1;
    return 0;
}
int field_test(int scenario,int count,const char *dir){
    if((unsigned)scenario>21||count<30||count>LONG_RUN)return 1;
    static Game g;static Level w;Display d;
    setvbuf(stdout,NULL,_IOLBF,0);setup(&g,&w);memory("idle");
    if(open_display(&d,getenv("MCL_SIM")?-1:0,0))return 1;
    FILE *frames=NULL;
    if(d.sim&&getenv("MCL_FIELD_FRAMES"))frames=fopen(getenv("MCL_FIELD_FRAMES"),"wbx");
    int rc=d.sim&&getenv("MCL_FIELD_FRAMES")&&!frames?-1:sample(&g,&d,scenario,count,dir,frames);
    if(scenario==16&&!d.sim)silent_session(0);
    if(frames&&fclose(frames))rc=-1;
    if(getenv("MCL_REPORT"))session_report(getenv("MCL_REPORT"));
    free_world(&w);close_display(&d);
    memory("after");printf("field_result=%d\n",rc);return !!rc;
}
