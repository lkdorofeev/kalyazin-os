/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SMARTBOOK_PLAY_H
#define SMARTBOOK_PLAY_H
#include "session.h"
enum { CELL_BAG, CELL_ARMOR, CELL_GRID, CELL_OUTPUT, CELL_STORE, CELL_OFF };
enum { FX_CLICK,FX_STONE,FX_GRASS,FX_WOOD,FX_STEP,FX_EAT,FX_HURT,FX_POP,FX_CRAFT,FX_DOOR,FX_SWIM,FX_COUNT };
/* Mineclonia mcl_hunger uses thousandths of exhaustion. The player
 * still stores whole saturation plus the existing tenths field. */
enum {
    COST_MINE=5, COST_JUMP=50, COST_LEAP=200, COST_STRIKE=100,
    COST_DAMAGE=100, COST_HUNGER=5, COST_HEAL=6000, COST_LEVEL=4000,
    COST_SWIM=10, COST_SPRINT=100
};
static inline void exert(Game *g,int cost){
    if(!g->creative&&g->card.difficulty!=PEACEFUL&&g->food_tick<COST_LEVEL)
        g->food_tick+=cost;
}
void play_sfx(int which);
void subtitle_event(Game *g,int label,const Vec *at);
static inline void sound_event(Game *g,int fx,int label,const Vec *at){
    if(g->visuals&SHOW_SUBTITLES)subtitle_event(g,label,at);
    play_sfx(fx);
}
void audio_start(void);
void audio_pump(void);
void audio_follow(Game *g);
int jukebox_test(Game *g);
int music_check(void);
int play_record(Game *g,Aim a);
int insert_record(Level *w,Store *s,Stack record);
int disc_signal(const Store *s);
void spin_record(Game *g,Store *s);
Kind rare_record(Game *g);
int ring_note(Game *g,Device *d,int report);
void silent_session(int on);
int mixer_ok(void);
void audio_stop(void);
int valid_stack(Stack s);
int silk_test(Game *g);
int pottery_test(Game *g);
void pot_grid(Stack *pot,int cell,Kind k);
int use_ceramic(Game *g,Aim a);
int put_ceramic(Game *g,int x,int y,int z);
void shatter(Game *g,Kind k,Vec at,Store *store);
void flower_support(Game *g,int x,int y,int z);
int weave_open(Game *g);
int loom_select(Game *g,int slot);
int weave_take(Game *g);
int layer_count(const Silk *s);
int fabric_color(Kind k);
const Silk *silk_of(const Level *w,Stack stack);
int silk_store(Level *w,const Silk *s,unsigned style);
int silk_valid(const Silk *s);
int silk_grid(Game *g,int size);
int fabric_pixel(const Silk *s,int color,int x,int y,int indexed);
int raise_banner(Game *g,Aim a);
int take_banner(Game *g,int x,int y,int z);
int wash_banner(Game *g,Aim a);
int add_charm(Stack *s,int id,int level);
Kind plain_kind(Kind k);
void spell_line(char *out,size_t cap,Charm c);
int add_stack(Stack *slots,int n,Stack add);
int pickup_stack(Game *g,Stack *ground);
int take(Stack *slot,int n);
int equip_single(Stack *slot,Stack *from);
int gain(Game *g,Kind k,int n);
void award(Game *g,Kind k,int n,Vec at);
void wear_tool(Game *g);
int wear_slot(Game *g,Stack *s,int points);
int gear_test(Game *g);
int legacy_test(Game *g);
int experience(int level);
int xp_level(int xp);
int xp_spend(Game *g,int level);
void xp_gain(Game *g,int n);
enum { ATTACK_HIT,ATTACK_RANGED,ATTACK_BURST,ATTACK_FIRE,ATTACK_FALL };
int armor_damage(Game *g,int amount,int cause,Mob *from);
void take_hit(Game *g,int amount,int cause,Mob *from);
int guard_hit(Game *g,Vec from,int amount,int cause,Mob *attacker);
int effective_armor(Game *g,int amount);
int defenses_test(Game *g);
int strike_test(Game *g);
int contact_test(Game *g);
int throw_test(Game *g);
int frost_test(Game *g);
void hit_mob(Game *g,Mob *m);
void apply_status(Game *g,Mob *m,int type,int rank,int time);
void food_effect(Game *g,Kind k);
void knockback(Game *g,Mob *m,int n,int yaw);
void push_tick(Game *g,int i);
int body_blocked(const Level *w,Vec at,Fx radius,Fx height);
int mob_in_cell(const Game *g,int x,int y,int z);
static inline int charged_attack(const Game *g){
    return !g->recovery_span||g->attack_wait*10<=g->recovery_span;
}
/* Local feet may pass below the first voxel only in streamed SDW5+
 * worlds. The bound outlasts five half-second hits at terminal speed. */
