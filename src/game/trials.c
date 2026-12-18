/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Trial chambers. The host bakes three rooms and the weighted Lua tables.
 * Runtime only reads the columns inside this particular 16x16 map cell.
 * All rewards and cooldowns belong to the local character, never to the
 * read-only source data or to a Classic network connection. */
#include "stream_entities.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { PLAIN,USED_SHIELD,BOTTLE_RANK,EQUIPMENT,SPELLBOOK,BURST_BOOK,ARROW_DOSE };
typedef struct {uint8_t first,end;uint16_t total;uint8_t lo,hi;} Roll;
typedef struct {Kind k;uint16_t weight;uint8_t lo,hi,bonus,a,b;} Chance;
typedef struct {int8_t x,y,z;uint16_t code;} Site;
typedef struct {Kind frame[9];uint8_t type,child,total,together,seconds;} Breed;
#include "trial_rooms.inc"
#define LENGTH(a) ((int)(sizeof(a)/sizeof(a[0])))
enum { TRIAL_X=-64,TRIAL_Z=-48,ENTRY_X=5,ENTRY_Z=16,BRICKS=915,CU_BULB=587,LADDER=796 };
static int local_x(int x){return ((x-TRIAL_X+32)&127)-32;}
static int local_z(int z){return ((z-TRIAL_Z+32)&127)-32;}
static uint32_t spatial(unsigned seed,int x,int z,int y){
    return dice(seed^((unsigned)x*0x7feb352du)^((unsigned)z*0x846ca68bu)^((unsigned)y*0x89ad9c17u));
}
static const Breed *cage_type(unsigned seed,int x,int z,int n){
    static const uint8_t start[]={0,3,7,9};
    int t=cages[n].code;
    unsigned key=spatial(seed,x,z,n);
    return breeds+start[t]+(int)(((uint64_t)key*(start[t+1]-start[t]))>>32);
}
void trial_entry(Game *g,int *x,int *z){
    int a=g->extra.ox+(g->player.at.x>>16),b=g->extra.oz+(g->player.at.z>>16);
    *x=a-(((a-TRIAL_X-ENTRY_X+64)&127)-64);
    *z=b-(((b-TRIAL_Z-ENTRY_Z+64)&127)-64);
}
static int install(Kind *p,int first,Orient *a,int x,int y,int z,unsigned code){
    int at=y*256+z*16+x;
    unsigned turn=code>>12;
    if(turn&&(!legal_shape(code)||!set_heading(a,first+at,turn)))return -1;
    p[at]=code&KIND_MASK;
    return 0;
}
int trial_overlay(Level *w,int index,int cx,int cz){
    int X=local_x(cx*16),Z=local_z(cz*16);
    if(X>16||X+15< -9||Z>56||Z+15<0)return 0;
    int first=index*column_size(w);
    Kind *p=w->blocks+first;
    for(int z=0;z<16;z++){
        int depth=z+Z;
        if((unsigned)depth>=57)continue;
        int i=depth/19,r=i==2?56-depth:depth-i*19;
        for(int x=0;x<16;x++){
            int col=i==2?16-X-x:X+x+9;
            if((unsigned)col>=19)continue;
            int key=i*361+19*r+col;
            int y=i==0?7:i==1?3:6;
            for(int j=column_at[key];j<column_at[key+1];j++){
                int k=room_palette[heights[j]>>5],end=y+(heights[j]&31);
                for(;y<end;y++)if(install(p,first,&w->orient,x,y,z,k))return -1;
            }
        }
    }
    for(int i=0;i<LENGTH(cages);i++){
        const Site *s=cages+i;
        int u=s->x-X,v=s->z-Z;
        if(u< -1||u>16||v< -1||v>16)continue;
        const Breed *t=cage_type(w->seed,16*cx+u,16*cz+v,i);
        for(int j=0;j<9;j++){
            int x=u+j%3-1,z=v+j/3-1;
            if((unsigned)x<16&&(unsigned)z<16)p[256*s->y+16*z+x]=t->frame[j];
        }
        if((unsigned)u<16&&(unsigned)v<16)p[256*(s->y+1)+16*v+u]=TRIAL_CAGE;
    }
    /* A dry, climbable shaft joins the low gallery to the surface.
     * Re-evaluate the same center height on either side of a cell edge. */
    int u=ENTRY_X-X,v=ENTRY_Z-Z;
    if(u< -2||u>17||v< -2||v>17)return 0;
    int top=w->h==LAND_TALL?limit(climate_height(w->seed,16*cx+u,16*cz+v,1),SURFACE_SEA+1,LAND_TALL-6):
        w->land&&w->land->natural?limit(natural_height(w->seed,16*cx+u,16*cz+v),32,LAND_HEIGHT-6):
        trial_surface(w->seed,16*cx+u,16*cz+v);
    for(int j=-2;j<=2;j++)for(int i=-2;i<=2;i++){
        int x=u+i,z=v+j;
        if((unsigned)x>=16||(unsigned)z>=16)continue;
        int a=16*z+x,post=abs(j)==2&&abs(i)==2;
        if(post&&w->land&&(w->land->natural==LAND_WILD||w->land->natural==LAND_CLIMATE)){
            /* A new village's resident can share this corner. Keep the
             * path and shaft intact without spawning them atop a lamp. */
            int dx,dz;settlement(w->seed,16*cx+x,16*cz+z,&dx,&dz);
            if(abs(dx)==9&&dz==2)post=0;
        }
        if(!i&&!j){
            for(int y=8;y<=top;y++){p[a+256*y]=LADDER;set_heading(&w->orient,first+a+256*y,0);}
            for(int y=1;y<=3;y++)p[a+256*(top+y)]=AIR;
            continue;
        }
        if(abs(j)+abs(i)==1)for(int y=25;y<top;y++)p[a+256*y]=BRICKS;
        p[256*top+a]=(i+j)&1?BRICKS:562;
        for(int y=1;y<=3;y++)p[256*(top+y)+a]=post?(y==3?CU_BULB:541):AIR;
    }
    return 0;
}
static int uniform(unsigned *seed,int lo,int hi){
    *seed=dice(*seed+0x9e3779b9u);
    return lo+(int)(((uint64_t)*seed*(hi+1-lo))>>32);
}
static Stack reward(const Chance *it,unsigned *seed){
    if(!it->k)return (Stack){0};
    Stack out={.kind=it->k,.n=uniform(seed,it->lo,it->hi)};
    switch(it->bonus){
    case BOTTLE_RANK:out.style=uniform(seed,it->a,it->b);break;
    case USED_SHIELD:out.wear=(item[out.kind].uses*uniform(seed,5000,60000))>>16;break;
    case ARROW_DOSE:out.style=it->a?POTENT:0;break;
    case EQUIPMENT:{
        int power=uniform(seed,it->a,it->b);
        trial_enchant(&out,power,seed);break;
    }
    case SPELLBOOK:{
        int id=book_pool[it->a+uniform(seed,0,it->b-1)];
        add_charm(&out,id,uniform(seed,1,spells[id].cap));break;
    }
    case BURST_BOOK:add_charm(&out,EN_WIND_BURST,1);break;
    default:break;
    }
    return out;
}
static int roll_pile(int table,unsigned *seed,Stack *out){
    const Roll *p=piles+table;
    int total=uniform(seed,p->lo,p->hi),n=0;
    for(int j=0;j<total;j++){
        int v=uniform(seed,0,p->total-1);
        for(int k=p->first;k<p->end;k++){
            const Chance *it=options+k;
            if((v-=it->weight)<0){
                Stack result=reward(it,seed);
                while(result.kind&&result.n){
                    Stack piece=result;
                    piece.n=limit(result.n,1,stack_limit(result.kind));
                    out[n++]=piece;result.n-=piece.n;
                }
                break;
            }
        }
    }
    return n;
}
#include "spire_prizes.inc"
static void spire_supply(Level *w,Store *st,int index){
    Kind k=w->blocks[index];
    if(ship_rack(w,index)){
        st->cells[0]=(Stack){.kind=WINGS,.n=1};
    }else if(k==BREWER){
        st->cells[0]=(Stack){.kind=CITY_HEAL,.style=POTENT,.n=1};
    }else if(chest_base(k)==CHEST){
        int x,y,z;coords(w,index,&x,&y,&z);
        unsigned r=spatial(w->seed^0x724a3bu,x+w->land->ox,z+w->land->oz,y);
        int n=uniform(&r,2,6);
        for(int i=0;i<n;i++){
            int t=uniform(&r,0,CITY_WEIGHT-1);
            for(int j=0;j<LENGTH(spire_prizes);j++){
                const Chance *e=spire_prizes+j;
                if((t-=e->weight)>=0)continue;
                int slot=uniform(&r,0,26);
                while(st->cells[slot].kind)slot=(slot+1)%27;
                st->cells[slot]=reward(e,&r);break;
            }
        }
        if(!uniform(&r,0,14)){
            int slot=uniform(&r,0,26);
            while(st->cells[slot].kind)slot=(slot+1)%27;
            st->cells[slot]=(Stack){.kind=CITY_SPIRE,.n=1};
        }
    }
}
void trial_supply(Level *w,Store *st,int index){
    /* store_at has already ruled out placed or altered blocks. */
    if(w->region==END&&w->land->cities){spire_supply(w,st,index);return;}
    if(w->region||!generated_structures(w->land))return;
    Kind k=w->blocks[index];if(!coffer(k)&&k!=BARREL)return;
    int x,y,z;coords(w,index,&x,&y,&z);x+=w->land->ox;z+=w->land->oz;
    if(k==CHEST&&vault_library(x,y,z)){stock_library(st);return;}
    if(w->land->natural==LAND_CLIMATE&&climate_supply(st,w->seed,x,y,z))return;
    if(w->land->natural==LAND_WILD&&wild_supply(st,w->seed,x,y,z))return;
    int u=local_x(x),v=local_z(z),table=-1;
    for(int i=0;i<LENGTH(treasures);i++){
        const Site *s=treasures+i;
        if(s->x==u&&s->z==v&&s->y==y){table=s->code;break;}
    }
    if(table<0)return;
    unsigned seed=spatial(w->seed,x,z,y);
    Stack drops[27];int n=roll_pile(table,&seed,drops);
    for(int i=0;i<n;i++){
        int j=uniform(&seed,0,26);
        while(st->cells[j].kind)j=(j+1)%27;
        st->cells[j]=drops[i];
    }
}


