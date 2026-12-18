/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "hud.h"
#include "menu_private.h"
#include <stdlib.h>
#include <string.h>
static unsigned char down[KEY_CNT],pressed[KEY_CNT];
static int64_t jump_tap,forward_tap;
static unsigned carry_key;
static unsigned pending_move;
/* A binding has at most two physical owners (left and right modifiers).
 * Preserve only an existing sneak across menus. A key first used while
 * typing or navigating must never start movement when play resumes. */
typedef struct {uint16_t raw[2];uint8_t toggle;} Sneak;
static Sneak suspended;
void controls_reset(void){
    memset(pressed,0,sizeof pressed);memset(down,0,sizeof down);
    suspended=(Sneak){0};jump_tap=forward_tap=0;carry_key=0;pending_move=0;bag_cancel();
}
void menu_controls(const Game *g){
    Sneak keep=suspended;
    if(g->previous==PLAY){
        keep=(Sneak){0};
        if(down[KEY_LEFTSHIFT]){
            keep.toggle=!!(g->layout.flags&LATCH_CROUCH);
            for(unsigned c=1,n=0;c<KEY_CNT&&n<2;c++)
                if(pressed[c]&&physical_binding(&g->layout,c)==KEY_LEFTSHIFT)keep.raw[n++]=c;
        }
    }
    controls_reset();
    /* In flight Shift descends and in a vehicle it dismounts. Neither is
     * a ledge guard. Never replay these actions or cross a world boundary. */
    if(!g->world_ready||g->menu==DEAD||g->menu==HOME_MENU||g->menu==CONNECT||
       g->player.fly||g->extra.riding||g->gliding||g->underwater)return;
    if(g->menu!=PLAY){
        suspended=keep;
        /* Shift+Enter transfers a stack even if Shift was held on entry.
         * A toggled sneak or a remapped letter is not a physical Shift. */
        for(int i=0;i<2;i++){
            unsigned c=keep.raw[i];
            if(c==KEY_LEFTSHIFT||c==KEY_RIGHTSHIFT)down[c]=1;
        }
        return;
    }
    if(keep.toggle!=!!(g->layout.flags&LATCH_CROUCH))return;
    down[KEY_LEFTSHIFT]=keep.toggle;
    for(int i=0;i<2;i++){
        unsigned c=keep.raw[i];
        if(c&&physical_binding(&g->layout,c)==KEY_LEFTSHIFT)
            pressed[c]=down[KEY_LEFTSHIFT]=1;
    }
}
static int twice(int64_t *tap){
    int64_t now=msec();
    if(*tap&&now>=*tap&&now-*tap<=350){*tap=0;return 1;}
    *tap=now;return 0;
}
static int ctrl(void){return down[KEY_LEFTCTRL]||down[KEY_RIGHTCTRL];}
const unsigned char *keys_now(void){return down;}
/* A physical tap can start and finish in one poll. Arrow look consumes
 * time every frame, while walking waits for a 1/128 s simulation step.
 * Synthetic movement routes own their input and never consume real keys. */
