/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MINECLONIA_H
#define MINECLONIA_H
#include "material.h"
#include "interactions.h"
#include "roster.h"
#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#include "engine.h"
/* The longest compatible set fits nine bytes, one code per spell and
 * rank. Style holds a trim, potion variant, or charged ammunition. */
typedef struct {Kind kind;uint16_t n,wear;uint8_t style,ench[MAX_CHARMS];} Stack;
_Static_assert(sizeof(Stack)==16,"two item stacks per cache line");
#include "expansion.h"
enum { CW=16, SHIFT=4, EYE=106168, BODY=117965,
       RADIUS=19005, HOT_COUNT=9, BAG=36, MAX_MOBS=40,MAX_PEERS=255,
       MAX_STORES=96, MAX_GROW=128, MAX_RANGE=46, MAX_DROPS=64,
       REGIONS=3, OVERWORLD=0, NETHER=1, END=2 };
extern Shared *scene;
static inline Fx ratio(Fx a,Fx b){return b?(Fx)(((int64_t)a*ONE)/b):0;}
static inline int floorfx(Fx f){return f>>16;}
typedef struct Chunk {
    Face *faces;
    /* Parent chunks record an LRU timestamp. The individual 8^3
     * patches use that word for 32 pairs of neighbouring block rows. */
    union { uint32_t last, refresh; };
    struct Chunk *patches;
    uint16_t n,cap,special;
    uint8_t state;
    union {
        struct {uint8_t dirty,patched,identical;}; /* 16-cube parent */
        struct {uint8_t change[2],changes;}; /* 8-cube child */
    };
    uint32_t cut_planes;
} Chunk;
static inline int used(Stack s){return s.wear;}
static inline int rune(Stack s){return s.ench[0];}
static inline int magic(Stack s){return charms[rune(s)].id;}
static inline int rank_of(Stack s){return charms[rune(s)].level;}
static inline int bonus(Stack s,int school){
    if(!s.ench[0])return 0;
    for(int j=0;j<MAX_CHARMS&&s.ench[j];j++)
        if(charms[s.ench[j]].id==school)return charms[s.ench[j]].level;
    return 0;
}
static inline int same_item(Stack a,Stack b){
    if(a.kind!=b.kind||a.wear!=b.wear||a.style!=b.style)return 0;
    if(!a.ench[0]&&!b.ench[0])return 1;
    return !__builtin_memcmp(a.ench,b.ench,MAX_CHARMS);
}
static inline Kind base_kind(Kind k){return item[k].base;}
/* The old last word was padding. Old saves always have recipe<ITEMS,
 * so the flag is clear even if those two bytes weren't initialized. */
enum { MAX_FURNACE_CREDIT=64000 };
typedef struct {
    int pos;
    Stack cells[27];
    uint16_t heat,progress;
    union {
        uint16_t recipe_word;
        struct {uint16_t recipe:15,has_xp:1;};
    };
    uint16_t xp_twentieths;
} Store;
_Static_assert(ITEMS<32768 && sizeof(Store)==444 && offsetof(Store,cells)==4 &&
    offsetof(Store,heat)==436 && offsetof(Store,progress)==438 &&
    offsetof(Store,recipe_word)==440 && offsetof(Store,xp_twentieths)==442,
    "preserve the 444-byte MCL4, MCL5 and column store layout");
typedef struct {int pos;uint32_t due;} Growth;
enum { FLOWER_POT=1225, POTTED=36, BRICK_ITEM=676, SHERD=2181, DECORATED_POT=2198, SHERDS=23 };
extern const Kind potted[POTTED+1];
static inline int planter(Kind k){return (unsigned)(k-FLOWER_POT)<=POTTED;}
static inline int ceramic(Kind k){return planter(k)||k==DECORATED_POT;}
/* This item never wears. Store four 5-bit sherd numbers inside its own
 * 16-byte stack. A plain brick is zero and consequently needs no tags. */
static inline unsigned pottery(Stack s){return s.wear|((unsigned)s.style<<16);}
static inline Kind clay_piece(unsigned id){
    if(!id||id>SHERDS)return BRICK_ITEM;
    return SHERD+id-1+(SHERD+id-1>=DECORATED_POT);
}
static inline int valid_pottery(unsigned code){
    for(int i=0;i<4;i++,code>>=5)if((code&31)>SHERDS)return 0;
    return !code;
}
enum { STONECUTTER=3206 };
int pot_tile(unsigned id);
int plant_tile(Kind k);
/* The catalog always indexes plain 12-bit node kinds. Pitch and yaw use
 * four spare bits on disk, a 4-byte sparse entry in resident RAM. */
enum { JO_DOOR=1,JO_BED,JO_HATCH,JO_GATE,JO_SLAB,JO_STAIR,FLIPPED=4,HINGE_RIGHT=8 };
enum { JO_WOOD=1,JO_BRICK,JO_WALL,JO_GLASS,JO_BAR };
extern const uint8_t connects[ITEMS];
typedef struct {Box box[16];unsigned turn;int n;} Shape;
extern const uint16_t shape_id[ITEMS];
enum {
    PAINTING=1924,PICTURES=27,FRAME_ITEM=1343,GLOW_FRAME=1344,GLOW_INK=1496,
    HANG_SIGN=2371,HANG_FIXED=2372,HANG_SIDE=2394,POST_SIGN=2407,WALL_SIGN=2419,
    SIGN_TYPES=12,SIGN_COUNT=512,SIGN_LINES=4,SIGN_CHARS=15,WHITE_DYE=1054
};
static inline int is_sign(Kind k){return (unsigned)(k-HANG_SIGN)<60;}
static inline int in_frame(Kind k){return (unsigned)(k-FRAME_ITEM)<2;}
enum {
    BANNER=101,HANGING_FLAG=117,PATTERN_CARD=118,STANDING_FLAG=128,LOOM=1401,
    SILK_LAYERS=12,MOTIFS=42,BASIC_MOTIFS=32,SILK_LIMIT=255
};
static inline int banner(Kind k){return (unsigned)(k-BANNER)<16;}
static inline int flag_node(Kind k){return k==HANGING_FLAG||k==STANDING_FLAG;}
static inline int pattern_item(Kind k){return (unsigned)(k-PATTERN_CARD)<10;}
static inline int mounted(Kind k){return is_sign(k)||in_frame(k)||k==PAINTING||flag_node(k);}
typedef struct {Pixel rgb;Kind shield;uint8_t index;} DyeColor;
typedef struct {const char *name;Kind card,source;uint16_t shape;uint8_t alpha[40*20];} Motif;
typedef struct {uint16_t layer[SILK_LAYERS];} Silk;
typedef struct {Silk *v;unsigned n,cap;} Designs;
typedef struct {int banner,dye,card,motif,page,keep;Silk pending;} Weave;
extern const DyeColor cloth_colors[16];
extern const Motif motifs[MOTIFS];
static inline Kind chest_base(Kind k){
    return (unsigned)(k-CHEST)<4?CHEST:(unsigned)(k-TRAPPED)<8?TRAPPED:0;
}
static inline int chest_half(Kind k){
    if(k==CHEST+1||k==TRAPPED+1||k==TRAPPED+3)return 1;
    if(k==CHEST+2||k==TRAPPED+6||k==TRAPPED+4)return 2;
    return 0;
}
static inline int coffer(Kind k){return chest_base(k)||(unsigned)(k-ENDER_STORE)<2;}
/* The catalog carries collision boxes for bamboo, but the flower,
 * ground scatter and vine meshes have separate selection boxes. Keep
 * the original node IDs and serialized orientation bits untouched. */
