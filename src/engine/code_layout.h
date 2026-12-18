/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Optional layout trial. Every A32 instruction is still word aligned.
 * Do not apply these values to lookup tables, masks, or framebuffer data.
 * Level 1 packs colder entries, 2 packs all except the pixel loops, and
 * 3 packs all entries. Compare displayed frames before selecting a mode. */
#ifndef FIT_CODE
#define FIT_CODE 0
#endif
#if FIT_CODE < 0 || FIT_CODE > 3
#error Unsupported ARM entry alignment
#endif
#if FIT_CODE >= 1
#define AUX_ALIGN 2
#define AUX_LOOP 2
#else
#define AUX_ALIGN 5
#define AUX_LOOP 4
#endif
#if FIT_CODE >= 2
#define DRAW_ALIGN 2
#else
#define DRAW_ALIGN 5
#endif
#if FIT_CODE >= 3
#define PIX_ALIGN 2
#else
#define PIX_ALIGN 5
#endif