enum { VOID_DEPTH=64,VOID_LIMIT=288 };
Vec return_spawn(Game *g);
int outside_sky(Level *w,Vec p);
int precipitation_at(const Game *g,Vec at);
int wet_sky(const Game *g,Vec at);
void field_weather(Game *g);
int fishing_pool(int luck,int roll);
Stack fishing_reward(Game *g);
void extra_tick(Game *g);
int save_totem(Game *g);
int thaw(Game *g,int x,int y,int z);
int plan_growth(Game *g,int pos,uint32_t delay);
void garden_tick(Game *g);
int garden_use(Game *g,Aim a,int sneak);
int garden_drops(Game *g,Kind k,Vec at,int luck,unsigned v);
int enrich(Game *g,int x,int y,int z);
int add_compost(Game *g,int x,int y,int z,Kind k);
int garden_test(Game *g);
int joinery_use(Game *g,Aim a,int sneak);
int joinery_put(Game *g,Aim a,int x,int y,int z);
int hinge_set(Game *g,int x,int y,int z,int open,int remote);
void unjoin(Game *g,int x,int y,int z,Kind k,unsigned turn);
int joinery_test(Game *g);
int display_test(Game *g);
int freight_test(Game *g);
int home_test(Game *g);
int library_test(Game *g);
int lettering_test(Game *g);
int paintings_test(Game *g);
int coffer_test(Game *g);
int open_gallery(Game *g,Aim a,int x,int y,int z);
int install_picture(Game *g,int id);
int remove_picture(Game *g,int x,int y,int z);
int picture_at(Level *w,int x,int y,int z,int *slot);
void check_support(Game *g,int x,int y,int z);
int hang_board(Game *g,Aim a,int x,int y,int z);
int board_use(Game *g,Aim a,int sneak);
int drop_art(Game *g,int p,Vec at);
void board_close(Game *g,int save);
int book_use(Game *g,Aim a,int sneak);
void update_shelf(Level *w,Store *c,int slot);
int shelf_slot(Game *g,Aim a,int slot);
int library_signal(Level *w,int p);
int store_book_level(Game *g,int page,int total);
const Volume *edition(const Level *w,Stack s);
void book_close(Game *g);
int take_lectern_book(Game *g,int slot);
void recycle_book(Level *w,Stack s);
int home_use(Game *g,Aim a,int sneak);
int place_lily(Game *g,Aim a);
void break_lily(Game *g,int x,int y,int z);
int sponge_absorb(Game *g,int x,int y,int z,Kind replaced);
void home_schedule(Game *g,int x,int y,int z,Kind k);
int home_event(Game *g,int x,int y,int z,Kind k);
int bee_flower(Kind k);
int active_colony(const Game *g,int x,int y,int z);
int wake_colony(Game *g,int x,int y,int z);
int disturb_bees(Game *g,Vec at);
void pollinate_crop(Game *g,int x,int y,int z);
void cancel_growth(Level *w,int pos);
int external_signal(Kind k);
Kind bulb_state(Kind k,int power);
int anchor_return(Game *g,Vec *target);
void cook_fire(Game *g,Store *c);
int place_chest(Game *g,int x,int y,int z,Kind k);
int card_load(int dir,WorldCard *c,unsigned id,unsigned map,unsigned seed,int build_mode);
int card_store(int dir,WorldCard *c);
void card_begin(Game *g,int map,int fresh);
void card_save(Game *g);
void card_capture(Game *g,const uint16_t *image);
void apply_difficulty(Game *g);
int peaceful_excludes(int type);
void close_box(Game *g);
int open_box(Game *g,int x,int y,int z,Kind k);
int seal_box(Game *g,Kind k,int x,int y,int z);
int place_box(Game *g,int x,int y,int z,Kind k);
int use_rack(Game *g,Aim a,int sneak);
int set_rack(Game *g,int x,int y,int z);
void uproot(Game *g,int x,int y,int z,Kind k);
static inline int compost_bin(Kind k){return k>=COMPOST&&k<=READY_BIN;}
extern const uint8_t compost_rate[ITEMS];
void return_gear(Game *g,Flying *f,int caught);
int strike_power(const Game *g,int amount);
void finish_strike(Game *g);
int gear_damage(Game *g,int amount);
int defend(Game *g,Vec from,int amount);
void hand_swap(Game *g);
int shortcut(Game *g,int type,int n,int dest);
int drop_from(Game *g,Stack *s,int all);
int gear_use(Game *g,Aim a,int sneak);
void gear_tick(Game *g,const unsigned char *keys);
void gear_release(Game *g);
/* The animation uses the same completion tick as release_charge. The
 * intermediate registry icons are for display only, never real stacks. */