enum { CANE_BIG=91, CANE_SMALL=96, WALL_VINE=862, LITTER_FIRST=1277,
       PETALS_FIRST=1288, SUN_STEM=1296, SUN_HEAD=1297,
       PALE_HANG=1927, PALE_TIP=1928, PALE_CARPET=1930 };
static inline int cane(Kind k){return (unsigned)(k-CANE_BIG)<3||(unsigned)(k-CANE_SMALL)<3;}
static inline int litter(Kind k){return (unsigned)(k-LITTER_FIRST)<4||(unsigned)(k-PETALS_FIRST)<4;}
static inline int sunflower(Kind k){return (unsigned)(k-SUN_STEM)<2;}
static inline int shaped(Kind k){
    return k==WATERLILY||shape_id[k]||connects[k]||mounted(k)||coffer(k)||ceramic(k)||
           cane(k)||k==WALL_VINE||k==PALE_CARPET||litter(k)||sunflower(k);
}
typedef struct {Kind part[5];uint8_t type,locked;} Family;
extern const Family parts_table[];
extern const Kind armor_sets[7][4];
static inline const Family *shape_of(Kind k){return &parts_table[shape_id[k]>>3];}
static inline unsigned variant(Kind k){return shape_id[k]&7;}
typedef struct {uint32_t *v;unsigned n,cap;} Orient;
enum { KIND_MASK=4095 };
_Static_assert(ITEMS<=4096&&MAX_WORLD<=256,"packed turn and block IDs");
/* Cards are allocated only when the player first fills a map. Map labels
 * and lodestone bindings travel in the stack's existing style byte. */
enum { PAGE_WIDTH=128, MAX_CHARTS=8, MAX_STONES=32 };
typedef struct {int32_t x,z;int16_t y;uint8_t realm,active;} Waypoint;
/* Banner coordinates stay relative to the center of the original sheet,
 * in whole blocks. They do not drift through zooms or window shifts.
 * A zero dye byte ends the list. An unmarked survey retains its exact
 * previous wire format, marked surveys add eight bytes per annotation. */
enum { CHART_PINS=32 };
typedef struct {int16_t x,z;uint16_t y;uint8_t dye,pad;} MapPin;
typedef struct {
    Waypoint corner;
    Pixel ink[PAGE_WIDTH][PAGE_WIDTH];
    MapPin pins[CHART_PINS];
} Chart;
enum { CHART_BASE=offsetof(Chart,pins) };
static inline size_t chart_bytes(const Chart *p){
    unsigned n=0;
    while(n<CHART_PINS&&p->pins[n].dye)n++;
    return CHART_BASE+n*sizeof(MapPin);
}
/* Charts use the two horizontal coordinates of the original 128 by 128
 * survey. Its unused elevation field was always zero. Preserve that origin
 * at every zoom so a map near the world edge never moves outside save bounds. */
enum { CHART_LOCK=8, CHART_VILLAGE=16, CHART_MAX_SCALE=4 };
static inline int chart_village(const Chart *p){return !!(p->corner.y&CHART_VILLAGE);}
static inline unsigned chart_scale(const Chart *p){return (unsigned)p->corner.y&7;}
static inline int chart_locked(const Chart *p){return !!(p->corner.y&CHART_LOCK);}
static inline int chart_position(const Chart *p,int pos,int origin){
    return 64+((pos-origin-64)>>chart_scale(p));
}
/* Preserve a surveyed swatch even when only part of a square is known.
 * Select the most frequent visible color. Unknown paper never contributes. */
static inline Pixel chart_patch(const Chart *p,int x,int y){
    const Pixel *a=&p->ink[y*2][x*2],*b=a+PAGE_WIDTH;
    if(a[0]&&(a[0]==a[1]||a[0]==b[0]||a[0]==b[1]))return a[0];
    if(a[1]&&(a[1]==b[0]||a[1]==b[1]))return a[1];
    if(b[0]&&b[0]==b[1])return b[0];
    return b[1]?b[1]:b[0]?b[0]:a[1]?a[1]:a[0];
}
enum { LIBRARY_SIZE=63, MAX_PAGES_TEXT=12800, BOOK_TITLE=64 };
/* The style byte holds a shared edition number and two generation bits.
 * Keep copies immutable. Backing text is allocated only for written pages. */