unsigned movement_taps(const unsigned char *keys,int stepped){
    if(keys!=down||!pending_move)return 0;
    unsigned taps=pending_move;
    pending_move=stepped?0:taps&(TAP_WALK|TAP_CAUTIOUS);
    return taps;
}
static int shift(void){return down[KEY_LEFTSHIFT]||down[KEY_RIGHTSHIFT];}
static int inventory(Game *g){return (g->menu>=CONTENT&&g->menu<=CONTAINER)||g->menu==BREW||g->menu==TRADE;}
static void leave(Game *g,int title){
    if(keep_world(g))return;
    if(title)show_title(g);
    else g->quit=1;
}
void menu_back(Game *g){
    if(g->searching||g->seed_entry){
        g->searching=g->seed_entry=0;event_dirty();return;
    }
    if(inventory(g)){
        if((g->menu==CONTENT&&net_online())||tidy(g))go_menu(g,PLAY);
    }else switch(g->menu){
        case WORLD_DETAIL:case CREATE_WORLD:case TEMPLATES:go_menu(g,WORLDS);break;
        case SIGN_EDIT:board_close(g,0);break;
        case READING:page_action(g,g->reading.signing?PAGE_CANCEL:PAGE_DONE);break;
        case DEAD:break;
        case PLAY:go_menu(g,BREAK_MENU);break;
        case HOME_MENU:leave(g,0);break;
        case ARCANA:case FORGE:
        case JOURNAL:go_menu(g,g->previous==BREAK_MENU?BREAK_MENU:PLAY);break;
        case BEACON_MENU:case WEAVING:case GALLERY:case BREAK_MENU:case CHAT:go_menu(g,PLAY);break;
        case HELP:go_menu(g,g->previous==PLAY?PLAY:g->world_ready?BREAK_MENU:HOME_MENU);break;
        case KEYSET_MENU:
            profile_save(g);go_menu(g,OPTIONS);break;
        case OPTIONS:
            profile_save(g);go_menu(g,g->world_ready?BREAK_MENU:HOME_MENU);break;
        case CONNECT:net_cancel(g);go_menu(g,HOME_MENU);break;
        default:go_menu(g,HOME_MENU);break;
    }
}
static void lens_step(Game *g,int f){
    f=limit(f,0,LENS_COUNT-1);
    if(g->fov==f)return;
    g->fov=f;
    g->dirty=1;worker.cached=0;event_dirty();
}
static void drag_fov(Game *g){
    int dx=limit(g->mouse_x-46,0,307);
    lens_step(g,(dx*(LENS_COUNT-1)+153)/307);
}
static void select_catalog_item(Game *g,Kind kind,int full){
    equip(g,kind);
    if(full&&g->creative&&!net_online()&&selected(g)->kind==kind)selected(g)->n=stack_limit(kind);
}
static void settings(Game *g,int n,int dir){
    if(n==11){
        g->visuals^=SHOW_SUBTITLES;
        memset(g->subtitles,0,sizeof g->subtitles);
    }else if(n>=6&&n<=10){
        g->visuals^=1u<<(n-6);
        if(!(g->visuals&VIEW_BOB))g->eye_bob=0;
        if(!(g->visuals&SPRINT_LENS))g->zoom_shift=0;
        if(!(g->visuals&SOFT_STEPS))g->step_lift=0;
        worker.cached=0;g->dirty=1;
    }else if(n==5){
        if(g->pointer&&dir>0&&down[BTN_LEFT]){g->lens_drag=1;drag_fov(g);}
        else lens_step(g,(g->fov+dir+LENS_COUNT)%LENS_COUNT);
    }else if(n==0){
        int val=g->range+2*dir;
        g->range=val>MAX_RANGE?22:val<22?MAX_RANGE:val;g->dirty=1;
    }else if(n==1)g->look_speed=(g->look_speed-1+dir+8)%8+1;
    else if(n==2){g->sound=!g->sound;sound_enabled(g->sound);}
    else if(n==3)g->info=!g->info;
    else if(n==4&&g->creative&&!net_online()){
        int t=!g->day_mode?0:g->night?2:1;
        t=(t+dir+3)%3;g->day_mode=!!t;
        if(t)g->clock=t==1?7000:22000;
        g->night=g->clock<4500||g->clock>=19500;g->auto_save=1;
    }
}
void action(Game *g,Widget w,int right,int fast){
    event_dirty();
    int value=w.value;
    if(w.act!=ACT_FIND)g->searching=0;
    if(w.act!=ACT_SEED)g->seed_entry=0;
    if(w.act!=ACT_CELL&&w.act!=ACT_RECIPE)play_sfx(FX_CLICK);
    switch(w.act){
    case ACT_BIND:case ACT_BIND_PAGE:case ACT_BIND_RESET:case ACT_BIND_OPTION:
        key_choice(g,w.act,value,right);break;
    case ACT_CANVAS:install_picture(g,value);break;
    case ACT_BEACON:beacon_action(g,value);break;
    case ACT_WEAVE:loom_action(g,value);break;
    case ACT_SIGN:sign_action(g,value);break;
    case ACT_READER:page_action(g,value);break;
    case ACT_CHAPTER:g->tips=value;break;
    case ACT_CUT:cut_action(g,value,fast);break;
    case ACT_WORK:station_apply(g,value);break;
    case ACT_PART:station_select(g,value,right);break;
    case ACT_OFFER:
        /* Mouse browses at the left and takes the result on the right.
         * Enter on a focused offer remains the single-key quick trade. */
        if(g->pointer&&!w.data&&!fast)g->tab=value-g->first;
        else if(w.data&&value!=g->first+g->tab)break; /* still awaiting a repaint */
        else if(!g->held.kind)market_use(g,value);
        else last_message(g,"Put down the held stack first");
        break;
    case ACT_GO:go_menu(g,value);break;
    case ACT_SET:settings(g,value,right?-1:1);break;
    case ACT_SAVE:if(!save_active(g))last_message(g,"World saved");break;
    case ACT_DIFFICULTY:worlds_edit(g,w.act,right?-1:1);break;
    case ACT_STAR:case ACT_ARCHIVES:case ACT_SHELVE:case ACT_RENAME:case ACT_RECREATE:
    case ACT_START_KIT:case ACT_EDIT_WORLD:case ACT_WORLD_TYPE:case ACT_STRUCTURES:
    case ACT_RECENT:case ACT_MAKE_WORLD:case ACT_NEW_FIELD:case ACT_ROLL:case ACT_WPAGE:
        worlds_edit(g,right&&w.act==ACT_RECENT?ACT_EDIT_WORLD:w.act,value);break;
    case ACT_MAP:if((unsigned)value<MAP_COUNT)g->pending=value+1;break;
    case ACT_MODE:g->preferred=!g->preferred;
        if(g->menu==TEMPLATES)find_saves(g);
        else if(g->menu==CREATE_WORLD)worlds_edit(g,ACT_NEW_FIELD,0);
        break;
    case ACT_SEED:g->seed_entry=1;g->query_len=0;break;
    case ACT_BACK:menu_back(g);break;
    case ACT_QUIT:leave(g,0);break;
    case ACT_LEAVE:leave(g,1);break;
    case ACT_RESPAWN:
        respawn_player(g);controls_reset();break;
    case ACT_RESUME:go_menu(g,PLAY);break;
    case ACT_EQUIP:
        if(g->menu==CONTENT&&g->pointer&&g->creative&&!net_online()){
            if(g->held.kind){
                /* Never replace a named, enchanted or linked stack with a
                 * raw catalogue type. Click the same plain tile for more. */
                if(g->held.kind==value&&!g->held.style&&!g->held.wear&&!rune(g->held)){
                    if(right)take(&g->held,1);
                    else g->held.n=fast?stack_limit(value):limit(g->held.n+1,1,stack_limit(value));
                }else last_message(g,"Place your held item in a slot first");
            }else g->held=(Stack){.kind=value,.n=fast?stack_limit(value):1};
            break;
        }
        if(g->held.kind||g->result.kind||g->grid[0].kind||g->grid[1].kind||
           g->grid[3].kind||g->grid[4].kind){
            if(!fast&&!right&&!tidy(g))break;
        }
        select_catalog_item(g,value,fast);
        if(!fast&&!right)go_menu(g,PLAY);
        else set_slot(g,g->player.slot+1);
        break;
    case ACT_PREV:browse_page(g,-1);break;
    case ACT_NEXT:browse_page(g,1);break;
    case ACT_TAB:
        g->tab=value;g->first=0;
        if(g->menu==CONTENT){g->query_len=g->query[0]=0;if(!g->pointer)g->selected=value;}
        catalog_search(g);widget_count=0;
        break;
    case ACT_ITEMS:
        if(g->menu==CONTENT||g->menu==BACKPACK||g->menu==WORKBENCH){
            if(value==CONTENT){
                if(g->creative&&g->menu==BACKPACK)go_menu(g,CONTENT);
            }else{
                if(g->menu==CONTENT)go_menu(g,BACKPACK);
                if(g->guide!=value)action(g,(Widget){.act=ACT_BOOK},0,0);
            }
        }
        break;
    case ACT_CLEAR:
        if(g->held.kind)g->held=(Stack){0};
        else *selected(g)=(Stack){0};
        g->auto_save=1;break;
    case ACT_HOT:set_slot(g,value);break;
    case ACT_FIND:search_focus(g,right,g->pointer);break;
    case ACT_FILTER:
        g->craftable=book_ready_only(g)?BOOK_SHOW_ALL:BOOK_READY_ONLY;
        g->first=0;catalog_search(g);widget_count=0;break;
    case ACT_RECIPE:
        if(value==GUIDE_BACK){guide_back(g);break;}
        if(value==GUIDE_TABLE){guide_table(g,g->guide_focus);break;}
        if(value<0){guide_cycle(g,-value-1);break;}
        g->guide_focus=value;
        if(w.data>=2){guide_material(g,value,w.data-2);break;}
        if(right){guide_cycle(g,value);break;}
        if(w.data&&guide_table(g,value))break;
        if(recipe_place(g,value,fast,!w.data)){
            catalog_search(g);
            if(w.data&&!g->pointer)for(int i=0;i<widget_count;i++)
                if(widgets[i].act==ACT_CELL&&widgets[i].value==CELL_OUTPUT){g->selected=i;break;}
        }
        break;
    case ACT_CELL:
        if(activate_cell(g,value,w.data,right,fast)&&g->guide)catalog_search(g);
        break;
    case ACT_BOOK:
        g->guide=!g->guide;g->first=0;if(g->guide)catalog_search(g);
        if(!g->pointer)g->selected=g->guide?-2:0;
        widget_count=0;
        break;
    case ACT_CONNECT_FIELD:net_field(value);g->selected=value;break;
    case ACT_JOIN:start_client(g);break;
    }
}
void menu_pick(Game *g,int index,int right,int fast){
    if((unsigned)index<(unsigned)widget_count)action(g,widgets[index],right,fast);
}
static int hovered(int x,int y){
    for(int i=0;i<widget_count;i++)if(contains(widgets[i].r,x,y))return i;
    return -1;
}
/* Enter and minus are the keyboard equivalents of the mouse buttons.
 * If the key stays down, each arrow step can add another destination. */