typedef struct {Kind icon;Fx pull;} ChargePose;
/* Snapshot the item before a final placement or an exchange changes its
 * stack. Only rendering sees this copy. Gameplay always uses the real slot. */
static inline void use_swing(Game *g,const Stack *hand){
    if(hand==&g->extra.pack.offhand){
        g->left_pose=*hand;
        g->left_swing=6;
        g->swing=0;
    }else g->swing=6;
}
static inline Stack shown_left(const Game *g){
    return g->left_swing?g->left_pose:g->extra.pack.offhand;
}
enum {CAST_FALL=1638}; /* half gravity, Q16.16 blocks per tick squared */
static inline int arm_phase(const Game *g,int left){
    int time=limit(UNIT(6-(left?g->left_swing:g->swing))+g->subtick,0,UNIT(6));
    return time*2048/UNIT(6);
}
static inline void hand_position(const Game *g,int *x,int *y){
    *x=331+(times(g->hand_weight,sinq(g->walk))>>14);
    *y=172+(times(g->hand_weight,cosq(g->walk*2))>>14);
}
/* The swing is driven by the 20 Hz action clock, interpolated between
 * ticks. Its return stroke follows a different path from the strike. */
static inline void hand_motion(Game *g,int *x,int *y,int *angle){
    *angle=0;
    if(!g->swing)return;
    int a=arm_phase(g,0);
    Fx push=sinq(a),lift=sinq(2*a);
    *x-=times(66,push);
    *y-=times(12,push)+times(17,lift);
    *angle=times(374,push)+times(48,lift);
}
static inline int charge_duration(Stack s){
    Kind k=base_kind(s.kind);
    return k==CROSSBOW?25-5*bonus(s,EN_QUICK_CHARGE):k==TRIDENT?10:k==BOW?20:0;
}
static inline ChargePose charge_pose(const Game *g){
    const Stack *s=g->bag+g->player.slot;
    ChargePose pose={s->kind,0};
    if(!g->extra.bow_ticks||s->kind!=g->charge_slot)return pose;
    int duration=charge_duration(*s);
    if(duration<=0)return pose;
    pose.pull=g->extra.bow_ticks>=duration?ONE:(UNIT(g->extra.bow_ticks)+g->subtick)/duration;
    Kind k=base_kind(s->kind);
    if(k==BOW||k==CROSSBOW){
        /* Mineclonia's three paired plain/enchanted draw stages follow
         * each resting icon. Scale their timing to the port's use clock. */
        int stage=pose.pull==ONE?2:pose.pull>=(k==BOW?2*ONE/5:7*ONE/18);
        pose.icon=k+1+2*stage+!!rune(*s);
    }
    return pose;
}
void change_hand(Game *g);
enum { GUARD_USE=1,GUARD_CROUCH };
static inline int shield_item(Kind k){return k>=SHIELD&&k<SHIELD+34;}
typedef struct {Kind icon;const char *name,*tip;} Chapter;
enum { CHAPTER_COUNT=26,FL_EYE=1,FL_XP,FL_ARROW,FL_MAGIC,FL_FIRE,FL_CLOUD,FL_PEARL,FL_TRIDENT,FL_SPARK,FL_TOSS,FL_POTION,FL_MIST,FL_SKULL,FL_LIFT };
extern const Chapter chapters[CHAPTER_COUNT];
void attain(Game *g,unsigned which);
int seek_hold(Game *g);
void summon_xp(Game *g,Vec at,int n);
int fly_item(Game *g,Vec at,Vec velocity,int type,Kind kind,int power,int owner);
int lob(Game *g,Vec at,Vec target,int type,int power,int owner);
void flights(Game *g);
static inline int rocket(Kind k){return k>=ROCKET_FIRST&&k<=ROCKET_LAST;}
static inline int throwable(Kind k){
    return k==HEN_EGG||k==SNOWBALL||k==EXP_BOTTLE||k==WIND_CHARGE||rocket(k);
}
int ranged_use(Game *g);
void release_charge(Game *g);
void burst(Game *g,Vec at,int strength);
int realm_test(Game *g);
int combat_test(Game *g);
int bearing(Fx dx,Fx dz);
int fill_socket(Game *g,Aim a);
void inspect_frame(Level *w,int x,int y,int z);
int quest_test(Game *g);
void adventure_tick(Game *g);
int trial_surface(unsigned seed,int x,int z);
int trial_overlay(Level *w,int index,int cx,int cz);
void trial_supply(Level *w,Store *st,int index);
int trial_use(Game *g,Aim a);
void trial_tick(Game *g);
void trial_kill(Game *g,int who);
int trial_valid_for(const Trials *s,const Mob *mobs,int bound);
int trial_valid(const Trials *s,const Mob *mobs);
int trial_test(Game *g);
int trial_loot_check(void);
void trial_enchant(Stack *s,int power,uint32_t *seed);
int trial_focus(const Game *g,int *ominous,int *won,int *total);
void trial_entry(Game *g,int *x,int *z);
Kind trial_preview(const Game *g,Vec *at);
extern const uint16_t wisps[22];
int base_craft(Game *g,Kind k);

