/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by actors.c after exhibit.h. Expanded faces borrow the same
 * frame-pinned overlay cache as signs. Virtual IDs resolve before span
 * submission. Startup, saved state and the renderer layout stay intact. */
#include "climate_art.inc"
_Static_assert(SKIN_TILES==3838&&COAT_TILES<256,"seasonal skin bank");
_Static_assert(sizeof coat_base==2*sizeof coat_index&&sizeof coat_slice==6*COAT_TILES,"coat definitions");
_Static_assert(BEAST_RABBIT==43&&BEAST_WOLF==62,"rebuild seasonal models");

/* Only visible, supported species need a climate sample. Position is in
 * local blocks, before camera smoothing, including the fallen pose. */
static int climate_coat(const Game *g,const Mob *m){
    if(g->region||!g->world||!g->world->land||g->world->land->natural<LAND_CLIMATE)return 0;
    int cold,temperate=0,hot;
    switch(m->type){
        case PIG:cold=COAT_COLD_PIG;hot=COAT_HOT_PIG;break;
        case COW:cold=COAT_COLD_COW;hot=COAT_HOT_COW;break;
        case HEN:cold=COAT_COLD_HEN;temperate=COAT_TEMPERATE_HEN;hot=0;break;
        case BEAST_RABBIT:cold=COAT_COLD_RABBIT;hot=COAT_HOT_RABBIT;break;
        case BEAST_WOLF:cold=COAT_COLD_WOLF;hot=COAT_HOT_WOLF;break;
        default:return 0;
    }
    int t=seasonal_climate(g,m->at.x>>16,m->at.y>>16,m->at.z>>16);
    return t<0?cold:(t>0?hot:temperate);
}

/* Offline, adjacent identical rows and columns collapse to a single
 * sample. Restore the exact 16x16 indexed face only on a cache miss. */
static void unpack_face(uint8_t *dst,const uint8_t *s,unsigned rows,unsigned cols,int full){
    for(unsigned y=0;y<16;y++,rows>>=1,dst+=16){
        if(!(rows&1)){memcpy(dst,dst-16,16);continue;}
        unsigned v=0,m=cols;
        for(unsigned x=0;x<16;x++,m>>=1){
            if(m&1){v=*s++;if(!full)v=coat_low[v];}
            dst[x]=v;
        }
    }
}
static void unpack_coat(uint8_t *dst,unsigned id,int full){
    unpack_face(dst,coat_pixels+coat_slice[id].start,coat_slice[id].rows,coat_slice[id].cols,full);
}
#define COAT_KEY 0xc5000000u
_Static_assert(FIELD_TILES<16384&&FIELD_START>=4096+sizeof coat_index,"disjoint virtual coat keys");
#include "spire_orb.inc"
static int field_tile(unsigned id,int *color){
    static uint16_t hint[FIELD_TILES+1];
    if(id>FIELD_TILES)return 0;
    unsigned h=hint[id],full=scene->detail&1;
    unsigned key=COAT_KEY|0x8000u|(full<<14)|id;
    if(inlays[h].key!=key){
        int slot=pick_cell(key);
        if(!slot){
            /* Complete every pending sample before reusing any slot.
             * There is no additional color or depth allocation. */
            fold_actors(active);
            if(++paint_frame==0)clear_overlays();
            slot=pick_cell(key);
        }
        hint[id]=h=slot-1;
        uint8_t *dst=scene->textures[FIRST_INLAY+h];
        if(id==FIELD_TILES)unpack_face(dst,lift_sprite,0x5555,0x5555,full);
        else{
            const CoatSlice *s=&field_slice[id];
            unpack_face(dst,field_pixels+s->start,s->rows,s->cols,full);
        }
    }
    inlays[h].frame=paint_frame;
    *color|=128;
    return FIRST_INLAY+h;
}
static int coat_tile(int face,int *color){
    static uint16_t hint[COAT_TILES];
    if(face>=FIELD_START)return field_tile(face-FIELD_START,color);
    unsigned k=face-4096;
    if(k>=sizeof coat_index)return 0;
    if(!coat_index[k])return coat_base[k];
    unsigned id=coat_index[k]-1,h=hint[id],full=scene->detail&1;
    unsigned key=COAT_KEY|(full<<8)|id;
    if(inlays[h].key!=key){
        int slot=pick_cell(key);
        if(!slot)return coat_base[k]; /* Never overwrite another live face. */
        hint[id]=h=slot-1;
        unpack_coat(scene->textures[FIRST_INLAY+h],id,full);
    }
    inlays[h].frame=paint_frame;
    *color|=128;
    return FIRST_INLAY+h;
}
