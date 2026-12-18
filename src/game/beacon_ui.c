/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The keyboard and trackpad operate the same inventory and effect slots. */
#include "hud.h"
#include <stdio.h>

static const char *const power_labels[]={"Speed","Haste","Resistance","Jump Boost","Strength","Regeneration"};
static int usable(const Game *g){
    const BeaconSetup *b=&g->beacon;
    return b->first&&beacon_needs(b->first)<=b->height&&(!b->second||b->height==4)&&
           (g->creative||((unsigned)b->payment<BAG&&beacon_mineral(g->bag[b->payment].kind)));
}
void beacon_action(Game *g,int id){
    BeaconSetup *b=&g->beacon;
    if(id==9){if(usable(g))beacon_apply(g);return;}
    if(id>=1&&id<=5&&beacon_needs(id)<=b->height){
        b->first=id;
    }else if((id==6||id==7)&&b->height==4&&b->first){
        b->second=b->second==id-5?0:id-5;
    }else if((unsigned)(id-100)<BAG&&beacon_mineral(g->bag[id-100].kind)){
        b->payment=b->payment==id-100?-1:id-100;
    }
    event_dirty();
}
static int power_button(Game *g,int x,int y,int id,int power,int enabled,int on){
    int hot=widget(g,x,y,21,21,ACT_BEACON,id,0);
    hud_box(x,y,21,21,BLACK);
    hud_box(x+1,y+1,19,19,on?RGB(0x27341c):RGB(0x373739));
    hud_box(x+1,y+1,18,18,on?RGB(0xc9f989):RGB(0xdfdfdf));
    hud_box(x+2,y+2,17,17,on?RGB(0x568638):hot?RGB(0x8294d1):RGB(0x84848a));
    power_icon(x+4,y+4,power);
    if(!enabled)shadow_box(x+1,y+1,19,19,19);
    if(hot)edge(x,y,21,21,WHITE);
    return hot;
}
void beacon_view(Game *g){
    BeaconSetup *b=&g->beacon;
    bevel(70,6,260,228);
    text_center(200,13,"Beacon",INK);
    flat_text(84,27,"Primary Power",INK,1);
    flat_text(215,27,"Secondary Power",INK,1);
    int hot=0;
    for(int i=0;i<5;i++){
        int tier=beacon_needs(i+1),y=38+23*(tier-1);
        if(!(i&1)){
            char n[2]={(char)('0'+tier),0};flat_text(88,y+7,n,INK,1);
        }
        if(power_button(g,114+24*(i&1)+(i==4?12:0),y,i+1,beacon_power[i],
                        b->height>=tier,b->first==i+1))hot=i+1;
    }
    flat_text(211,56,"4",INK,1);
    int first=limit(b->first,1,5)-1;
    if(power_button(g,232,49,6,beacon_power[first],b->height==4&&b->first,b->second==1))hot=6;
    if(power_button(g,257,49,7,EF_REGENERATION,b->height==4&&b->first,b->second==2))hot=7;
    flat_text(238,72,"II",INK,1);
    for(int i=0;i<5;i++)hud_stamp(210+i*16,88,beacon_cost[i],1);
    int h=b->height;char name[64];
    if(h<0)snprintf(name,sizeof name,"Beam blocked  /  Clear the sky above");
    else if(!h)snprintf(name,sizeof name,"Build a 3 x 3 mineral base");
    else if(hot){
        int id=hot==6?first:hot==7?5:hot-1;
        const char *locked=h<(hot>=6?4:beacon_needs(hot))?"   (locked)":"";
        snprintf(name,sizeof name,"%s%s%s",power_labels[id],hot==6?" II":"",locked);
    }else snprintf(name,sizeof name,"Tier %d   /   %d blocks",h,(h+1)*10);
    hud_box(80,108,240,15,RGB(0x3a3a3a));text_center(200,112,name,WHITE);
    const char *help=!b->first?"Choose a power":g->creative?"Creative":
        b->payment<0?"Select a mineral":item[g->bag[b->payment].kind].title;
    flat_text(81,131,help,INK,1);
    button(g,246,126,72,18,"Confirm",ACT_BEACON,9);
    if(!usable(g))shadow_box(247,127,70,16,15);
    button(g,307,10,17,14,"x",ACT_BACK,0);
    for(int j=0;j<BAG;j++){
        int i=(j+9)%BAG,x=119+(j%9)*18,y=148+(j/9)*18+(j>=27?4:0);
        int over=widget(g,x,y,18,18,ACT_BEACON,100+i,0);
        Stack stack=g->bag[i];
        hud_box(x,y,18,18,WHITE);hud_box(x,y,17,17,RGB(0x363636));
        hud_box(x+1,y+1,16,16,over?RGB(0xc9d5ec):RGB(0x89898a));
        hud_item(g,x+1,y+1,stack);
        if(i==b->payment||over)edge(x,y,18,18,over?WHITE:GOLDEN);
        if(over){g->picked=stack.kind;g->focus_stack=stack;}
    }
    if(g->picked)draw_inventory_hint(g,g->picked);
}