typedef struct {uint16_t len;uint8_t signed_text,pad;char title[65],author[19];char text[];} Volume;
_Static_assert(sizeof(Volume)==88,"book header");
static inline unsigned book_bytes(unsigned n){return sizeof(Volume)+((n+4)&~3u);}
typedef struct {int volume,stand,cursor,page,signing,readonly,copy;char title[BOOK_TITLE+1];} Reader;
static inline int lectern(Kind k){return (unsigned)(k-LECTERN)<2;}
static inline int bookcase(Kind k){return (unsigned)(k-CARVED_SHELF)<64;}
static inline int manuscript(Kind k){return k==QUILL||k==WRITTEN;}
static inline int readable(Kind k){return k==BOOK||k==BOOK_MAGIC||manuscript(k);}
typedef struct {char line[SIGN_LINES][SIGN_CHARS+1];uint8_t tint,glow;} Lettering;
typedef struct {Lettering side[2];uint8_t wax,pad[3];} Plaque;
_Static_assert(sizeof(Plaque)==136,"two sides of four 15-character lines");
typedef struct {const char *title;uint8_t width,height;uint16_t first;uint8_t density;} Picture;
typedef struct {int x,y,z,turn;uint32_t space;} Wall;
extern const Picture collection[PICTURES];
extern const uint8_t canvas_tiles[][256];
typedef struct {Lettering draft;int slot,side,row,caret;} SignEdit;
enum { SEALED_LIMIT=255, END_STORAGE=MAX_STORES+MAX_RIDES, TAG_NAMES=255, TAG_CHARS=31 };
typedef struct {char text[TAG_CHARS+1];} TagName;
_Static_assert(sizeof(TagName)==32,"portable name tag record");
typedef struct {
    Chart *card[MAX_CHARTS];Waypoint link[MAX_STONES];
    Store ender,*sealed[SEALED_LIMIT];
    Waypoint anchor;
    Volume *volumes[LIBRARY_SIZE];
    TagName *names;
    unsigned name_count;
    Designs fabric;
    Plaque *signs[SIGN_COUNT];
} TravelItems;
extern const Kind crate_base[ITEMS];
static inline int ender_store(Kind k){return (unsigned)(k-ENDER_STORE)<2;}
/* Both lit and cold forms have the same output, inventory and fuel rules. */
static inline Kind hearth(Kind k){
    if((unsigned)(k-FURNACE)<2)return FURNACE;
    if((unsigned)(k-BLAST)<2)return BLAST;
    if((unsigned)(k-SMOKER)<2)return SMOKER;
    return 0;
}
Kind prepare_item(Kind furnace,Kind input);
void free_travel_items(TravelItems *c);
static inline int stack_limit(Kind k){return k==FILLED_MAP||crate_base[k]?1:item[k].stack;}
_Static_assert(CHART_BASE==32780&&sizeof(MapPin)==8,"chart file layout");
/* Trade ledgers live with their region. Pay only for people visited.
 * Owners below MAX_MOBS are active, the rest index Land.asleep. */
enum { OFFER_SLOTS=86 };
typedef struct {
    uint32_t seed,stamp;
    uint16_t owner,xp,sun;
    uint8_t job,stocks,reputation,cured,dirty,pad;
    uint8_t used[OFFER_SLOTS];int8_t demand[OFFER_SLOTS];
} Merchant;
_Static_assert(sizeof(Merchant)==192,"merchant save layout");
typedef struct {
    Kind *blocks;
    Chunk *chunks;
    uint8_t *changed;
    int w,h,l,layer,count,nx,ny,nz,chunks_n;
    int edited,region;uint32_t stamp,seed,base_crc,allocated;
    uint32_t pending[128],age; /* one queued bit for each of at most 4096 sub-chunks */
    unsigned pending_count,cursor;
    uint8_t light_at[MAX_STORES];
    Store stores[MAX_STORES]; Growth growth[MAX_GROW];
    Land *land;
    Merchant *market;unsigned markets,market_cap;
    Device devices[MAX_DEVICES]; Wiring wiring;
    Flow flows[FLOW_LIMIT];
    unsigned flow_start,flow_count,flow_retry,flow_cursor;
    int simulator;
    int trapped[2]; /* transient positions plus one, only while viewing */
    TravelItems personal;
    Orient orient;
    /* Camera-local effects only. Physics uses the live source blocks. */
    struct {
        uint32_t stamp;
        int16_t x,y,z;
        uint8_t valid,n;
        struct {uint8_t x,z;int16_t low,high,drift;} jets[12];
    } bubbles;
    struct {uint32_t stamp;uint8_t valid,n,index[MAX_STORES];} displays;
} Level;
/* Q16 blocks/second. A save can capture any phase of a fall or boost. */
enum { PLAYER_MIN_VY=-UNIT(78), PLAYER_MAX_VY=UNIT(48) };
typedef struct {
    Vec at;Fx vel;int yaw,pitch,ground,fly,slot;
    int hp,hunger,saturation,xp,air,recovery;
    Fx distance,fall;
} Player;
enum { RUN_PLAY=0,RUN_BENCH,RUN_TEST,RUN_PREVIEW };
enum { KEY_ACTIONS=36, INVERT_AIM=1, LATCH_CROUCH=2, LATCH_RUN=4, INVERT_SCROLL=8 };
typedef struct {
    uint16_t code[KEY_ACTIONS]; /* zero inherits the built-in assignment */
    uint8_t flags,speed;
    uint16_t reserved;
} KeyLayout;
_Static_assert(sizeof(KeyLayout)==76,"stable profile extension");
enum { PLAY, HOME_MENU, CONTENT, BACKPACK, WORKBENCH, OVEN, CONTAINER, HELP, CONNECT, CHAT, DEAD, OPTIONS, WORLDS, BREAK_MENU, TRADE, ARCANA, FORGE, BREW, JOURNAL, READING, SIGN_EDIT, GALLERY, WEAVING, BEACON_MENU, TEMPLATES, CREATE_WORLD, WORLD_DETAIL, KEYSET_MENU };
enum { MAP_OAK,MAP_VILLAGE,MAP_BIRCH,MAP_SAVANNA,MAP_PINE,MAP_FLAT,MAP_WINTER,MAP_SEEDED,MAP_FRONTIER,MAP_DEPOT,MAP_COUNT };
enum { PIG=1,COW,SHEEP,HEN,ZOMBIE,SKELETON,FRIEND,VILLAGER,GOLEM,CREEPER,ENDERMAN,PIGLIN,BLAZE,SPIDER };
typedef struct {
    Vec at;
    Fx vx,vy,vz;
    uint16_t yaw,phase;
    uint8_t hp,type,state,timer;
} Mob;
_Static_assert(sizeof(Mob)==32,"Keep one actor per cache line");
typedef struct {Vec at;int yaw,pitch,active;char name[20];} Peer;
typedef struct {Vec at;Stack stack;int age;} Drop;
/* Optional item-state records live outside the frozen v4 save header.
 * Only one returning item is allowed at a time. It belongs to its realm. */