void set_slot(Game *g,int slot);
void equip(Game *g,Kind k);
void pick(Game *g);
int activate_cell(Game *g,int type,int n,int right,int fast);
int tidy(Game *g);
int match_grid(Game *g,int size);
int craft(Game *g,int count);
int recipe_available(Game *g,int index,int size);
int guided_craft(Game *g,int index);
void furnaces(Game *g);
int use_action(Game *g,int sneak);
void meal_tick(Game *g);
void cancel_meal(Game *g);
void start_dig(Game *g);
void hurt(Game *g,int amount);
enum { FARMER, SMITH_WORKER, LIBRARIAN, JOB_ARMORER, JOB_BUTCHER,
       JOB_CARTOGRAPHER, JOB_CLERIC, JOB_FISHERMAN, JOB_FLETCHER,
       JOB_LEATHER, JOB_MASON, JOB_SHEPHERD, JOB_WEAPONSMITH, JOB_WANDERER };
enum { TRADES_SHOWN=5, CARTOGRAPHY_TABLE=388, MAP_PAPER=821, FLETCHING_TABLE=1224 };
enum { MEET=1, WORKING=2, REST=3, PATROL=4 };
enum { SLEEPING=128 };
enum { ANGRY=1,SWIMS=2,WINGS_AI=4,UNDEAD=8,BUG=16,FIREPROOF=32,EQUINE=64,RANGED=128 };
extern const uint8_t traits[MOB_TYPES];
extern const Kind spawn_eggs[EGG_COUNT];
static inline int enemy(int type){return !!(traits[type]&ANGRY);}
int egg_mob(Kind egg);
int summon(Game *g,int type,Vec feet,int yaw);
int from_egg(Game *g,Kind egg,int x,int y,int z,int yaw);
int use_egg(Game *g,Aim a);
static inline int animal_bucket(Kind k){
    return k==BUCKET_AXOLOTL||k==BUCKET_COD||k==BUCKET_PUFFERFISH||
           k==BUCKET_SALMON||k==BUCKET_TROPICAL_FISH;
}
static inline int carries_name(Kind k){return k==NAMETAG||animal_bucket(k);}
int aquarium_from(Game *g,Aim a,Stack *hand);
static inline int aquarium(Game *g,Aim a){return aquarium_from(g,a,selected(g));}
int tame(Game *g,Mob *m,Kind k);
int tend_animal(Game *g,Mob *m,Stack *hand);
void wildlife(Game *g);
void biome_spawn(Game *g,int x,int y,int z,int yaw,int pick,int herd);
int soar(Game *g,int i,Fx vx,Fx vz);
void potion_end(Game *g,Mob *m,int died);
void gust(Game *g,Vec p);
int stable_test(Game *g);
int ecosystem_test(Game *g);
int throwables_test(Game *g);
static inline int compass(Kind k){return k>=SPAWN_COMPASS&&k<=RECOVERY_COMPASS;}
static inline int instrument(Kind k){return k==SUN_CLOCK||compass(k);}
int instrument_frame(const Game *g,Stack s);
int navigation_use(Game *g,Aim a);
int chart_banner(Game *g,Aim a,Stack map);
void chart_erase_banner(Game *g,int x,int y,int z);
/* A chart's ink belongs to the world. Copying the item can refer to
 * the same chart from any realm, but only survey its original terrain. */
