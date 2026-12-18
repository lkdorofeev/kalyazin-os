/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MINECLONIA_MENU_PRIVATE_H
#define MINECLONIA_MENU_PRIVATE_H
/* Shared by the four controller menu units only. */
int world_text_active(const Game *g);
const char *binding_label(const Game *g,unsigned logical,char label[20]);
#endif
