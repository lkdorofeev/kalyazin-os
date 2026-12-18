/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Plants use the same SD-backed timers as frosted ice. Site and stage
 * lookups run at planting or on a due timer, never per voxel per frame. */
#include "play.h"
#include <stdlib.h>
#include <string.h>
typedef struct {Kind seed,log,crown;int height;} Tree;
#include "orchard.inc"
typedef struct {Kind seed,first,last,ripe,fruit;} Crop;
static const Crop crops[]={
    {SEEDS,WHEAT1,WHEAT7,WHEAT,0},
    {BEET_SEED,BEET_CROP+1,BEET_CROP+3,BEET_CROP,0},
    {CARROT,CARROTS+1,CARROTS+7,CARROTS,0},
    {POTATO,POTATOES+1,POTATOES+7,POTATOES,0},
    {PUMPKIN_SEED,PUMPKIN_START,PUMPKIN_START+6,PUMPKIN_STEM,PUMPKIN},
    {MELON_SEED,MELON_START,MELON_START+6,MELON_STEM,MELON_BLOCK},
    {NETHER_WART,WART_CROP+1,WART_CROP+3,WART_CROP,0},
    {SWEET,BUSH_0,BUSH_0+2,BUSH_0+3,0},
    {COCOA_BEAN,COCOA_FIRST,COCOA_FIRST+1,COCOA_LAST,0}
};
static const int8_t axis[4][2]={{0,-1},{-1,0},{1,0},{0,1}};
static int matches(const Crop *c,Kind k){
    return k==c->ripe||(k>=c->first&&k<=c->last)||(c->fruit&&k>=c->ripe-4&&k<c->ripe);
}
static const Tree *sapling(Kind k){
    if(k>=SAP_ACACIA&&k<=SAP_SPRUCE)return &trees[k-SAP_ACACIA];
    for(unsigned i=8;i<sizeof trees/sizeof *trees;i++)if(trees[i].seed==k)return trees+i;
    return NULL;
}
static int dirt(Kind b){
    return b==GRASS||b==SOIL||b==SPRUCES||b==PODZOL||b==MYCELIUM||b==MUD;
}
static int farm(Kind b){return b==FARM||b==WET;}
static int sand(Kind b){return b==SAND||b==REDSAND;}
static int jungle(Kind b){return b==JUNGLE_TRUNK||b==JUNGLE_BARK;}
static int bamboo(Kind b){return cane(b)||b==BAMBOO_SHOOT;}
/* Each double flower owns one harvestable stem. Breaking either half
 * must not award its partner again, or remove an unrelated neighbour. */
static Kind twin_flower(Kind k){
    if((unsigned)(k-1281)<2)return 1281; /* lilac */
    if((unsigned)(k-1285)<2)return 1285; /* peony */
    if((unsigned)(k-1293)<2)return 1293; /* rose bush */
    return sunflower(k)?SUN_STEM:0;
}
static int adjacent(const Level *w,int x,int y,int z,int (*yes)(Kind)){
    for(int i=0;i<4;i++)if(yes(block(w,x+axis[i][0],y,z+axis[i][1])))return 1;
    return 0;
}
static int watered(Game *g,int x,int y,int z){
    Level *w=g->world;
    if(wet_sky(g,(Vec){UNIT(x),UNIT(y),UNIT(z)})==SKY_RAIN)return 1;
    for(int j=-4;j<=4;j++)for(int i=-4;i<=4;i++)
        if(water(block(w,x+i,y,z+j))||water(block(w,x+i,y+1,z+j)))return 1;
    return 0;
}
static int occupied(Game *g,int x,int y,int z){
    Vec p=g->player.at;
    if(p.x+RADIUS>UNIT(x)&&p.x-RADIUS<UNIT(x+1)&&p.z+RADIUS>UNIT(z)&&
       p.z-RADIUS<UNIT(z+1)&&p.y-EYE+BODY>UNIT(y)&&p.y-EYE<UNIT(y+1))return 1;
    for(int i=0;i<MAX_MOBS;i++){
        Mob *m=g->mobs+i;if(!m->type)continue;
        if(m->at.x>>16==x&&m->at.z>>16==z&&m->at.y<UNIT(y+1)&&m->at.y+mob_height(m->type)>UNIT(y))return 1;
    }
    return 0;
}
void cancel_growth(Level *w,int pos){
    if(pos<0)return;
    for(int i=0;i<MAX_GROW;i++)if(w->growth[i].pos==pos+1){
        w->growth[i]=(Growth){0};mark_column(w,pos);return;
    }
}
static int update(Game *g,int x,int y,int z,Kind k){
    if(!place(g->world,x,y,z,k))return 0;
    g->auto_save=1;return 1;
}
static int sow(Game *g,int x,int y,int z,Kind k,int delay){
    Level *w=g->world;
    if(!within(w,x,y,z)||(solid(k)&&occupied(g,x,y,z)))return 0;
    int at=address(w,x,y,z);
    if(at<0)return 0;
    if(!plan_growth(g,at,delay)){
        last_message(g,"No free growth slots here");return 0;
    }
    if(!update(g,x,y,z,k)){cancel_growth(w,at);return 0;}
    return 1;
}
/* mcl_trees.sapling_add_bee_nest considers a five-by-five flower
 * bed at soil level. Do not consume a world roll for other saplings. */