typedef struct {
    uint16_t absorption,expires,hunger,nausea;
    /* Two previously zero bytes in the optional vitals record. */
    uint8_t meal_timer,no_air;
    uint16_t shield,jet,jet_yaw;
    Fx impulse,vertical;
} Vitals;
_Static_assert(sizeof(Vitals)==24,"portable vitals layout");
/* Rare animal state is cold. Never enlarge a 32-byte Mob or its v4 save. */
enum { PET=1, STAY=2, PERSIST=4, LEASHED=8 };
/* Only the new species interpret bits in their old wool-color byte.
 * A white winter coat is inherited, even after moving to a warm home. */
enum { FIELD_COAT=1, FOX_TRUST=2, BEE_NECTAR=1 };
/* Loaded-column hints. Both locations are checked before each use.
 * Nectar, age and the sting timer travel with the ordinary actor. */
typedef struct {
    int home,flower;
    uint16_t seek;
    uint8_t door,stuck;
} BeeTrip;
typedef struct {
    Kind barding;
    uint16_t cooldown,growing;
    uint8_t flags,fleece;
} Animal;

/* Transient feedback only. A fallen body cannot collide, be hit or
 * yield loot twice. Neither effect extends a saved Mob or Animal. */
enum { MAX_FALLEN=6, FALL_TIME=20 };
typedef struct {Mob body;Animal coat;uint8_t age,role;} Fallen;
typedef struct {
    uint8_t kind,wait,damage,flash;
    uint16_t heading;
    uint8_t strength,step;
    Vec before;
    int16_t turn; /* visual offset only, never saved with the mob */
    uint8_t defend,rest; /* recent threat and companion cooldown, in ticks */
} Impact;
_Static_assert(sizeof(Impact)==24,"keep temporary contact state compact");
/* Local, short-lived texture fragments. They never occupy a drop slot,
 * enter a save, or consume the world's random stream. */
enum { MAX_CHIPS=40 };
typedef struct {
    Vec at,step;
    uint16_t tile;
    uint8_t uv,size,life,angle;
    int8_t spin;
    uint8_t gravity;
} Chip;
_Static_assert(sizeof(Chip)==32,"one cache line per moving fragment");
_Static_assert(sizeof(Animal)==8,"portable pet record");
/* Fixed point in active RAM, signed block addresses on disk. The latter
 * never overflow Q16.16 when the terrain ring moves past 32768 blocks. */
typedef struct {Waypoint grave;uint16_t boost,delay;} Trail;
_Static_assert(sizeof(Trail)==16,"portable trail state");
enum { BEACON=131, NOTE_BLOCK=1703, TONES=6 };
typedef struct {
    int pos;
    uint32_t born;
    uint8_t pitch,instrument,region,trigger;
} Tone;
extern const uint32_t note_offsets[45],note_crc,note_rate[25];
extern const uint16_t note_pixels[10],note_colors[25];
enum { JUKEBOX=1347, FIRST_DISC=1348, SONGS=8 };
typedef struct {
    const char *title,*artist;
    uint32_t frames,crc;
    uint8_t track,signal,creeper;
} Song;
extern const Song records[SONGS];
static inline const Song *song(Kind k){
    unsigned i=k-FIRST_DISC;
    return i<SONGS?records+i:NULL;
}
typedef struct {int slot,first,second,payment,height;} BeaconSetup;
/* A trial lives in absolute Frontier coordinates. Spent vaults become
 * ordinary block deltas. Only live fights and cooldowns need records. */
enum { TRIAL_LIMIT=96, OMINOUS_CAGE=3377, TRIAL_CAGE=3379,
    DARK_KEY=3383,DARK_VAULT=3384,TRIAL_KEY=3387,TRIAL_VAULT=3388,
    BAD_OMEN=2076,HEAVY_CORE=3238 };
static inline int is_vault(Kind k){return (unsigned)(k-TRIAL_VAULT)<3||(unsigned)(k-DARK_VAULT)<3;}
static inline int is_trial(Kind k){return (unsigned)(k-OMINOUS_CAGE)<4;}
typedef struct {
    int32_t x,z;
    uint16_t cooldown;
    uint8_t cage,ominous,won,next,pulse,pad;
} Trial;
int trial_height(const Trial *t);
_Static_assert(sizeof(Trial)==16,"trial state");
typedef struct {
    int32_t x,z;
    uint8_t y,n,delay,dark;
    Stack drops[5];
} Ejection;
typedef struct {
    Trial record[TRIAL_LIMIT];
    Ejection vault;
    uint8_t owner[MAX_MOBS];
    uint16_t omen;
    uint8_t bad,count;
} Trials;
_Static_assert(sizeof(Trials)==1672,"trials section");
enum { STANDARD, PEACEFUL, EASY_GAME, HARD_GAME, LEVELS_GAME };
enum { SHOW_SKY=1, VIEW_BOB=2, SPRINT_LENS=4, WEATHER_FX=8, SOFT_STEPS=16, MOTION_DEFAULT=31,
       SHOW_SUBTITLES=32, VALID_VISUALS=MOTION_DEFAULT|SHOW_SUBTITLES };
/* Event positions stay in local Q16.16. Keep the originating column
 * separately so a rolling map can rebase while the sound fades. */
typedef struct {
    uint32_t born;
    Fx x,z;
    int32_t ox,oz;
    uint8_t id,source;
} Subtitle;
enum { SUB_STEPS=1, SUB_LAND, SUB_HURT, SUB_PICKUP, SUB_EAT, SUB_DRINK,
       SUB_DIG, SUB_PLACE, SUB_STRUCK, SUB_ALERT, SUB_OPEN, SUB_CLOSE,
       SUB_PISTON, SUB_NOTE, SUB_COUNT, SUB_LINES=3, SUB_TICKS=50 };
