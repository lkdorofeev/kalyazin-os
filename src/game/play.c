/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "play.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "chips.h"

/* Capture sounds where the event and its location are still known.
 * The caption queue does not depend on ALSA, the PCM bank or volume.
 * There is no world scan, allocation or save data associated with it. */
void subtitle_event(Game *g,int label,const Vec *at){
    if(!(g->visuals&SHOW_SUBTITLES)||g->menu!=PLAY||
       label<=0||label>=SUB_COUNT||!g->world_ready)return;
    Subtitle line={.born=g->ticks,.id=(uint8_t)label};
    if(at){
        Vec p=g->player.at;
        int64_t x=(int64_t)at->x-p.x,y=(int64_t)at->y-p.y,z=(int64_t)at->z-p.z;
        /* Reject outlying coordinates before squaring. */
        if(x>UNIT(16)||x<-UNIT(16)||y>UNIT(16)||y<-UNIT(16)||z>UNIT(16)||z<-UNIT(16))return;
        if(x*x+y*y+z*z>(int64_t)UNIT(16)*UNIT(16))return;
        line.x=at->x;line.z=at->z;line.source=1;
        line.ox=g->extra.ox;line.oz=g->extra.oz;
    }
    /* Refresh duplicates in place in the history, most recent first.
     * Three different events can coexist even during a continuous walk. */
    int pos=0;
    while(pos<SUB_LINES-1&&g->subtitles[pos].id&&g->subtitles[pos].id!=label)pos++;
    while(pos){g->subtitles[pos]=g->subtitles[pos-1];pos--;}
    g->subtitles[0]=line;
}

static int change(Game *g,int x,int y,int z,Kind k){
    Level *w=g->world;
    int idle=!w->pending_count;
    if(!place(w,x,y,z,k))return 0;
    /* On a chunk seam the neighbour can have a lower queue index.
     * When starting a fresh batch, show the clicked block on the next
     * frame. Preserve round-robin service for any existing backlog. */
    if(idle&&w->pending_count>1){
        unsigned i=index3(w,x>>4,y>>4,z>>4);
        if(i<(unsigned)w->chunks_n&&(w->pending[i>>5]&(1u<<(i&31))))w->cursor=i;
    }
    g->auto_save=1;net_send_block(g,x,y,z,k);return 1;
}
static int overlap(const Player *p,int x,int y,int z){
    return p->at.x+RADIUS>UNIT(x)&&p->at.x-RADIUS<UNIT(x+1)&&
        p->at.z+RADIUS>UNIT(z)&&p->at.z-RADIUS<UNIT(z+1)&&
        p->at.y-EYE+BODY>UNIT(y)&&p->at.y-EYE<UNIT(y+1);
}
static void consume(Game *g){if(!g->creative)take(selected(g),1);}
static void damage_hp(Game *g,int amount,int abyss){
    Player *p=&g->player;
    if(g->creative||p->hp<1||amount<1)return;
    if(!abyss){
        int resist=benefit(g,EF_RESISTANCE);
        amount=limit((amount*(5-resist)+2)/5,0,1000);if(!amount)return;
        int absorbed=limit(amount,0,g->vitals.absorption);
        amount-=absorbed;g->vitals.absorption-=absorbed;
        if(!g->vitals.absorption)g->vitals.expires=0;
    }
    g->previous_hp=p->hp;
    p->hp-=amount;
    if(amount)exert(g,COST_DAMAGE);
    if(amount&&p->hp>0)potion_end(g,NULL,0);
    g->damage=10;p->recovery=15;g->auto_save=1;sound_event(g,FX_HURT,SUB_HURT,NULL);
    if(p->hp<=0){
        if(!abyss&&save_totem(g))return;
        potion_end(g,NULL,1);
        p->hp=0;g->vitals=(Vitals){0};g->trials.bad=0;g->trials.omen=0;
        g->trail=(Trail){.grave={g->extra.ox+(p->at.x>>16),g->extra.oz+(p->at.z>>16),
            (p->at.y-EYE)>>16,g->region,1}};
        drop_possessions(g);
        g->extra.pack=(Traveler){.goals=g->extra.pack.goals};
        g->extra.riding=g->extra.bow_ticks=g->extra.speed=g->extra.strength=0;
        g->blocking=g->casting=g->telescope=g->gliding=0;
        p->xp/=2;go_menu(g,DEAD);
    }
}
void magic_damage(Game *g,int amount){damage_hp(g,amount,0);}
void take_hit(Game *g,int amount,int cause,Mob *from){
    if(g->creative||g->player.recovery>0||g->player.hp<1||amount<1)return;
    if(from&&cause!=ATTACK_FALL&&cause!=ATTACK_FIRE){
        if(g->card.difficulty==PEACEFUL&&peaceful_excludes(from->type))return;
        if(g->card.difficulty==EASY_GAME)amount=bound(amount/2+1,1,amount);
        if(g->card.difficulty==HARD_GAME)amount+=amount/2;
    }
    int hp=g->player.hp;
    damage_hp(g,armor_damage(g,amount,cause,from),0);
    if(from&&g->player.hp>0&&g->player.hp<hp)pet_threat(g,from);
}
void hurt(Game *g,int amount){take_hit(g,amount,ATTACK_HIT,NULL);}
/* On a block, dig and level describe what can mine it. Only a tool
 * provides that capability when held in the hotbar. */
