/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A world consists of a seed, the player's save and checksummed column
 * deltas. Logical coordinates follow the camera. Only 6x6 columns plus
 * the LRU fringe are normally resident. Shifting never copies block data. */
#include "stream_entities.h"
#include "world_info.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
enum { SIDE=LAND_WIDTH*16, MID=SIDE/2, HALF_GRID=LAND_WIDTH/2,
       LIMIT_XZ=16000000, FORMAT=0x3243434d, WILD_FORMAT=0x3343434d };
static unsigned column_version(const Land *l){
    switch(l->natural){
    case LAND_CLIMATE:case LAND_WILDERNESS:case LAND_VOID:case LAND_LEVEL:
        return 0x3643434du+((unsigned)(l->natural-LAND_CLIMATE)<<24);
    case LAND_FLAT:return 0x3543434d;
    case LAND_OPEN:return 0x3443434d;
    case LAND_WILD:return WILD_FORMAT;
    default:return FORMAT;
    }
}
typedef struct {
    uint32_t magic,catalog,seed;
    int32_t cx,cz;
    uint16_t n,s,g,d;
    uint32_t crc;
} Header;
typedef struct {uint16_t address,kind;} Delta;
/* The new columns have up to 98,304 nodes. Split sorted edits into
 * two 192-row bands so a block change still costs four bytes. There is
 * one header for both bands and all object state, committed atomically. */