enum { CARD_STAR=1, CARD_ARCHIVE=2, CARD_START=4, CARD_PHOTO=8, CARD_EDGE=24 };
typedef struct {
    uint32_t magic,id,map,seed,creative,flags,difficulty,ticks;
    int32_t x,y,z;
    uint32_t region;
    char title[24];
    uint16_t photo[CARD_EDGE*CARD_EDGE];
    uint32_t checksum;
} WorldCard;
/* A held action is transient. Saving mid-bite must leave the original
 * stack intact without making its effect or empty container persistent. */
typedef struct {Stack start;uint8_t slot,ticks,left,drink,off;} Meal;
enum { DIVE_PATH=112 };
typedef struct {
    int32_t x,z;
    int16_t y;
    uint16_t ttl;
    uint8_t owner,left,linger;
    int8_t steps[DIVE_PATH][3];
} DiveRoute;
typedef struct Game {
    Level *world;
    Player player;
    Stack bag[BAG],armor[4],grid[9],held;
    Stack result;
    Mob mobs[MAX_MOBS];
    Drop drops[MAX_DROPS];
    Peer peers[MAX_PEERS];int peer_slots;Vec spawn[REGIONS],return_at[REGIONS];
    int mouse_x,mouse_y,pointer,tab,selected,recipe,guide,first,active_store,other_store;
    int menu,previous,world_id,creative,hud,info,fps10,slot,range,mode,light,night,underwater;
    int frame,quit,dirty,gamepad,auto_save,save_ok,region,rest,world_ready;
    unsigned resume_land; /* populated only while opening a saved streamed world */
    int attack,using_item,swing,damage,walk,hit,held_id,respawn,portal,teleport;
    int left_swing;
    Stack left_pose; /* Transient animation only. Never an inventory slot. */
    int dig_index,dig_time,dig_goal,food_tick,travel_cost,shake,look_speed,sound;
    int perspective,view_active,avatar_stride,sprint_latch,avatar_yaw,avatar_pitch;
    Vec avatar_eye;
    int action_cd,run,query_len,page_cursor,searching,craftable,day_mode;
    int picked,preferred,map_mask,chosen,return_menu,setting,errors,benchmark,seed_entry;
    int pending,preferred_map,guide_focus,last_page,tips;
    int ghost_recipe,query_cursor,query_anchor;
    WorldCard card;
    int card_dirty;
    uint32_t world_seed;
    char slot_prefix[12]; /* generated once, independent of the user-entered world name */
    int fov;
    unsigned visuals;
    KeyLayout layout;
    int bind_page,binding,clear_all;
    Fx turn_frac[2],subtick;
    Meal meal;
    int crouched,lens_drag;
    Fx eye_bob,step_lift,zoom_shift,hand_weight;
    uint32_t seed,clock,ticks,rng,revision;
    int64_t ai_ns; int ai_ticks,drawn,actor_spans;
    int64_t message_until;
    char message[100],query[36],profile[PATH_MAX],player_name[20];
    int matches[PALETTE_SIZE],match_count;
    Stats stats; Aim aim;
    Progress extra;
    Store cargo[MAX_RIDES];
    Citizen villagers[MAX_CITIZENS];
    Flying flying[MAX_FLYING];
    int vendor,station,spell_slot,second,third,show_health,residents;
    Kind cut_from,cut_into;
    Stack focus_stack;
    int turntable,audible,volume;
    Tone tones[TONES];unsigned note_count;
    /* Runtime motion is never replayed from an old save on startup. */
    Fx motion_x,motion_z,eye_drop,eye_dx,eye_dy,eye_dz;
    int microtime,jump_delay,mouse_frac[2];
    int recovery_span;
    Impact impacts[MAX_MOBS];
    Fallen fallen[MAX_FALLEN];
    int attack_wait,casting,blocking,telescope,gliding,hook,hook_cd,brush_count,brush_pos;
    int charge_slot,use_ticks,advance_time,advance_id,gate_bearing,gate_time,shield_hit;
    int32_t camera_shake;
    Vec cast_at,cast_back;
    Fx cast_time,cast_age;
    /* The inventory owns the reward immediately. Only the visual flight
     * from the water to the collecting player is transient. */
    Vec reel_at;
    uint16_t reel_kind;
    uint8_t reel_left;
    int8_t chase[MAX_MOBS],fuse[MAX_MOBS];
    uint16_t temper[MAX_MOBS];
    Condition condition[MAX_MOBS];
    unsigned logic_dirty,logic_time,logic_index;
    int64_t next_market;
    Vitals vitals;
    Stack thrown;
    Animal animal[MAX_MOBS];
    uint8_t named[MAX_MOBS];
    /* Transient slot indices. Rebuilt locally after load or streaming. */
    uint8_t shoal[MAX_MOBS],shoal_rank[MAX_MOBS],dolphin;
    DiveRoute dive;
    TagName inscription;
    uint8_t inscribe,tag_caret,tag_anchor;
    BeeTrip trip[MAX_MOBS];
    int totem,flash,frozen_at;
    Trail trail;
    Trials trials;
    unsigned map_line;
    Reader reading;
    SignEdit writing;
    Wall gallery;
    Weave loom;
    BeaconSetup beacon;
    uint8_t previous_hp,jump_pending,dig_repeat,tap_guard;
    Kind dig_kind;
    unsigned chips;
    Chip chip[MAX_CHIPS];
    Subtitle subtitles[SUB_LINES];
} Game;
static inline Vec visual_position(const Game *g){
    Vec p=g->player.at;
    p.x+=g->eye_dx;p.y+=g->eye_dy;p.z+=g->eye_dz;
    return p;
}
static inline Vec eye_at(const Game *g){
    Vec p=visual_position(g);
    p.y-=g->eye_drop;
    if(!g->view_active)p.y+=g->eye_bob-g->step_lift;
    return p;
}
#define view (scene->surface)
/* Vertical FOV. Even focal lengths let the DSP projector keep its
 * extra six bits of precision. Index 0 matches the original lens. */