static void flower_bed(Game *g,int x,int y,int z,const Tree *tree){
    if(tree->seed!=SAP_OAK&&tree->seed!=SAP_BIRCH&&tree->seed!=SAP_CHERRY_BLOSSOM)return;
    if(g->region)return;
    Level *w=g->world;int flowers=0;
    for(int a=-2;a<=2&&!flowers;a++)for(int b=-2;b<=2;b++){
        if(bee_flower(block(w,x+a,y,z+b))){flowers=1;break;}
    }
    if(!flowers||random_u(g)%20)return;
    unsigned start=random_u(g)&3;
    for(unsigned n=0;n<4;n++){
        int dx=axis[(start+n)&3][0],dz=axis[(start+n)&3][1],a=x+dx,b=z+dz;
        for(int h=y+1;h<y+tree->height;h++){
            if(block(w,a,h,b)||block(w,a+dx,h,b+dz)||occupied(g,a,h,b))continue;
            if(!(item[block(w,a,h+1,b)].flags&(LOGS|LEAF)))continue;
            if(update(g,a,h,b,NEST)){wake_colony(g,a,h,b);return;}
        }
    }
}
static int tree(Game *g,int x,int y,int z,const Tree *t){
    Level *w=g->world;Kind base=block(w,x,y-1,z);
    int red=t->seed==CRIMSON_FUNGUS,warp=t->seed==WARP_FUNGUS;
    if(red?base!=RED_SOIL:warp?base!=WARP_SOIL:!(dirt(base)||farm(base)||(t->seed==MANGROVE_SEED&&base==CLAY)))return 0;
    int conifer=t->seed==SAP_SPRUCE,wide=t->seed==SAP_CHERRY_BLOSSOM||t->seed==SAP_DARK_OAK;
    int h=t->height;
    if(y+h+1>=w->h||occupied(g,x,y,z))return 0;
    for(int j=1;j<=h;j++){
        Kind b=block(w,x,y+j,z);
        if((b&&!(item[b].flags&LEAF))||occupied(g,x,y+j,z))return 0;
    }
    for(int j=0;j<h;j++)update(g,x,y+j,z,t->log);
    for(int j=conifer?2:h-(wide||red||warp?3:2);j<=h;j++){
        int r=j==h?(conifer?0:wide?2:1):conifer?1+((h-j)>>1):wide?3:2;
        for(int a=-r;a<=r;a++)for(int b=-r;b<=r;b++){
            if((abs(a)==r&&abs(b)==r&&r>0&&(j==h||r>1))||
               block(w,x+a,y+j,z+b)||occupied(g,x+a,y+j,z+b))continue;
            Kind k=t->crown;
            if((red||warp)&&!(random_u(g)&31))k=SHROOMLIGHT;
            update(g,x+a,y+j,z+b,k);
        }
    }
    flower_bed(g,x,y,z,t);
    return 1;
}
static int fruit(Game *g,const Crop *c,int x,int y,int z,Kind k){
    Level *w=g->world;
    for(int j=0;j<4;j++)if(block(w,x+axis[j][0],y,z+axis[j][1])==c->fruit){
        update(g,x,y,z,c->ripe-4+j);return 0;
    }
    if(k!=c->ripe)update(g,x,y,z,c->ripe);
    int start=random_u(g)&3;
    for(int n=0;n<4;n++){
        int j=(start+n)&3,a=x+axis[j][0],b=z+axis[j][1];
        Kind base=block(w,a,y-1,b);
        if(!(farm(base)||dirt(base))||block(w,a,y,b)||occupied(g,a,y,b))continue;
        if(update(g,a,y,b,c->fruit)){update(g,x,y,z,c->ripe-4+j);return 1;}
    }
    return 0;
}
static int cultivate(Game *g,const Crop *c,int x,int y,int z,Kind k,int power){
    Level *w=g->world;
    int p=address(w,x,y,z),wet=0;
    Kind b=block(w,x,y-1,z);
    if(c->seed==COCOA_BEAN){
        if(!adjacent(w,x,y,z,jungle))return 0;
    }else if(c->seed==SWEET){
        if(!dirt(b)&&!farm(b))return 0;
    }else if(c->seed==NETHER_WART){
        if(power||b!=SOUL_SAND)return 0;
    }else{
        if(!farm(b))return 0;
        wet=watered(g,x,y-1,z);
        if((b==WET)!=wet)update(g,x,y-1,z,wet?WET:FARM);
    }
    int delay=g->creative?40:wet?100:220;
    if(c->fruit&&k>=c->ripe-4&&k<=c->ripe){
        int result=fruit(g,c,x,y,z,k);
        plan_growth(g,p,delay);return result;
    }
    if(k==c->ripe)return 0;
    int advance=power?2+(random_u(g)&3):1;
    if(c->seed==COCOA_BEAN||c->seed==SWEET||c->seed==BEET_SEED)advance=1;
    Kind next=k+advance>c->last?c->ripe:k+advance;
    if(!update(g,x,y,z,next))return 0;
    if(next!=c->ripe||c->fruit)plan_growth(g,p,delay);
    else cancel_growth(w,p);
    return 1;
}
/* One step on the field crop immediately below a returning bee.
 * A flower, sapling or mature stem must never consume this visit. */
