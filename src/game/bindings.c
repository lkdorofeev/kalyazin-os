/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Key bindings belong to a profile. Only live gameplay is translated.
 * Menus, chat and text entry keep their regular physical keys. */
#include "hud.h"
#include "menu_private.h"
#include <stdio.h>
#include <string.h>

typedef struct {uint16_t code;const char *name;} Binding;
static const Binding defaults[]={
    {KEY_W,"Forward"},{KEY_A,"Left"},{KEY_S,"Back"},{KEY_D,"Right"},
    {KEY_SPACE,"Jump / ascend"},{KEY_LEFTSHIFT,"Sneak / descend"},{KEY_LEFTCTRL,"Sprint"},
    {KEY_LEFTALT,"Fine aim"},{KEY_LEFT,"Look left"},{KEY_RIGHT,"Look right"},
    {KEY_UP,"Look up"},{KEY_DOWN,"Look down"},
    {KEY_J,"Mine / attack"},{KEY_K,"Use / place"},{KEY_I,"Pick block"},{KEY_Q,"Drop"},
    {KEY_F,"Swap hands"},{KEY_E,"Inventory"},{KEY_B,"Backpack"},
    {KEY_LEFTBRACE,"Previous slot"},{KEY_RIGHTBRACE,"Next slot"},
    {KEY_L,"Advancements"},{KEY_T,"Chat"},{KEY_TAB,"Players"},
    {KEY_1,"Slot 1"},{KEY_2,"Slot 2"},{KEY_3,"Slot 3"},{KEY_4,"Slot 4"},
    {KEY_5,"Slot 5"},{KEY_6,"Slot 6"},{KEY_7,"Slot 7"},{KEY_8,"Slot 8"},
    {KEY_9,"Slot 9"},{KEY_F5,"Change view"},{KEY_R,"Respawn"},{KEY_F1,"HUD"}
};
_Static_assert(sizeof defaults/sizeof *defaults==KEY_ACTIONS,"key action table");
enum { ROW_KEYS=12,PREF_PAGE=3 };
static int canonical(unsigned c){
    if(c==KEY_RIGHTSHIFT)return KEY_LEFTSHIFT;
    if(c==KEY_RIGHTALT)return KEY_LEFTALT;
    if(c==KEY_RIGHTCTRL)return KEY_LEFTCTRL;
    return (int)c;
}
static int keycode(const KeyLayout *k,int i){
    return k->code[i]?k->code[i]:defaults[i].code;
}
static const char *caption(int c,char name[20]){
    switch(c){
    case KEY_LEFTCTRL:return "Ctrl";
    case KEY_LEFTSHIFT:return "Shift";
    case KEY_LEFTALT:return "Alt";
    case KEY_UP:return "Up";
    case KEY_RIGHT:return "Right";
    case KEY_LEFT:return "Left";
    case KEY_DOWN:return "Down";
    case KEY_TAB:return "Tab";
    case KEY_CAPSLOCK:return "Caps Lock";
    case KEY_INSERT:return "Insert";
    case KEY_DELETE:return "Delete";
    case KEY_END:return "End";
    case KEY_SPACE:return "Space";
    case KEY_ENTER:return "Enter";
    case KEY_KPENTER:return "Num Enter";
    case KEY_BACKSPACE:return "Backspace";
    case BTN_SIDE:return "Mouse 4";
    case BTN_EXTRA:return "Mouse 5";
    case KEY_X:case KEY_P:case KEY_H:case KEY_SLASH:return NULL;
    }
    if(c==KEY_F1||(c>=KEY_F4&&c<=KEY_F10)||c==KEY_F11||c==KEY_F12){
        snprintf(name,20,"F%d",c>=KEY_F11?11+c-KEY_F11:c-KEY_F1+1);return name;
    }
    if(c>=KEY_KP7&&c<=KEY_KPDOT){snprintf(name,20,"Num %c","789-456+1230."[c-KEY_KP7]);return name;}
    int ch=key_ascii(c,0);
    if(ch<33||ch>126)return NULL;
    name[0]=(char)(ch>='a'&&ch<='z'?ch-'a'+'A':ch);
    name[1]=0;return name;
}
const char *binding_label(const Game *g,unsigned logical,char label[20]){
    for(int i=0;i<KEY_ACTIONS;i++)if(defaults[i].code==logical){
        const char *name=caption(keycode(&g->layout,i),label);
        if(name)return name;
        break;
    }
    return "?";
}
int valid_layout(const KeyLayout *k){
    if(k->speed>5||k->flags>15||k->reserved)return 0;
    for(int i=0;i<KEY_ACTIONS;i++){
        int c=keycode(k,i);char buf[20];
        if(c>=KEY_CNT||canonical(c)!=c||!caption(c,buf))return 0;
        for(int j=0;j<i;j++)if(keycode(k,j)==c)return 0;
    }
    return 1;
}
unsigned physical_binding(const KeyLayout *k,unsigned physical){
    unsigned c=(unsigned)canonical(physical);
    int replaced=0;
    for(int i=0;i<KEY_ACTIONS;i++){
        if((unsigned)keycode(k,i)==c)return defaults[i].code;
        replaced|=defaults[i].code==c;
    }
    /* A free key must not continue performing its former action. */
    return replaced?KEY_RESERVED:physical;
}
static void assign(KeyLayout *k,int index,int next){
    int was=keycode(k,index);
    for(int i=0;i<KEY_ACTIONS;i++)if(i!=index&&keycode(k,i)==next){
        k->code[i]=defaults[i].code==was?0:was;
        break;
    }
    k->code[index]=defaults[index].code==next?0:next;
}
void key_page(Game *g,int page){
    g->bind_page=(page+4)%4;g->selected=g->bind_page;widget_count=0;
    g->binding=g->clear_all=g->pointer=0;g->message_until=0;event_dirty();
}
int capture_binding(Game *g,unsigned code){
    if(!g->binding)return 0;
    int i=g->binding-1;char name[20];
    if(code==KEY_ESC||code==BTN_RIGHT){g->binding=0;}
    else{
        int c=code==KEY_BACKSPACE?defaults[i].code:canonical(code);
        if(!caption(c,name)){
            last_message(g,"Reserved key. Press another key or Esc.");
            event_dirty();return 1;
        }
        assign(&g->layout,i,c);g->binding=0;
        g->selected=4+i%ROW_KEYS;
    }
    controls_reset();g->pointer=0;g->message_until=0;event_dirty();return 1;
}
void key_choice(Game *g,int operation,int value,int right){
    if(operation!=ACT_BIND_RESET)g->clear_all=0;
    g->message_until=0;
    if(operation==ACT_BIND){
        if((unsigned)value>=KEY_ACTIONS)return;
        if(right)assign(&g->layout,value,defaults[value].code);
        else{g->binding=value+1;g->pointer=0;g->selected=4+value%ROW_KEYS;}
    }else if(operation==ACT_BIND_PAGE)key_page(g,value);
    else if(operation==ACT_BIND_OPTION){
        if(value==4)g->layout.speed=(g->layout.speed+(right?5:1))%6;
        else if(value==5)g->look_speed=(g->look_speed-1+(right?7:1))%8+1;
        else if((unsigned)value<=3)g->layout.flags^=(1u<<value);
    }else if(operation==ACT_BIND_RESET){
        if(g->clear_all){
            memset(&g->layout,0,sizeof g->layout);g->look_speed=3;
            g->clear_all=0;last_message(g,"Default controls restored");
        }else g->clear_all=1;
    }
    event_dirty();
}
static void input_options(Game *g){
    int f=g->layout.flags;
    char rate[36],sense[36];
    static const int percent[]={100,125,150,200,50,75};
    snprintf(rate,sizeof rate,"Arrow speed: %d%%",percent[g->layout.speed]);
    snprintf(sense,sizeof sense,"Mouse sensitivity: %d",g->look_speed);
    const char *items[]={f&INVERT_AIM?"Invert mouse: On":"Invert mouse: Off",
                        f&LATCH_CROUCH?"Sneak: Toggle":"Sneak: Hold",
                        f&LATCH_RUN?"Sprint: Toggle":"Sprint: Hold",
                        f&INVERT_SCROLL?"Wheel: Reversed":"Wheel: Normal",rate,sense};
    for(int i=0;i<6;i++)button(g,17+i%2*186,60+i/2*29,180,23,items[i],ACT_BIND_OPTION,i);
    char hint[80],key[20];
    snprintf(hint,sizeof hint,"Hold %s for fine aim with arrows or mouse.",binding_label(g,KEY_LEFTALT,key));
    hud_mid(200,153,hint,WHITE,1);
    char prev[20],next[20];
    snprintf(hint,sizeof hint,"Change slots with %s, %s or the wheel.",
             binding_label(g,KEY_LEFTBRACE,prev),binding_label(g,KEY_RIGHTBRACE,next));
    hud_mid(200,166,hint,PAPER,1);
}
void keys_panel(Game *g){
    static const char *const tabs[]={"Move","Actions","Hotbar","Input"};
    hud_mid(200,6,"Key binds",WHITE,2);
    for(int j=0;j<4;j++){
        int x=16+j*93;
        button(g,x,26,89,19,tabs[j],ACT_BIND_PAGE,j);
        if(g->bind_page==j)hud_box(x+3,42,83,2,MINT);
    }
    if(g->bind_page==PREF_PAGE)input_options(g);
    else for(int n=0;n<12;n++){
        int i=g->bind_page*ROW_KEYS+n;
        /* Leave these positions in KeyLayout for old profiles. The two
         * Classic actions are exposed only in an active v7 session. */
        if((defaults[i].code==KEY_T||defaults[i].code==KEY_TAB)&&!net_online())continue;
        int x=16+(n%2)*186,y=50+n/2*22;
        char key[20];int code=keycode(&g->layout,i);
        const char *s=caption(code,key);
        int selected=widget(g,x,y,181,20,ACT_BIND,i,0);
        shadow_box(x,y,181,20,selected?29:25);
        if(selected)edge(x,y,181,20,WHITE);
        int waiting=i+1==g->binding;
        int nx=x+109;
        hud_box(nx,y+2,70,16,waiting?RGB(0x6c543a):selected?RGB(0x696a98):RGB(0x4e4e55));
        hud_box(nx,y+2,70,1,RGB(0x84848c));
        hud_text(x+5,y+6,defaults[i].name,selected?GOLDEN:WHITE,1);
        hud_mid(nx+35,y+6,waiting?"Press key":s?s:"?",code==defaults[i].code?WHITE:MINT,1);
    }
    button(g,41,186,156,22,g->clear_all?"Confirm reset":"Reset all",ACT_BIND_RESET,0);
    button(g,203,186,156,22,"Done",ACT_BACK,0);
    if(!g->message_until){
        const char *text=g->binding?"Press a key. Backspace resets. Esc cancels.":
              g->bind_page==PREF_PAGE?"Enter cycles. Minus reverses. PgUp and PgDn switch tabs.":
              "Enter to change. Backspace resets. Used keys swap.";
        hud_mid(200,218,text,WHITE,1);
    }
}