static int inventory_button(unsigned code){
    if(code==KEY_ENTER||code==KEY_KPENTER||code==KEY_SPACE)return BTN_LEFT;
    if(code==KEY_MINUS||code==KEY_KPMINUS)return BTN_RIGHT;
    if(code==KEY_I)return BTN_MIDDLE;
    return 0;
}
static int inventory_press(Game *g,unsigned code){
    int button=inventory_button(code);
    if(!button||(unsigned)g->selected>=(unsigned)widget_count)return 0;
    g->pointer=0;
    Widget w=widgets[g->selected];
    if(w.act==ACT_CELL){
        if(ctrl()&&button==BTN_LEFT&&w.value!=CELL_OUTPUT){
            if(bag_matching(g,w.value,w.data,shift())&&g->guide)catalog_search(g);
            return 1;
        }
        int result=bag_click(g,w.value,w.data,button,shift());
        if(result){
            if(bag_dragging(g))carry_key=code;
            if(result==2&&g->guide)catalog_search(g);
            return 1;
        }
    }else bag_cancel();
    if(button==BTN_MIDDLE){
        if(w.act==ACT_EQUIP&&g->creative&&!net_online()){
            select_catalog_item(g,w.value,1);play_sfx(FX_CLICK);
        }
    }else menu_pick(g,g->selected,button==BTN_RIGHT,shift());
    return 1;
}
/* One physical mouse report can include both X and Y. Walk its complete
 * segment so a fast diagonal doesn't cut an L through unrelated slots. */
