/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Internal single-player helpers. No new saved or per-frame state. */
#ifndef MCL_MOB_AI_H
#define MCL_MOB_AI_H
int clear_mob_path(const Level *w,Vec from,Vec to);
int herd_goal(Game *g,int i,Vec *destination);
void bee_ai(Game *g,int i);
void nearby_nests(Game *g);
#endif