enum { LENS_COUNT=12, NORMAL_LENS=3 };
static inline int lens_pixels(const Game *g){
    static const uint8_t f[LENS_COUNT]={214,208,188,172,156,144,130,120,110,100,92,84};
    int base=f[(unsigned)g->fov<LENS_COUNT?g->fov:0];
    int change=g->visuals&SPRINT_LENS?((g->zoom_shift+65536)>>17)*2:0;
    return base-change<84?84:base-change;
}
static inline int lens_degrees(const Game *g){
    return g->fov?55+g->fov*5:59;
}
extern const char *const map_names[MAP_COUNT];
extern const char *const map_files[MAP_COUNT];
static inline int within(const Level *w,int x,int y,int z){
    return (unsigned)x<(unsigned)w->w&&(unsigned)y<(unsigned)w->h&&(unsigned)z<(unsigned)w->l;
}
/* Frontier columns stay packed in SDRAM. Shifting the camera window
 * changes a 100-byte index, never the block or mesh data. */
static inline int column(const Level *w,int x,int z){
    return w->land->slot[z*LAND_WIDTH+x]-1;
}
/* The slot stride is shared by the renderer, chunk builder and save
 * code. Local Y is absolute Y minus WORLD_FLOOR in tall worlds. */
static inline int vertical_base(const Level *w){return w->h==LAND_TALL?WORLD_FLOOR:0;}
static inline int column_size(const Level *w){return w->h<<8;}
static inline int column_owner(const Level *w,unsigned i){
    /* 96 and 384 are the old and new overworld formats. Fixed
     * reciprocals keep both paths free of ARM software divides. */
    if(w->h==LAND_TALL)return (i>>2)/COLUMN_SIZE;
    if(w->h==LAND_HEIGHT)return i/COLUMN_SIZE;
    return w->h==256?i>>16:i>>15;
}
static inline int mesh_owner(const Level *w,unsigned i){return column_owner(w,i<<12);}
static inline int address(const Level *w,int x,int y,int z){
    if(!w->land)return (y*w->l+z)*w->w+x;
    int i=column(w,x>>4,z>>4);
    return i<0?-1:i*column_size(w)+256*y+(z&15)*16+(x&15);
}
static inline Kind block(const Level *w,int x,int y,int z){int i=within(w,x,y,z)?address(w,x,y,z):-1;return i<0?0:w->blocks[i];}
static inline int index3(const Level *w,int x,int y,int z){return w->land?column(w,x,z)*w->ny+y:(y*w->nz+z)*w->nx+x;}
static inline void coords(const Level *w,int i,int *x,int *y,int *z){
    if(!w->land){*x=i%w->w;*z=i/w->w%w->l;*y=i/w->layer;return;}
    int owner=column_owner(w,i);
    const LandCell *c=w->land->cell+owner;
    *x=16*c->cx-w->land->ox+(i&15);
    *z=16*c->cz-w->land->oz+((i>>4)&15);
    *y=(i>>8)-owner*w->h;
}
static inline int located(const Level *w,int i,int *x,int *y,int *z){
    if((unsigned)i>=(unsigned)w->count)return 0;
    coords(w,i,x,y,z);
    return within(w,*x,*y,*z)&&address(w,*x,*y,*z)==i;
}
static inline void mark_column(Level *w,int pos){
    if(w->land&&(unsigned)pos<(unsigned)w->count)w->land->cell[column_owner(w,pos)].dirty=1;
}
static inline int solid(Kind k){return item[k].flags&SOLID;}
enum { RIVER_FLOW=3536,RIVER=3537 };
static inline int river(Kind k){return k==RIVER||k==RIVER_FLOW;}
static inline int source_water(Kind k){return k==WATER||k==RIVER;}
/* Return the direction of an unbroken column at a source. The two
 * world layouts have different vertical strides. Never step across the
 * bottom edge, a streaming boundary, flowing water or a submerged plant. */
static inline int water_jet(const Level *w,int x,int y,int z){
    if(y<1||!within(w,x,y,z))return 0;
    int at=address(w,x,y,z);
    if(at<0||!source_water(w->blocks[at]))return 0;
    int stride=w->land?256:w->w*w->l;
    do {at-=stride;y--;}while(y&&source_water(w->blocks[at]));
    Kind base=w->blocks[at];
    return (base==SOUL_SAND)-(base==MAGMA_BLOCK);
}
static inline int water(Kind k){return k==WATER||k==FLOW_WATER||river(k);}
/* Wet plants are harvestable nodes. Keep them targetable, and count
 * their occupied water for swimming and breath only. The IDs are the
 * contiguous mcl_ocean substrate variants in the supplied catalog. */
