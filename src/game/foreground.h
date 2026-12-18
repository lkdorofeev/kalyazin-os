/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MINECLONIA_FOREGROUND_H
#define MINECLONIA_FOREGROUND_H
#include "display.h"
#include <signal.h>

/* Returns 1 after a switch or refused request, 0 for ordinary input
 * and -1 on a lost seat, display or desktop session. */
int foreground_input(Game *g,Seat *s,Display *d,int idle,int channel,
                     const volatile sig_atomic_t *stop);
#endif