static inline Chart *chart_for(const Game *g,Stack stack){
    if(stack.kind!=FILLED_MAP||!stack.style||stack.style>MAX_CHARTS)return NULL;
    return g->world->personal.card[stack.style-1];
}
void update_chart(Game *g);
void chart_outline(Chart *p,unsigned seed);
void chart_paper(const Chart *map,Pixel *out,unsigned shift);
void wall_ink_changed(const Chart *map,int x,unsigned bands);
int navigation_test(Game *g);
static inline int steed(int t){return t==PIG||t==BEAST_STRIDER||(traits[t]&EQUINE);}
static inline int armored_horse(int t){return t==BEAST_HORSE||t==BEAST_SKELETON_HORSE||t==BEAST_ZOMBIE_HORSE;}
/* The serialized fleece byte is species-specific. Untinted pets in
 * older worlds use the standard red collar, without changing save size. */
static inline int companion(int t){return t==BEAST_CAT||t==BEAST_WOLF;}
static inline int pet_dye(Animal p){return p.fleece&&p.fleece<=16?p.fleece-1:RED_DYE-BLACK_DYE;}
static inline Kind fleece(Animal p){return p.fleece?BLACK_WOOL+2*(p.fleece-1):WOOL;}
int roster_test(Game *g);
enum { MOVE=1, PANIC=2, PURSUE=4, SHORN=8, FED=16, JUMPING=32, FLASH=64, ADMIRE=128 };
enum { WITHER_ROSE=1310,WITHER_HEAD=1329,NETHER_STAR=1509 };
extern const Kind beacon_base[5],beacon_cost[5];
extern const uint16_t beacon_tiles[5],beacon_glow[17];
extern const uint8_t beacon_power[6];
static inline int beacon_needs(int id){return 1+((id-1)>>1);}
static inline int haste_level(const Game *g){
    uint16_t q=g->extra.pack.haste;
    return (q&32767)?1+(q>>15):0;
}
int beacon_mineral(Kind k);
int pyramid(const Level *w,int x,int y,int z);
int beacon_open(Game *g);
int beacon_apply(Game *g);
void beacon_tick(Game *g,int slot);
enum { W_VOLLEY=3,W_WINDUP=4,W_SHELL=8,W_ODD=16,W_DASH=32,W_HIT=64,W_SPAWN=128,
       WITHER_HP=450,WITHER_TICKS=200 };
/* A Wither uses two hit points per hp unit and one spare state bit.
 * Keep all the original 32-byte mobs and world files compatible. */