static int tool_dig(Kind k){
    return item[k].flags&TOOL?item[k].dig:DIG_HAND;
}
static int harvest(Game *g,Kind k){
    const Item *m=item+k;
    Kind held=selected(g)->kind;
    return !m->level||(m->dig&&tool_dig(held)==m->dig&&item[held].level>=m->level);
}
static int dig_ticks(Game *g,int k){
    if(g->creative)return 1;
    const Item *m=&item[k],*tool=item+selected(g)->kind;
    if(m->hardness<0)return INT_MAX;
    int proper=m->dig&&tool_dig(selected(g)->kind)==m->dig;
    int speed=proper?tool->speed2:2;
    if(base_kind(selected(g)->kind)==MCL_SHEARS&&((m->flags&LEAF)||k==WEB||k==WOOL))speed=30;
    int eff=bonus(*selected(g),EN_EFFICIENCY);
    if(proper&&eff)speed+=2*(eff*eff+1);
    if(speed<2)speed=2;
    int scale=speed*(50+10*haste_level(g));
    int hardness=m->hardness*(harvest(g,k)?30:100);
    int tick=(hardness+scale-1)/scale;
    return bound(tick,1,900);
}
static void collect(Game *g,Kind k,Vec at){
    if(g->creative||!harvest(g,k))return;
    /* Deep and shallow seams share reward rules. Keep their distinct
     * inventory nodes, except the temporary glow on lit redstone. */
    enum { DEEP_STONE=880, DEEP_COAL_ORE=889, DEEP_REDSTONE_ORE=896 };
    static const Kind seam[]={
        COAL_ORE,COPPER_ORE,DIAMOND_ORE,EMERALD_ORE,
        GOLD_ORE,IRON_ORE,LAPIS_ORE,REDSTONE_ORE
    };
    if(k==REDSTONE_ORE+1||k==DEEP_REDSTONE_ORE+1)k--;
    Kind mineral=k>=DEEP_COAL_ORE&&k<=DEEP_REDSTONE_ORE?seam[k-DEEP_COAL_ORE]:k;
    Kind d=item[k].drop;int count=item[k].drop_n;
    unsigned v=random_u(g);
    int luck=bonus(*selected(g),EN_FORTUNE);
    const Item *m=item+k;
    if(m->options){
        d=0;
        for(int j=0;j<m->options;j++){
            DropRule r=dropset[m->drop_index+j];
            if(r.one_in>1&&random_u(g)%r.one_in)continue;
            d=r.kind;count=r.n;break;
        }
    }
    if(m->flags&LEAF){
        if(base_kind(selected(g)->kind)==MCL_SHEARS)d=k;
        else if(!m->options)d=v%20==0?SAPLING:v%83==0?APPLE:v%47==1?STICK:0;
        count=1;
    }
    if(base_kind(selected(g)->kind)==MCL_SHEARS&&(k==TALL_GRASS||k==WEB))d=k;
    if(k==GRAVEL&&luck&&v%limit(10-3*luck,1,10)==0)d=FLINT;
    if(garden_drops(g,k,at,luck,v))return;
    if(mineral==REDSTONE_ORE){d=DUST;count=4+(v&1);}
    int ore=mineral==COAL_ORE||mineral==DIAMOND_ORE||mineral==REDSTONE_ORE||
        mineral==LAPIS_ORE||mineral==EMERALD_ORE||mineral==NETHER_GOLD;
    int metal=mineral==GOLD_ORE||mineral==IRON_ORE||mineral==COPPER_ORE;
    if(bonus(*selected(g),EN_SILK_TOUCH)&&(ore||metal||k==STONE||k==DEEP_STONE||
       k==GLASS||k==ICE||k==GRAVEL||(m->flags&LEAF))){d=k;count=1;}
    else{
        if(ore)summon_xp(g,at,1+v%3);
        if(luck&&(ore||metal))count+=v%(luck+1);
    }
    if(is_sign(k)){d=sign_item(k);count=1;}
    if(bookcase(k)){d=CARVED_SHELF;count=1;}
    if(chest_base(k)){d=chest_base(k);count=1;}
    if(ender_store(k)){d=bonus(*selected(g),EN_SILK_TOUCH)?ENDER_STORE:OBSIDIAN;count=d==OBSIDIAN?8:1;}
    if(hearth(k)){d=hearth(k);count=1;}
    if(shape_id[k]){
        d=shape_of(k)->part[0];count=shape_of(k)->type==JO_SLAB&&variant(k)==2?2:1;
    }
    if(d)award(g,d,limit(count,1,item[d].stack),at);
}
int plan_growth(Game *g,int pos,uint32_t delay){
    if((unsigned)pos>=(unsigned)g->world->count)return 0;
    Growth *a=g->world->growth;int free=-1;
    for(int i=0;i<MAX_GROW;i++){
        if(a[i].pos==pos+1){free=i;break;}
        if(!a[i].pos&&free==-1)free=i;
    }
    if(free<0)return 0;
    a[free]=(Growth){pos+1,g->ticks+delay};mark_column(g->world,pos);return 1;
}
/* Gravity is instantaneous. A clear placement cell can still lead to
 * a rail, a furnished stand or somebody's feet. Keep the last open
 * cell for a pickup when a collapsing column cannot settle. */