static int get_record(const Trials *h,int x,int z){
    for(int i=0;i<h->count;i++){
        const Trial *t=h->record+i;
        if(t->cage&&x==t->x&&z==t->z)return i;
    }
    return -1;
}
int trial_height(const Trial *t){return cages[t->cage-1].y+1;}
static int target(const Breed *b,int dark){
    return b->total*(1+(dark&&!(traits[b->type]&UNDEAD)));
}
static void detach(Game *g,int r){
    drop_trial_members(g,r+1);
    for(int i=0;i<MAX_MOBS;i++)if(g->trials.owner[i]==r+1){
        g->trials.owner[i]=0;g->named[i]=0;g->mobs[i]=(Mob){0};g->animal[i]=(Animal){0};
        g->condition[i]=(Condition){0};
    }
}
static int cage_at(int x,int y,int z){
    int u=local_x(x),v=local_z(z);
    for(int i=0;i<LENGTH(cages);i++)if(cages[i].x==u&&cages[i].y+1==y&&cages[i].z==v)return i+1;
    return 0;
}
static int known_vault(int x,int y,int z,int dark){
    int u=local_x(x),v=local_z(z);
    for(int i=0;i<LENGTH(vaults);i++){
        const Site *s=vaults+i;
        if(s->x==u&&s->z==v&&s->y==y&&s->code==(dark?DARK_VAULT:TRIAL_VAULT)+2)return 1;
    }
    return 0;
}
int trial_valid_for(const Trials *s,const Mob *mobs,int bound){
    if(s->count>TRIAL_LIMIT||s->bad>5||s->omen>(s->bad?6000:4500)||(s->bad&&!s->omen))return 0;
    const Ejection *v=&s->vault;
    if(v->n>5||v->dark>1||v->delay>12||v->x< -bound||v->x>bound||
       v->z< -bound||v->z>bound||(v->n&&!known_vault(v->x,v->y,v->z,v->dark)))return 0;
    for(int j=0;j<5;j++)if(!valid_stack(v->drops[j])||(j<v->n)!=!!v->drops[j].kind)return 0;
    for(int j=0;j<s->count;j++){
        const Trial *t=s->record+j;
        if(!t->cage)continue;
        if(t->cage>LENGTH(cages)||t->x< -bound||t->x>bound||t->z< -bound||t->z>bound||
           t->cooldown>1800||t->next>2||t->pulse>8||t->ominous>1||t->won>12||
           t->cage!=cage_at(t->x,trial_height(t),t->z)||get_record(s,t->x,t->z)!=j)return 0;
    }
    for(int i=0;i<MAX_MOBS;i++){
        int r=s->owner[i];
        if(r&&(r>s->count||!s->record[r-1].cage||s->record[r-1].cooldown||
               (mobs[i].type&&mobs[i].type<MOB_TYPES&&!enemy(mobs[i].type))))return 0;
    }
    return 1;
}
static void eject(Game *g){
    Level *w=g->world;Ejection *v=&g->trials.vault;
    if(v->delay&&--v->delay)return;
    int x=v->x-g->extra.ox,y=v->y,z=v->z-g->extra.oz;
    if(!within(w,x,y,z)||address(w,x,y,z)<0)return;
    Kind closed=v->dark?DARK_VAULT:TRIAL_VAULT;
    Vec at={UNIT(x)+HALF,UNIT(y+1)+HALF,UNIT(z)+HALF};
    if(solid(block(w,x,y+1,z)))at.y-=HALF;
    spawn_drop(g,at,v->drops[0]);
    if(--v->n)memmove(v->drops,v->drops+1,sizeof(Stack)*v->n);
    v->drops[v->n]=(Stack){0};v->delay=10;
    if(!v->n){
        if(block(w,x,y,z)==closed+1)place(w,x,y,z,closed);
        *v=(Ejection){0};
    }
    g->auto_save=1;play_sfx(FX_POP);
}
int trial_valid(const Trials *s,const Mob *mobs){
    return trial_valid_for(s,mobs,16100000);
}
int trial_use(Game *g,Aim a){
    Level *w=g->world;if(w->region||!generated_structures(w->land)||!a.valid)return 0;
    Trials *h=&g->trials;
    int x=g->extra.ox+a.x,z=g->extra.oz+a.z;
    if(is_trial(a.kind)){
        int id=cage_at(x,a.y,z);if(!id)return 0;
        int r=get_record(h,x,z);
        char msg[80];
        if(r<0)last_message(g,"Trial spawner - step into its line of sight");
        else{
            const Trial *t=h->record+r;
            const Breed *b=cage_type(w->seed,x,z,id-1);
            if(t->cooldown)snprintf(msg,sizeof msg,"Spawner resting   %u:%02u",t->cooldown/60,t->cooldown%60);
            else snprintf(msg,sizeof msg,"%s trial   %u / %d",t->ominous?"Ominous":"Combat",t->won,target(b,t->ominous));
            last_message(g,msg);
        }
        return 1;
    }
    if(!is_vault(a.kind))return 0;
    int dark=a.kind<TRIAL_VAULT;
    if(!known_vault(x,a.y,z,dark))return 0;
    Kind closed=dark?DARK_VAULT:TRIAL_VAULT;
    if(a.kind==closed){last_message(g,"Already unlocked");return 1;}
    if(h->vault.n||a.kind!=closed+2){last_message(g,"Wait for the last item");return 1;}
    if(selected(g)->kind!=(dark?DARK_KEY:TRIAL_KEY)){
        last_message(g,dark?"Ominous trial key required":"Trial key required");return 1;
    }
    Ejection payout={.x=x,.z=z,.y=a.y,.dark=dark,.delay=8};
    unsigned seed=spatial(w->seed,x,z,a.y^0x503);
    for(int j=0;j<3;j++){
        int n=roll_pile((dark?TAKE_OMINOUS:TAKE_VAULT)+j,&seed,payout.drops+payout.n);
        payout.n+=n;
    }
    if(!payout.n||!place(w,a.x,a.y,a.z,closed+1))return 1;
    if(!g->creative)take(selected(g),1);
    h->vault=payout;g->swing=6;g->auto_save=1;
    play_sfx(FX_DOOR);attain(g,dark?DARK_VAULT_OPEN:UNLOCKED);
    return 1;
}
static int distance2(const Game *g,int x,int y,int z){
    int dx=(g->player.at.x>>16)-x,dy=(g->player.at.y>>16)-y,dz=(g->player.at.z>>16)-z;
    if(abs(dx)>20||abs(dz)>20||abs(dy)>20)return INT_MAX;
    dx=(g->player.at.x>>8)-(x*256+128);dz=(g->player.at.z>>8)-(z*256+128);
    dy=(g->player.at.y>>8)-(y*256+128);
    return (dx*dx+dy*dy+dz*dz)>>16;
}
Kind trial_preview(const Game *g,Vec *at){
    if(g->region||!generated_structures(g->world->land))return 0;
    int px=g->player.at.x>>16,pz=g->player.at.z>>16;
    int X=local_x(g->extra.ox+px),Z=local_z(g->extra.oz+pz);
    if(X< -13||X>20||Z< -4||Z>60)return 0;
    for(int i=0;i<LENGTH(vaults);i++){
        const Site *s=vaults+i;
        int x=px-X+s->x,y=s->y,z=pz-Z+s->z;
        if(distance2(g,x,y,z)>16||block(g->world,x,y,z)!=s->code)continue;
        *at=(Vec){UNIT(x)+HALF,UNIT(y)+HALF-12288,UNIT(z)+HALF};
        const Roll *p=piles+(s->code<TRIAL_VAULT?TAKE_OMINOUS:TAKE_VAULT);
        return options[p->first+((g->ticks/36+i)%(p->end-p->first))].k;
    }
    return 0;
}
static int clear_path(Level *w,Vec from,Vec to){
    int dx=to.x-from.x,dy=to.y-from.y,dz=to.z-from.z;
    int n=1+((abs(dx)|abs(dy)|abs(dz))>>14);
    dx/=n;dy/=n;dz/=n;
    for(int j=1;j<n;j++){
        from.x+=dx;from.y+=dy;from.z+=dz;
        int x=from.x>>16,y=from.y>>16,z=from.z>>16;
        if(x==(to.x>>16)&&y==(to.y>>16)&&z==(to.z>>16))return 1;
        if(solid(block(w,x,y,z)))return 0;
    }
    return 1;
}
static int activate(Game *g,int x,int z,int cage){
    Level *w=g->world;Trials *h=&g->trials;
    int y=cages[cage].y+1;
    if(distance2(g,x,y,z)>196||!is_trial(block(w,x,y,z)))return -1;
    int X=g->extra.ox+x,Z=g->extra.oz+z,r=get_record(h,X,Z);
    if(r>=0&&(h->record[r].ominous||!h->omen))return r;
    if(!clear_path(w,g->player.at,(Vec){UNIT(x)+HALF,UNIT(y)+HALF,UNIT(z)+HALF}))return -1;
    if(r<0){
        for(r=0;r<h->count&&h->record[r].cage;r++){}
        if(r>=TRIAL_LIMIT)return -1;
        if(r==h->count)h->count++;
    }else detach(g,r);
    if(h->bad){h->omen=900*h->bad;h->bad=0;}
    h->record[r]=(Trial){.x=X,.z=Z,.cage=cage+1,.next=1,.ominous=!!h->omen,.pulse=8};
    Kind k=h->omen?OMINOUS_CAGE+1:TRIAL_CAGE+1;
    if(block(w,x,y,z)!=k)place(w,x,y,z,k);
    if(h->omen)attain(g,DARK_TRIAL);
    play_sfx(FX_STONE);g->auto_save=1;
    return r;
}
void trial_kill(Game *g,int who){
    int r=g->trials.owner[who];if(!r)return;
    Trial *t=g->trials.record+r-1;
    g->trials.owner[who]=0;
    if(t->cage&&!t->cooldown&&t->won<12){t->won++;g->auto_save=1;}
}


