/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* One shared set of milestones follows a survival character between
 * regions. Milestones explain the route but never gate a valid shortcut
 * such as casting obsidian without a diamond pick. */
#include "play.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
const Chapter chapters[]={
    {WOOD,"Getting Wood","Break a log. Open E and turn it into planks."},
    {TABLE,"Crafting Table","Use four planks to craft a table. Place it with K."},
    {COBBLE,"Stone Age","Mine stone with a wood pick. Make a stone pick."},
    {IRON,"Acquire Hardware","Smelt raw iron in a furnace with coal or wood."},
    {DIAMOND,"Diamonds!","Use an iron pick near the bottom of the world."},
    {OBSIDIAN,"Ice and Fire","Cool source lava with water. Use a diamond pick."},
    {FIRESTART,"Light the Portal","Use flint and steel on a 4 by 5 or larger frame."},
    {BRIMSTONE,"Into the Nether","Enter the violet gate. The return gate is behind you."},
    {INGOT_GOLD,"A Fair Trade","Wear gold. Offer piglins an ingot and wait for loot."},
    {BLAZE_ROD,"Into Fire","Follow the bridge to the fortress and defeat blazes."},
    {PEARL,"Ender Pearls","Hunt Endermen or barter with piglins for pearls."},
    {END_EYE,"Eyes of Ender","Craft rods into powder. Mix powder with a pearl."},
    {END_FRAME,"Stronghold","Use an eye to find the portal room underground."},
    {EYE_FRAME,"Portal Complete","Fill all 12 sockets with eyes. Jump into the center."},
    {END_STONE,"The End","Break the healing crystals atop the obsidian towers."},
    {DRAGON_EGG,"Free the End","Defeat the dragon. Watch for dives and dragon breath."},
    {GRASS,"Return Home","Enter the open fountain at the center of the island."},
    {WITHER_HEAD,"Withering Heights","Set three skulls atop a T of four soul blocks."},
    {NETHER_STAR,"A Star Is Born","Defeat the Wither. Arrows bounce off its shell."},
    {BEACON,"Bring Home the Beacon","Build a mineral pyramid. Power its beacon with K."},
    {TRIAL_CAGE,"Trial Chambers","Frontier. Look for copper lights near -59, -32."},
    {TRIAL_KEY,"Trial by Combat","Defeat each wave. Watch the cage for a key."},
    {TRIAL_VAULT+2,"Under Lock and Key","Use the matching key on a vault. Stand nearby."},
    {BAD_OMEN,"Trial Omen","Drink an ominous bottle near a trial spawner."},
    {DARK_KEY,"Ominous Vault","Use an ominous key. Look for a heavy core."},
    {MACE,"Heavy Metal","Set a heavy core above a breeze rod to craft a mace."}
};
_Static_assert(sizeof chapters/sizeof *chapters==CHAPTER_COUNT,"journal length");
void attain(Game *g,unsigned which){
    if(!which||g->creative||g->mode==RUN_BENCH||(g->extra.pack.goals&which))return;
    g->extra.pack.goals|=which;g->auto_save=1;
    g->advance_id=__builtin_ctz(which);g->advance_time=75;
}
static void milestones(Game *g){
    unsigned points=0;
    for(int i=0;i<BAG;i++){
        Kind k=g->bag[i].kind;if(!k)continue;
        if(item[k].flags&LOGS)points|=FIRST_LOG;
        switch(k){
        case TABLE:points|=MAKE_TABLE;break;
        case COBBLE:case PICK_STONE:points|=STONE_AGE;break;
        case IRON:case PICK_IRON:points|=IRON_AGE;break;
        case DIAMOND:case PICK_DIAMOND:points|=SHINE;break;
        case OBSIDIAN:points|=MOLTEN;break;
        case BLAZE_ROD:points|=FIERY;break;
        case PEARL:points|=GOT_PEARL;break;
        case END_EYE:points|=EYES;break;
        case NETHER_STAR:points|=STAR_FOUND;break;
        case MACE:points|=MACE_MADE;break;
        default:break;
        }
    }
    points&=~g->extra.pack.goals;
    while(points){attain(g,points&-points);points&=points-1;}
}
/* The largest component determines the dominant octant. Refining only
 * that octant is enough for a direction indicator in a 400-pixel view. */
