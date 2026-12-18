/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Test actual Frontier column generation, controls and checked saves.
 * The profile is temporary even when running on a booted SD system. */
#include "play.h"
#include <stdio.h>
#include <string.h>
#define CHECK(q) do{if(!(q)){fprintf(stderr,"Chamber check line %d failed %s\n",__LINE__,#q);return -1;}}while(0)
enum { X=80,Z=48,SEED=8505 };
static int reload(Game *g){
    CHECK(!save_active(g));
    CHECK(!load_or_create(g,MAP_FRONTIER,0,SEED));
    CHECK(g->extra.ox== -144&&g->extra.oz== -96);
    return 0;
}
static Vec at(int x,int y,int z){
    return (Vec){UNIT(X+x)+HALF,UNIT(y)+EYE,UNIT(Z+z)+HALF};
}
static int rooms(Game *g,unsigned *checksum){
    Level *w=g->world;
    int nv=0,nc=0,nb=0,turns=0;
    unsigned hash=0;
    for(int z=0;z<=56;z++)for(int x=-9;x<=16;x++)for(int y=3;y<=25;y++){
        int pos=address(w,X+x,y,Z+z);
        CHECK(pos>=0);
        unsigned bits=packed_node(w,pos);Kind k=bits&KIND_MASK;
        CHECK(legal_shape(bits));turns+=!!(bits>>12);
        hash=(hash^bits)*16777619;
        nv+=is_vault(k);nc+=is_trial(k);
        if((coffer(k)||k==BARREL)&&((z<38&&x<=9)||(z>=38&&x>=-2))){
            int n=store_at(w,pos,1),items=0;CHECK(n>=0);
            for(int t=0;t<27;t++){
                Stack s=w->stores[n].cells[t];
                CHECK(valid_stack(s));items+=!!s.kind;
            }
            CHECK(items);nb++;
        }
    }
    CHECK(nv==7&&nc==15&&nb==11&&turns>=250);
    if(*checksum)CHECK(hash==*checksum);
    *checksum=hash;
    for(int z=18;z<=38;z++)for(int x=-1;x<=1;x++){
        if(z>19&&z<37)continue;
        CHECK(!collision(w,at(x,8,z)));
    }
    int a,b;trial_entry(g,&a,&b);
    CHECK(a== -59&&b== -32);
    int h=trial_surface(SEED,a,b);
    for(int y=8;y<=h;y++)CHECK(item[block(w,X+5,y,Z+16)].flags&CLIMB);
    CHECK(!block(w,X+5,h+1,Z+16));
    printf("PASS rooms hash=%08x headings=%d chests=%d vaults=%d spawners=%d shaft=%d\n",
           hash,turns,nb,nv,nc,h-7);
    return 0;
}
static int payout(Game *g){
    Level *w=g->world;
    g->player.slot=0;
    g->player.at=at(6,8,16);g->player.pitch=-325;g->player.yaw=1024;
    CHECK(!collision(w,g->player.at));
    Aim a=ray(g);
    CHECK(a.valid&&a.kind==TRIAL_VAULT+2);
    int rot=heading(w,address(w,a.x,a.y,a.z));
    for(int i=0;i<BAG;i++)g->bag[i]=(Stack){STONE,64,.wear=0};
    *selected(g)=(Stack){DARK_KEY,2,.wear=0};
    CHECK(use_action(g,0)&&selected(g)->n==2&&!g->trials.vault.n);
    *selected(g)=(Stack){TRIAL_KEY,2,.wear=0};
    CHECK(use_action(g,0)&&selected(g)->n==1&&g->trials.vault.n>=2);
    Ejection original=g->trials.vault;
    CHECK(use_action(g,0)&&selected(g)->n==1);
    for(int i=0;i<8;i++){g->ticks++;trial_tick(g);}
    CHECK(g->trials.vault.n==original.n-1&&g->drops[0].stack.kind==original.drops[0].kind);
    Ejection saved=g->trials.vault;
    CHECK(!reload(g)&&!memcmp(&saved,&g->trials.vault,sizeof saved));
    for(int i=0;i<50;i++){g->ticks++;trial_tick(g);}
    CHECK(!g->trials.vault.n&&block(w,a.x,a.y,a.z)==TRIAL_VAULT);
    CHECK(rot==(int)heading(w,address(w,a.x,a.y,a.z)));
    for(int i=0;i<original.n;i++){
        int need=0,have=0;
        for(int j=0;j<original.n;j++)if(same_item(original.drops[i],original.drops[j]))need+=original.drops[j].n;
        for(int j=0;j<MAX_DROPS;j++)if(same_item(original.drops[i],g->drops[j].stack))have+=g->drops[j].stack.n;
        CHECK(need==have);
    }
    CHECK(!reload(g)&&use_action(g,0)&&selected(g)->n==1&&!g->trials.vault.n);
    CHECK(g->extra.pack.goals&UNLOCKED);
    memset(g->bag,0,sizeof g->bag);memset(g->drops,0,sizeof g->drops);
    *selected(g)=(Stack){DARK_KEY,1,.wear=0};
    a=(Aim){.valid=1,.x=X+15,.z=Z+40,.y=15,.kind=DARK_VAULT+2};
    CHECK(a.kind==block(w,a.x,a.y,a.z)&&trial_use(g,a));
    CHECK(g->trials.vault.n>=2&&!selected(g)->kind&&g->extra.pack.goals&DARK_VAULT_OPEN);
    for(int i=0;i<50;i++){g->ticks++;trial_tick(g);}
    CHECK(block(w,a.x,a.y,a.z)==DARK_VAULT);
    return 0;
}
static void second(Game *g){
    g->ticks+=20-g->ticks%20;trial_tick(g);
}
static int defeated(Game *g,int id){
    int n=0;
    for(int i=0;i<MAX_MOBS;i++)if(g->trials.owner[i]==id+1){
        harm_mob(g,g->mobs+i,1024);n++;
    }
    return n;
}
static int battle(Game *g){
    Level *w=g->world;Trials *h=&g->trials;
    g->player.at=at(4,8,43);
    CHECK(!collision(w,g->player.at));
    int x=X+4,y=7,z=Z+40;
    CHECK(block(w,x,y,z)==TRIAL_CAGE);
    /* No spawning behind a solid wall, even within fourteen blocks. */
    Kind saved[3];for(int i=0;i<3;i++){saved[i]=block(w,x,y+i,z+1);place(w,x,y+i,z+1,STONE);}
    second(g);CHECK(block(w,x,y,z)==TRIAL_CAGE);
    for(int i=0;i<3;i++)place(w,x,y+i,z+1,saved[i]);
    second(g);
    CHECK(block(w,x,y,z)==TRIAL_CAGE+1);
    int r=0;
    while(r<h->count&&(h->record[r].x!=x+g->extra.ox||h->record[r].z!=z+g->extra.oz))r++;
    CHECK(r<h->count);
    for(int i=0;i<6;i++)second(g);
    int live=0;for(int j=0;j<MAX_MOBS;j++)live+=h->owner[j]==r+1;
    CHECK(live==2);
    Vec entry=g->player.at;
    CHECK(!frontier_center(g,160,160)&&w->land->sleepers>=2);
    CHECK(!save_active(g)&&!load_or_create(g,MAP_FRONTIER,0,SEED));
    CHECK(g->extra.ox==160&&w->land->sleepers>=2&&!frontier_center(g,-144,-96));
    g->player.at=entry;
    live=0;for(int j=0;j<MAX_MOBS;j++)live+=h->owner[j]==r+1;
    CHECK(live==2);
    CHECK(!reload(g)&&defeated(g,r)==2&&h->record[r].won==2);
    for(int i=0;i<20&&!h->record[r].cooldown;i++){second(g);defeated(g,r);}
    CHECK(h->record[r].won==6&&h->record[r].cooldown==1800);
    CHECK(block(w,x,y,z)==TRIAL_CAGE&&g->extra.pack.goals&TRIAL_WON);
    CHECK(!reload(g)&&h->record[r].cooldown==1800);
    second(g);CHECK(h->record[r].cooldown==1799);
    *selected(g)=(Stack){.kind=BAD_OMEN,.n=1,.style=4};
    CHECK(use_elixir(g,BAD_OMEN)&&h->bad==4&&h->omen==6000);
    second(g);
    CHECK(!h->bad&&h->omen==3600&&h->record[r].ominous&&!h->record[r].won);
    CHECK(block(w,x,y,z)==OMINOUS_CAGE+1&&g->extra.pack.goals&DARK_TRIAL);
    for(int i=0;i<8;i++)second(g);
    CHECK(defeated(g,r)==3);
    int dark,kills,goal;
    CHECK(trial_focus(g,&dark,&kills,&goal)&&dark&&(goal==6||goal==12));
    for(int i=0;i<35&&!h->record[r].cooldown;i++){second(g);defeated(g,r);}
    CHECK(h->record[r].cooldown==1800&&h->record[r].won>=6);
    *selected(g)=(Stack){MILK,1,.wear=0};
    CHECK(use_elixir(g,MILK)&&!h->bad&&!h->omen);
    Trial correct=h->record[r];h->record[r].cage=200;
    CHECK(!trial_valid(h,g->mobs));h->record[r]=correct;
    CHECK(trial_valid(h,g->mobs));
    h->record[r].cooldown=1;second(g);
    CHECK(!h->record[r].cage&&block(w,x,y,z)==TRIAL_CAGE);
    printf("PASS saved waves, 2 regular, 3 ominous, %d dark defeats, milk and cooldown\n",correct.won);
    return 0;
}
int trial_test(Game *g){
    CHECK(!trial_loot_check());
    CHECK(!new_run(g,MAP_FRONTIER,0,SEED));
    memset(g->mobs,0,sizeof g->mobs);memset(g->animal,0,sizeof g->animal);
    g->range=22;
    CHECK(!frontier_center(g,-144,-96));
    g->player.at=at(6,8,16);
    unsigned hash=0;
    CHECK(!rooms(g,&hash));
    CHECK(!frontier_center(g,160,160)&&!frontier_center(g,-144,-96));
    g->player.at=at(6,8,16);
    CHECK(!rooms(g,&hash)&&!reload(g)&&!rooms(g,&hash));
    CHECK(!payout(g)&&!battle(g));
    memset(g->bag,0,sizeof g->bag);g->menu=BACKPACK;
    g->held=(Stack){HEAVY_CORE,1,.wear=0};CHECK(activate_cell(g,CELL_GRID,0,0,0));
    g->held=(Stack){BREEZE_ROD,1,.wear=0};CHECK(activate_cell(g,CELL_GRID,3,0,0));
    CHECK(match_grid(g,2)>=0&&g->result.kind==MACE&&craft(g,1)==1);
    CHECK(g->bag[0].kind==MACE&&item[MACE].uses==450);
    g->ticks+=8-(g->ticks&7);adventure_tick(g);CHECK(g->extra.pack.goals&MACE_MADE);
    CHECK(!wear_slot(g,g->bag,449)&&g->bag[0].wear==449);
    CHECK(wear_slot(g,g->bag,1)&&!g->bag[0].kind);
    puts("PASS trial rooms, two keys, no double payout, exact vault inventory on reload, 450-use mace");
    return 0;
}
