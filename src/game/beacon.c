/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Mineclonia mcl_beacons, with derived rather than persisted beam blocks.
 * The selected primary/secondary live in the beacon's sparse Store. A
 * preview never owns the payment, so Esc or a broken base loses nothing. */
#include "play.h"
const Kind beacon_base[5]={795,787,698,691,1693};
const Kind beacon_cost[5]={IRON,INGOT_GOLD,EMERALD,DIAMOND,NETHER_INGOT};
const uint8_t beacon_power[6]={EF_SWIFTNESS,EF_COUNT,EF_RESISTANCE,EF_LEAPING,EF_STRENGTH,EF_REGENERATION};
int beacon_mineral(Kind k){
    for(int i=0;i<5;i++)if(k==beacon_cost[i])return i+1;
    return 0;
}
static int pillar(Kind k){
    return k==795||k==787||k==698||k==691||k==1693;
}
int pyramid(const Level *w,int x,int y,int z){
    if(block(w,x,y,z)!=BEACON)return 0;
    int h=0;
    for(int i=1;i<=4;i++){
        for(int a=x-i;a<=x+i;a++)for(int b=z-i;b<=z+i;b++)
            if(!pillar(block(w,a,y-i,b)))goto done;
        h++;
    }
done:
    if(!h)return 0;
    for(int b=y+1;b<w->h;b++){
        Kind k=block(w,x,b,z);
        if(!k||k==BEDROCK||k==BEACON+1||(unsigned)(k-GLASS)<=16)continue;
        if(solid(k)&&!(item[k].flags&(PLANT|CUTOUT|LEAF)))return -h;
    }
    return h;
}
static void enchant_area(Game *g,Store *s,int x,int y,int z,int h){
    if((unsigned)(s->recipe-1)>=5||h<beacon_needs(s->recipe))return;
    int r=(h+1)*10;
    int64_t dx=g->player.at.x-UNIT(x)-HALF,dy=g->player.at.y-EYE-UNIT(y)-HALF;
    int64_t dz=g->player.at.z-UNIT(z)-HALF;
    if(dx*dx+dy*dy+dz*dz>(int64_t)UNIT(r)*UNIT(r))return;
    int rank=1+(h==4&&s->progress==1);
    int id=beacon_power[s->recipe-1];
    if(id==EF_COUNT){
        /* Haste pre-dates the effects array. Keep that save field for it.
         * Low 15 bits are remaining ticks and bit 15 enables level II. */
        if(rank==2||haste_level(g)<2)g->extra.pack.haste=320|((rank-1)<<15);
    }else apply_status(g,NULL,id,rank,320);
    if(h==4&&s->progress==2)apply_status(g,NULL,EF_REGENERATION,1,320);
}
void beacon_tick(Game *g,int i){
    Level *w=g->world;
    Store *s=w->stores+i;
    int x,y,z;
    if(!located(w,s->pos-1,&x,&y,&z))return;
    if(!(g->ticks%20)||!w->light_at[i]){
        int h=pyramid(w,x,y,z);
        w->light_at[i]=h>0?h:0;
    }
    int h=w->light_at[i];
    if(h>0&&!(g->ticks%60))enchant_area(g,s,x,y,z,h);
}
int beacon_open(Game *g){
    Level *w=g->world;
    int slot=store_at(w,g->station-1,1);
    if(slot<0){last_message(g,"No room for a beacon here");return 1;}
    Store *s=w->stores+slot;
    int x,y,z;
    if(!located(w,g->station-1,&x,&y,&z))return 0;
    int h=pyramid(w,x,y,z);
    w->light_at[slot]=h>0?h:0;
    g->beacon=(BeaconSetup){slot,s->recipe<=5?s->recipe:0,s->progress<3?s->progress:0,-1,h};
    if(h<4)g->beacon.second=0;
    if(beacon_mineral(selected(g)->kind))g->beacon.payment=g->player.slot;
    go_menu(g,BEACON_MENU);
    if(g->beacon.first)g->selected=g->beacon.first-1;
    return 1;
}
int beacon_apply(Game *g){
    BeaconSetup *b=&g->beacon;
    Level *w=g->world;
    if(g->menu!=BEACON_MENU||station_at(g)!=BEACON||(unsigned)b->slot>=MAX_STORES)return 0;
    Store *s=w->stores+b->slot;
    int x,y,z;
    if(s->pos!=g->station||!located(w,s->pos-1,&x,&y,&z))return 0;
    int h=b->height=pyramid(w,x,y,z);
    w->light_at[b->slot]=h>0?h:0;
    if((unsigned)(b->first-1)>=5||h<beacon_needs(b->first)||(unsigned)b->second>2||
       (b->second&&h<4))return 0;
    if(!g->creative){
        if((unsigned)b->payment>=BAG||!beacon_mineral(g->bag[b->payment].kind)||
           !g->bag[b->payment].n)return 0;
        take(g->bag+b->payment,1);
    }
    s->recipe=b->first;s->progress=b->second;mark_column(w,s->pos-1);
    enchant_area(g,s,x,y,z,h);
    attain(g,BEACON_LIT);g->auto_save=1;play_sfx(FX_CRAFT);
    go_menu(g,PLAY);return 1;
}