static int last_x,last_y;
static void visit_cells(Game *g){
    int dx=g->mouse_x-last_x,dy=g->mouse_y-last_y;
    int extent=abs(dx)>abs(dy)?abs(dx):abs(dy);
    if(!extent)return;
    int steps=(extent+5)/6;
    for(int p=1;p<=steps;p++){
        int x=last_x+dx*p/steps,y=last_y+dy*p/steps;
        int i=hovered(x,y);
        if(i>=0&&widgets[i].act==ACT_CELL)bag_visit(g,widgets[i].value,widgets[i].data);
    }
    last_x=g->mouse_x;last_y=g->mouse_y;
}
static void mouse(Game *g,unsigned code,int value){
    if(code==REL_WHEEL){
        bag_cancel();
        if(g->menu==PLAY)set_slot(g,g->player.slot+((g->layout.flags&INVERT_SCROLL)?value:-value));
        else if(g->menu==KEYSET_MENU)key_page(g,g->bind_page+(value>0?-1:1));
        else if(g->menu==WORLDS)worlds_page(g,-value);
        else if(g->menu==OPTIONS){
            /* A move and a wheel report often precede the same redraw. */
            int focus=g->pointer?hovered(g->mouse_x,g->mouse_y):g->selected;
            if(focus==0)lens_step(g,g->fov+value);
        }else browse_page(g,-value);
    }else if(code==REL_X||code==REL_Y){
        if(g->menu==PLAY){
            /* Preserve fractional counts, including on a slow USB mouse.
             * The middle setting turns about 0.15 degrees per count. */
            static const uint8_t gain[9]={0,5,13,27,38,53,72,96,128};
            int *rem=g->mouse_frac+(code==REL_Y);
            /* The same fifth-speed fine control as the arrows. Preserve
             * tiny reports and reversals without a smoothing delay. */
            int fine=down[KEY_LEFTALT]||down[KEY_RIGHTALT];
            int sum=*rem+limit(value,-1024,1024)*gain[limit(g->look_speed,1,8)]*(fine?1:5);
            int delta=sum/80;*rem=sum-delta*80;
            if(code==REL_X)g->player.yaw=(g->player.yaw+delta)&4095;
            else{
                int pitch=g->player.pitch+(g->layout.flags&INVERT_AIM?delta:-delta);
                g->player.pitch=limit(pitch,-1024,1024);
                if(g->player.pitch!=pitch)*rem=0;
            }
        }else{
            if(code==REL_X)g->mouse_x=limit(g->mouse_x+value,0,399);
            else g->mouse_y=limit(g->mouse_y+value,0,239);
            if(g->menu==KEYSET_MENU&&g->clear_all){
                int i=hovered(g->mouse_x,g->mouse_y);
                if(i<0||widgets[i].act!=ACT_BIND_RESET)g->clear_all=0;
            }
            g->pointer=1;
            if(g->lens_drag&&g->menu==OPTIONS&&code==REL_X)drag_fov(g);
        }
    }
    event_dirty();
}
static void gameplay(Game *g,unsigned code){
    if(code>=KEY_1&&code<=KEY_9)set_slot(g,code-KEY_1);
    if((code==KEY_W||code==KEY_S||code==KEY_A||code==KEY_D)&&shift())pending_move|=TAP_CAUTIOUS;
    switch(code){
    case KEY_L:if(!net_online())go_menu(g,JOURNAL);break;
    case KEY_P:go_menu(g,BREAK_MENU);break;
    case KEY_F1:g->hud=!g->hud;break;
    case KEY_F3:g->info=!g->info;break;
    case KEY_E:go_menu(g,g->creative?CONTENT:BACKPACK);break;
    case KEY_B:go_menu(g,BACKPACK);break;
    case KEY_W:pending_move|=TAP_W;if(twice(&forward_tap))g->sprint_latch=1;break;
    case KEY_S:pending_move|=TAP_S;break;
    case KEY_A:pending_move|=TAP_A;break;
    case KEY_D:pending_move|=TAP_D;break;
    case KEY_LEFT:case KEY_RIGHT:case KEY_UP:case KEY_DOWN:
        pending_move|=code==KEY_LEFT?TAP_LEFT:code==KEY_RIGHT?TAP_RIGHT:code==KEY_UP?TAP_UP:TAP_DOWN;
        if(down[KEY_LEFTALT]||down[KEY_RIGHTALT])pending_move|=TAP_FINE;
        break;
    case KEY_SPACE:
        if(g->creative&&!g->extra.riding&&twice(&jump_tap)){
            g->player.fly^=1;g->player.vel=g->player.fall=0;
            g->jump_pending=0;
            last_message(g,g->player.fly?"Flight on":"Flight off");
        }else if(!g->extra.riding)g->jump_pending=1;
        break;
    case KEY_F:case KEY_X:hand_swap(g);break;
    case KEY_Q:drop_from(g,selected(g),ctrl());break;
    case KEY_R:if(g->creative)respawn_player(g);break;
    case KEY_J:case BTN_LEFT:start_dig(g);break;
    case KEY_K:case BTN_RIGHT:
        if(!g->action_cd){
            use_action(g,shift());
            if(g->menu==PLAY)g->action_cd=6;
        }
        g->using_item=g->menu==PLAY;
        break;
    case KEY_I:case BTN_MIDDLE:pick(g);break;
    case KEY_T:case KEY_SLASH:if(net_online())chat_open(g,code==KEY_SLASH);break;
    case KEY_H:go_menu(g,HELP);break;
    case KEY_F5:g->perspective=(g->perspective+1)%3;break;
    case KEY_TAB:g->tab=0;break;
    case KEY_PAGEDOWN:if(net_online()&&down[KEY_TAB])g->tab++;break;
    case KEY_PAGEUP:if(net_online()&&down[KEY_TAB]&&g->tab>0)g->tab--;break;
    case KEY_LEFTBRACE:set_slot(g,g->player.slot-1);break;
    case KEY_RIGHTBRACE:set_slot(g,g->player.slot+1);break;
    }
}
static int search_word(const char *text,int len,int pos,int dir){
    if(dir<0){
        while(pos&&text[pos-1]==' ')pos--;
        while(pos&&text[pos-1]!=' ')pos--;
    }else{
        while(pos<len&&text[pos]!=' ')pos++;
        while(pos<len&&text[pos]==' ')pos++;
    }
    return pos;
}
/* Inventory search and anvil labels share the same editing rules.
 * Return one only on a text change, so moving the caret never refilters. */