void pollinate_crop(Game *g,int x,int y,int z){
    Level *w=g->world;
    for(int j=y;j>=y-2;j--){
        Kind k=block(w,x,j,z);
        if(!k)continue;
        for(int c=0;c<4;c++)if(matches(crops+c,k)&&k!=crops[c].ripe){
            cultivate(g,crops+c,x,j,z,k,0);break;
        }
        break;
    }
}
static int column_crop(Kind k){
    return k==CACTUS||k==CANE||bamboo(k)||k==VINE||k==VINE_GLOW||
        k==TWIST||k==WEEP||k==CHORUS_FLOWER||kelp_stem(k);
}
/* The world stores water by kind, without a separate downward-flow
 * flag. A supplied flow under another water cell is a waterfall.
 * Horizontal runoff cannot be turned into a line of sources. */
static int kelp_water(const Level *w,int x,int y,int z){
    Kind cell=block(w,x,y,z);
    return source_water(cell)||(water(cell)&&water(block(w,x,y+1,z)));
}
static int column_step(Game *g,int x,int y,int z,Kind k,int power){
    Level *w=g->world;
    int inverted=k==VINE||k==VINE_GLOW||k==WEEP;
    int step=inverted?-1:1;
    int cap=k==CACTUS||k==CANE?3:bamboo(k)?13:k==CHORUS_FLOWER?6:kelp_stem(k)?25:10;
    if(power&&(k==CANE||k==CACTUS||k==CHORUS_FLOWER))return 0;
    if(power&&k==VINE)return update(g,x,y,z,VINE_GLOW);
    Kind above=block(w,x,y+step,z);
    int p=address(w,x,y,z);
    if(kelp_stem(k)?!kelp_water(w,x,y+1,z):above!=AIR)return 0;
    int n=1;
    for(;n<cap;n++){
        Kind prev=block(w,x,y-n*step,z);
        if(bamboo(k)?!bamboo(prev):kelp_stem(k)?!kelp_stem(prev):k==CHORUS_FLOWER?prev!=CHORUS_STEM:
           (k==VINE||k==VINE_GLOW)?prev!=VINE&&prev!=VINE_GLOW:prev!=k)break;
    }
    if(n==cap||!within(w,x,y+step,z)||occupied(g,x,y+step,z))return 0;
    if(k==CACTUS&&adjacent(w,x,y+1,z,solid))return 0;
    Kind next=k;
    if(k==VINE||k==VINE_GLOW)next=random_u(g)%9==0?VINE_GLOW:VINE;
    if(bamboo(k))next=BAMBOO_TALL+1;
    if(!update(g,x,y+step,z,next))return 0;
    if(bamboo(k))update(g,x,y,z,n==1?BAMBOO:BAMBOO_TALL);
    if(k==CHORUS_FLOWER)update(g,x,y,z,CHORUS_STEM);
    cancel_growth(w,p);
    if(n+1<cap)plan_growth(g,address(w,x,y+step,z),g->creative?40:180);
    return 1;
}
static int cultivate_at(Game *g,int x,int y,int z,int power){
    Level *w=g->world;Kind k=block(w,x,y,z);
    if(!k)return 0;
    int p=address(w,x,y,z);
    if(k==FULL_BIN&&!power)return update(g,x,y,z,READY_BIN);
    if(column_crop(k)){
        if(column_step(g,x,y,z,k,power))return 1;
        if(!power)plan_growth(g,p,320);
        return 0;
    }
    const Tree *t=sapling(k);
    if(t){
        if(tree(g,x,y,z,t)){cancel_growth(w,p);return 1;}
        if(!power)plan_growth(g,p,400);
        return 0;
    }
    for(unsigned i=0;i<sizeof crops/sizeof *crops;i++)
        if(matches(crops+i,k))return cultivate(g,crops+i,x,y,z,k,power);
    return 0;
}
int enrich(Game *g,int x,int y,int z){
    Level *w=g->world;Kind k=block(w,x,y,z);
    if(k==GRASS||k==RED_SOIL||k==WARP_SOIL){
        int grown=0;
        for(int n=0;n<36;n++){
            int a=x+(int)(random_u(g)%7)-3,b=z+(int)(random_u(g)%7)-3;
            if(block(w,a,y,b)!=k||block(w,a,y+1,b))continue;
            unsigned r=random_u(g)&15;
            Kind plant=k==GRASS?(r==0?POPPY:r==1?DANDELION:r==2?ORCHID:TALL_GRASS):
                k==RED_SOIL?CRIMSON_FUNGUS:WARP_FUNGUS;
            if(update(g,a,y+1,b,plant))grown++;
        }
        return grown!=0;
    }
    return cultivate_at(g,x,y,z,1);
}
/* Run one column each tick. At 20 Hz every local column gets one
 * weather sample per 20 seconds. Phase belongs to the world cell, so
 * moving the player or streaming the ring cannot repeat a collection.
 * No grow slots, new save data or consumption of the loot RNG. */