static int fall_site(const Game *g,Kind k,int x,int *y,int z){
    const Level *w=g->world;
    if(!(item[block(w,x,*y,z)].flags&BUILD_OVER))return 0;
    while(*y>0){
        Kind below=block(w,x,*y-1,z);
        if(solid(below))break;
        if(!(item[below].flags&BUILD_OVER))return 0;
        --*y;
    }
    return !solid(k)||(!overlap(&g->player,x,*y,z)&&!mob_in_cell(g,x,*y,z));
}
static void drop_column(Game *g,int x,int y,int z){
    Level *w=g->world;
    int ny=y;
    while(within(w,x,y+1,z)){
        Kind b=block(w,x,y+1,z);
        if(!(item[b].flags&FALLS))break;
        if(!change(g,x,y+1,z,AIR))break;
        /* Only the first block needs to scan the entire gap. */
        if(fall_site(g,b,x,&ny,z)&&change(g,x,ny,z,b))ny++;
        else spawn_drop(g,(Vec){UNIT(x)+HALF,UNIT(ny)+HALF,UNIT(z)+HALF},(Stack){.kind=b,.n=1});
        y++;
    }
}
static int break_block(Game *g,Aim a){
    if(!a.valid||(!g->creative&&item[a.kind].hardness<0))return 0;
    if(a.kind==BEDROCK&&(!g->creative||g->region||a.y||g->world->h!=LAND_TALL||net_online()))return 0;
    int x=a.x,y=a.y,z=a.z;
    Level *w=g->world;Kind k=block(w,x,y,z);
    if(!k||k!=a.kind||liquid(k))return 0;
    int ix=address(w,x,y,z);
    if(!net_online()&&flag_node(k))return take_banner(g,x,y,z);
    if(!net_online()&&k==PAINTING)return remove_picture(g,x,y,z);
    if(!net_online()&&in_frame(k)&&drop_art(g,ix,(Vec){UNIT(x)+HALF,UNIT(y)+HALF,UNIT(z)+HALF}))return 1;
    /* Record the in-world shape before removing its orientation. Only
     * commit visual debris after the corresponding edit has succeeded. */
    Shape parts;chip_shape(w,x,y,z,k,&parts);
    if(!net_online()&&crate_base[k]){
        if(!seal_box(g,k,x,y,z))return 0;
        release_chips(g,a,&parts,1);
        if(tool_dig(selected(g)->kind))wear_tool(g);
        drop_column(g,x,y,z);return 1;
    }
    if(!net_online()&&w->land&&(coffer(k)||k==BARREL)&&!(w->changed[ix>>3]&(1<<(ix&7)))){
        /* A previously unopened loot chest must also drop its contents. */
        if(store_at(w,ix,1)<0)return 0;
    }
    unsigned turn=shape_id[k]?heading(w,ix):0;
    if(!change(g,x,y,z,AIR))return 0;
    release_chips(g,a,&parts,1);
    if(!net_online()&&k==OBSIDIAN)inspect_frame(w,x,y,z);
    Vec at={UNIT(x)+HALF,UNIT(y)+HALF,UNIT(z)+HALF};
    int st=store_at(w,ix,0);
    if(!net_online()&&ceramic(k))shatter(g,k,at,st>=0?w->stores+st:NULL);
    if(st>=0){
        if(!net_online()&&hearth(k))furnace_collect(g,w->stores+st);
        for(int j=0;j<27;j++){
            Stack s=w->stores[st].cells[j];
            if(s.kind)spawn_drop(g,at,s);
        }
        w->stores[st]=(Store){0};
    }
    if(!net_online()&&shape_id[k])unjoin(g,x,y,z,k,turn);
    if(k>=NEST&&k<HIVE+6&&!net_online()){
        /* Preserve both the nest and its honey level on relocation. */
        cancel_growth(w,ix);
        if(!g->creative){
            if(bonus(*selected(g),EN_SILK_TOUCH))award(g,k,1,at);
            else{
                disturb_bees(g,at);
                if(k>=HIVE)award(g,HIVE,1,at);
            }
        }
    }else if(!ceramic(k))collect(g,k,at);
    Kind held=base_kind(selected(g)->kind);
    int dig=tool_dig(held);
    if(dig&&item[k].hardness)wear_slot(g,selected(g),dig==DIG_SWORD?2:1);
    else if(held==MCL_SHEARS&&(k==WEB||k==TALL_GRASS||item[k].flags&LEAF))wear_tool(g);
    exert(g,COST_MINE);
    g->swing=6;
    sound_event(g,item[k].dig==DIG_PICK?FX_STONE:(item[k].flags&LOGS)?FX_WOOD:FX_GRASS,SUB_DIG,&at);
    if(!net_online()){uproot(g,x,y,z,k);check_support(g,x,y,z);drop_column(g,x,y,z);}
    return 1;
}
static int place_from(Game *g,Aim a,Stack *hand){
    if(!a.valid)return 0;
    Level *w=g->world;
    int x=a.px,y=a.py,z=a.pz;
    if(item[a.kind].flags&BUILD_OVER){x=a.x;y=a.y;z=a.z;}
    Kind k=hand->kind;
    if(!k||(net_online()&&k==BEDROCK)||!(item[k].flags&NODE)||!within(w,x,y,z))return 0;
    if(!(item[block(w,x,y,z)].flags&BUILD_OVER))return 0;
    if(solid(k)&&overlap(&g->player,x,y,z))return 0;
    if(!net_online()&&solid(k)&&!item[k].count&&mob_in_cell(g,x,y,z))return 0;
    if(!net_online()&&(block(w,x,y-1,z)==ARMOR_STAND||block(w,x,y-1,z)==STANDING_FLAG))return 0;
    /* Special placements own item metadata or start another interaction.
     * Only the hand-aware block path may consume an offhand stack. */
    if(hand!=selected(g)&&(ceramic(k)||coffer(k)||crate_base[k]||mounted(k)||k==ARMOR_STAND||
       shape_id[k]||banner(k)||k==WATERLILY||item[k].flags&FOOD))return 0;
    if(!net_online()&&ceramic(k))return put_ceramic(g,x,y,z);
    if(!net_online()&&coffer(k))return place_chest(g,x,y,z,k);
    if(!net_online()&&crate_base[k])return place_box(g,x,y,z,k);
    if(!net_online()&&mounted(k))return hang_board(g,a,x,y,z);
    if(!net_online()&&k==ARMOR_STAND)return set_rack(g,x,y,z);
    if(!net_online()&&k==BEACON){
        int slot=store_at(w,address(w,x,y,z),1);
        if(slot<0){last_message(g,"No room for a beacon here");return 0;}
        w->light_at[slot]=0;
    }
    if(!net_online()&&k==LECTERN){
        int slot=store_at(w,address(w,x,y,z),1);
        if(slot<0){last_message(g,"No more space for lecterns nearby");return 0;}
        w->stores[slot].progress=((g->player.yaw+512)>>10)&3;
    }
    if(!net_online()&&shape_id[k])return joinery_put(g,a,x,y,z);
    if(k==DUST)k=WIRE;
    if(!net_online()&&(item[k].flags&FALLS)&&!fall_site(g,k,x,&y,z))return 0;
    /* Both faces of the cutter use the same strip. Record its axis
     * with the other placed shapes, reserving memory before the edit. */
    int across=k==STONECUTTER&&!net_online()&&(((g->player.yaw+512)>>10)&1);
    if(across&&!prepare_heading(&w->orient))return 0;
    Kind replaced=block(w,x,y,z);
    if(!change(g,x,y,z,k)){if(component[k])last_message(g,"Too many active devices nearby");return 0;}
    if(across)aim_shape(w,x,y,z,1);
    if(!net_online()){
        if(k==SPONGE)sponge_absorb(g,x,y,z,replaced);else home_schedule(g,x,y,z,k);
    }
    if(k==WITHER_HEAD&&!net_online())wither_shape(g,x,y,z);
    if(inventory_node(k)&&!ender_store(k))store_at(w,address(w,x,y,z),1);
    if(!net_online()&&component[k]){orient_machine(g,x,y,z,a);circuit_tick(g,0);}
    use_swing(g,hand);
    if(!g->creative)take(hand,1);
    sound_event(g,item[k].dig==DIG_PICK?FX_STONE:FX_WOOD,SUB_PLACE,
                &(Vec){UNIT(x)+HALF,UNIT(y)+HALF,UNIT(z)+HALF});return 1;
}
int edit(Game *g,int put){
    Aim a=ray(g);
    return put?place_from(g,a,selected(g)):break_block(g,a);
}
static int busy_hands(const Game *g){
    return g->meal.left||g->blocking==GUARD_USE||g->extra.bow_ticks||g->telescope;
}
static void latch_strike(Game *g,int delay){
    /* A local hit waits for attack release and weapon recovery. It must
     * not delay Use, which may need to raise a shield before the next tick. */
    g->attack=2;g->dig_time=0;
    if(net_online())g->action_cd=delay;
}
/* The inter-block delay limits repeated digging. A separate Use press
 * can raise a guard or open the newly exposed workstation immediately. */
