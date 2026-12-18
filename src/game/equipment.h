/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Offline snapshots of the supplied Luanti enchantment and alchemy APIs. */
#ifndef MCL_EQUIPMENT_H
#define MCL_EQUIPMENT_H
#include "rules.h"
enum { CAKE=367, BOWL=675, BEET_SOUP=1078, HONEY=1336, RABBIT_STEW=1514, MUSHROOM_STEW=1607, STEW=3217, HEN_EGG=3220 };
enum { MILK=1505, SLIME_GEL=1518, SPIDER_EYE=1519, DRAGON_BREATH=2010, SOUL_SOIL=205 };
enum { TREASURE=1,CURSE=2,MAX_CHARMS=9,GRIND=1313 };
typedef struct {
    const char *title;
    uint64_t conflict;
    uint8_t weight,cap,start,flags,tool_cost,book_cost,range[5][2];
} Spell;
typedef struct {uint8_t id,level;} Charm;
typedef struct {uint64_t allowed,primary;uint8_t power;} Ability;
extern const Spell spells[EN_COUNT];
extern const Charm charms[CHARM_COUNT];
extern const Ability abilities[ABILITY_COUNT];
extern const uint8_t rule_index[ITEMS];
extern const Kind templates[TEMPLATE_COUNT],minerals[MINERAL_COUNT];
extern const Pixel trim_colors[MINERAL_COUNT];
static inline const Ability *ability(Kind k){return abilities+rule_index[k];}
static inline uint64_t effect_bit(unsigned k){return (uint64_t)1<<k;}
enum { DRINK, SPLASH, LINGER, TIPPED };
enum { POTENT=1,EXTENDED=2 };
typedef struct {uint8_t type,level[3];uint16_t ticks[3];} Dose;
typedef struct {Kind item[4];uint8_t strong,longer; Dose effect[2];} Elixir;
typedef struct {Kind source,agent,result; uint8_t modifier;} Brew;
typedef struct {uint8_t id,form;} Drink;
extern const Elixir liquids[POT_COUNT];
extern const Brew transformations[BREW_COUNT];
extern const Drink drink_info[LAST_LIQUID-FIRST_LIQUID+1];
static inline Drink potion(Kind k){
    return (unsigned)(k-FIRST_LIQUID)<=LAST_LIQUID-FIRST_LIQUID?
        drink_info[k-FIRST_LIQUID]:(Drink){0};
}
typedef struct {uint16_t time;uint8_t rank,extra;} Status;
/* Long-lived effects live outside the 32-byte movement and rendering record. */
typedef struct {uint32_t mask; Status status[EF_COUNT]; uint16_t burning,slow;} Condition;
#endif