static inline int wither_health(const Mob *m){return m->hp*2-!!(m->state&W_ODD);}
static inline void wither_set(Mob *m,int n){
    m->hp=(n+1)>>1;m->state=(m->state&~W_ODD)|((n&1)*W_ODD);
}
void wither_shape(Game *g,int x,int y,int z);
void wither_ai(Game *g,Mob *m,int i);
int wither_hurt(Game *g,Mob *m,int n);
int wither_visible(const Game *g);
void blast_except(Game *g,Vec at,int r,Mob *source);
int wither_test(Game *g);
int beacon_test(Game *g);
enum { D_ORBIT=1,D_STRAFE,D_DIVE,D_LAND,D_PERCH,D_ASCEND,D_DYING,D_CLEAR };
Vec crystal_pos(int i);
Vec dragon_head(Dragon *d);
void dragon_start(Game *g,int next);
int end_arena(const Game *g);
Vec end_local(const Game *g,Vec pos);
void end_tick(Game *g);
int end_strike(Game *g,Vec point,int power,int ranged);
int end_melee(Game *g);
int revive(Game *g,Aim a);
Stack barter_reward(Game *g);
void realm_welcome(Game *g);
void realm_spawn(Game *g);
void realm_tick(Game *g);
int gold_worn(Game *g);
int barter(Game *g,Mob *m);
int new_behavior(Game *g,Mob *m,int index,Fx far,int *hostile);
void mob_alert(Game *g,Mob *m);
int blink_mob(Game *g,Mob *m);
int sight(const Game *g,const Mob *m);
Fx mob_height(int k);
Fx mob_width(int k);
enum { YOUNG_SCALE=36045 };
static inline Fx body_scale(const Game *g,int i,Fx size){
    return g->animal[i].growing?times(size,YOUNG_SCALE):size;
}
static inline int same_push(Vec at,const Impact *h){
    return (unsigned)(at.x-h->before.x+ONE)<=UNIT(2)&&
           (unsigned)(at.y-h->before.y+ONE)<=UNIT(2)&&
           (unsigned)(at.z-h->before.z+ONE)<=UNIT(2);
}
/* During a shove the displayed position and the interaction ray must
 * agree, even between two simulation steps. A teleport always wins.
 * Only the model needs the visual heading. */
static inline Vec body_pose(const Game *g,int i,int *yaw){
    Vec at=g->mobs[i].at;
    const Impact *h=g->impacts+i;
    if(h->step<(yaw?1:2)||!same_push(at,h))return at;
    if(yaw&&h->turn&&h->kind==g->mobs[i].type&&h->heading==*yaw){
        /* Keep the contact pose until the first tick. Smoothly turn
         * along the short arc over the four remaining push intervals. */
        Fx t=h->step==1?ONE:(UNIT(6-h->step)-g->subtick)>>2;
        t=times(times(t,t),3*ONE-2*t);
        *yaw=(*yaw+((h->turn*t+HALF)>>16))&4095;
    }
    if(h->step==1)return at;
    Fx x=at.x-h->before.x,y=at.y-h->before.y,z=at.z-h->before.z;
    return (Vec){h->before.x+times(x,g->subtick),h->before.y+times(y,g->subtick),
        h->before.z+times(z,g->subtick)};
}
static inline Vec body_position(const Game *g,int i){return body_pose(g,i,NULL);}
/* The visual body tips towards local -X. Its transient shadow and
 * dispersal follow the centre of that silhouette instead of the feet. */
static inline int fall_turn(const Fallen *f,Fx subtick){
    return limit(f->age*112+times(subtick,112),0,1024);
}
static inline Vec fall_center(const Fallen *f,Fx subtick){
    Vec p=f->body.at;
    Fx offset=times(mob_height(f->body.type)/2,sinq(fall_turn(f,subtick)));
    if(f->coat.growing)offset=times(offset,YOUNG_SCALE);
    p.x-=times(cosq(f->body.yaw),offset);
    p.z+=times(sinq(f->body.yaw),offset);
    return p;
}
int add_mob(Game *g,int type,int x,int z,int y,int yaw);
void harm_mob(Game *g,Mob *m,int power);
void pet_threat(Game *g,const Mob *m);
void village_tick(Game *g);
void villagers_join(Game *g);
int village_role(const Game *g,int index);
Vec village_bed(const Game *g,int index);
typedef struct { Vec lo,hi; } BodyBox;
/* The shulker is one solid block closed. High tag bits distinguish an
 * attachment from a walking phase saved by older controllers. Low four
 * bits hold the eight animation ticks. No change to the 32-byte actor. */