static void pause_dig(Game *g,int ticks){
    if(net_online())g->action_cd=ticks;
    else g->dig_repeat=ticks;
}
void start_dig(Game *g){
    if(g->attack||g->menu!=PLAY||busy_hands(g))return;
    g->attack=1;g->swing=6;g->dig_repeat=0;
    /* Mouse movement and a click can arrive before the next rendered
     * frame. Compare mobs, rides and blocks along the same current ray. */
    Aim a=ray(g);
    g->aim=a;
    if(interact_mob(g,0)){latch_strike(g,8);return;}
    if(!net_online()&&ride_use(g,a,0,0)){
        g->attack=2;g->dig_time=0;g->action_cd=8;return;
    }
    /* A single primary press takes the displayed item. Consume the press
     * until release so a long click cannot also break its empty frame. */
    if(a.valid&&in_frame(a.kind)&&!net_online()){
        int p=address(g->world,a.x,a.y,a.z);
        if(drop_art(g,p,(Vec){UNIT(a.x)+HALF,UNIT(a.y)+HALF,UNIT(a.z)+HALF})){
            latch_strike(g,0);return;
        }
    }
    if(g->creative){break_block(g,a);pause_dig(g,5);}
    else{
        if(a.valid){
            g->dig_index=address(g->world,a.x,a.y,a.z);
            g->dig_kind=a.kind;
            if(a.kind==NOTE_BLOCK&&!net_online())ring_note(g,device_at(g->world,g->dig_index),0);
            g->dig_goal=dig_ticks(g,a.kind);g->dig_time=0;
            if(g->dig_goal==1){break_block(g,a);g->dig_index=-1;pause_dig(g,4);}
        }
    }
}
/* Test a standing rectangle from a prospective inside corner. The
 * source pack permits 6..256 portal cells, not just a 2 x 3 opening.
 * Probe only the two vertical planes through the selected obsidian.
 * Invalid frames cost no tool wear, writes or temporary allocations. */