void field_weather(Game *g){
    Level *w=g->world;
    if(g->region||g->mode==RUN_BENCH)return;
    unsigned phase=(g->ticks%400u)*137u%400u;
    int ox=w->land?w->land->ox:0,oz=w->land?w->land->oz:0;
    int x=(g->player.at.x>>16)-10,z=(g->player.at.z>>16)-10;
    x+=((int)(phase%20)-(ox+x)%20+20)%20;
    z+=((int)(phase/20)-(oz+z)%20+20)%20;
    if(!within(w,x,0,z))return;
    int i=address(w,x,0,z),stride=w->land?256:w->layer;
    if(i<0)return;
    /* Stop at a roof even if it is made of glass or leaves. Crop
     * sprites above the tilled soil are permeable. */
    for(int y=w->h-1;y>=0;y--){
        Kind k=w->blocks[i+y*stride];
        if(!k)continue;
        if(farm(k)){
            int wet=watered(g,x,y,z);
            if((k==WET)!=wet)update(g,x,y,z,wet?WET:FARM);
            return;
        }
        if((unsigned)(k-CAULDRON)<13){
            int d=k-CAULDRON;
            if(d>8||!storm(g))return;
            Vec p={UNIT(x),UNIT(y+1),UNIT(z)};
            int sky=precipitation_at(g,p),type=sky==SKY_SNOW?2:0;
            if(sky!=SKY_DRY&&(!d||((d-1)&3)==type))
                update(g,x,y,z,d?k+4:CAULDRON+1+type);
            return;
        }
        if(solid(k)||liquid(k)||(item[k].flags&LEAF))return;
    }
}
void garden_tick(Game *g){
    Level *w=g->world;
    for(int i=0;i<MAX_GROW;i++){
        Growth *a=w->growth+i;
        if(!a->pos||(int32_t)(a->due-g->ticks)>0)continue;
        int p=a->pos-1,x,y,z;
        if(!located(w,p,&x,&y,&z))continue;
        *a=(Growth){0};mark_column(w,p);
        Kind k=w->blocks[p];
        if(k>=FROST&&k<=FROST+3)thaw(g,x,y,z);
        else if(!home_event(g,x,y,z,k))cultivate_at(g,x,y,z,0);
    }
}