static int line_edit(char *text,int cap,int *cursor,int *anchor_ptr,unsigned code){
    int len=strlen(text);
    if(ctrl()&&code==KEY_A){*cursor=len;*anchor_ptr=0;return 0;}
    int pos=limit(*cursor,0,len),anchor=limit(*anchor_ptr,0,len);
    int first=pos<anchor?pos:anchor,last=pos>anchor?pos:anchor;
    if(code==KEY_LEFT||code==KEY_RIGHT||code==KEY_HOME||code==KEY_END){
        int step=code==KEY_LEFT?-1:1;
        if(code==KEY_HOME)pos=0;
        else if(code==KEY_END)pos=len;
        else if(first!=last&&!shift())pos=step<0?first:last;
        else if(ctrl())pos=search_word(text,len,pos,step);
        else pos=limit(pos+step,0,len);
        *cursor=pos;if(!shift())*anchor_ptr=pos;
        return 0;
    }
    int ch=0;
    if(code==KEY_BACKSPACE||code==KEY_DELETE){
        if(first==last){
            if(code==KEY_BACKSPACE&&first)first=ctrl()?search_word(text,len,pos,-1):first-1;
            else if(code==KEY_DELETE&&last<len)last=ctrl()?search_word(text,len,pos,1):last+1;
            else return 0;
        }
    }else{
        if(ctrl())return 0;
        ch=key_ascii(code,shift());
        if(ch<32||ch>126||len-last+first>=(int)cap)return 0;
    }
    memmove(text+first+!!ch,text+last,len-last+1);
    if(ch)text[first]=(char)ch;

    *cursor=*anchor_ptr=first+!!ch;
    return 1;
}
static void tag_key(Game *g,unsigned code){
    if(code==KEY_ENTER||code==KEY_KPENTER||code==KEY_DOWN||code==KEY_TAB||code==KEY_ESC){
        g->inscribe=g->pointer=0;
        g->selected=code==KEY_ESC?2:0;
        return;
    }
    int caret=g->tag_caret,anchor=g->tag_anchor;
    line_edit(g->inscription.text,TAG_CHARS,&caret,&anchor,code);
    g->tag_caret=caret;g->tag_anchor=anchor;
}
static void search(Game *g,unsigned code){
    if(code==KEY_UP){
        g->searching=g->pointer=0;
        for(int i=0;i<widget_count;i++)if(widgets[i].act==(g->menu==CONTENT?ACT_TAB:ACT_FILTER)){
            g->selected=i;break;
        }
        return;
    }
    if(code==KEY_ENTER||code==KEY_KPENTER||code==KEY_TAB||code==KEY_DOWN){
        g->searching=0;g->pointer=0;
        if(g->menu==CONTENT)g->selected=g->match_count?7:6;
        else g->selected=-2; /* focus the next painted result, including changes in this input burst */
        return;
    }
    if(ctrl()&&code==KEY_F){g->query_cursor=g->query_len;g->query_anchor=0;return;}
    if(!line_edit(g->query,sizeof g->query-1,&g->query_cursor,&g->query_anchor,code))return;
    g->query_len=strlen(g->query);
    g->first=0;catalog_search(g);widget_count=0;
}
static void seed_key(Game *g,unsigned code){
    int c=key_ascii(code,0);
    if(c>='0'&&c<='9'&&g->query_len<9){
        if(!g->query_len)g->world_seed=0;
        g->world_seed=g->world_seed*10+c-'0';g->query_len++;
    }else if(code==KEY_BACKSPACE){
        g->world_seed/=10;if(g->query_len>1)g->query_len--;
        else g->query_len=1;
    }else if(code==KEY_TAB||code==KEY_ENTER||code==KEY_KPENTER){
        g->seed_entry=0;g->selected=MAP_FRONTIER;g->pointer=0;
    }
    find_saves(g);
}
void game_input(void *ptr,unsigned type,unsigned code,int value){
    Game *g=ptr;
    if(type==EV_SYN&&code==SYN_DROPPED){
        g->lens_drag=0;controls_reset();cancel_meal(g);
        g->extra.bow_ticks=g->use_ticks=g->dig_time=g->telescope=g->blocking=0;
        g->sprint_latch=g->using_item=g->attack=g->jump_pending=0;event_dirty();return;
    }
    if(g->quit||g->pending)return;
    if(type==EV_KEY&&!value&&g->menu!=PLAY){
        for(int i=0;i<2;i++)if(suspended.raw[i]==code)suspended.raw[i]=0;
    }
    if(g->menu==KEYSET_MENU&&g->binding){
        if(type==EV_KEY&&value==1&&code<KEY_CNT)capture_binding(g,code);
        return;
    }
    if(type==EV_SYN&&code==SYN_REPORT&&!carry_key&&bag_dragging(g)){visit_cells(g);return;}
    if(type==EV_REL){
        if(carry_key){carry_key=0;bag_cancel();}
        mouse(g,code,value);return;
    }
    if(type!=EV_KEY||code>=KEY_CNT)return;
    /* Repeats from the shortcut that opened a page must not type into
     * its new text field or immediately navigate its controls. */
    if(value==2&&g->menu!=PLAY&&!down[code])return;
    if(g->menu==PLAY){
        unsigned raw=code;code=physical_binding(&g->layout,code);
        if(code==KEY_RESERVED)return;
        /* Treat both sides of a modifier as a single physical switch, even
         * when it has been reassigned to a non-modifier like Forward. */
        unsigned other=raw==KEY_LEFTSHIFT?KEY_RIGHTSHIFT:raw==KEY_RIGHTSHIFT?KEY_LEFTSHIFT:
            raw==KEY_LEFTCTRL?KEY_RIGHTCTRL:raw==KEY_RIGHTCTRL?KEY_LEFTCTRL:
            raw==KEY_LEFTALT?KEY_RIGHTALT:raw==KEY_RIGHTALT?KEY_LEFTALT:0;
        if(value==2&&!pressed[raw])return;
        pressed[raw]=value!=0;
        if(other&&pressed[other])return;
        int latch=code==KEY_LEFTSHIFT?LATCH_CROUCH:code==KEY_LEFTCTRL?LATCH_RUN:0;
        if(latch&g->layout.flags){
            if(value==1)down[code]=!down[code];
            return;
        }
    }
    down[code]=value!=0;
    if(!value){
        if((code==KEY_LEFTSHIFT||code==KEY_RIGHTSHIFT)&&g->menu!=PLAY&&
           g->focus_stack.style&&crate_base[g->focus_stack.kind])event_dirty();
        if(carry_key&&code==carry_key){
            carry_key=0;
            if(bag_finish(g,inventory_button(code))&&g->guide)catalog_search(g);
            event_dirty();return;
        }
        if(!carry_key&&(code==BTN_LEFT||code==BTN_RIGHT||code==BTN_MIDDLE)&&bag_dragging(g)){
            visit_cells(g);
            if(bag_finish(g,code)&&g->guide)catalog_search(g);
            event_dirty();
        }
        if(code==BTN_LEFT)g->lens_drag=0;
        if(code==KEY_W)g->sprint_latch=0;
        if((code==KEY_J||code==BTN_LEFT)&&!down[KEY_J]&&!down[BTN_LEFT]){g->attack=0;g->dig_time=0;g->dig_index=-1;}
        if((code==KEY_K||code==BTN_RIGHT)&&!down[KEY_K]&&!down[BTN_RIGHT]){if(g->using_item){
            gear_release(g);
        }g->using_item=0;}
        return;
    }
    int arrow=code==KEY_LEFT||code==KEY_RIGHT||code==KEY_UP||code==KEY_DOWN;
    if(value==1&&bag_dragging(g)){
        if(!carry_key||!arrow){
            carry_key=0;bag_cancel();event_dirty();
            if(code==BTN_LEFT||code==BTN_RIGHT||code==BTN_MIDDLE)return;
        }
    }else if(value==1&&code!=BTN_LEFT&&(!inventory(g)||inventory_button(code)!=BTN_LEFT))bag_cancel();
    if(code==KEY_F2){
        if(value==1){if(game_photo(g))last_message(g,"Could not save screenshot");event_dirty();}
        return;
    }
    if(g->menu==FORGE&&g->inscribe&&code<BTN_MISC){
        tag_key(g,code);event_dirty();return;
    }
    if(code==KEY_HOME&&value==1&&!world_text_active(g)&&g->menu!=SIGN_EDIT&&g->menu!=READING&&!(g->searching&&inventory(g))){leave(g,0);return;}
    if(code==KEY_ESC){if(value==1)menu_back(g);return;}
    if(g->menu==PLAY){if(value==1)gameplay(g,code);return;}
    event_dirty();
    /* Several reports can arrive before the next draw. Page changes and
     * new panels invalidate the old controls, including offer and item IDs.
     * Lay out only for a key that needs a target, never per typed letter. */
    if(!widget_count){
        int target=arrow||code==KEY_TAB||inventory_button(code)||code==KEY_E||
                   (g->menu==KEYSET_MENU&&code==KEY_BACKSPACE)||
                   (inventory(g)&&((code>=KEY_1&&code<=KEY_9)||code==KEY_R||code==KEY_Q||code==KEY_F));
        if(g->searching){if(code==KEY_UP)paint_menu(g);}
        else if(target&&!g->seed_entry&&!world_text_active(g)&&g->menu!=SIGN_EDIT&&
                g->menu!=READING&&g->menu!=CONNECT&&g->menu!=CHAT)paint_menu(g);
    }
    if(code==BTN_LEFT||code==BTN_RIGHT||code==BTN_MIDDLE){
        if(!g->pointer||value!=1)return;
        /* Never act on unseen confirmations, trades or world controls. */
        if(!widget_count&&(g->menu==CONTENT||g->guide))paint_menu(g);
        int i=hovered(g->mouse_x,g->mouse_y);
        if(i<0){bag_cancel();return;}
        Widget w=widgets[i];
        if(code==BTN_MIDDLE&&w.act==ACT_EQUIP&&g->creative&&!net_online()){
            select_catalog_item(g,w.value,1);g->searching=0;play_sfx(FX_CLICK);return;
        }
        if(w.act==ACT_CELL){
            int result=bag_click(g,w.value,w.data,code,shift());
            if(result){
                g->searching=0;
                last_x=g->mouse_x;last_y=g->mouse_y;
                if(result==2&&g->guide)catalog_search(g);
                return;
            }
        }else bag_cancel();
        if(code!=BTN_MIDDLE)menu_pick(g,i,code==BTN_RIGHT,shift());
        return;
    }
    if(g->pointer&&!inventory(g)&&!g->searching&&g->menu!=CONNECT&&g->menu!=CHAT&&
       (arrow||code==KEY_ENTER||code==KEY_KPENTER||code==KEY_SPACE||
        code==KEY_MINUS||code==KEY_KPMINUS||code==KEY_TAB||code==KEY_E)){
        /* A mouse report and Enter may arrive in the same input burst.
         * Don't act on the last frame's focus after the pointer moved. */
        g->selected=hovered(g->mouse_x,g->mouse_y);g->pointer=0;
    }
    if((g->menu==WORLDS||g->menu==CREATE_WORLD||g->menu==WORLD_DETAIL)&&worlds_key(g,code,shift()))return;
    if(g->menu==SIGN_EDIT){sign_key(g,code,value);return;}
    if(g->menu==READING){book_key(g,code,value);return;}
    if((g->menu==CONNECT||g->menu==CHAT)&&net_input(g,code,value))return;
    if(g->menu==OPTIONS&&g->selected==0&&(code==KEY_LEFT||code==KEY_RIGHT)){
        g->pointer=0;lens_step(g,g->fov+(code==KEY_RIGHT?1:-1));return;
    }
    if(g->searching){search(g,code);return;}
    if(g->seed_entry){seed_key(g,code);return;}
    /* Search, Back and ingredient links defer focus until the next book
     * layout. A second key in the same input report needs that layout now.
     * Refresh only on a focus-dependent action, never per typed letter. */
    if(g->guide&&!g->pointer){
        int pending=g->selected==-2&&(arrow||code==KEY_TAB||code==KEY_R||inventory_button(code));
        if(code==KEY_R&&(unsigned)g->selected<(unsigned)widget_count){
            Widget w=widgets[g->selected];
            pending=w.act==ACT_RECIPE&&w.data==1&&w.value!=g->guide_focus;
        }
        if(pending)paint_menu(g);
    }
    /* Mouse and keyboard events may arrive together before the next draw. */
    if(inventory(g)&&g->pointer)g->selected=hovered(g->mouse_x,g->mouse_y);
    if(g->menu==KEYSET_MENU&&(arrow||code==KEY_TAB))g->clear_all=0;
    if(arrow){
        widget_select(g,(code==KEY_RIGHT)-(code==KEY_LEFT),(code==KEY_DOWN)-(code==KEY_UP));
        if(carry_key&&(unsigned)g->selected<(unsigned)widget_count){
            Widget w=widgets[g->selected];
            if(w.act==ACT_CELL)bag_visit(g,w.value,w.data);
        }
        return;
    }
    if(code==KEY_PAGEUP||code==KEY_PAGEDOWN){
        int step=code==KEY_PAGEUP?-1:1;
        if(g->menu==KEYSET_MENU)key_page(g,g->bind_page+step);else browse_page(g,step);
        return;
    }
    if(value!=1)return;
    if(inventory(g)&&inventory_press(g,code))return;
    if(g->menu==KEYSET_MENU&&code==KEY_BACKSPACE&&(unsigned)g->selected<(unsigned)widget_count&&widgets[g->selected].act==ACT_BIND){
        menu_pick(g,g->selected,1,0);return;
    }
    if(code==KEY_TAB&&widget_count){
        if(g->menu==TEMPLATES)action(g,(Widget){.act=ACT_MODE},0,0);
        else{g->pointer=0;g->selected=(g->selected+(shift()?-1:1)+widget_count)%widget_count;}
    }else if(code==KEY_ENTER||code==KEY_KPENTER||code==KEY_SPACE||code==KEY_MINUS||code==KEY_KPMINUS){
        menu_pick(g,g->selected,code==KEY_MINUS||code==KEY_KPMINUS,shift());
    }else if(g->menu==HOME_MENU&&code==KEY_N)go_menu(g,CREATE_WORLD);
    else if((g->menu==HOME_MENU||g->menu==BREAK_MENU)&&code==KEY_H)go_menu(g,HELP);
    else if(g->menu==BREAK_MENU&&code==KEY_S&&ctrl()&&!net_online())action(g,(Widget){.act=ACT_SAVE},0,0);
    else if(code==KEY_P&&g->menu==BREAK_MENU)go_menu(g,PLAY);
    else if(code==KEY_H&&g->menu==HELP)menu_back(g);
    else if(g->menu==OPTIONS&&code==KEY_C)go_menu(g,KEYSET_MENU);
    else if(code==KEY_L&&g->menu==JOURNAL)menu_back(g);
    else if(inventory(g)){
        if(code==KEY_E||code==KEY_B)menu_back(g);
        else if(code==KEY_BACKSPACE&&g->guide){g->pointer=0;guide_back(g);}
        else if(code==KEY_R&&g->guide){
            int parts=(unsigned)g->selected<(unsigned)widget_count&&widgets[g->selected].act==ACT_RECIPE&&widgets[g->selected].data>=2;
            for(int i=0;i<widget_count;i++){
                Widget w=widgets[i];
                if(w.act==ACT_RECIPE&&w.value==g->guide_focus&&(parts?w.data==1:w.data>=2)){
                    g->selected=i;g->pointer=0;break;
                }
            }
        }
        else if((code>=KEY_1&&code<=KEY_9)||(code==KEY_F&&!ctrl())||code==KEY_Q){
            int dest=code==KEY_F?-1:code==KEY_Q?(ctrl()?-3:-2):(int)code-KEY_1;
            if((unsigned)g->selected<(unsigned)widget_count){
                Widget w=widgets[g->selected];
                if(w.act==ACT_CELL&&shortcut(g,w.value,w.data,dest)&&g->guide)catalog_search(g);
                if(w.act==ACT_HOT)shortcut(g,CELL_BAG,w.value,dest);
                if(w.act==ACT_EQUIP&&g->creative){
                    if(dest>=0){set_slot(g,dest);select_catalog_item(g,w.value,shift());}
                    else if(!net_online()){
                        Stack item_stack={.kind=w.value,.n=dest== -3?stack_limit(w.value):1};
                        if(dest== -1){g->extra.pack.offhand=item_stack;g->auto_save=1;}
                        else drop_from(g,&item_stack,1);
                    }
                }
            }
        }else if((code==KEY_SLASH||(ctrl()&&code==KEY_F))&&(g->menu==CONTENT||g->menu==BACKPACK||g->menu==WORKBENCH)){
            if(g->menu!=CONTENT)g->guide=1;
            g->first=0;catalog_search(g);search_focus(g,0,0);widget_count=0;
        }else if(code==KEY_G&&(g->menu==BACKPACK||g->menu==WORKBENCH))
            action(g,(Widget){.act=ACT_BOOK},0,0);
    }
}