static int gate_plane(Game *g,Aim a,int dx,int du,int dv){
    enum { CELLS=256 };
    int dz=1-dx,x=a.x+du*dx,z=a.z+du*dz,y=a.y+dv;
    Level *w=g->world;
    if(block(w,x,y,z)!=AIR)return 0;
    int lo=0,hi=0,base=y,top=y;
    /* Bounds are tight even when the candidate opens onto an empty sky. */
    while(block(w,x+dx*(lo-1),y,z+dz*(lo-1))==AIR)if(--lo<=-85)return 0;
    while(block(w,x+dx*(hi+1),y,z+dz*(hi+1))==AIR)if(++hi-lo>=CELLS/3)return 0;
    int width=hi-lo+1;
    if(width<2)return 0;
    while(block(w,x,base-1,z)==AIR)if(--base<1||y-base>=CELLS/2)return 0;
    while(block(w,x,top+1,z)==AIR)if(++top>=w->h-1||top-base>=CELLS/2)return 0;
    if(top-base<2||width*(top-base+1)>CELLS)return 0;
    if(-du!=lo-1&&-du!=hi+1&&a.y!=base-1&&a.y!=top+1)return 0;
    for(int i=lo-1;i<=hi+1;i++)for(int j=base-1;j<=top+1;j++){
        int post=i<lo||i>hi,cap=j<base||j>top;
        if(post&&cap)continue;
        if(block(w,x+dx*i,j,z+dz*i)!=(post||cap?OBSIDIAN:AIR))return 0;
    }
    /* Every interior cell was air. Keep a single bit per cell for old
     * edits, so an interrupted attempt can also undo its save deltas. */
    uint32_t keep[CELLS/32]={0};
    int count=0,edited=w->edited,save=g->auto_save;
    for(int i=lo;i<=hi;i++)for(int j=base;j<=top;j++){
        int u=x+dx*i,v=z+dz*i,p=address(w,u,j,v);
        if(p>=0&&(w->changed[p>>3]&(1u<<(p&7))))keep[count>>5]|=1u<<(count&31);
        if(p>=0&&change(g,u,j,v,PORTAL)){count++;continue;}
        /* Undo exactly the successful prefix, including the first
         * partial column. No second ignition attempt on this click. */
        int n=0;
        for(int h=lo;h<=i;h++)for(int b=base;b<(h==i?j:top+1);b++,n++){
            int cx=x+dx*h,cz=z+dz*h,ix=address(w,cx,b,cz);
            if(!place(w,cx,b,cz,AIR)){
                /* A persistent write refusal must not strand a portal.
                 * Air and portal interiors have no stored metadata. */
                w->blocks[ix]=AIR;mark_mesh(w,cx,b,cz);
            }
            if(!(keep[n>>5]&(1u<<(n&31))))w->changed[ix>>3]&=~(1u<<(ix&7));
            net_send_block(g,cx,b,cz,AIR);
        }
        w->edited=edited;g->auto_save=save;
        return -1;
    }
    return 1;
}
static int gateway(Game *g,Aim a){
    static const int8_t step[8][2]={{0,1},{1,0},{-1,0},{0,-1},{1,1},{-1,1},{1,-1},{-1,-1}};
    for(int i=0;i<8;i++)for(int axis=0;axis<2;axis++){
        int lit=gate_plane(g,a,axis,step[i][0],step[i][1]);
        if(!lit)continue;
        if(lit<0){last_message(g,"Could not light the portal");return 1;}
        if(base_kind(selected(g)->kind)==FIRESTART)wear_tool(g);else consume(g);
        attain(g,NETHER_LIT);last_message(g,"Portal lit");return 1;
    }
    last_message(g,"Build a hollow obsidian frame, at least 4 x 5");return 0;
}
/* Mineclonia's hold-to-eat uses a 1.61 s interval, quantized to 32
 * game ticks. Dried kelp is the 0.8 s exception. No cost, status, or
 * leftover item is applied until the last tick. */
static int fed(const Game *g,Kind k){
    return g->player.hunger>=20&&!g->creative&&k!=GOLD_APPLE&&k!=GOLD_FRUIT&&k!=HONEY&&k!=CHORUS_FOOD;
}
static int begin_meal(Game *g,int drink,int off){
    Stack s=off?g->extra.pack.offhand:*selected(g);
    if(!s.n||net_online()||g->attack)return 0;
    if(!drink&&fed(g,s.kind)){last_message(g,"Already full");return 0;}
    int length=s.kind==DRIED_KELP?16:32;
    g->meal=(Meal){s,g->player.slot,length,length,drink,off};
    g->left_swing=g->blocking=g->use_ticks=g->swing=0;g->using_item=1;
    return 1;
}
void cancel_meal(Game *g){
    if(!g->meal.left)return;
    g->meal=(Meal){0};g->using_item=g->use_ticks=g->action_cd=0;
}
void meal_tick(Game *g){
    if(!g->meal.left)return;
    Player *p=&g->player;
    Stack *hand=g->meal.off?&g->extra.pack.offhand:selected(g);
    Stack s=*hand;Kind k=s.kind;
    if(!g->using_item||g->menu!=PLAY||p->hp<1||g->meal.slot!=p->slot||
       !s.n||!same_item(g->meal.start,s)||(!g->meal.drink&&fed(g,k))){
        cancel_meal(g);return;
    }
    if(--g->meal.left){
        if(!g->meal.drink&&!(g->meal.left&3)&&g->meal.left<=g->meal.ticks-8)sound_event(g,FX_EAT,SUB_EAT,NULL);
        return;
    }
    int drink=g->meal.drink;
    g->meal=(Meal){0};g->use_ticks=0;
    if(drink)drink_from(g,hand,base_kind(k));
    else{
        p->hunger=bound(p->hunger+item[k].food,0,20);
        int sat=p->saturation*10+g->extra.pack.sat10+item[k].sat10;
        sat=bound(sat,0,p->hunger*10);p->saturation=sat/10;g->extra.pack.sat10=sat%10;
        food_effect(g,k);
        if(k==HONEY)g->extra.pack.effect[EF_POISON]=(Status){0};
        int bowl=k==BEET_SOUP||k==RABBIT_STEW||k==MUSHROOM_STEW||k==STEW;
        finish_serving(g,hand,k==HONEY?BOTTLE:bowl?BOWL:0);
        sound_event(g,FX_EAT,SUB_EAT,NULL);g->auto_save=1;
    }
    /* Holding Use can start a second bite only with the same food. Never
     * place an empty bottle or bucket returned to the selected slot. */
    if(!hand->n||!same_item(*hand,s)||drink||fed(g,k))g->using_item=0;
    g->action_cd=1;g->swing=0;
}
/* Search the ring around both halves, regardless of which was clicked.
 * Never record a position in mid-air, inside a low roof or over lava. */
