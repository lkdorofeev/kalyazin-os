/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The advancement screen uses the same focus, text and block palette as
 * the inventory. Trackpad and keyboard users get the same explanations. */
#include "hud.h"
#include "menu_private.h"
#include <stdio.h>
static void tree(Game *g){
    int t=node_tile(SLATE,4)-1;
    int detail=scene->detail&1;
    for(int j=0;j<98;j++)for(int i=0;i<344;i++){
        int x=i+28,y=j+44;
        int col=detail?scene->textures[t][(j&15)*16+(i&15)]:0;
        Pixel c=detail?scene->palette[col]:scene->icons[t&127][(j&14)*4+((i&15)>>1)];
        view[y*400+x]=mix565(c,BLACK,18);
    }
    edge(27,43,346,100,RGB(0x272727));
    _Static_assert(CHAPTER_COUNT>=19&&CHAPTER_COUNT<=27,"three advancement rows");
    for(int row=0;row<3;row++){
        int y=62+row*31,width=(row==2?CHAPTER_COUNT-19:8)*38;
        hud_box(49,y-3,width,6,BLACK);
        hud_box(49,y-1,width,2,WHITE);
        if(row==2)break;
        int x=row==0?353:49;
        hud_box(x-3,y-3,6,36,BLACK);
        hud_box(x-1,y-1,2,36,WHITE);
    }
}
/* Locations use the same absolute blocks as F3, even after streaming.
 * The immutable generator decides which rooms can actually exist. */
static const char *goal_hint(Game *g,int focus,char out[64]){
    const Land *land=g->world->land;
    char key[20];
    switch(1u<<focus){
    case FIRST_LOG:
        snprintf(out,64,"Break a log. Press %s to craft planks.",binding_label(g,KEY_E,key));return out;
    case MAKE_TABLE:
        snprintf(out,64,"Make a table with four planks. Use %s to place it.",binding_label(g,KEY_K,key));return out;
    case BEACON_LIT:
        snprintf(out,64,"Build a mineral pyramid. Use %s on the beacon.",binding_label(g,KEY_K,key));return out;
    case FOUND_GATE:case END_LIT:
        if(land&&!generated_structures(land))return "Structures are off. This world has no stronghold.";
        break;
    case ENTER_TRIAL:{
        if(g->world_id!=MAP_FRONTIER)return "Create a world with structures to find trial chambers.";
        if(land&&!generated_structures(land))return "Structures are off. This world has no trial chambers.";
        if(g->region)return "Look for a copper-lit shaft in the Overworld.";
        int x,z;trial_entry(g,&x,&z);
        /* The closest shaft can be beyond the negative Z border. */
        if(z< -WORLD_EDGE)z+=128;
        snprintf(out,64,"Copper lights at X %d, Z %d. F3 shows X Y Z.",x,z);
        return out;
    }
    }
    return chapters[focus].tip;
}
void journal_view(Game *g){
    unsigned flags=g->extra.pack.goals;
    int first=0,complete=0;
    for(int i=0;i<CHAPTER_COUNT;i++)if(flags&(1u<<i)){complete++;first=i+1;}
    if(first>=CHAPTER_COUNT)first=CHAPTER_COUNT-1;
    int focus=(unsigned)g->tips<CHAPTER_COUNT?g->tips:first;
    bevel(18,14,364,211);
    flat_text(28,26,"Advancements",INK,1);
    char s[64];snprintf(s,sizeof s,"%d / %d",complete,CHAPTER_COUNT);
    flat_text(371-measure(s),26,s,INK,1);
    tree(g);
    for(int i=0;i<CHAPTER_COUNT;i++){
        int x=36+38*((i/9)&1?8-i%9:i%9),y=49+31*(i/9);
        int done=!!(flags&(1u<<i));
        int hot=widget(g,x,y,26,26,ACT_CHAPTER,i,0);
        if(hot)focus=i;
        hud_box(x,y,26,26,BLACK);
        hud_box(x+1,y+1,24,24,done?RGB(0x754013):RGB(0x515151));
        hud_box(x+1,y+1,22,22,done?RGB(0xfff396):WHITE);
        hud_box(x+3,y+3,20,20,done?RGB(0xc18d41):RGB(0x797979));
        hud_stamp(x+5,y+5,chapters[i].icon,1);
        if(hot||(!g->pointer&&focus==i&&g->selected>=CHAPTER_COUNT))
            edge(x-1,y-1,28,28,WHITE);
    }
    hud_box(28,148,344,38,RGB(0x17121b));
    edge(29,149,342,36,RGB(0x462168));
    const Chapter *c=chapters+focus;
    hud_text(37,155,c->name,GOLDEN,1);
    if(flags&(1u<<focus))hud_text(304,155,"Completed",MINT,1);
    hud_text(37,170,goal_hint(g,focus,s),WHITE,1);
    flat_text(29,198,"Select an icon to see its goal",INK,1);
    button(g,280,190,92,22,"Done",ACT_BACK,0);
}