enum {SHELL_UP,SHELL_DOWN,SHELL_EAST,SHELL_WEST,SHELL_SOUTH,SHELL_NORTH};
static inline int shell_face(const Mob *m){
    unsigned f=(m->phase>>4)&7;
    return (m->phase&0xff80)==0xa000&&f<6?(int)f:0;
}
static inline int shell_step(const Mob *m){
    unsigned p=m->phase&15;
    return (m->phase<9||(m->phase&0xff80)==0xa000)&&p<=8?(int)p:0;
}
static inline int shell_rise(const Mob *m){return shell_step(m)*20;}
static inline void shell_set(Mob *m,int face,int tick){
    m->phase=(uint16_t)(0xa000|(face<<4)|tick);
}
static inline Vec shell_axis(int face){
    return (Vec){(face==SHELL_EAST)-(face==SHELL_WEST),
                 (face==SHELL_UP)-(face==SHELL_DOWN),
                 (face==SHELL_SOUTH)-(face==SHELL_NORTH)};
}
int shell_perch(const Level *w,int x,int y,int z,int face);
/* A sleeping villager lies along +Z at the bed. The moving shulker
 * lid extends only the face that opens, including on walls. */
static inline BodyBox mob_box(const Game *g,int i,Vec at){
    const Mob *m=g->mobs+i;
    Fx r=body_scale(g,i,mob_width(m->type)),h=body_scale(g,i,mob_height(m->type));
    if(m->type==BEAST_SHULKER){
        Vec d=shell_axis(shell_face(m));int lift=shell_rise(m)<<8;
        return (BodyBox){{at.x-r-lift*(d.x<0),at.y-lift*(d.y<0),at.z-r-lift*(d.z<0)},
                         {at.x+r+lift*(d.x>0),at.y+h+lift*(d.y>0),at.z+r+lift*(d.z>0)}};
    }
    if(m->type==VILLAGER&&(m->state&SLEEPING)){
        at=village_bed(g,i);
        return (BodyBox){{at.x-r,at.y-r,at.z},{at.x+r,at.y+r,at.z+h}};
    }
    return (BodyBox){{at.x-r,at.y,at.z-r},{at.x+r,at.y+h,at.z+r}};
}
int village_test(Game *g);
int collect_cost(Stack *bag,int k,int n);
int possessions(const Game *g,Kind k);
typedef struct {Stack cost,bonus,out;uint16_t code;uint8_t stock,xp,base,tier;} Offer;
int market_job(Kind k);
Merchant *market_find(Level *w,int slot);
void market_forget(Level *w,int slot);
void market_move(Level *w,int from,int to);
void market_cured(Game *g,int i);
void market_tick(Game *g,int i,int at_work);
void market_switch(Game *g,int i,int role);
int valid_market(const Merchant *m,int type);
int market_count(Game *g);
int market_offer(Game *g,int i,Offer *o);
int market_test(Game *g);
int market_use(Game *g,int i);
/* A workstation preview never owns the input items. Only the final
 * transaction removes them. Indices always refer to the current bag. */
typedef struct {
    Stack out;
    const char *hint;
    int levels,required,lapis,shelves,n,refund;
} Work;
static inline int brewing(Kind k){return (unsigned)(k-BREWER)<8;}
static inline int is_anvil(Kind k){return (unsigned)(k-ANVIL)<3;}
int open_station(Game *g,Aim a);
void station_select(Game *g,int i,int force);
void station_preview(Game *g,Work *w,int slot);
int station_apply(Game *g,int slot);
enum { STONE_OPTIONS=18 };
int cut_list(Kind k,Stack *options);
int cut_action(Game *g,int result,int bulk);
int station_test(Game *g);
Stack mix_bottle(Stack s,Kind ingredient);
void brew_tick(Game *g,Store *b);
int brew_slot(Kind k,int i);
int brew_test(Game *g);
int potion_test(Game *g);
static inline const char *name_text(const Level *world,unsigned id){
    if(!world||!id||id>world->personal.name_count)return "";
    return world->personal.names[id-1].text;
}
int mob_hp(int type);
/* Wild and tamed wolves share an entry in the roster. The save already
 * stores both the tame flag and current health, including wounded pets. */
static inline int creature_max_hp(const Game *g,int slot){
    int t=g->mobs[slot].type;
    return t==BEAST_WOLF&&(g->animal[slot].flags&PET)?40:mob_hp(t);
}
int use_elixir(Game *g,Kind k);
int drink_from(Game *g,Stack *hand,Kind k);
/* A returned container replaces the last item in the opposite hand.
 * Only stacked leftovers need an inventory slot or a world drop. */