static int use_bed(Game *g,Aim a){
    if(g->region){last_message(g,"Beds work in the Overworld");return 1;}
    Level *w=g->world;
    unsigned rot=heading(w,address(w,a.x,a.y,a.z))&3;
    int dx=(rot==1)-(rot==3),dz=(rot==0)-(rot==2);
    int x0=a.x-(variant(a.kind)?dx:0),z0=a.z-(variant(a.kind)?dz:0);
    int px=g->player.at.x>>16,pz=g->player.at.z>>16,best=INT_MAX;
    Vec spawn={0};
    for(int along=-1;along<=2;along++)for(int side=-1;side<=1;side++){
        if(!side&&(along==0||along==1))continue;
        int x=x0+dx*along+dz*side,z=z0+dz*along-dx*side,y=a.y;
        int distance=abs(px-x)+abs(pz-z);
        if(distance>=best||y<1||!within(w,x,y+1,z))continue;
        Kind below=block(w,x,y-1,z),base=block(w,x,y,z);
        if(!solid(below)||below==CACTUS||below==POWDER_SNOW||liquid(below))continue;
        if(base!=AIR&&(!solid(base)||base==CACTUS||base==POWDER_SNOW||(item[base].flags&BED)))continue;
        if(block(w,x,y+1,z)!=AIR||mob_in_cell(g,x,y,z))continue;
        Vec at={UNIT(x)+HALF,UNIT(y)+EYE,UNIT(z)+HALF};
        /* Slabs and carpets can be lower or higher than the bed floor.
         * Require both standing room and an actual contact underfoot. */
        for(int step=0;step<=8;step++){
            if(base&&step>3&&liquid(block(w,x,y+2,z)))break;
            at.y=UNIT(y)+EYE+(base?step:-step)*4096;
            if(collision(w,at))continue;
            Vec probe=at;probe.y--;
            if(collision(w,probe)){best=distance;spawn=at;break;}
        }
    }
    if(best==INT_MAX){last_message(g,"Clear a spot beside the bed");return 1;}
    w->personal.anchor=(Waypoint){0};
    g->spawn[OVERWORLD]=spawn;frontier_home(g);
    if(g->night){g->clock=6000;g->night=0;last_message(g,"Good morning");}
    else last_message(g,"Spawn point saved");
    g->auto_save=1;return 1;
}
/* Right-clicking a cleared gateway moves to the corresponding generated
 * island. Never write over a player's bridge or load just the destination
 * block. The full landing area is checked before the view can move. */
