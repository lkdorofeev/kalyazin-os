/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SMARTBOOK_GAME_HUD
#define SMARTBOOK_GAME_HUD
#include "play.h"
#define WHITE ((Pixel)0xffff)
#define BLACK ((Pixel)0)
#define PAPER RGB(0xd5d5d5)
#define INK RGB(0x303034)
#define GOLDEN RGB(0xffe47d)
#define MINT RGB(0xc6ff98)
enum { ACT_GO=1,ACT_QUIT,ACT_PLAY,ACT_SAVE,ACT_SET,ACT_MAP,ACT_SEED,ACT_MODE,ACT_LEAVE,
       ACT_HELP,ACT_RESUME,ACT_RESPAWN,ACT_EQUIP,ACT_PREV,ACT_NEXT,ACT_TAB,ACT_FIND,ACT_ITEMS,
       ACT_RECIPE,ACT_BOOK,ACT_CELL,ACT_CONNECT_FIELD,ACT_JOIN,ACT_CLOSE,ACT_HOT,ACT_CLEAR,ACT_FILTER,ACT_BACK,ACT_OFFER,ACT_CHAPTER,ACT_WORK,ACT_PART,ACT_READER,ACT_SIGN,ACT_CANVAS,ACT_WEAVE,ACT_BEACON,ACT_RECENT,ACT_NEW_FIELD,ACT_MAKE_WORLD,ACT_ROLL,ACT_WPAGE,ACT_DIFFICULTY,ACT_START_KIT,ACT_EDIT_WORLD,ACT_ARCHIVES,ACT_STAR,ACT_SHELVE,ACT_RENAME,ACT_RECREATE,ACT_BIND,ACT_BIND_OPTION,ACT_BIND_PAGE,ACT_BIND_RESET };
typedef struct {Rect r;int act,value,data;} Widget;
enum { ACT_WORLD_TYPE=ACT_BIND_RESET+1,ACT_STRUCTURES,ACT_CUT };
/* Keep an explicit Craftable choice separate from the opening filter.
 * A new search can show plans when nothing is craftable yet. */
enum { BOOK_SHOW_ALL,BOOK_DEFAULT,BOOK_PLANS,BOOK_READY_ONLY };
enum { GUIDE_BACK=-RECIPES-1,GUIDE_TABLE=-RECIPES-2 };
static inline int book_ready_only(const Game *g){
    return g->craftable==BOOK_DEFAULT||g->craftable==BOOK_READY_ONLY;
}
int guide_table(Game *g,int index);
enum { MAX_WIDGETS=160 };
extern Widget widgets[MAX_WIDGETS];
extern int widget_count;
void menu_controls(const Game *g);
int widget(Game *g,int x,int y,int w,int h,int act,int value,int data);
void widget_select(Game *g,int dx,int dy);
void button(Game *g,int x,int y,int w,int h,const char *s,int act,int value);
void flat_text(int x,int y,const char *s,Pixel color,int zoom);
void text_center(int x,int y,const char *s,Pixel color);
void sprite(int x,int y,int w,int h,const Pixel *art);
void shadow_box(int x,int y,int w,int h,int shade);
void edge(int x,int y,int w,int h,Pixel shade);
void bevel(int x,int y,int w,int h);
void panel_slot(int x,int y,int size,int hot);
void panel_tab(int x,int y,int w,int h,int selected,int focus);
void panel_noise(int x,int y,int w,int h,Pixel base,unsigned contrast);
void hud_item(Game *g,int x,int y,Stack s);
void chart_preview(const Chart *map,int x,int y,int zoom);
void inventory_portrait(Game *g,int x,int y);
void beacon_view(Game *g);
void beacon_action(Game *g,int action);
void power_icon(int x,int y,int id);
void loom_view(Game *g);
void loom_action(Game *g,int value);
void hud_invalidate(int x,int y,int w,int h);
int subtitle_side(const Game *g,const Subtitle *line);
void hud_bar(Game *g,int y);
void hud_title(void);
void game_cursor(Game *g);
void catalog_view(Game *g);
void storage_view(Game *g);
void show_effects(Game *g,int inventory);
void market_view(Game *g);
void workshop_view(Game *g);
void journal_view(Game *g);
enum { PAGE_DONE,PAGE_PREV,PAGE_NEXT,PAGE_SIGN,PAGE_SEAL,PAGE_CANCEL,PAGE_EDIT,PAGE_TAKE };
void gallery_view(Game *g);
void sign_view(Game *g);
void sign_key(Game *g,unsigned code,int value);
void sign_action(Game *g,int op);
void reading_view(Game *g);
void book_key(Game *g,unsigned code,int value);
void page_action(Game *g,int action);
#define HELP_PAGES 4
int help_check(void);
int game_photo(Game *g);
int render_play(Game *g);
void chat_open(Game *g,int slash);
void chat_menu(Game *g);
void action(Game *g,Widget w,int right,int fast);
void menu_prepare(Game *g);
void menu_world_frame(void);
int start_loaded(Game *g,int map,int mode);
void show_title(Game *g);
void draw_inventory_hint(Game *g,int k);
void tool_tip(Game *g,const char *text);
void event_dirty(void);
int input_dirty(void);
void sound_enabled(int enabled);
int sound_muted(void);
int audio_check(void);
void draw_connect(Game *g);
void net_field(int field);
void net_cancel(Game *g);
int net_allowed(Kind k);
int net_test_link(Game *g,int port);
void find_saves(Game *g);
void worlds_init(Game *g);
void worlds_menu(Game *g);
void worlds_edit(Game *g,int op,int value);
int worlds_key(Game *g,unsigned code,int shift);
void worlds_page(Game *g,int dir);
const char *worlds_title(const Game *g);
int named_world_test(Game *g);
void browse_page(Game *g,int move);
void menu_back(Game *g);
void menu_pick(Game *g,int index,int right,int fast);
void keys_panel(Game *g);
void key_choice(Game *g,int operation,int value,int right);
void key_page(Game *g,int page);
int capture_binding(Game *g,unsigned code);
unsigned physical_binding(const KeyLayout *layout,unsigned code);
int valid_layout(const KeyLayout *layout);
int key_layout_test(Game *g);
int held_use_test(Game *g);
int feedback_test(Game *g);
int contact_preview(Game *g,const char *dir);
int feedback_preview(Game *g,const char *dir);
int check_arrow_routes(Game *g,int focus_check);
void profile_save(Game *g);
void profile_read(Game *g);
int preview_game(const char *path);
#endif