enum { BAND_SIZE=192*256 };
typedef struct {uint16_t count,height; } Upper;
_Static_assert(sizeof(Upper)==4&&2*BAND_SIZE==LAND_TALL*256,"column bands");
_Static_assert(sizeof(Header)==32&&sizeof(Delta)==4,"column disk layout");
static unsigned digest(const Header *h,size_t n){
    return dice(crc32_data(h,offsetof(Header,crc)))^crc32_data(h+1,n-sizeof *h);
}
static int file_name(const Land *l,const LandCell *c,char *path){
    if(!*l->path)return -1;
    return snprintf(path,PATH_MAX,"%s.%d.%d.mcc",l->path,c->cx,c->cz)<PATH_MAX?0:-1;
}
static int belongs(const Level *w,int pos,int first){
    return ((unsigned)pos-1u-(unsigned)first)<(unsigned)column_size(w);
}
static int store_column(Level *w,int index){
    Land *l=w->land;LandCell *c=&l->cell[index];
    if(!c->used)return 0;
    /* Every eviction passes here, as does a save that clears dirty.
     * A placement, piston, door, etc. can occupy any altitude. */
    if(c->dirty)l->air[index]=0;
    int size=column_size(w),first=index*size;
    int split=l->natural>=LAND_CLIMATE;
    int ns=0,ng=0,nd=0;
    for(int i=0;i<MAX_STORES;i++)ns+=belongs(w,w->stores[i].pos,first);
    for(int i=0;i<MAX_GROW;i++)ng+=belongs(w,w->growth[i].pos,first);
    for(int i=0;i<MAX_DEVICES;i++)nd+=belongs(w,w->devices[i].pos,first);
    if(!c->dirty&&!c->meta&&!ns&&!ng&&!nd)return 0;
    char path[PATH_MAX];
    if(file_name(l,c,path))return -1;
    int n=0,below=0;
    const uint8_t *bits=w->changed+(first>>3);
    for(int i=0;i<size/8;i++){
        if(i==BAND_SIZE/8)below=n;
        for(unsigned b=bits[i];b;b&=b-1)n++;
    }
    if(size<=BAND_SIZE)below=n;
    size_t bytes=sizeof(Header)+(split?sizeof(Upper):0)+n*sizeof(Delta)+ns*sizeof(Store)+ng*sizeof(Growth)+nd*sizeof(Device);
    Header *h=calloc(1,bytes);if(!h)return -1;
    *h=(Header){column_version(l),CATALOG_ID,w->seed,c->cx,c->cz,below,ns,ng,nd,0};
    Upper *u=(Upper*)(h+1);
    if(split)*u=(Upper){n-below,w->h};
    Delta *p=(Delta*)(u+split);
    for(int i=0;i<size/8;i++)for(unsigned b=bits[i];b;b&=b-1){
        int j=i*8+__builtin_ctz(b);
        *p++=(Delta){j<BAND_SIZE?j:j-BAND_SIZE,packed_node(w,first+j)};
    }
    Store *st=(Store*)p;
    for(int i=0;i<MAX_STORES;i++)if(belongs(w,w->stores[i].pos,first)){
        *st=w->stores[i];st->pos-=first;st++;
    }
    Growth *gt=(Growth*)st;
    for(int i=0;i<MAX_GROW;i++)if(belongs(w,w->growth[i].pos,first)){
        *gt=w->growth[i];gt->pos-=first;gt++;
    }
    Device *dt=(Device*)gt;
    for(int i=0;i<MAX_DEVICES;i++)if(belongs(w,w->devices[i].pos,first)){
        *dt=w->devices[i];dt->pos-=first;dt++;
    }
    h->crc=digest(h,bytes);
    if((!c->checksum||c->checksum!=h->crc)){
        if(atomic_file(path,h,bytes)){free(h);return -1;}
        l->writes++;c->checksum=h->crc;
    }
    c->meta=!!(ns||ng||nd);c->dirty=0;free(h);
    return 0;
}
int frontier_store(Game *g){
    Level *w=g->world;Land *l=w->land;
    if(!l)return 0;
    if(l->failed)return -1;
    for(int i=0;i<LAND_CELLS;i++)if(store_column(w,i))return -1;
    return 0;
}
static int load_delta(Level *w,int index,const Header *h,size_t bytes){
    Land *l=w->land;LandCell *c=&l->cell[index];
    int size=column_size(w),split=l->natural>=LAND_CLIMATE;
    size_t start=sizeof *h+(split?sizeof(Upper):0);
    if(bytes<start||h->magic!=column_version(l)||h->catalog!=CATALOG_ID||h->seed!=w->seed||
       h->cx!=c->cx||h->cz!=c->cz||h->n>BAND_SIZE||h->s>MAX_STORES||
       h->g>MAX_GROW||h->d>MAX_DEVICES)return -1;
    const Upper *u=(const Upper*)(h+1);
    if(split&&(u->height!=w->h||u->count>BAND_SIZE))return -1;
    int count=h->n+(split?u->count:0);
    if(count)l->air[index]=0;
    if(count>size||bytes!=start+count*sizeof(Delta)+h->s*sizeof(Store)+
       h->g*sizeof(Growth)+h->d*sizeof(Device)||h->crc!=digest(h,bytes))return -1;
    const Delta *d=(const Delta*)(u+split);
    const Store *s=(const Store*)(d+count);
    const Growth *gt=(const Growth*)(s+h->s);
    const Device *dt=(const Device*)(gt+h->g);
    int ns=0,ng=0,nd=0,first=index*size;
    for(int i=0;i<MAX_STORES;i++)ns+=!w->stores[i].pos;
    for(int i=0;i<MAX_GROW;i++)ng+=!w->growth[i].pos;
    for(int i=0;i<MAX_DEVICES;i++)nd+=!w->devices[i].pos;
    if(ns<h->s||ng<h->g||nd<h->d)return -1;
    for(int i=0;i<count;i++)if(d[i].address>=BAND_SIZE||
        d[i].address+(i>=h->n?BAND_SIZE:0)>=size||
        (i&&i!=h->n&&d[i].address<=d[i-1].address)||!legal_shape(d[i].kind))return -1;
    for(int i=0;i<h->s;i++){
        if(!belongs(w,s[i].pos,0)||s[i].recipe>=ITEMS||s[i].progress>=200||
           (s[i].has_xp&&(!s[i].xp_twentieths||s[i].xp_twentieths>MAX_FURNACE_CREDIT)))return -1;
        for(int j=0;j<27;j++)if(!valid_stack(s[i].cells[j]))return -1;
    }
    for(int i=0;i<h->g;i++)if(!belongs(w,gt[i].pos,0))return -1;
    for(int i=0;i<h->d;i++)if(!belongs(w,dt[i].pos,0)||dt[i].face>5||dt[i].signal>15)return -1;
    for(int i=0;i<count;i++){
        int at=first+d[i].address+(i>=h->n?BAND_SIZE:0);
        if(!set_heading(&w->orient,at,d[i].kind>>12))return -1;
        w->blocks[at]=d[i].kind&KIND_MASK;w->changed[at>>3]|=1u<<(at&7);
        if(liquid(w->blocks[at]))flow_restore(w,at);
    }
    for(int i=0,k=0;i<h->s;i++){
        while(w->stores[k].pos)k++;
        w->stores[k]=s[i];w->stores[k].pos+=first;
        if(!s[i].has_xp)w->stores[k].xp_twentieths=0;
        w->light_at[k]=0;w->displays.valid=0;
    }
    for(int i=0,k=0;i<h->g;i++){
        while(w->growth[k].pos)k++;
        w->growth[k]=gt[i];w->growth[k].pos+=first;
    }
    for(int i=0,k=0;i<h->d;i++){
        while(w->devices[k].pos)k++;
        w->devices[k]=dt[i];w->devices[k].pos+=first;
    }
    c->meta=!!(h->s||h->g||h->d);c->checksum=h->crc;l->reads++;return 0;
}
static int load_column(Level *w,int i){
    Land *l=w->land;LandCell *c=&l->cell[i];char path[PATH_MAX];
    if(l->natural>=LAND_CLIMATE){
        int size=column_size(w),first=i*size;
        Kind *p=w->blocks+first;
        int outside=c->cx< -(WORLD_EDGE/16)||c->cx>=WORLD_EDGE/16||
                    c->cz< -(WORLD_EDGE/16)||c->cz>=WORLD_EDGE/16;
        if(outside){
            memset(p,0,(size_t)size*sizeof *p);
            return 0;
        }
        if(w->region){
            if(dimension_column(p,w->h,0,w->region,w->seed,c->cx,c->cz))return -1;
            if(l->cities&&spire_column(w,i))return -1;
        }else if(l->natural==LAND_LEVEL){
            memset(p,0,(size_t)size*sizeof *p);
            for(int j=0;j<256;j++){
                p[j]=BEDROCK;p[256+j]=p[512+j]=SOIL;p[768+j]=GRASS;
            }
        }else if(l->natural==LAND_VOID){
            /* A single 33-square starting platform. No repeated islands. */
            memset(p,0,(size_t)size*sizeof *p);
            if(c->cx>=-1&&c->cx<=1&&c->cz>=-1&&c->cz<=1)
                for(int j=0;j<256;j++){
                    int x=16*c->cx+(j&15),z=16*c->cz+(j>>4);
                    if(abs(x)<=16&&abs(z)<=16)p[128*256+j]=x||z?STONE:COBBLE;
                }
        }else if(climate_refill(w,i))return -1;
    }else if(l->natural==LAND_FLAT){
        Kind *p=w->blocks+i*COLUMN_SIZE;
        memset(p,0,COLUMN_SIZE*sizeof *p);
        for(int j=0;j<256;j++){
            p[j]=BEDROCK;p[256+j]=p[512+j]=SOIL;p[768+j]=GRASS;
        }
    }else if(l->natural==LAND_OPEN){
        int first=i*COLUMN_SIZE;
        if(open_column(w->blocks+first,&w->orient,first,w->seed,c->cx,c->cz))return -1;
    }else if(l->natural==LAND_WILD){
        int first=i*COLUMN_SIZE;
        if(wild_column(w->blocks+first,&w->orient,first,w->seed,c->cx,c->cz))return -1;
    }else if(l->natural)natural_column(w->blocks+i*COLUMN_SIZE,w->seed,c->cx,c->cz);
    else terrain_column(w->blocks+i*COLUMN_SIZE,w->seed,c->cx,c->cz);
    if(!w->region&&generated_structures(l)&&trial_overlay(w,i,c->cx,c->cz))return -1;
    l->created++;
    if(!*l->path)return 0;
    if(file_name(l,c,path))return -1;
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    if(fd<0)return errno==ENOENT?0:-1;
    struct stat st;
    size_t cap=sizeof(Header)+sizeof(Upper)+sizeof(Delta)*column_size(w)+
               sizeof(w->stores)+sizeof(w->growth)+sizeof(w->devices);
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<(off_t)sizeof(Header)||st.st_size>(off_t)cap){
        close(fd);return -1;
    }
    void *mem=mmap(NULL,st.st_size,PROT_READ,MAP_PRIVATE,fd,0);
    close(fd);if(mem==MAP_FAILED)return -1;
    int ok=load_delta(w,i,mem,st.st_size);
    munmap(mem,st.st_size);return ok;
}
static void clear_mesh(Level *w,int i){
    for(int j=i*w->ny;j<(i+1)*w->ny;j++){
        Chunk *m=&w->chunks[j];if(m->state)release_chunk(w,m);
        unsigned bit=1u<<(j&31);
        if(w->pending[j>>5]&bit){w->pending[j>>5]&=~bit;w->pending_count--;}
    }
}
static void discard(Game *g,int i){
    Level *w=g->world;Land *l=w->land;
    int first=i*column_size(w);
    clear_mesh(w,i);
    l->ship_frame[i]=0;
    forget_range(&w->orient,first,column_size(w));
    /* A retained generated ceiling certifies a pristine slot. Every
     * marked edit clears it in store_column, even if saved earlier,
     * and load_delta clears it before restoring any saved nodes.
     * Avoid faulting in 12 KiB of already-zero change bits per slot. */
    if(!l->air[i])memset(w->changed+(first>>3),0,(unsigned)column_size(w)>>3);
    for(int j=0;j<MAX_STORES;j++)if(belongs(w,w->stores[j].pos,first)){
        w->stores[j]=(Store){0};w->light_at[j]=0;w->displays.valid=0;
    }
    for(int j=0;j<MAX_GROW;j++)if(belongs(w,w->growth[j].pos,first))w->growth[j]=(Growth){0};
    for(int j=0;j<MAX_DEVICES;j++)if(belongs(w,w->devices[j].pos,first))w->devices[j]=(Device){0};
    for(int j=0;j<FLOW_LIMIT;j++)if(belongs(w,w->flows[j].pos,first))w->flows[j].pos=0;
    for(int j=0;j<MAX_CITIZENS;j++){
        Citizen *c=&g->villagers[j];
        if(belongs(w,c->bed,first))c->bed=0;
        if(belongs(w,c->work,first))c->work=0;
        if(belongs(w,c->door,first))c->door=0;
    }
    for(int j=0;j<LAND_CELLS;j++)if(l->slot[j]==i+1)l->slot[j]=0;
    l->cell[i]=(LandCell){0};l->evictions++;l->loaded--;
}
static int acquire(Game *g,int x,int z){
    Level *w=g->world;Land *l=w->land;
    int at=x+z*LAND_WIDTH;
    if(l->slot[at])return 0;
    int slot=-1,old=-1;
    unsigned age=0;
    for(int i=0;i<LAND_CELLS;i++){
        LandCell *c=&l->cell[i];
        if(!c->used){if(slot<0)slot=i;continue;}
        if(!c->wanted&&(old<0||l->serial-c->touched>age)){old=i;age=l->serial-c->touched;}
    }
    if(l->loaded>=l->limit||slot<0)slot=old;
    if(slot<0)return -1;
    LandCell *c=&l->cell[slot];
    if(c->used){
        if(store_column(w,slot))return -1;
        discard(g,slot);
    }
    *c=(LandCell){.cx=(l->ox>>4)+x,.cz=(l->oz>>4)+z,.touched=++l->serial,.used=1,.wanted=1};
    if(load_column(w,slot))return -1;
    l->slot[at]=slot+1;l->loaded++;w->wiring.topology=1;
    /* A formerly empty neighbour can change boundary faces. These are
     * cold fringe cells. Drop stale geometry before it enters the view. */
    static const int dx[]={-1,1,0,0},dz[]={0,0,-1,1};
    for(int i=0;i<4;i++){
        int a=x+dx[i],b=z+dz[i];
        if((unsigned)a>=LAND_WIDTH||(unsigned)b>=LAND_WIDTH)continue;
        int n=column(w,a,b);
        if(n>=0&&l->cell[n].adjacent&(1u<<(i^1))){
            clear_mesh(w,n);l->cell[n].adjacent&=~(1u<<(i^1));
        }
    }
    return 0;
}
static void touch_required(Land *l,int r){
    for(int i=0;i<LAND_CELLS;i++){
        LandCell *c=l->cell+i;if(!c->used)continue;
        int x=c->cx-(l->ox>>4),z=c->cz-(l->oz>>4);
        c->wanted=0;
        if((unsigned)x>=LAND_WIDTH||(unsigned)z>=LAND_WIDTH)continue;
        l->slot[z*LAND_WIDTH+x]=i+1;
        if((unsigned)(x-HALF_GRID+r)<(unsigned)(2*r)&&(unsigned)(z-HALF_GRID+r)<(unsigned)(2*r)){
            c->wanted=1;c->touched=++l->serial;l->hits++;
        }
    }
}
static int shift(Vec *at,int dx,int dz){
    if(abs(dx)>=SIDE||abs(dz)>=SIDE)return 0;
    at->x-=UNIT(dx);at->z-=UNIT(dz);
    return (unsigned)at->x<UNIT(SIDE)&&(unsigned)at->z<UNIT(SIDE);
}
static void translate(Game *g,int x,int z){
    int dx=x-g->extra.ox,dz=z-g->extra.oz;
    if(!dx&&!dz)return;
    shift(&g->player.at,dx,dz);
    if(g->casting&&!shift(&g->cast_at,dx,dz))g->casting=g->hook=0;
    if(g->reel_left&&!shift(&g->reel_at,dx,dz))g->reel_left=0;
    for(int j=0;j<MAX_FALLEN;j++){
        Mob *body=&g->fallen[j].body;
        if(body->type&&!shift(&body->at,dx,dz))body->type=0;
    }
    for(unsigned i=0;i<g->chips;){
        if(shift(&g->chip[i].at,dx,dz))i++;
        else g->chip[i]=g->chip[--g->chips];
    }
    for(int i=0;i<MAX_MOBS;i++){
        if(g->impacts[i].step>1)shift(&g->impacts[i].before,dx,dz);
        Mob *m=&g->mobs[i];if(m->type&&!shift(&m->at,dx,dz)){*m=(Mob){0};g->animal[i]=(Animal){0};g->trials.owner[i]=0;}
    }
    for(int i=0;i<MAX_DROPS;i++){
        Drop *d=&g->drops[i];if(d->stack.kind&&!shift(&d->at,dx,dz))retire_drop(g,d);
    }
    for(int i=0;i<MAX_FLYING;i++){
        Flying *f=g->flying+i;
        if(f->life&&!shift(&f->at,dx,dz)){
            if(f->state==FL_TRIDENT)return_gear(g,f,1);
            *f=(Flying){0};
        }
    }
    for(int i=0;i<MAX_RIDES;i++){
        Ride *r=&g->extra.rides[i];if(!r->kind)continue;
        Vec p=r->at;
        if(shift(&p,x-r->origin_x,z-r->origin_z)){r->at=p;r->origin_x=x;r->origin_z=z;}
    }
    g->extra.ox=x;g->extra.oz=z;
    if(g->aim.valid){
        g->aim.x-=dx;g->aim.px-=dx;g->aim.z-=dz;g->aim.pz-=dz;
        if(!within(g->world,g->aim.x,g->aim.y,g->aim.z))g->aim=(Aim){0};
    }
}
static int load_error(Game *g){
    g->world->land->failed=1;g->save_ok=0;
    fprintf(stderr,"World data unavailable. Existing saves protected.\n");
    return -1;
}
static int radius(const Game *g){return limit((g->range+19+15)>>4,3,HALF_GRID);}
int frontier_center(Game *g,int x,int z){
    Land *l=g->world->land;
    if(!l||l->failed||((x|z)&15))return -1;
    int low=l->natural>=LAND_CLIMATE?-WORLD_PAD:-LIMIT_XZ;
    int high=l->natural>=LAND_CLIMATE?WORLD_EDGE-MID:LIMIT_XZ;
    if(x<low||z<low||x>high||z>high)return -1;
    int r=radius(g);
    if(pause_entities(g,x,z,r)){
        last_message(g,"Cannot unload animals or items. Save and return home.");
        return -1;
    }
    if(r<HALF_GRID&&l->approach){free(l->approach);l->approach=NULL;}
    l->ox=x;l->oz=z;l->radius=r;l->limit=limit(4*r*r+4*r+4,52,100);
    memset(l->slot,0,sizeof l->slot);touch_required(l,r);
    for(int j=HALF_GRID-r;j<HALF_GRID+r;j++)for(int i=HALF_GRID-r;i<HALF_GRID+r;i++)
        if(acquire(g,i,j))return load_error(g);
    g->world->wiring.topology=1;translate(g,x,z);resume_entities(g);
    g->dirty=1;g->world->stamp++;
    return 0;
}
int frontier_step(Game *g,int ahead){
    Land *l=g->world->land;if(!l||l->remote)return 0;
    if(l->failed)return -1;
    int x=(g->player.at.x>>16)-MID,z=(g->player.at.z>>16)-MID;
    /* With ten columns visible at the maximum setting, crossing the
     * midpoint immediately evicts the opposite edge. Leave room for a
     * short backward step so the same ten columns don't swap every
     * time the player crosses the same line. The farthest patch centre
     * is range + 6, plus 4 to its edge and 4 for a trailing camera. */
    int rnow=radius(g);
    int margin=l->natural>=LAND_CLIMATE?limit(16*rnow-g->range-15,8,12):8;
    if(x< -margin||x>=margin||z< -margin||z>=margin||l->radius!=rnow){
        int ox=l->ox+(x< -margin?-16:x>=margin?16:0),oz=l->oz+(z< -margin?-16:z>=margin?16:0);
        if(l->natural>=LAND_CLIMATE){
            ox=limit(ox,-WORLD_PAD,WORLD_EDGE-MID);oz=limit(oz,-WORLD_PAD,WORLD_EDGE-MID);
            if(ox==l->ox&&oz==l->oz&&l->radius==radius(g))return 0;
        }
        if(frontier_center(g,ox,oz))return -1;
        return 0;
    }
    if(ahead&&l->retry_wake&&!(g->ticks&15))resume_entities(g);
    if(!ahead)return 0;
    if(l->radius==HALF_GRID){
        /* Every slot is occupied. Predict only seed samples up to one
         * second ahead. A slow step also warms the last three blocks.
         * Never evict a resident, touch the SD card or change its age. */
        if(!g->world->region&&(l->natural==LAND_CLIMATE||l->natural==LAND_WILDERNESS)){
            Fx px=g->player.at.x-UNIT(MID)+g->motion_x;
            Fx pz=g->player.at.z-UNIT(MID)+g->motion_z;
            int sx=px>=UNIT(margin)?1:px< -UNIT(margin)?-1:x>=9?1:x< -9?-1:0;
            int sz=pz>=UNIT(margin)?1:pz< -UNIT(margin)?-1:z>=9?1:z< -9?-1:0;
            if(sx||sz)climate_approach(l,g->world->seed,sx,sz);
        }
        return 0;
    }
    /* Prefetch at most one incoming column per call. An immediate reversal
     * hits the most recently used fringe, without touching the SD card. */
    int a=x< -1?-1:x>0?1:0,b=z< -1?-1:z>0?1:0;
    if(!a&&!b)return 0;
    int r=l->radius;
    for(int j=HALF_GRID-r+b;j<HALF_GRID+r+b;j++)for(int i=HALF_GRID-r+a;i<HALF_GRID+r+a;i++){
        if(l->slot[j*LAND_WIDTH+i])continue;
        if(acquire(g,i,j))return load_error(g);
        l->cell[column(g->world,i,j)].wanted=0;
        return 0;
    }
    return 0;
}
void frontier_home(Game *g){
    if(g->world->land){g->extra.home_x=g->extra.ox;g->extra.home_z=g->extra.oz;}
}
int frontier_return(Game *g){
    if(g->world->land&&g->world->region)return frontier_center(g,g->world->region==END?48:16,16);
    return g->world->land?frontier_center(g,g->extra.home_x,g->extra.home_z):0;
}
void natural_origin(unsigned seed,int *ox,int *oz){
    int x=0,z=0;
    unsigned pick=dice(seed^0xa7d950abu);
    for(int i=0;i<96;i++){
        pick=dice(pick+0x9e3779b9u);
        int a=((int)(pick%31)-15)*16,b=((int)((pick>>12)%31)-15)*16;
        int u,v;settlement(seed,a,b,&u,&v);
        if(abs(u)<36&&abs(v)<36)continue;
        int y=natural_height(seed,a,b);
        if(y<33||y>61||abs(natural_height(seed,a+3,b)-y)>3||
                abs(natural_height(seed,a,b+3)-y)>3)continue;
        x=a;z=b;break;
    }
    *ox=x;*oz=z;
}
static int rolling_world(Game *g,unsigned seed,int version,int region,int nests,int cities){
    static const uint32_t salts[]={0x10f1bcd9u,0x917ca2e4u,0xc1de076bu,0x86a16be9u,
                                   0x6342e1f8u,0x866df52cu,0x99abc7b6u,0x0e541af1u,0x63332af1u};
    Level *w=g->world;
    if((unsigned)version>LAND_LEVEL||(region&&version<LAND_CLIMATE))return -1;
    int height=region?256:version>=LAND_CLIMATE?LAND_TALL:LAND_HEIGHT;
    unsigned prior=scene?worker.borrowed:0;
    if(allocate_world(w,SIDE,height,SIDE))return -1;
    Land *l=calloc(1,sizeof *l);if(!l)return -1;
    /* Unborrowed pages are still blank, as is a new private calloc.
     * The title scene dirties just two physical columns. Treat even
     * partially used columns as unknown, including after a failed load. */
    if(!region&&(version==LAND_CLIMATE||version==LAND_WILDERNESS)){
        unsigned first=(prior+LAND_TALL*256-1)/(LAND_TALL*256);
        for(unsigned i=first;i<LAND_CELLS;i++)l->air[i]=1;
    }
    w->land=l;w->seed=seed;w->region=region;l->natural=version;l->nests=nests;
    l->cities=cities&&region==END;
    w->base_crc=dice(seed^(region==NETHER?0x37868d92u:region==END?0x5d6c2b18u:salts[version]));
    const char *name=region==NETHER?"nether":region==END?"end":"land";
    if(*g->profile&&snprintf(l->path,sizeof l->path,"%s/%s%s-%08x-%c",g->profile,g->slot_prefix,name,
        seed,g->creative?'c':'s')>=(int)sizeof l->path)return -1;
    /* A returning player can be millions of blocks from spawn. The save
     * reader will verify the checkpoint before requesting any columns. */
    if(g->resume_land)return 0;
    int x=0,z=0;
    if(region){x=region==END?128:96;z=96;}
    else if(version==LAND_CLIMATE||version==LAND_WILDERNESS)
        climate_origin(seed,generated_structures(l),&x,&z);
    else if(version&&version!=LAND_FLAT&&version<LAND_CLIMATE)natural_origin(seed,&x,&z);
    g->extra.ox=x-MID;g->extra.oz=z-MID;
    if(!region)frontier_home(g);
    return frontier_center(g,x-MID,z-MID);
}
int frontier_start(Game *g,uint32_t seed){
    int nests=0;
    int v=*g->slot_prefix?world_features(g,seed,&nests,NULL):0;
    if(*g->slot_prefix&&v<1)return -1;
    return rolling_world(g,seed,v,OVERWORLD,nests,0);
}
int frontier_dimension(Game *g,int region,unsigned seed,int version,int cities){
    if(region!=NETHER&&region!=END)return -1;
    return rolling_world(g,seed,version,region,0,cities);
}
