/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Optional world-library data. Corruption here cannot make an original
 * world, inventory or terrain unreadable. All names are numeric identities. */
#include "play.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { CARD_VERSION=0x31445243 };
static void card_name(char *s,const WorldCard *c){
    snprintf(s,56,"card-%08x-%u-%08x-%c.mci",c->id,c->map,c->seed,c->creative?'c':'s');
}
static uint32_t card_crc(const WorldCard *c){
    return crc32_data(c,offsetof(WorldCard,checksum));
}
static int clean(const WorldCard *c){
    if(c->magic!=CARD_VERSION||c->map>=MAP_COUNT||c->creative>1||c->region>=REGIONS||
        c->difficulty>=LEVELS_GAME||(c->flags&~15u)||c->title[sizeof c->title-1])return 0;
    for(const char *p=c->title;*p;p++)if(*p<32||*p>126)return 0;
    return 1;
}
int card_load(int dir,WorldCard *c,unsigned id,unsigned map,unsigned seed,int build_mode){
    *c=(WorldCard){.magic=CARD_VERSION,.id=id,.map=map,.seed=map<MAP_SEEDED?0:seed,.creative=build_mode};
    if(dir<0||!clean(c))goto error;
    char name[56];card_name(name,c);
    int fd=openat(dir,name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if(fd<0){if(errno==ENOENT)return 0;goto error;}
    struct stat st;WorldCard v;
    int ok=!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_size==sizeof v&&read(fd,&v,sizeof v)==sizeof v;
    close(fd);
    if(!ok||!clean(&v)||v.id!=id||v.map!=map||v.seed!=c->seed||v.creative!=(unsigned)build_mode||
       v.checksum!=card_crc(&v))goto error;
    *c=v;return 1;
error:
    c->magic=0;return -1;
}
int card_store(int dir,WorldCard *c){
    WorldCard on_disk;
    if(!clean(c))return -1;
    int exists=card_load(dir,&on_disk,c->id,c->map,c->seed,c->creative);
    if(exists<0||c->checksum!=on_disk.checksum)return -1;
    char name[56],tmp[84];card_name(name,c);
    snprintf(tmp,sizeof tmp,".%s-%d",name,(int)getpid());
    int fd=openat(dir,tmp,O_WRONLY|O_NOFOLLOW|O_CREAT|O_CLOEXEC|O_EXCL,0600);
    if(fd<0)return -1;
    WorldCard v=*c;v.checksum=card_crc(&v);
    int ok=write(fd,&v,sizeof v)==sizeof v&&!fsync(fd);
    if(close(fd)||!ok||renameat(dir,tmp,dir,name)){
        unlinkat(dir,tmp,0);return -1;
    }
    *c=v;return fsync(dir);
}

/* A bonus chest must have support, two empty spaces and no neighboring
 * chest. Never combine with another container or replace a plant. */
static int bonus_chest(Game *g){
    int px=g->player.at.x>>16,pz=g->player.at.z>>16,py=(g->player.at.y-EYE+HALF)>>16;
    Level *w=g->world;
    static const int8_t offsets[][2]={{0,2},{-2,0},{2,0},{0,-2},{2,2},{-2,2},{-2,-2},{2,-2}};
    int turn=((g->player.yaw+512)>>10)&3;
    for(int radius=0;radius<3;radius++)for(int i=0;i<8;i++){
        int a=(i+turn)&3;
        int dx=offsets[a+(i&4)][0],dz=offsets[a+(i&4)][1];
        int x=px+dx*(2+radius)/2,z=pz+dz*(2+radius)/2;
        for(int j=0;j<5;j++){
            int y=py+(j&1?-(j+1)/2:j/2);
            if(!within(w,x,y+1,z)||y<=0||block(w,x,y,z)||block(w,x,y+1,z))continue;
            Kind base=block(w,x,y-1,z);
            if(!solid(base)||liquid(base)||item[base].flags&LEAF)continue;
            if(coffer(block(w,x-1,y,z))||coffer(block(w,x+1,y,z))||
               coffer(block(w,x,y,z-1))||coffer(block(w,x,y,z+1)))continue;
            int pos=address(w,x,y,z);
            if(store_at(w,pos,0)>=0)continue;
            int slot=store_at(w,pos,1);
            if(slot<0)return 0;
            if(!place(w,x,y,z,CHEST)){w->stores[slot]=(Store){0};continue;}
            Store *s=w->stores+slot;
            const Kind kit[]={AXE_WOOD,PICK_WOOD,BREAD,STICK,APPLE,TORCH,WOOD,SAPLING};
            const int sizes[]={1,1,3,4,2,6,3,1};
            unsigned k=dice(g->seed^0xb0ab1eu);
            for(int n=0;n<8;n++)s->cells[(k%27+n*11)%27]=(Stack){.kind=kit[n],.n=sizes[n]};
            g->auto_save=1;return 1;
        }
    }
    return 0;
}
void card_begin(Game *g,int map,int fresh){
    unsigned id=0;
    if(*g->slot_prefix&&sscanf(g->slot_prefix,"w%8x-",&id)!=1)return;
    int d=open(g->profile,O_DIRECTORY|O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    int r=card_load(d,&g->card,id,map,g->seed,g->creative);
    if(d>=0)close(d);
    if(r<0)return;
    apply_difficulty(g);
    if(fresh&&id&&!g->region&&(g->card.flags&CARD_START))bonus_chest(g);
}
void card_capture(Game *g,const uint16_t *image){
    WorldCard *c=&g->card;
    if(!c->magic||!g->world_ready||!image||net_online()||g->mode==RUN_BENCH)return;
    /* The central 192x192 square excludes all status and inventory slots.
     * Four samples per box mean thin rails and branches remain recognizable. */
    for(int y=0;y<CARD_EDGE;y++)for(int x=0;x<CARD_EDGE;x++){
        const uint16_t *p=image+(26+y*8)*400+106+x*8;
        unsigned r=0,b=0,v=0;
        for(int i=0;i<4;i++){
            unsigned a=p[(i&1)*4+(i>>1)*1600];
            r+=a>>11;v+=(a>>5)&63;b+=a&31;
        }
        c->photo[y*CARD_EDGE+x]=(uint16_t)((((r+2)>>2)<<11)|(((v+2)>>2)<<5)|((b+2)>>2));
    }
    c->flags|=CARD_PHOTO;g->card_dirty=1;
}
void card_save(Game *g){
    WorldCard *c=&g->card;
    if(!g->card_dirty||!c->magic||!g->save_ok||net_online()||!*g->profile)return;
    c->region=g->region;c->ticks=g->ticks;
    c->x=g->extra.ox+(g->player.at.x>>16);
    c->y=(g->player.at.y-EYE)>>16;
    c->z=g->extra.oz+(g->player.at.z>>16);
    int dir=open(g->profile,O_DIRECTORY|O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(dir<0)return;
    if(!card_store(dir,c))g->card_dirty=0;
    close(dir);
}