static int cross_islands(Game *g,Aim a){
    Level *w=g->world;
    if(!w->land||w->region!=END||w->land->natural<LAND_CLIMATE)return 0;
    if(g->extra.dragon.phase!=D_CLEAR){last_message(g,"Defeat the dragon to open this gateway");return 1;}
    if(g->extra.riding){last_message(g,"Dismount before crossing");return 1;}
    int ox=g->extra.ox,oz=g->extra.oz,x=a.x+ox,z=a.z+oz,tx,ty,tz;
    if(!dimension_gateway_target(w->seed,x,a.y,z,&tx,&ty,&tz))return 0;
    int nx=((tx+8)&~15)-8*LAND_WIDTH,nz=((tz+8)&~15)-8*LAND_WIDTH;
    Vec prior=g->player.at;
    if(frontier_center(g,nx,nz))return 1;
    int u=tx-nx,v=tz-nz;
    if(block(w,u-2,ty+2,v)==ISLAND_GATE){
        static const int8_t pads[][2]={{0,0},{-4,0},{-2,2},{-2,-2},{0,1},{0,-1},{-4,1},{-4,-1}};
        for(int i=0;i<8;i++){
            int px=u+pads[i][0],pz=v+pads[i][1];
            Vec p={UNIT(px)+HALF,UNIT(ty)+EYE+64,UNIT(pz)+HALF};
            Kind floor=block(w,px,ty-1,pz);
            if(!solid(floor)||magma(floor)||collision(w,p)||liquid(block(w,px,ty,pz))||
               liquid(block(w,px,ty+1,pz)))continue;
            g->player.at=p;g->player.vel=g->player.fall=0;
            g->motion_x=g->motion_z=0;g->player.ground=1;
            g->aim=(Aim){0};g->hit=g->dig_index=-1;g->portal=20;g->auto_save=1;
            g->dirty=1;g->swing=6;play_sfx(FX_DOOR);
            return 1;
        }
    }
    if(!frontier_center(g,ox,oz)){
        g->player.at=prior;last_message(g,"The far gateway has no clear landing");
    }
    return 1;
}
static int use_other(Game *g){
    Stack *other=&g->extra.pack.offhand;
    if(net_online()||!other->kind)return 0;
    Kind kind=base_kind(other->kind);
    if(animal_bucket(other->kind)&&aquarium_from(g,g->aim,other))return 1;
    Drink d=potion(kind);
    if(kind==MILK||(d.id&&d.form==DRINK))return begin_meal(g,1,1);
    if(item[other->kind].flags&FOOD)return begin_meal(g,0,1);
    if(shield_item(other->kind))g->blocking=GUARD_USE;
    else{
        Kind main=selected(g)->kind;
        if((main&&main!=FILLED_MAP&&!(item[main].flags&TOOL))||!place_from(g,g->aim,other))return 0;
        if(g->attack==1){g->attack=g->dig_time=0;g->dig_index=-1;}
    }
    return 1;
}
static int use_main(Game *g,int sneak){
    if(g->meal.left)return 1;
    Stack *s=selected(g);Kind k=s->kind;
    Aim a=ray(g);
    g->aim=a;
    /* Activate the targeted bed or gateway before spending a held item
     * (notably a spare Eye after completing the ring). Sneak overrides. */
    if(!sneak&&!net_online()&&a.valid){
        if(a.kind==ISLAND_GATE&&cross_islands(g,a))return 1;
        if(item[a.kind].flags&BED)return interact_mob(g,1)||use_bed(g,a);
        if(a.kind==PORTAL||a.kind==END_PORTAL){
            if(!interact_mob(g,1))g->teleport=1+(g->region?OVERWORLD:a.kind==PORTAL?NETHER:END);
            return 1;
        }
    }
    if(!net_online()&&egg_mob(k))return use_egg(g,a);
    if(!sneak&&interact_mob(g,1))return 1;
    if(!net_online()&&!sneak&&a.valid&&(is_trial(a.kind)||is_vault(a.kind))&&trial_use(g,a))return 1;
    if(!net_online()&&!sneak&&a.valid&&a.kind==JUKEBOX)return play_record(g,a);
    if(!net_online()&&!sneak&&a.valid&&ceramic(a.kind))return use_ceramic(g,a);
    if(!net_online()&&a.valid&&mounted(a.kind)&&board_use(g,a,sneak))return 1;
    if(!net_online()&&book_use(g,a,sneak))return 1;
    if(!net_online()&&a.valid&&banner(k)&&wash_banner(g,a))return 1;
    if(!net_online()&&a.valid&&home_use(g,a,sneak))return 1;
    if(!net_online()&&aquarium(g,a))return 1;
    if(!net_online()&&ride_use(g,a,sneak,1))return 1;
    if(!net_online()&&a.valid&&a.kind==ARMOR_STAND&&use_rack(g,a,sneak))return 1;
    if(!net_online()&&joinery_use(g,a,sneak))return 1;
    if(!net_online()&&machine_use(g,a,sneak))return 1;
    /* A normal click uses a workstation before raising a shield, eating
     * or charging a tool. Sneak keeps the held action available. */
    if(!net_online()&&!sneak&&a.valid){
        if(open_station(g,a))return 1;
        /* Keep direct equip available immediately after crafting armor. */
        if(!item[k].slot||(item[k].flags&NODE)){
            if(a.kind==TABLE){go_menu(g,WORKBENCH);return 1;}
            if(inventory_node(a.kind))return open_box(g,a.x,a.y,a.z,a.kind);
        }
    }
    if(!net_online()&&k==WATERLILY)return place_lily(g,a);
    if(!net_online()&&k==BOTTLE&&use_elixir(g,k))return 1;
    if(!net_online()&&(k==BUCKET||k==BOTTLE||k==WATER_BUCKET||k==RIVER_BUCKET||k==LAVA_BUCKET))return bucket_use(g);
    Drink d=potion(base_kind(k));
    if(!net_online()&&(k==MILK||(d.id&&d.form==DRINK)))return begin_meal(g,1,0);
    /* A map is readable while using the other hand. Sneak still asks
     * for coordinates. A nearby station has already had first refusal. */
    if(k==FILLED_MAP&&!sneak&&use_other(g))return 1;
    if(!net_online()&&gear_use(g,a,sneak))return 1;
    if(!net_online()&&k==CRYSTAL&&revive(g,a))return 1;
    if(!net_online()&&k==END_EYE){
        if(a.valid&&a.kind==END_FRAME)return fill_socket(g,a);
        if(a.valid&&a.kind==EYE_FRAME){last_message(g,"This socket already has an eye");return 1;}
        return seek_hold(g);
    }
    if(!net_online()&&a.valid&&garden_use(g,a,sneak))return 1;
    if(item[k].flags&FOOD)return begin_meal(g,0,0);
    /* Wearable blocks use the targeted face. Aim at the sky to wear
     * one or equip one through the inventory. */
    if(item[k].slot&&(!a.valid||!(item[k].flags&NODE))){
        Stack *slot=&g->armor[item[k].slot-1];
        if(!g->creative&&bonus(*slot,EN_CURSE_OF_BINDING)){last_message(g,"Curse of Binding");return 1;}
        if(!equip_single(slot,s)){last_message(g,"Empty the armor slot first");return 1;}
        g->auto_save=1;return 1;
    }
    if(!a.valid)return 0;
    Kind b=a.kind;
    if(net_online())return place_from(g,a,s);
    if((base_kind(k)==FIRESTART||k==FIREBALL)&&b==OBSIDIAN&&g->region!=END)return gateway(g,a);
    if(banner(k))return raise_banner(g,a);
    return place_from(g,a,s);
}
int use_action(Game *g,int sneak){
    /* Give the target and main hand priority. A pick can stay in hand
     * while the player raises a shield or places an offhand torch. */
    if(!use_main(g,sneak)&&!use_other(g))return 0;
    /* Raising a shield or charging an item interrupts an existing dig.
     * Sneak alone remains usable when mining along a ledge. */
    if(g->attack==1&&busy_hands(g)){
        g->attack=g->dig_time=0;g->dig_index=-1;
    }
    return 1;
}
/* mcl_hunger/api.lua caps a charge at one exhaustion level. A
 * recovery charge spends one level even if the previous meter was
 * nearly full. Spend fractional saturation before visible food. */
