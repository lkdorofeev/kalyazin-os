/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The immutable .mcw descriptor selects the generator. A card only owns
 * presentation and game options, and may be absent, edited or archived.
 * Keep the old record size and checksum for SDW1 saves and recreations. */
#ifndef MCL_WORLD_INFO_H
#define MCL_WORLD_INFO_H
#include "mine.h"
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { WORLD_INFO=0x31574453, WORLD_WILD=0x32574453, WORLD_OPEN=0x33574453, WORLD_FLAT=0x34574453,
       WORLD_CLIMATE=0x35574453,WORLD_WILDERNESS=0x36574453,WORLD_VOID=0x37574453,WORLD_LEVEL=0x38574453,
       WORLD_ORCHARD=0x39574453,WORLD_ORCHARD_OPEN=0x41574453,
       WORLD_CITY=0x42574453,WORLD_CITY_OPEN=0x43574453 };
/* The generator is immutable. A missing or restored settings card must
 * never silently change the landscape beyond the last saved column. */
static inline int descriptor_generator(unsigned v){
    switch(v){
    case WORLD_INFO:return LAND_ORIGINAL;
    case WORLD_WILD:return LAND_WILD;
    case WORLD_OPEN:return LAND_OPEN;
    case WORLD_FLAT:return LAND_FLAT;
    case WORLD_CITY:case WORLD_ORCHARD:case WORLD_CLIMATE:return LAND_CLIMATE;
    case WORLD_CITY_OPEN:case WORLD_ORCHARD_OPEN:case WORLD_WILDERNESS:return LAND_WILDERNESS;
    case WORLD_VOID:return LAND_VOID;
    case WORLD_LEVEL:return LAND_LEVEL;
    default:return -1;
    }
}
typedef struct {
    uint32_t version,id,seed,creative;
    char title[24];
    uint32_t check;
} WorldInfo;
_Static_assert(sizeof(WorldInfo)==44,"world descriptor layout");
static inline int world_dir(const Game *g){
    if(!g->profile[0])return -1;
    return open(g->profile,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
}
static inline unsigned world_info_check(const WorldInfo *m){
    return crc32_data(m,offsetof(WorldInfo,check));
}
static inline int world_info_read(int dir,const char *file,WorldInfo *w){
    int fd=openat(dir,file,O_NOFOLLOW|O_RDONLY|O_NONBLOCK|O_CLOEXEC);
    if(fd<0)return 0;
    struct stat st;
    int ok=!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_size==sizeof *w&&
            read(fd,w,sizeof *w)==sizeof *w;
    close(fd);
    if(!ok||descriptor_generator(w->version)<0||!w->id||
       w->creative>1||w->check!=world_info_check(w)||!w->title[0]||
       w->title[sizeof w->title-1])return 0;
    char expected[32];snprintf(expected,sizeof expected,"world-%08x.mcw",w->id);
    if(strcmp(expected,file))return 0;
    for(const char *s=w->title;*s;s++)if(*s<32||*s>126)return 0;
    return 1;
}
static inline int world_features(const Game *g,uint32_t seed,int *nests,int *cities){
    if(nests)*nests=0;
    if(cities)*cities=0;
    /* The existing in-memory survey has no disk profile and tests SDW1. */
    if(!g->profile[0])return 1;
    const char *s=g->slot_prefix;
    if(s[0]!='w'||strspn(s+1,"0123456789abcdef")!=8||s[9]!='-'||s[10])return -1;
    int dir=world_dir(g);
    if(dir<0)return -1;
    char file[32];snprintf(file,sizeof file,"world-%.8s.mcw",s+1);
    WorldInfo w;
    int ok=world_info_read(dir,file,&w);
    close(dir);
    if(!ok||w.seed!=seed||w.creative!=(unsigned)g->creative)return -1;
    if(nests)*nests=w.version==WORLD_ORCHARD||w.version==WORLD_ORCHARD_OPEN||
                    w.version==WORLD_CITY||w.version==WORLD_CITY_OPEN;
    if(cities)*cities=w.version==WORLD_CITY;
    return descriptor_generator(w.version);
}
static inline int world_generation(const Game *g,uint32_t seed){
    return world_features(g,seed,NULL,NULL);
}
#endif
