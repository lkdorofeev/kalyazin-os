/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef STREAM_ENTITIES_H
#define STREAM_ENTITIES_H
#include "play.h"
/* Disk records contain no addresses into the LRU arena. A resident's
 * station offset is relative to its own block, y is stored plus one. */
typedef struct {int16_t x,z;uint16_t y;} Claim;
typedef struct {
    Claim bed,work,door;
    uint8_t owner,job,stall,stock,timer,pad;
} Household;
_Static_assert(sizeof(Household)==24,"claim layout");
/* A single owner for an entity. Active positions are Q16.16 in the
 * current 160-block window. Inactive positions keep the fractional
 * parts in at.x and at.z and two signed world block addresses. */
typedef struct Sleeping {
    int32_t x,z;
    Mob m;
    Animal pet;
    Condition status;
    Household house;
    uint16_t temper;
    uint8_t fuse,trial;
    uint8_t slot,name,spare[2];
} Sleeping;
typedef struct Stashed {
    int32_t x,z;
    Drop item;
} Stashed;
enum { MAX_SLEEPING=2048,MAX_STASHED=2048 };
_Static_assert(sizeof(Sleeping)==80+sizeof(Condition)&&sizeof(Stashed)==sizeof(Drop)+8,"sleep layout");
int pause_entities(Game *g,int ox,int oz,int radius);
int defer_drop(Game *g,Drop *p);
void resume_entities(Game *g);
void drop_trial_members(Game *g,int owner);
int resident_claims(const Game *g,Household *out);
void rebind_residents(Game *g,const Household *v,int n);
/* Save limits come from the loaded terrain descriptor, never from
 * the records being validated. An inactive item can sit anywhere in
 * the 160-block window, including its margin beyond the walkable edge. */
static inline int wide_land(const Level *w){return w->land&&w->land->natural>=LAND_CLIMATE;}
static inline int local_ceiling(const Level *w){return w->h==LAND_TALL?LAND_TALL:MAX_WORLD;}
static inline int absolute_bound(const Level *w){return wide_land(w)?WORLD_PAD+16*LAND_WIDTH:16100000;}
int valid_house(const Level *w,const Household *h);
int valid_sleep(const Level *w,const Sleeping *m,const Trials *q);
int valid_stash(const Level *w,const Stashed *d);
#endif