static void spent(Game *g){
    if(!g->creative)take(selected(g),1);
    g->swing=5;g->auto_save=1;play_sfx(FX_GRASS);
}
int add_compost(Game *g,int x,int y,int z,Kind k){
    Level *w=g->world;Kind b=block(w,x,y,z);
    if(!compost_bin(b)||b>=FULL_BIN||k>=ITEMS||!compost_rate[k])return 0;
    if(b==COMPOST||random_u(g)%100<compost_rate[k]){
        if(b+1==FULL_BIN&&!plan_growth(g,address(w,x,y,z),20))return 0;
        if(!update(g,x,y,z,b+1))return 0;
    }
    return 1;
}
int garden_use(Game *g,Aim a,int sneak){
    if(!a.valid)return 0;
    Level *w=g->world;Kind k=selected(g)->kind,b=a.kind;
    int x=a.x,y=a.y,z=a.z;
    if(!sneak){
        if(compost_bin(b)){
            if(b==READY_BIN){
                if(update(g,x,y,z,COMPOST)){award(g,MEAL,1,g->player.at);play_sfx(FX_POP);}
                return 1;
            }
            if(add_compost(g,x,y,z,k)){spent(g);return 1;}
            if(compost_rate[k])return 1;
        }
        if((b==BUSH_0+3||b==BUSH_0+2||b==VINE_GLOW)&&k!=MEAL){
            int vine=b==VINE_GLOW;
            if(plan_growth(g,address(w,x,y,z),120)&&update(g,x,y,z,vine?VINE:BUSH_0+1)){
                award(g,vine?GLOW:SWEET,vine?1:1+(b==BUSH_0+3)+(random_u(g)&1),g->player.at);
                play_sfx(FX_POP);
            }
            return 1;
        }
    }
    if(k==MEAL){
        if(enrich(g,x,y,z))spent(g);
        return 1;
    }
    const Item *tool=item+base_kind(k);
    if((tool->flags&TOOL)&&tool->dig==DIG_HOE&&(b==GRASS||b==SOIL||b==SPRUCES||b==PATH_BLOCK)&&
       !block(w,x,y+1,z)){
        Kind ground=b==SPRUCES?SOIL:watered(g,x,y,z)?WET:FARM;
        if(update(g,x,y,z,ground)){wear_tool(g);play_sfx(FX_GRASS);}
        return 1;
    }
    if(!k)return 0;
    Kind flower=twin_flower(k);
    if(flower){
        if(!(dirt(b)||farm(b))||!within(w,x,y+2,z)||block(w,x,y+1,z)||block(w,x,y+2,z))return 1;
        if(update(g,x,y+1,z,flower)){
            if(update(g,x,y+2,z,flower+1))spent(g);
            else update(g,x,y+1,z,AIR);
        }
        return 1;
    }
    if(k==SEA_GRASS||grass_bed(k)){
        if((b==SOIL||sand(b)||b==GRAVEL||(unsigned)(b-1755)<2||b==1758)&&
           source_water(block(w,x,y+1,z))&&update(g,x,y+1,z,SEA_GRASS_BED))spent(g);
        return 1;
    }
    if(wet_plant(k)&&!kelp_stem(k)&&!source_water(block(w,a.px,a.py,a.pz)))return 1;
    Kind next=0;
    int delay=g->creative?30:140;
    for(unsigned i=0;i<sizeof crops/sizeof *crops;i++){
        const Crop *c=crops+i;if(k!=c->seed)continue;
        if(k==COCOA_BEAN){
            if(!jungle(b)||a.py!=a.y)return 0;
            x=a.px;z=a.pz;
        }else{
            if(k==NETHER_WART?b!=SOUL_SAND:k==SWEET?!dirt(b)&&!farm(b):!farm(b))return 0;
            y++;
        }
        next=c->first;break;
    }
    if(!next){
        const Tree *t=sapling(k);
        if(t){
            if(k==CRIMSON_FUNGUS||k==WARP_FUNGUS){
                if(b!=(k==CRIMSON_FUNGUS?RED_SOIL:WARP_SOIL))return 0;
            }else if(!(dirt(b)||farm(b)||(k==MANGROVE_SEED&&b==CLAY)))return 1;
            next=k;y++;delay=g->creative?70:500+random_u(g)%600;
        }else if(k==GLOW){
            if(a.py!=a.y-1||(!solid(b)&&b!=VINE&&b!=VINE_GLOW))return 0;
            y--;next=VINE;
        }else if(k==TWIST||k==WEEP){
            int dir=k==TWIST?1:-1;
            if((!solid(b)&&b!=k)||a.py!=a.y+dir)return 1;
            y+=dir;next=k;
        }else if(k==BAMBOO){
            if(!dirt(b)&&!farm(b)&&!sand(b)&&!bamboo(b))return 1;
            y++;next=bamboo(b)?BAMBOO:BAMBOO_SHOOT;
        }else if(k==CANE||k==CACTUS){
            if(k==CANE&&b!=CANE&&(!(dirt(b)||sand(b))||!adjacent(w,x,y,z,water)))return 1;
            if(k==CACTUS&&((!sand(b)&&b!=CACTUS)||adjacent(w,x,y+1,z,solid)))return 1;
            y++;next=k;
        }else if(k==KELP||kelp_stem(k)){
            if((!solid(b)&&!kelp_stem(b))||!kelp_water(w,x,y+1,z))return 1;
            y++;next=KELP_BED;
        }else if(k==CHORUS_FLOWER){
            if(b!=END_STONE&&b!=CHORUS_STEM)return 1;
            y++;next=k;
        }else return 0;
    }
    if(next!=KELP_BED&&block(w,x,y,z))return 1;
    if(sow(g,x,y,z,next,delay)){
        if(column_crop(b))cancel_growth(w,address(w,a.x,a.y,a.z));
        spent(g);
    }
    return 1;
}