enum { SEA_GRASS=1913, SEA_GRASS_BED=1914 };
static inline int kelp_stem(Kind k){return (unsigned)(k-KELP-1)<15;}
static inline int grass_bed(Kind k){return (unsigned)(k-SEA_GRASS_BED)<7;}
static inline int wet_plant(Kind k){
    return ((unsigned)(k-1710)<45||(unsigned)(k-1914)<10)&&(item[k].flags&PLANT);
}
static inline int pad_support(Kind k){return source_water(k)||k==ICE||(unsigned)(k-FROST)<4;}
static inline int magma(Kind k){return k==LAVA||k==FLOW_LAVA||k==HOT_LAVA||k==HOT_FLOW;}
static inline int liquid(Kind k){return item[k].flags&LIQUID;}
static inline int opaque(Kind k){return (item[k].flags&(SOLID|CUTOUT))==SOLID&&!item[k].count&&!connects[k]&&!lectern(k)&&!coffer(k)&&!ceramic(k);}
static inline Stack *selected(Game *g){return g->bag+g->player.slot;}
static inline uint32_t dice(uint32_t x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);}
static inline uint32_t random_u(Game *g){uint32_t x=g->rng;x^=x<<13;x^=x>>17;x^=x<<5;return g->rng=x;}
int node_tile(Kind k,int face);
enum { CAST_SHAFT=3560,REEL_TIME=10 };
static inline int loose_hook_texel(int u,int v){
    return v>=2&&u>=10&&(u+v>16||u==14);
}
int icon_tile(Kind k);
int turn_tile(int tile,int rotation);
int reflect_tile(int tile);
int trace_tile(int links,int power);
int rail_edges(const Level *w,int x,int y,int z);
int machine_face(Level *w,int x,int y,int z);
Box rotate_box(Box b,int face);
int prepare_heading(Orient *a);
int set_heading(Orient *a,int pos,unsigned code);
void forget_range(Orient *a,int first,int n);
unsigned heading(const Level *w,int pos);
int legal_shape(unsigned record);
Kind packed_node(const Level *w,int pos);
int aim_shape(Level *w,int x,int y,int z,unsigned turn);
Box shaped_box(Kind k,int i,unsigned turn);
void form_at(const Level *w,int x,int y,int z,Kind k,Shape *o);
Aim precise_aim(const Game *g,Aim a);
void find_displays(Level *w);
Kind sign_item(Kind k);
int sign_wood(Kind k);
Plaque *sign_text(Level *w,const Store *s);
void release_sign(Level *w,int p);
void mounted_form(Kind k,unsigned turn,Shape *out);
int frame_signal(Level *w,int p);
int store_at(Level *w,int index,int make);
void furnace_collect(Game *g,Store *c);
void retire_drop(Game *g,Drop *d);
Aim display_aim(const Game *g,Aim a);
void clear_overlays(void);
int kit_badge(Kind k,Pixel *tile,Pixel trim);
void kit_tiles(void);
Pixel kit_glow(Pixel c,int x,int y,unsigned tick);
const Pixel *kit_slot(int n);
int walk_door(Kind k);
int bed_foot(Kind k);
uint32_t crc32_add(uint32_t previous,const void *data,size_t n);
uint32_t crc32_data(const void *ptr,size_t n);
void setup(Game *g,Level *w);
int storm(const Game *g);
enum { SKY_DRY, SKY_RAIN, SKY_SNOW };
int local_weather(const Game *g);
int atomic_file(const char *path,const void *ptr,size_t n);
enum { PLAINS, DESERT, TAIGA, MOUNTAINS };
int biome_at(uint32_t seed,int x,int z);
void landmarks(Game *g);
int ring_coord(int x,int z);
void gate_location(Game *g,int *x,int *y,int *z);
int vault_library(int x,int y,int z);
void stock_library(Store *s);
void vault_column(Kind *p,int cx,int cz);
extern const uint8_t spire[SPIRES][3];
unsigned settlement(unsigned seed,int x,int z,int *dx,int *dz);
int natural_height(unsigned seed,int x,int z);
void natural_origin(unsigned seed,int *ox,int *oz);
uint16_t relief_color(unsigned seed,int x,int z);
int habitat(unsigned seed,int x,int z);
const char *landscape(unsigned seed,int x,int z);
void natural_column(Kind *p,unsigned seed,int cx,int cz);
int wild_column(Kind *p,Orient *orient,int first,unsigned seed,int cx,int cz);
int open_column(Kind *p,Orient *orient,int first,unsigned seed,int cx,int cz);
int wild_supply(Store *st,unsigned seed,int x,int y,int z);
int seed_dimension(Level *w,int region,unsigned seed);
void terrain_column(Kind *out,uint32_t seed,int cx,int cz);
#include "climates.h"
int frontier_start(Game *g,uint32_t seed);
int frontier_dimension(Game *g,int region,uint32_t seed,int version,int cities);
int spire_column(Level *w,int slot);
int spire_posts(const Level *w,Vec at,int *positions,int room);
/* Immutable, untouched displays occupy no store in RAM or on disk.
 * Once used, the normal saved store owns the frame, even if empty. */
static inline int ship_rack(const Level *w,int p){
    return w->region==END&&w->land&&w->land->cities&&(unsigned)p<(unsigned)w->count&&
        w->land->ship_frame[p>>16]==1+(p&65535)&&w->blocks[p]==FRAME_ITEM&&
        !(w->changed[p>>3]&(1<<(p&7)));
}
int spire_origin(unsigned seed,int u,int v,int *x,int *y,int *z,int *r,int *dock);
int frontier_center(Game *g,int x,int z);
int frontier_step(Game *g,int ahead);
int frontier_store(Game *g);
int frontier_return(Game *g);
void frontier_home(Game *g);
int frontier_test(Game *g);
enum { SW_LEVER=1,SW_BUTTON,SW_PLATE,SW_RAIL,SW_BLOCK,SW_SUN,SW_TORCH,SW_DUST,SW_RELAY,SW_COMP,
       SW_WATCH,SW_LAMP,SW_BOOST,SW_ACT,SW_PISTON,SW_HOPPER,SW_NOZZLE,SW_NOTE,SW_TARGET,SW_HINGE,SW_BULB };
extern const uint8_t component[ITEMS];
extern const int8_t axis6[6][3];
static inline int on_rail(Kind k){
    return k==RAIL||(unsigned)(k-SENSOR_RAIL)<2||(unsigned)(k-BOOST_RAIL)<2||(unsigned)(k-ACT_RAIL)<2;
}
/* Selection volumes can be much smaller than the world cells walked by
 * the ARM ray. Keep them separate from collision and terrain meshing. */