int bearing(Fx dx,Fx dz){
    int low=0,high=1024;
    dx=limit(dx,-UNIT(512),UNIT(512));dz=limit(dz,-UNIT(512),UNIT(512));
    for(int i=0;i<9;i++){
        int m=(low+high)>>1;
        if(times(abs(dx),cosq(m))>times(abs(dz),sinq(m)))low=m;else high=m;
    }
    int h=dz<0?2048-low:low;
    return (dx<0?-h:h)&4095;
}
static int count_eyes(Level *w,int x,int y,int z,int *filled){
    *filled=0;
    for(int i=-2;i<=2;i++)for(int j=-2;j<=2;j++)if(ring_coord(i,j)){
        Kind k=block(w,x+i,y,z+j);
        if(k!=END_FRAME&&k!=EYE_FRAME)return 0;
        *filled+=k==EYE_FRAME;
    }
    return 1;
}
/* The last eye commits after all nine tiles. Retain the original block,
 * orientation and one history bit per tile until the socket succeeds.
 * Live mechanisms can alter neighbours, so leave those for the player. */
static int open_ring(Level *w,int cx,int cz,Aim a){
    uint16_t old[9];
    unsigned keep=0;
    int edited=w->edited,n=0;
    for(int i=0;i<9;i++){
        int x=cx-1+i%3,z=cz-1+i/3;
        if(!within(w,x,a.y,z))return 0;
        int p=address(w,x,a.y,z);
        if(p<0)return 0;
        Kind k=w->blocks[p];
        if(inventory_node(k)||mounted(k)||component[k]||k==PUSHER||k==STICKY_HEAD||k==DRAGON_EGG)return -1;
        old[i]=k|(heading(w,p)<<12);
        if(w->changed[p>>3]&(1u<<(p&7)))keep|=1u<<i;
    }
    for(;n<9;n++){
        if((old[n]&KIND_MASK)==END_PORTAL)continue;
        if(!place(w,cx-1+n%3,a.y,cz-1+n/3,END_PORTAL))break;
    }
    if(n==9&&place(w,a.x,a.y,a.z,EYE_FRAME))return 1;
    while(n){
        n--;
        int x=cx-1+n%3,z=cz-1+n/3,p=address(w,x,a.y,z);
        Kind k=old[n]&KIND_MASK;
        if(k==END_PORTAL)continue;
        if(!place(w,x,a.y,z,k)){w->blocks[p]=k;mark_mesh(w,x,a.y,z);}
        /* Removing a heading never shrinks the allocated table. */
        if(old[n]>>12)set_heading(&w->orient,p,old[n]>>12);
        if(!(keep&(1u<<n)))w->changed[p>>3]&=~(1u<<(p&7));
    }
    w->edited=edited;
    return 0;
}
int fill_socket(Game *g,Aim a){
    Level *w=g->world;
    if(!a.valid||g->region!=OVERWORLD||selected(g)->kind!=END_EYE||
       block(w,a.x,a.y,a.z)!=END_FRAME)return 0;
    int cx=0,cz=0,filled=0;
    for(int i=-2;i<=2&&!filled;i++)for(int j=-2;j<=2;j++)if(ring_coord(i,j)){
        int n;
        if(!count_eyes(w,a.x-i,a.y,a.z-j,&n))continue;
        cx=a.x-i;cz=a.z-j;filled=n+1;break;
    }
    if(filled==12){
        int r=open_ring(w,cx,cz,a);
        if(r<0){last_message(g,"Clear valuables and mechanisms from the portal");return 1;}
        if(!r){last_message(g,"Could not open the portal");return 1;}
    }else if(!place(w,a.x,a.y,a.z,EYE_FRAME))return 0;
    if(!g->creative)take(selected(g),1);
    g->auto_save=1;g->swing=6;play_sfx(FX_CLICK);
    if(!filled){last_message(g,"A complete ring needs 12 frames");return 1;}
    attain(g,FOUND_GATE);
    if(filled==12){
        play_sfx(FX_DOOR);attain(g,END_LIT);last_message(g,"End portal opened");
    }else{
        char msg[56];snprintf(msg,sizeof msg,"Eyes of Ender   %d / 12",filled);last_message(g,msg);
    }
    return 1;
}
static int has_strongholds(const Game *g){
    return !g->world->land||generated_structures(g->world->land);
}
int seek_hold(Game *g){
    if(g->region||g->gate_time||selected(g)->kind!=END_EYE)return 0;
    if(!has_strongholds(g)){last_message(g,"No strongholds. Structures are off.");return 1;}
    /* A failed throw must not start guidance or delay the next attempt. */
    int i=0;while(i<MAX_FLYING&&g->flying[i].life)i++;
    if(i==MAX_FLYING)return 0;
    int x,y,z;
    gate_location(g,&x,&y,&z);
    Player *p=&g->player;
    Fx dx=UNIT(x)+HALF-p->at.x,dz=UNIT(z)+HALF-p->at.z;
    g->gate_bearing=bearing(dx,dz);g->gate_time=64;
    int close=abs(dx)<UNIT(10)&&abs(dz)<UNIT(10);
    Vec at={p->at.x+sinq(p->yaw),p->at.y,p->at.z+cosq(p->yaw)};
    Vec vel={sinq(g->gate_bearing)>>2,close?-ONE/10:ONE/12,cosq(g->gate_bearing)>>2};
    int flight=close?14:42;
    if(close){vel.x=dx/flight;vel.z=dz/flight;}
    g->flying[i]=(Flying){at,vel,flight,END_EYE,0,(uint8_t)(!g->creative&&random_u(g)%5!=0),FL_EYE,0};
    if(!g->creative)take(selected(g),1);
    play_sfx(FX_POP);g->swing=6;g->auto_save=1;
    if(close){
        char s[64];snprintf(s,sizeof s,"Stronghold nearby   Y %d",y+vertical_base(g->world));last_message(g,s);
        attain(g,FOUND_GATE);
    }else last_message(g,"Follow the Eye of Ender");
    return 1;
}
static void guide_eye(Game *g,Flying *f){
    f->at.x+=f->vel.x;f->at.z+=f->vel.z;f->at.y+=f->vel.y;
    if(f->at.y>UNIT(g->world->h+5))f->life=1;
    if(!--f->life){
        if(f->value){
            Vec at=f->at;
            if(!within(g->world,at.x>>16,at.y>>16,at.z>>16)||
               solid(block(g->world,at.x>>16,at.y>>16,at.z>>16)))at=g->player.at;
            spawn_drop(g,at,(Stack){END_EYE,1,.wear=0});play_sfx(FX_POP);
        }else if(!g->creative)play_sfx(FX_STONE);
        return;
    }
}
void adventure_tick(Game *g){
    if(g->advance_time)g->advance_time--;
    if(g->world->land||g->trials.omen)trial_tick(g);
    if(g->gate_time){
        int x,y,z;gate_location(g,&x,&y,&z);
        g->gate_bearing=bearing(UNIT(x)+HALF-g->player.at.x,UNIT(z)+HALF-g->player.at.z);
        g->gate_time--;
    }
    if(!g->creative&&!(g->ticks&7)){
        milestones(g);
        if(g->region==OVERWORLD&&has_strongholds(g)){
            int x,y,z;gate_location(g,&x,&y,&z);
            if(abs((g->player.at.x>>16)-x)<8&&abs((g->player.at.y>>16)-y)<7&&
               abs((g->player.at.z>>16)-z)<14)attain(g,FOUND_GATE);
        }
    }
    for(int i=0;i<MAX_FLYING;i++){
        Flying *f=g->flying+i;
        if(f->life&&f->state==FL_EYE)guide_eye(g,f);
    }
}
/* A broken perimeter extinguishes an entire standing portal. A nearby
 * unrelated obsidian edit must leave a complete frame alone. */
void inspect_frame(Level *w,int x,int y,int z){
    static const int8_t d[6][3]={{0,-1,0},{0,1,0},{1,0,0},{-1,0,0},{0,0,1},{0,0,-1}};
    for(int k=0;k<6;k++){
        int a=x+d[k][0],b=y+d[k][1],c=z+d[k][2];
        if(block(w,a,b,c)!=PORTAL)continue;
        int dx=block(w,a-1,b,c)==PORTAL||block(w,a+1,b,c)==PORTAL,dz=!dx;
        if(dx&&z!=c)continue;
        if(dz&&x!=a)continue;
        while(block(w,a,b-1,c)==PORTAL)b--;
        while(block(w,a-dx,b,c-dz)==PORTAL){a-=dx;c-=dz;}
        /* The entire connected rectangle goes out, even across patch
         * boundaries. Stop at the frame, not at the minimum 2 x 3. */
        for(int j=b;block(w,a,j,c)==PORTAL;j++)
            for(int u=a,v=c;block(w,u,j,v)==PORTAL;u+=dx,v+=dz)
                if(!place(w,u,j,v,AIR))break;
    }
}