static void spend_food(Game *g){
    if(g->food_tick<COST_LEVEL)return;
    g->food_tick=0;
    Player *p=&g->player;
    int sat=p->saturation*10+g->extra.pack.sat10;
    if(sat){
        sat=sat>15?sat-15:0;
        p->saturation=sat/10;g->extra.pack.sat10=sat%10;
    }else if(p->hunger)p->hunger--;
}
static void nutrition_tick(Game *g){
    Player *p=&g->player;
    Vitals *v=&g->vitals;
    if(p->hp<=0)return;
    if(g->card.difficulty==PEACEFUL){
        if(!(g->ticks%10)&&p->hunger<20)p->hunger++;
        if(!(g->ticks%20)&&p->hp<20)p->hp++;
        g->food_tick=g->travel_cost=v->meal_timer=0;
        return;
    }
    spend_food(g);
    if(p->hunger>=18&&p->hp<20){
        int fed=p->hunger==20&&(p->saturation||g->extra.pack.sat10);
        if(++v->meal_timer>=(fed?10:80)){
            v->meal_timer=0;p->hp++;
            exert(g,COST_HEAL);spend_food(g);
        }
    }else if(!p->hunger){
        int floor=g->card.difficulty==HARD_GAME?0:g->card.difficulty==EASY_GAME?10:1;
        if(++v->meal_timer>=80){
            v->meal_timer=0;
            if(p->hp>floor)magic_damage(g,1);
        }
    }else v->meal_timer=0;
}
static void breath_tick(Game *g){
    Player *p=&g->player;
    if(g->underwater==1&&water_jet(g->world,p->at.x>>16,(p->at.y-g->eye_drop)>>16,p->at.z>>16)){
        g->vitals.no_air=0;p->air=300;return;
    }
    if(g->underwater!=1||benefit(g,EF_WATER_BREATHING)){
        g->vitals.no_air=0;
        p->air=bound(p->air+4,0,300);
    }else if(p->air){
        g->vitals.no_air=0;
        if(!(g->ticks%(1+bonus(g->armor[0],EN_RESPIRATION))))p->air--;
    }else if(++g->vitals.no_air>=20){
        g->vitals.no_air=0;magic_damage(g,2);
    }
}
void tick(Game *g,const unsigned char *keys){
    Player *p=&g->player;
    if(!g->world_ready||g->menu==DEAD)return;
    g->ticks++;if(g->swing)g->swing--;
    if(g->left_swing)g->left_swing--;
    if(g->chips)tick_chips(g);
    if(g->damage)g->damage--;
    if(g->action_cd)g->action_cd--;
    if(g->dig_repeat)g->dig_repeat--;
    if(p->recovery)p->recovery--;
    /* mcl_void_damage runs at 2 Hz and bypasses ordinary protection.
     * Leave the first 64 blocks available to recover by flight. */
    if(p->at.y<EYE-UNIT(VOID_DEPTH)&&g->world->land&&g->world->land->natural>=LAND_CLIMATE){
        if(g->creative){
            respawn_player(g);g->player.fly=1;last_message(g,"Returned from the void");return;
        }
        if(!(g->ticks%10)){
            damage_hp(g,4,1);
            if(!p->hp)return;
        }
    }
    if(!g->day_mode)g->clock=(g->clock+1)%24000;
    g->night=g->clock<4500||g->clock>=19500;
    g->light=bound((g->clock<12000?(int)g->clock-3900:20100-(int)g->clock)/90,2,15);
    if(g->region)g->light=g->region==NETHER?10:8;
    if(benefit(g,EF_NIGHT_VISION))g->light=15;
    if(g->menu==PLAY&&g->attack==1&&!g->action_cd&&!g->dig_repeat){
        Aim a=ray(g);
        g->aim=a;
        if(!g->swing)g->swing=6;
        if(interact_mob(g,0))latch_strike(g,9);
        else if(!a.valid)g->dig_time=0;
        else if(g->creative){break_block(g,a);pause_dig(g,5);}
        else{
            int i=address(g->world,a.x,a.y,a.z);
            /* A piston or another world update may exchange the block
             * without moving the crosshair to a different address. */
            if(i!=g->dig_index||a.kind!=g->dig_kind){
                g->dig_index=i;g->dig_kind=a.kind;g->dig_goal=dig_ticks(g,a.kind);g->dig_time=0;
            }
            int finished=++g->dig_time>=g->dig_goal;
            if(finished){break_block(g,a);g->dig_index=-1;g->dig_time=0;pause_dig(g,5);}
            else if(g->swing==3&&g->dig_goal<INT_MAX&&a.kind!=BEDROCK&&
                    block(g->world,a.x,a.y,a.z)==a.kind){
                Shape parts;chip_shape(g->world,a.x,a.y,a.z,a.kind,&parts);
                release_chips(g,a,&parts,0);
            }
        }
    }
    if(g->menu==PLAY&&g->using_item&&!g->meal.left&&!g->action_cd&&!g->telescope&&g->blocking!=GUARD_USE&&
       base_kind(selected(g)->kind)!=ROD&&selected(g)->kind!=END_EYE&&selected(g)->kind!=PEARL&&!g->extra.bow_ticks){
        use_action(g,keys[KEY_LEFTSHIFT]||keys[KEY_RIGHTSHIFT]);
        if(g->menu==PLAY)g->action_cd=6;
    }
    if(net_online())return;
    if(selected(g)->kind==FILLED_MAP||g->extra.pack.offhand.kind==FILLED_MAP)update_chart(g);
    if(g->world->land&&frontier_step(g,1)){
        go_menu(g,BREAK_MENU);
        last_message(g,"World data unavailable. Previous save protected.");return;
    }
    if(g->mode!=RUN_BENCH){gear_tick(g,keys);adventure_tick(g);meal_tick(g);}
    if(!g->creative){
        nutrition_tick(g);
        if(!p->hp)return;
        breath_tick(g);
        if(!p->hp)return;
        if(!p->recovery&&!benefit(g,EF_FIRE_RESISTANCE)&&!g->extra.pack.fire){
            int x=p->at.x>>16,z=p->at.z>>16;
            Fx feet=p->at.y-EYE;
            if(g->underwater==2||magma(block(g->world,x,(feet+4096)>>16,z)))
                take_hit(g,4,ATTACK_FIRE,NULL);
            else if(p->ground&&!p->fly&&!g->crouched&&!g->extra.riding&&
                    block(g->world,x,(feet-1)>>16,z)==MAGMA_BLOCK&&
                    !bonus(g->armor[3],EN_FROST_WALKER))
                take_hit(g,1,ATTACK_FIRE,NULL);
        }
    }
    if(g->mode!=RUN_BENCH){transport(g,keys);flow_tick(g);circuit_tick(g,1);}
    field_weather(g);
    if(!(g->ticks%20))garden_tick(g);
    furnaces(g);creatures(g);
    if(g->portal>0)g->portal--;
    else{
        Kind k=block(g->world,p->at.x>>16,(p->at.y-EYE+HALF)>>16,p->at.z>>16);
        if(k==PORTAL||k==END_PORTAL)g->teleport=1+(g->region?OVERWORLD:k==PORTAL?NETHER:END);
    }
}