enum { FIELD_FERN=1274, SHORT_DRY_GRASS=1295 };
static inline int low_frond(Kind k){return k==FIELD_FERN||k==TALL_GRASS||k==SHORT_DRY_GRASS;}
static inline int precise_cell(Kind k){
    return shaped(k)||k==SNOW_DUST||low_frond(k)||on_rail(k)||component[k]==SW_DUST;
}
static inline int is_cart(Kind k){return k==CART||k==CART_CHEST||k==CART_HOPPER||k==CART_FUEL||k==CART_TNT;}
static inline int is_boat(Kind k){return k>=BOAT_ACACIA&&k<=BOAT_LAST;}
static inline int cargo_slots(Kind k){return k==CART_HOPPER?5:k==CART_CHEST||(is_boat(k)&&(k&1))?27:0;}
static inline int ride_here(const Game *g,const Ride *r){
    return r->kind&&r->origin_x==g->extra.ox&&r->origin_z==g->extra.oz;
}
static inline int machine_slots(Kind k){return (unsigned)(k-HOPPER)<4?5:(unsigned)(k-DISPENSER)<6?9:0;}
static inline int store_slots(Kind k){return (k==DECORATED_POT||k==JUKEBOX)?1:k==ARMOR_STAND?4:machine_slots(k)?machine_slots(k):hearth(k)?3:(unsigned)(k-BREWER)<8?5:27;}
static inline Store *active_container(Game *g){
    int n=g->active_store;
    if((unsigned)n<MAX_STORES){
        Store *c=g->world->stores+n;
        return (unsigned)(c->pos-1)<(unsigned)g->world->count?c:NULL;
    }
    if(n==END_STORAGE)return &g->world->personal.ender;
    if((unsigned)n>=MAX_STORES+MAX_RIDES||!cargo_slots(g->extra.rides[n-MAX_STORES].kind))return NULL;
    return g->cargo+(n-MAX_STORES);
}
/* The two 27-slot arrays keep their own positions and SD ownership. */
static inline Store *second_container(Game *g,Store *c){
    if(g->menu!=CONTAINER||!c||!c->pos||(unsigned)(g->other_store-1)>=MAX_STORES)return NULL;
    Store *d=&g->world->stores[g->other_store-1];
    if(!d->pos||d==c||chest_half(g->world->blocks[c->pos-1])!=1||chest_half(g->world->blocks[d->pos-1])!=2)return NULL;
    return d;
}
int chest_neighbour(const Level *w,int pos);
int store_pair(Store *a,Store *b,Stack add);
static inline int inventory_node(Kind k){
    return (item[k].flags&STORAGE)||store_slots(k)<27||crate_base[k]||ender_store(k)||(unsigned)(k-TRAPPED)<8;
}
static inline int funnel_allowed(Kind k){return inventory_node(k)&&!ender_store(k)&&k!=ARMOR_STAND;}
static inline Kind storage_type(Game *g,Store *c){
    if(!c)return 0;
    if(c->pos)return g->world->blocks[c->pos-1];
    if(g->active_store==END_STORAGE)return ENDER_STORE;
    int i=g->active_store-MAX_STORES;
    return (unsigned)i<MAX_RIDES?g->extra.rides[i].kind:0;
}
static inline int storage_capacity(Kind k){return cargo_slots(k)?cargo_slots(k):store_slots(k);}
static inline int face_yaw(int yaw){
    static const uint8_t dir[]={5,1,4,0};
    return dir[((yaw+512)>>10)&3];
}
void mark_mesh(Level *w,int x,int y,int z);
#ifdef CANCEL_PATCH
int ordinary_edit(Kind k);
int unchanged_patch(Level *w,unsigned id,Chunk *part);
#ifdef SLICE_PATCH
unsigned patch_log(const Level *w,unsigned id,const Chunk *part,
                   uint32_t *rows,const unsigned **pos,const Kind **before);
#endif
#endif
Device *device_at(Level *w,int pos);
int device_change(Level *w,int i,Kind old,Kind k);
void watch_change(Level *w,int x,int y,int z,Kind old,Kind k,int prev_face);
void flow_wake(Level *w,int x,int y,int z,Kind was,Kind k);
void flow_restore(Level *w,int index);
void flow_tick(Game *g);
/* A few stacks in one block can share the same flow query for one tick.
 * The item position already belongs to the world save. */
typedef struct {int cell;int8_t dx,dz,lift,pad;} DropFlow;
void drift_drop(const Level *w,Vec *p,DropFlow cache[8]);
Aim liquid_hit(Game *g,int source);
int bucket_use(Game *g);
int flow_test(Game *g);
int generate(Game *g,int map,int region,uint32_t seed);
int allocate_world(Level *w,int x,int y,int z);
void free_mesh(Level *w);
void release_chunk(Level *w,Chunk *c);
int build_patches(Level *w,Chunk *c);
int first_patch(Level *w,Chunk *group,int x,int y,int z);
int update_patches(Level *w,int ix,int x,int y,int z);
void free_world(Level *w);
void invalidate_all(Level *w);
int rebuild(Level *w,int idx,int cx,int cy,int cz);
void remesh(Level *w);
int place(Level *w,int x,int y,int z,unsigned kind);
Fx ground_at(const Level *w,int x,int z);
int collision(const Level *w,Vec a);
Aim ray(const Game *g);
int edit(Game *g,int put);
Fx movement_time(int64_t elapsed,int *remainder);
void move_player(Game *g,const unsigned char *keys,Fx dt);
void respawn_player(Game *g);
void start_inventory(Game *g,int creative_mode);
/* Each set bit in the low nine positions identifies one missing input. */
enum { RECIPE_MISSING=511,RECIPE_TABLE=512,RECIPE_SPACE=1024 };
typedef struct {Stack grid[9];int16_t tokens[9];} RecipeView;
int recipe_preview(const Game *g,int index,int size,RecipeView *pattern);
int recipe_place(Game *g,int index,int all,int quick);
void guide_cycle(Game *g,int index);
void guide_material(Game *g,int index,int pos);
void guide_back(Game *g);
void search_focus(Game *g,int clear,int from_mouse);
/* The cursor and selected slots are previews until the mouse button lifts. */
Stack bag_cursor(Game *g);
int bag_preview(Game *g,int type,int n,Stack *cell);
void bag_cancel(void);
int bag_click(Game *g,int type,int n,int button,int fast);
int bag_matching(Game *g,int type,int n,int transfer_all);
int bag_dragging(Game *g);
void bag_visit(Game *g,int type,int n);
int bag_finish(Game *g,int button);
void tick(Game *g,const unsigned char *keys);
int load_game(Game *g,const char *path);
int save_game(Game *g,const char *path);
void last_message(Game *g,const char *text);
void renderer_init(void);
void render(Game *g);
void overlay(Game *g);
void hud_text(int x,int y,const char *str,Pixel c,int zoom);
void hud_box(int x,int y,int w,int h,Pixel c);
void hud_mid(int x,int y,const char *str,Pixel c,int zoom);
int run_game(int mode,int bits,int frames,const char *file);
int game_test(void);
void net_hud(Game *g);
int net_input(Game *g,unsigned code,int value);
void net_tick(Game *g);
void net_send_block(Game *g,int x,int y,int z,int k);
int net_is_guest(void);
void net_end(Game *g);
#endif
