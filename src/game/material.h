/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MINECLONIA_MATERIAL_H
#define MINECLONIA_MATERIAL_H
#include "panel.h"
#include "catalog.h"
/* Generated from the user's Mineclonia 0.124.1 registry. No Lua ABI or VM. */
enum { NODE=1, SOLID=2, CUTOUT=4, PLANT=8, LIQUID=16, LEAF=32,
    LIGHT=64, LOGS=128, CROP=256, BED=512, CLIMB=1024, BUILD_OVER=2048, FALLS=4096,
    FOOD=8192, TOOL=16384, STORAGE=32768 };
enum { DIG_HAND, DIG_PICK, DIG_AXE, DIG_SHOVEL, DIG_SWORD, DIG_HOE };
typedef uint16_t Kind;
#include "equipment.h"
typedef struct {
    const char *title,*id;
    uint32_t groups;
    uint16_t flags,tex[6],icon,drop,smelt,plant,box,uses;
    int16_t hardness;
    uint16_t fuel;
    uint8_t count,drop_n,rarity,stack,light,dig,level,speed,damage,food,armor,slot;
    uint16_t base,enchanted,upgrade,strip;
    int16_t repair;
    uint16_t drop_index;
    uint8_t options,toughness,interval,speed2,sat10;
} Item;
typedef struct {Kind kind;uint8_t n,one_in;} DropRule;
extern const DropRule dropset[];
typedef struct {uint8_t lo[3],hi[3];} Box;
typedef struct {Kind product;uint8_t n,width;int16_t in[9];} Recipe;
extern const Item item[ITEMS];
extern const Box boxes[BOXES];
extern const Recipe recipes[RECIPES];
extern const Kind creative[PALETTE_SIZE];
extern const char *const groups[GROUP_COUNT];
int asset_open(const char *file);
static inline Pixel mix565(Pixel src,Pixel to,unsigned n){
    uint32_t m=32-n;
    return (Pixel)(((((src&0xf81fu)*m+(to&0xf81fu)*n)>>5)&0xf81fu)|
                   ((((src&0x7e0u)*m+(to&0x7e0u)*n)>>5)&0x7e0u));
}
#endif