static void surprise(Game *g){
    /* A vertical ray never launches through the roof. Include lingering
     * effects shared with the brewing and projectile implementations. */
    static const Kind list[]={2167,2079,2163,2039,2125,2133,2108,WIND_CHARGE,MCL_ARROW};
    Vec p=g->player.at;
    int x=p.x>>16,z=p.z>>16,y=p.y>>16;
    int reach=2+(random_u(g)%5),up=0;
    while(up<reach&&!solid(block(g->world,x,y+up+1,z)))up++;
    if(!up)return;
    p.y=UNIT(y+up)+HALF;
    Kind k=list[random_u(g)%LENGTH(list)];
    int form=k==WIND_CHARGE?FL_TOSS:k==MCL_ARROW?FL_ARROW:FL_POTION;
    fly_item(g,p,(Vec){0,-4096,0},form,k,4,form==FL_TOSS?0:MAX_MOBS+1);
}
static void spawn_wave(Game *g,int id,const Breed *b,int x,int y,int z){
    Level *w=g->world;
    Vec look={UNIT(x)+HALF,UNIT(y)+HALF,UNIT(z)+HALF};
    int high=(mob_height(b->type)-1)>>16;
    for(int n=0;n<20;n++){
        unsigned v=random_u(g);
        int dx=(int)(v%9)-4,dz=(int)((v>>8)%9)-4;
        if(dx*dx+dz*dz>16||(!dx&&!dz))continue;
        int a=x+dx,c=z+dz;
        for(int pass=0;pass<5;pass++){
            int dy=(int[]){0,1,-1,2,-2}[pass],h=y+dy;
            if(dx*dx+dz*dz+dy*dy>16||!solid(block(w,a,h-1,c))||block(w,a,h,c))continue;
            if(high&&block(w,a,h+high,c))continue;
            Vec point={UNIT(a)+HALF,UNIT(h),UNIT(c)+HALF};
            Vec head=point;head.y+=HALF;
            if(distance2(g,a,h+1,c)<2||!clear_path(w,head,look))continue;
            int who=summon(g,b->type,point,(int)(v>>19))-1;
            if(who<0)break;
            g->trials.owner[who]=id+1;
            g->animal[who].growing=b->child?24000:0;
            g->animal[who].flags=PERSIST;
            g->trials.record[id].next=b->seconds;
            play_sfx(FX_POP);
            return;
        }
    }
}
static void complete(Game *g,Trial *t,int x,int y,int z){
    unsigned seed=random_u(g);
    Stack out={0};
    if(uniform(&seed,0,9)<(t->ominous?3:5)){
        out.kind=t->ominous?DARK_KEY:TRIAL_KEY;out.n=1;
    }else roll_pile(t->ominous?TAKE_BONUS_OMINOUS:TAKE_BONUS_STANDARD,&seed,&out);
    spawn_drop(g,(Vec){UNIT(x)+HALF,UNIT(y+1)+HALF,UNIT(z)+HALF},out);
    place(g->world,x,y,z,t->ominous?OMINOUS_CAGE:TRIAL_CAGE);
    t->cooldown=1800;g->auto_save=1;
    char msg[84];snprintf(msg,sizeof msg,"Trial complete   %s",item[out.kind].title);
    last_message(g,msg);attain(g,TRIAL_WON);play_sfx(FX_CRAFT);
}
int trial_focus(const Game *g,int *ominous,int *won,int *total){
    int best=257,id=-1;
    for(int i=0;i<g->trials.count;i++){
        const Trial *t=g->trials.record+i;
        if(!t->cage||t->cooldown)continue;
        int d=distance2(g,t->x-g->extra.ox,trial_height(t),t->z-g->extra.oz);
        if(d<best){id=i;best=d;}
    }
    if(id<0)return 0;
    const Trial *t=g->trials.record+id;
    *ominous=t->ominous;*won=t->won;
    *total=target(cage_type(g->world->seed,t->x,t->z,t->cage-1),*ominous);
    return 1;
}
void trial_tick(Game *g){
    Trials *h=&g->trials;
    if(h->vault.n&&!g->region&&generated_structures(g->world->land))eject(g);
    if(g->ticks%20)return;
    if(h->omen&&!--h->omen)h->bad=0;
    Level *w=g->world;
    if(g->region||!generated_structures(w->land))return;
    int px=g->player.at.x>>16,pz=g->player.at.z>>16;
    int X=local_x(g->extra.ox+px),Z=local_z(g->extra.oz+pz),Y=g->player.at.y>>16;
    if(Y<26&&X>=-9&&X<=16&&Z>=0&&Z<=56)attain(g,ENTER_TRIAL);
    if(Y<30&&X>=-17&&X<=31&&Z>=24&&Z<=70&&!g->creative&&g->player.hp>0){
        for(int i=0;i<LENGTH(cages);i++)activate(g,px-X+cages[i].x,pz-Z+cages[i].z,i);
    }
    if(!h->count)return;
    uint8_t living[TRIAL_LIMIT]={0};
    for(unsigned i=0;i<w->land->sleepers;i++){
        unsigned r=w->land->asleep[i].trial;
        if(r&&r<=h->count&&living[r-1]<128)living[r-1]++;
    }
    for(int i=0;i<MAX_MOBS;i++)if(h->owner[i]){
        if(!g->mobs[i].type){h->owner[i]=0;continue;}
        living[h->owner[i]-1]++;
    }
    for(int i=0;i<h->count;i++){
        Trial *t=h->record+i;
        if(!t->cage)continue;
        int x=t->x-g->extra.ox,z=t->z-g->extra.oz,y=trial_height(t);
        if(t->cooldown){
            if(!--t->cooldown){
                if(block(w,x,y,z)==OMINOUS_CAGE)place(w,x,y,z,TRIAL_CAGE);
                *t=(Trial){0};g->auto_save=1;
            }
            continue;
        }
        if(g->creative||g->player.hp<=0||distance2(g,x,y,z)>256)continue;
        if(!is_trial(block(w,x,y,z))){
            detach(g,i);*t=(Trial){0};continue;
        }
        const Breed *b=cage_type(w->seed,t->x,t->z,t->cage-1);
        int total=target(b,t->ominous);
        if(t->won>=total&&!living[i]){complete(g,t,x,y,z);continue;}
        if(t->ominous&&(!t->pulse||!--t->pulse)){t->pulse=8;surprise(g);}
        if(t->next&&--t->next)continue;
        if(t->won+living[i]<total&&living[i]<b->together+t->ominous)spawn_wave(g,i,b,x,y,z);
    }
    while(h->count&&!h->record[h->count-1].cage)h->count--;
}
int trial_loot_check(void){
    unsigned seed=8505;
    for(int j=0;j<LENGTH(piles);j++){
        const Roll *p=piles+j;
        int sum=0;
        for(int i=p->first;i<p->end;i++){
            const Chance *c=options+i;sum+=c->weight;
            for(int n=0;n<32;n++){
                Stack s=reward(c,&seed);
                int amount=s.n;
                if(s.kind&&s.n>stack_limit(s.kind)){
                    if(j!=TAKE_CHEST_SUPPLY||s.n>2)return -1;
                    s.n=stack_limit(s.kind);
                }
                if(!valid_stack(s)||amount<c->lo*!!s.kind||amount>c->hi||
                   ((c->bonus==SPELLBOOK||c->bonus==BURST_BOOK)&&!s.ench[0])){
                    fprintf(stderr,"Invalid loot %d kind %d n %d style %d\n",i,s.kind,s.n,s.style);return -1;
                }
            }
        }
        if(sum!=p->total)return -1;
    }
    int cores=0,rods=0;
    for(int i=0;i<10000;i++){
        Stack v[5];int n=0;
        for(int j=0;j<3;j++)n+=roll_pile(TAKE_OMINOUS+j,&seed,v+n);
        if(n<2||n>5)return -1;
        for(int k=0;k<n;k++){cores+=v[k].kind==HEAVY_CORE;rods+=v[k].kind==BREEZE_ROD;}
    }
    if(cores<650||cores>850||!rods)return -1;
    printf("PASS %d loot entries, %d vault cores and %d rod stacks in 10000 rolls\n",LENGTH(options),cores,rods);
    return 0;
}