int garden_drops(Game *g,Kind k,Vec at,int luck,unsigned v){
    Kind seed=0;int count=1;
    if(k==MELON_BLOCK){
        if(bonus(*selected(g),EN_SILK_TOUCH))seed=k;
        else{seed=MELON_PIECE;count=limit(3+(int)(v%(5+luck)),3,9);}
    }else if(k==PUMPKIN||k==CHORUS_FLOWER||k==CANE||k==CACTUS)seed=k;
    else if(kelp_stem(k))seed=KELP;
    else if(grass_bed(k)){
        if(base_kind(selected(g)->kind)!=MCL_SHEARS)return 1;
        wear_tool(g);seed=SEA_GRASS;
    }
    else if(k==CHORUS_STEM)seed=CHORUS_FOOD;
    else if(k==VINE_GLOW)seed=GLOW;
    else if(bamboo(k))seed=BAMBOO;
    else if(k==WHEAT||k==BEET_CROP){
        award(g,k==WHEAT?GRAIN:BEETS,1,at);
        seed=k==WHEAT?SEEDS:BEET_SEED;count=1+v%(3+luck);
    }else if(k==CARROTS||k==POTATOES){
        seed=k==CARROTS?CARROT:POTATO;count=2+v%(4+luck);
        if(k==POTATOES&&v%50==0)award(g,TUBER_TOXIC,1,at);
    }else if(k==WART_CROP){seed=NETHER_WART;count=2+v%(3+luck);}
    else if(k==COCOA_LAST){seed=COCOA_BEAN;count=3;}
    else if(k==BUSH_0+2||k==BUSH_0+3){seed=SWEET;count=1+(k==BUSH_0+3)+(v&1);}
    else{
        for(unsigned i=0;i<sizeof crops/sizeof *crops;i++)if(matches(crops+i,k)){
            seed=crops[i].seed;break;
        }
    }
    if(!seed)return 0;
    award(g,seed,count,at);
    return 1;
}
/* Keep river plants in a river if that was the surrounding fluid. */
static Kind joined_water(const Level *w,int x,int y,int z){
    Kind b=block(w,x,y+1,z);
    if(source_water(b))return b;
    if(river(block(w,x,y-1,z))||adjacent(w,x,y,z,river))return RIVER;
    return WATER;
}
static void remove_partner(Game *g,int x,int y,int z,Kind k){
    Kind stem=twin_flower(k);if(!stem)return;
    int j=y+(k==stem?1:-1);
    if(block(g->world,x,j,z)==(k==stem?stem+1:stem))update(g,x,j,z,AIR);
}
static void dislodge(Game *g,int x,int y,int z,Kind k){
    if(!update(g,x,y,z,wet_plant(k)?joined_water(g->world,x,y,z):AIR))return;
    remove_partner(g,x,y,z,k);
    cancel_growth(g->world,address(g->world,x,y,z));
    if(g->creative||grass_bed(k))return;
    Vec p={UNIT(x)+HALF,UNIT(y)+HALF,UNIT(z)+HALF};
    if(!garden_drops(g,k,p,0,random_u(g))&&item[k].drop)award(g,item[k].drop,1,p);
}
void uproot(Game *g,int x,int y,int z,Kind k){
    Level *w=g->world;
    cancel_growth(w,address(w,x,y,z));
    if(wet_plant(k))update(g,x,y,z,joined_water(w,x,y,z));
    remove_partner(g,x,y,z,k);
    if(jungle(k))for(int i=0;i<4;i++){
        int a=x+axis[i][0],b=z+axis[i][1];Kind pod=block(w,a,y,b);
        if(pod>=COCOA_FIRST&&pod<=COCOA_LAST&&!adjacent(w,a,y,b,jungle))dislodge(g,a,y,b,pod);
    }
    if(k==MELON_BLOCK||k==PUMPKIN)for(int i=0;i<4;i++){
        int a=x+axis[i][0],b=z+axis[i][1];Kind stem=k==PUMPKIN?PUMPKIN_STEM:MELON_STEM;
        Kind old=block(w,a,y,b);
        if(old>=stem-4&&old<stem){
            update(g,a,y,b,stem);plan_growth(g,address(w,a,y,b),100);
        }
    }
    /* Hand-planted kelp can span an entire shaft. Stop at the first
     * unsupported gap or the edge of the loaded column. */
    for(int dir=-1;dir<=1;dir+=2)for(int n=1;n<w->h;n++){
        int j=y+n*dir;
        Kind next=block(w,x,j,z);if(!next)break;
        if(dir<0){
            if(next!=VINE&&next!=VINE_GLOW&&next!=WEEP)break;
        }else{
            int attached=(column_crop(next)&&next!=VINE&&next!=VINE_GLOW&&next!=WEEP)||
                next==CHORUS_STEM||wet_plant(next)||sapling(next)!=NULL||
                (!twin_flower(k)&&twin_flower(next)==next);
            if(!attached)for(unsigned i=0;i<sizeof crops/sizeof *crops;i++)
                if(crops[i].seed!=COCOA_BEAN&&matches(crops+i,next)){attached=1;break;}
            if(!attached)break;
        }
        dislodge(g,x,j,z,next);
    }
    for(int dir=-1;dir<=1;dir+=2){
        Kind root=block(w,x,y+dir,z);
        if(!column_crop(root))continue;
        int hanging=root==VINE||root==VINE_GLOW||root==WEEP;
        if(hanging==(dir>0))plan_growth(g,address(w,x,y+dir,z),160);
    }
}