static inline void finish_serving(Game *g,Stack *hand,Kind container){
    if(g->creative)return;
    take(hand,1);
    if(!container)return;
    if(hand==&g->extra.pack.offhand&&!hand->n)*hand=(Stack){.kind=container,.n=1};
    else award(g,container,1,g->player.at);
}
void bottle_effect(Game *g,Mob *m,Stack s,int scale);
void mist(Game *g,Flying *f);
void conditions(Game *g);
void magic_damage(Game *g,int amount);
static inline int benefit(const Game *g,int type){return type?g->extra.pack.effect[type].rank:0;}
static inline int mob_status(const Game *g,int i,int type){return g->condition[i].status[type].rank;}
static inline int tipped(Kind k){return potion(k).form==TIPPED;}
static inline int ammo(Kind k){return k==MCL_ARROW||tipped(k);}
static inline int coating(Stack s){Drink d=potion(s.kind);return d.id?1+3*(d.id-1)+s.style:0;}
Stack from_coating(int id);
extern const char *const condition_title[EF_COUNT];
Kind station_at(const Game *g);

void spawn_mobs(Game *g);
void benchmark_mobs(Game *g);
void creatures(Game *g);
void spawn_drop(Game *g,Vec at,Stack s);
int drop_if_room(Game *g,Vec at,Stack s);
void drop_possessions(Game *g);
void school_fish(Game *g);
int guide_dolphin(Game *g,int slot);
int wreck_chests(Level *w,Vec origin,int out[4][3]);
int unopened_hull(Level *w,int x,int y,int z);
static inline void leave_school(Game *g,int i){
    if(g->dolphin==i+1)g->dolphin=0;
    if(g->dive.owner==i+1)g->dive.owner=0;
    if(!g->shoal[i])return;
    if(g->shoal[i]==i+1){
        for(int j=0;j<MAX_MOBS;j++)
            if(g->shoal[j]==i+1)g->shoal[j]=g->shoal_rank[j]=0;
    }else g->shoal[i]=g->shoal_rank[i]=0;
}
void draw_actors(Game *g);
int creature_top(int i);
Mob *aimed_mob(Game *g);
int interact_mob(Game *g,int use);
void go_menu(Game *g,int mode);
void game_input(void *ptr,unsigned type,unsigned code,int value);
void paint_menu(Game *g);
void controls_reset(void);
const unsigned char *keys_now(void);
enum { TAP_W=1,TAP_S=2,TAP_A=4,TAP_D=8,TAP_LEFT=16,TAP_RIGHT=32,TAP_UP=64,TAP_DOWN=128,
       TAP_FINE=256,TAP_CAUTIOUS=512,TAP_WALK=TAP_W|TAP_S|TAP_A|TAP_D };
unsigned movement_taps(const unsigned char *keys,int stepped);
int new_run(Game *g,int map,int creative_mode,uint32_t seed);
int load_or_create(Game *g,int map,int creative_mode,uint32_t seed);
int keep_world(Game *g);
int save_exists(const Game *g,int id,int creative_mode,uint32_t seed);
int switch_region(Game *g,int region);
int save_active(Game *g);
void catalog_search(Game *g);
void hud_stamp(int x,int y,int kind,int scale);
int measure(const char *s);
int bench_game(int bits,int frames,int mode);
int start_client(Game *g);
void net_setup(Game *g);
void net_chat(Game *g,const char *msg);
int net_online(void);
int net_server(void);
int session_check(void);
int controls_test(Game *g);
void open_depot(Game *g);
int transit_test(Game *g);
int ride_target(Game *g,Aim a);
int ride_use(Game *g,Aim a,int sneak,int use);
int mount_mob(Game *g,Mob *m);
void transport(Game *g,const unsigned char *keys);
int circuits_test(Game *g);
int machine_use(Game *g,Aim a,int sneak);
void orient_machine(Game *g,int x,int y,int z,Aim a);
void circuit_tick(Game *g,int step);
int storage_test(Game *g);
int physics_test(Game *g);
int survival_test(Game *g);
#endif
