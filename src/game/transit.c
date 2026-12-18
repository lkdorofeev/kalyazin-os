/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The same 20 Hz clock drives transport, sensors and hopper cooldowns.
 * All distances are Q16.16 blocks. A turn consumes the unused travel
 * beyond the cell centre, so even a fast cart cannot skip a junction. */
#include "play.h"
#include "menu_private.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { CRUISE=26214, MOUNTED=1, TRIGGERED=2, STOPPER=4 };
static int vacant(Game *g){
    for(int i=0;i<MAX_RIDES;i++)if(!g->extra.rides[i].kind)return i;
    last_message(g,"Recover a parked vehicle first");return -1;
}
static int same_square(const Ride *r,int x,int y,int z){
    return r->at.x>>16==x&&r->at.z>>16==z&&r->at.y>>16==y;
}
int ride_target(Game *g,Aim a){
    Player *p=&g->player;
    Fx sy=sinq(p->yaw),cy=cosq(p->yaw),cp=cosq(p->pitch),sp=sinq(p->pitch);
    int found=-1,nearest=a.valid?a.distance:UNIT(5);
    if(nearest>UNIT(5))nearest=UNIT(5);
    for(int i=0;i<MAX_RIDES;i++){
        Ride *r=g->extra.rides+i;
        if(!ride_here(g,r)||r->kind==SADDLE)continue;
        Fx x=r->at.x-p->at.x,z=r->at.z-p->at.z,y=r->at.y+22000-p->at.y;
        Fx f=times(sy,x)+times(cy,z),depth=times(f,cp)+times(y,sp);
        int rad=is_boat(r->kind)?46000:32000;
        /* The block picker enters the rail cell at its near plane.
         * The cart rides inside that cell, right above the track. */
        int under=a.valid&&on_rail(a.kind)&&same_square(r,a.x,a.y,a.z);
        if(depth<=0||depth-rad>=nearest+(under&&found<0?ONE:0))continue;
        if(abs(times(x,cy)-times(z,sy))>rad)continue;
        if(abs(times(y,cp)-times(f,sp))>times(cp,23000)+times(abs(sp),rad))continue;
        nearest=depth-rad;found=i;
    }
    return found;
}
static int saddle_kind(const Game *g,const Ride *r){
    if(r->kind!=SADDLE||!r->pad||r->pad>MAX_MOBS)return 0;
    return g->mobs[r->pad-1].type;
}
static Vec seat(const Game *g,const Ride *r){
    Vec at=r->at;
    int t=saddle_kind(g,r);
    if(t)at.y+=EYE+((traits[t]&EQUINE)?mob_height(t)*7/8:t==BEAST_STRIDER?ONE+24576:46000);
    else at.y+=is_boat(r->kind)?EYE-15500:EYE-4096;
    return at;
}
static void detach(Game *g){
    int idx=g->extra.riding-1;
    if((unsigned)idx>=MAX_RIDES)return;
    Ride *r=g->extra.rides+idx;
    g->extra.riding=0;g->auto_save=1;
    r->state&=~MOUNTED;
    g->player.vel=g->player.fall=0;
    Vec base=r->at;
    for(int i=0;i<5;i++){
        int f=face_yaw(r->yaw+1024+1024*i);
        Vec at=base;
        if(i<4){at.x+=UNIT(axis6[f][0]);at.z+=UNIT(axis6[f][2]);}
        int x=at.x>>16,z=at.z>>16,y=base.y>>16;
        for(int j=y+1;j>=y-2;j--){
            Kind floor=block(g->world,x,j,z);
            if(!solid(floor))continue;
            at.y=UNIT(j+1)+EYE;
            if(!collision(g->world,at)){g->player.at=at;return;}
            break;
        }
    }
    if(is_boat(r->kind)){base.y+=EYE;g->player.at=base;}
}
static int board(Game *g,int id){
    Ride *r=g->extra.rides+id;
    Vec at=seat(g,r);
    if(collision(g->world,at)){last_message(g,"Too little headroom");return 0;}
    r->state|=MOUNTED;g->extra.riding=id+1;g->auto_save=1;g->gliding=0;
    g->player.at=at;g->player.vel=g->player.fall=g->player.fly=0;
    g->underwater=0;g->player.ground=1;g->action_cd=8;
    /* Resolve once on boarding. Physical Shift and the default movement
     * keys may have been reassigned, including the way off the vehicle. */
    char msg[100],a[20],b[20],c[20],d[20],e[20];
    const char *off=binding_label(g,KEY_LEFTSHIFT,e);
#define KEY(k,tmp) binding_label(g,KEY_##k,tmp)
    if(traits[saddle_kind(g,r)]&EQUINE)
        snprintf(msg,sizeof msg,"%s ride   %s jump   %s off",KEY(W,a),KEY(SPACE,b),off);
    else if(r->kind==SADDLE)
        snprintf(msg,sizeof msg,"Hold the steering rod   %s boost   %s off",KEY(K,a),off);
    else if(is_boat(r->kind))
        snprintf(msg,sizeof msg,"%s paddle   %s %s turn   %s off",KEY(W,a),KEY(A,b),KEY(D,c),off);
    else
        snprintf(msg,sizeof msg,"%s roll   %s %s switch   %s brake   %s off",KEY(W,a),KEY(A,b),KEY(D,c),KEY(S,d),off);
#undef KEY
    if(measure(msg)>386)snprintf(msg,sizeof msg,"%s  Dismount",off);
    last_message(g,msg);
    return 1;
}
static int riding_hint(Game *g,int ready){
    char key[20],msg[56];
    const char *use=binding_label(g,KEY_K,key);
    if(ready)snprintf(msg,sizeof msg,"Saddled   %s to ride",use);
    else snprintf(msg,sizeof msg,"Tame first   %s with an empty hand",use);
    last_message(g,msg);return 1;
}
int mount_mob(Game *g,Mob *m){
    if(g->extra.riding||!steed(m->type)||net_online())return 0;
    int rider=m-g->mobs+1;Animal *pet=g->animal+rider-1;
    if(pet->growing){last_message(g,"Too young to ride");return 1;}
    if((traits[m->type]&EQUINE)&&!(pet->flags&PET)){
        if(selected(g)->kind&&(m->type!=BEAST_SKELETON_HORSE||selected(g)->kind!=SADDLE)){
            return riding_hint(g,0);
        }
        pet->flags|=PET|PERSIST;g->auto_save=1;play_sfx(FX_POP);
        if(!selected(g)->kind){last_message(g,"Tamed   Put on a saddle to ride");return 1;}
    }
    if(!(m->state&SHORN)){
        if(selected(g)->kind!=SADDLE)return 0;
        if(!g->creative)take(selected(g),1);
        m->state|=SHORN;pet->flags|=PERSIST;g->auto_save=1;
        return riding_hint(g,1);
    }
    int i=vacant(g);if(i<0)return 1;
    Ride *r=g->extra.rides+i;
    *r=(Ride){.at=m->at,.yaw=m->yaw,.kind=SADDLE,.pad=rider,.origin_x=g->extra.ox,.origin_z=g->extra.oz};
    if(!board(g,i))*r=(Ride){0};
    return 1;
}
static void steer_cart(Ride *r,int dir){
    r->dx=axis6[dir][0];r->dz=axis6[dir][2];
    r->yaw=r->dx>0?1024:r->dx<0?3072:r->dz<0?2048:0;
}
static int edge(int f){return 1<<(f<2?f:f-2);}
static int exit_rail(const Ride *r,int links,int side,int initial){
    int ahead=face_yaw(r->yaw),reverse=ahead^1;
    int right=face_yaw(r->yaw+1024),left=right^1;
    if(side&&links&edge(side<0?left:right))return side<0?left:right;
    if(links&edge(ahead))return ahead;
    if(links&edge(left))return left;
    if(links&edge(right))return right;
    if(initial&&links&edge(reverse))return reverse;
    return -1;
}
static void open_hold(Game *g,int i){
    g->active_store=MAX_STORES+i;go_menu(g,CONTAINER);play_sfx(FX_DOOR);
}
int ride_use(Game *g,Aim a,int sneak,int use){
    if(net_online())return 0;
    Level *w=g->world;Kind held=base_kind(selected(g)->kind);
    if(g->extra.riding){
        int i=g->extra.riding-1;Ride *r=g->extra.rides+i;
        if(!use)return 0;
        int animal=saddle_kind(g,r);
        if((animal==PIG&&held==CARROT_STICK)||(animal==BEAST_STRIDER&&held==WARP_STICK)){
            if(r->speed<13500){
                r->speed=21800;g->swing=6;
                if(wear_slot(g,selected(g),animal==PIG?7:1))*selected(g)=(Stack){.kind=ROD,.n=1};
                play_sfx(FX_STEP);
            }
            return 1;
        }
        if(cargo_slots(r->kind)&&!held){open_hold(g,i);return 1;}
        return is_boat(held)||is_cart(held);
    }
    int id=ride_target(g,a);
    if(id>=0){
        Ride *r=g->extra.rides+id;
        if(!use){
            if(r->kind==CART_TNT&&r->pad)return 1;
            for(int i=0;i<cargo_slots(r->kind);i++)if(g->cargo[id].cells[i].kind)
                spawn_drop(g,r->at,g->cargo[id].cells[i]);
            if(!g->creative)award(g,r->kind,1,r->at);
            *r=(Ride){0};g->cargo[id]=(Store){0};g->auto_save=1;
            g->attack=0;play_sfx(FX_POP);return 1;
        }
        if(cargo_slots(r->kind)&&(sneak||is_cart(r->kind))){open_hold(g,id);return 1;}
        if(r->kind==CART_FUEL&&(held==COAL||held==680)){
            if(g->cargo[id].heat<=28400){
                g->cargo[id].heat+=3600;
                if(!g->creative)take(selected(g),1);
                if(!r->speed)steer_cart(r,face_yaw(g->player.yaw));
                g->auto_save=1;last_message(g,"Minecart powered");
            }
            return 1;
        }
        if(r->kind==CART_TNT&&held==FIRESTART&&!r->pad){
            r->pad=80;wear_tool(g);g->auto_save=1;return 1;
        }
        if(is_cart(r->kind)&&r->kind!=CART){
            if(!r->speed)steer_cart(r,face_yaw(g->player.yaw));
            r->speed=21000;g->auto_save=1;
        }else board(g,id);
        return 1;
    }
    if(!use||(!is_cart(held)&&!is_boat(held)))return 0;
    int boat=is_boat(held);
    if(boat)a=liquid_hit(g,0);
    if(!a.valid||!(boat?water(a.kind):on_rail(a.kind))){
        last_message(g,boat?"Aim at the water":"Aim at a rail");return 1;
    }
    int x=a.x,y=a.y,z=a.z;
    if(boat)while(water(block(w,x,y+1,z)))y++;
    for(int i=0;i<MAX_RIDES;i++){
        Ride *r=g->extra.rides+i;
        if(ride_here(g,r)&&same_square(r,x,y,z)){last_message(g,"Space occupied");return 1;}
    }
    id=vacant(g);if(id<0)return 1;
    Ride *r=g->extra.rides+id;
    *r=(Ride){.at={UNIT(x)+HALF,UNIT(y)+(boat?55000:4096),UNIT(z)+HALF},
        .kind=held,.yaw=g->player.yaw,.origin_x=g->extra.ox,.origin_z=g->extra.oz};
    if(!boat){
        int dir=exit_rail(r,rail_edges(w,x,y,z),0,1);
        steer_cart(r,dir<0?face_yaw(g->player.yaw):dir);
    }
    if(collision(w,seat(g,r))){*r=(Ride){0};last_message(g,"Clear the space above first");return 1;}
    g->cargo[id]=(Store){0};g->swing=6;g->auto_save=1;
    if(!g->creative)take(selected(g),1);
    if((boat||held==CART)&&!sneak)board(g,id);
    play_sfx(boat?FX_SWIM:FX_CLICK);return 1;
}
static void paddle(Game *g,Ride *r,int driver,const unsigned char *keys){
    int gas=driver?keys[KEY_W]-keys[KEY_S]:0;
    int turn=driver?keys[KEY_D]-keys[KEY_A]:0;
    int x=r->at.x>>16,y=r->at.y>>16,z=r->at.z>>16;
    Level *w=g->world;
    int wet=water(block(w,x,y,z))||water(block(w,x,y-1,z));
    if(turn)r->yaw=(r->yaw+turn*86)&4095;
    else if(driver&&gas){
        int delta=((g->player.yaw-r->yaw+2048)&4095)-2048;
        r->yaw=(r->yaw+limit(delta,-62,62))&4095;
    }
    r->speed=limit(times(r->speed,wet?60520:44800)+gas*(wet?2130:700),-9400,26000);
    if(!gas&&abs(r->speed)<150)r->speed=0;
    Vec next=r->at;
    next.x+=times(sinq(r->yaw),r->speed);next.z+=times(cosq(r->yaw),r->speed);
    int nx=next.x>>16,nz=next.z>>16;
    if(!within(w,nx,y,nz)||address(w,nx,y,nz)<0){r->speed=0;return;}
    Fx target=0;
    for(int j=y+1;j>=y-2;j--){
        Kind k=block(w,nx,j,nz);
        if(k==WATERLILY){break_lily(g,nx,j,nz);continue;}
        if(water(k)){target=UNIT(j)+55000;break;}
        if(solid(k)){target=UNIT(j+1);break;}
    }
    if(!target||target-next.y>18000||solid(block(w,nx,y+1,nz))){r->speed=0;return;}
    next.y+=limit(target-next.y,-6400,6400);
    Vec test=next;test.y+=EYE-15500;
    if(collision(w,test)){r->speed=0;return;}
    r->at=next;
    if(driver&&gas&&!(g->ticks%14))play_sfx(FX_SWIM);
}

static void loader(Game *g,int id){
    Ride *r=g->extra.rides+id;Store *bin=g->cargo+id;
    if(r->pad){r->pad--;return;}
    Level *w=g->world;
    int x=r->at.x>>16,y=r->at.y>>16,z=r->at.z>>16;
    if(!within(w,x,y+1,z))return;
    int p=address(w,x,y+1,z),s=store_at(w,p,0);
    if(s>=0&&funnel_allowed(w->blocks[p])){
        Kind k=w->blocks[p];Store *src=w->stores+s;
        int first=hearth(k)?2:0,n=brewing(k)?3:store_slots(k);
        if(k==JUKEBOX&&src->progress)return;
        for(int i=first;i<n;i++){
            Stack *slot=src->cells+i;if(!slot->n)continue;
            Stack one=*slot;one.n=1;
            if(add_stack(bin->cells,5,one)){
                take(slot,1);mark_column(w,p);w->wiring.dirty=1;
                if(k==JUKEBOX)src->heat=src->recipe=0;
                r->pad=3;g->auto_save=1;return;
            }
        }
    }
    for(int i=0;i<MAX_DROPS;i++){
        Drop *it=g->drops+i;
        if(!it->stack.n||abs(it->at.x-r->at.x)>ONE||abs(it->at.z-r->at.z)>ONE||abs(it->at.y-r->at.y)>ONE+HALF)continue;
        if(add_stack(bin->cells,5,it->stack)){
            *it=(Drop){0};r->pad=3;g->auto_save=1;return;
        }
    }
}
static void rail_move(Game *g,int id,int driver,const unsigned char *keys){
    Level *w=g->world;Ride *r=g->extra.rides+id;
    int x=r->at.x>>16,y=r->at.y>>16,z=r->at.z>>16;
    Kind track=block(w,x,y,z);
    if(!on_rail(track)){r->speed=0;return;}
    if(track==ACT_ON){
        if(!(r->state&TRIGGERED)){
            if(driver){detach(g);driver=0;}
            if(r->kind==CART_TNT&&!r->pad)r->pad=80;
            if(r->kind==CART_HOPPER)r->state^=STOPPER;
            r->state|=TRIGGERED;
        }
    }else r->state&=~TRIGGERED;
    if(r->kind==CART_TNT&&r->pad&&!--r->pad){
        Vec at=r->at;*r=(Ride){0};burst(g,at,4);return;
    }
    if(r->kind==CART_HOPPER&&!(r->state&STOPPER))loader(g,id);
    int engine=r->kind==CART_FUEL&&g->cargo[id].heat;
    if(engine)g->cargo[id].heat--;
    int gas=driver&&keys[KEY_W],brake=driver&&keys[KEY_S];
    int steer=driver?keys[KEY_D]-keys[KEY_A]:0;
    if(!r->speed&&!gas&&!brake&&!engine&&track!=BOOST_ON)return;
    int restart=!r->speed;
    int edges=rail_edges(w,x,y,z);
    if(restart&&driver&&(gas||brake)){
        int dir=face_yaw(g->player.yaw)^(brake!=0);
        if(edges&edge(dir))steer_cart(r,dir);
    }
    if(brake&&!restart)r->speed=limit(r->speed-3800,0,CRUISE);
    else if(track==BOOST_RAIL)r->speed=r->speed>1000?r->speed>>1:0;
    else if(track==BOOST_ON)r->speed=limit(r->speed+4200,0,CRUISE);
    else if(gas||engine||brake)r->speed=limit(r->speed+1380,0,engine?13200:19700);
    else r->speed=limit(r->speed-(driver?92:380),0,CRUISE);
    if(!r->speed)return;
    Fx step=r->speed;
    Fx cx=UNIT(x)+HALF,cz=UNIT(z)+HALF;
    int left=(cx-r->at.x)*r->dx+(cz-r->at.z)*r->dz;
    Vec before=r->at;
    if(left>=0&&left<=step){
        step-=left;r->at.x=cx;r->at.z=cz;
        int f=exit_rail(r,edges,steer,restart);
        if(f<0){r->speed=0;return;}
        steer_cart(r,f);
    }
    if(!r->dx&&!r->dz){r->speed=0;return;}
    r->at.x+=r->dx*step;r->at.z+=r->dz*step;
    int nx=r->at.x>>16,nz=r->at.z>>16;
    if(!on_rail(block(w,nx,y,nz))||solid(block(w,nx,y+1,nz))||(driver&&collision(w,seat(g,r)))){
        r->at=before;r->speed=0;return;
    }
    for(int j=0;j<MAX_RIDES;j++){
        Ride *other=g->extra.rides+j;
        if(j==id||!ride_here(g,other)||!is_cart(other->kind))continue;
        if(abs(r->at.x-other->at.x)>=56000||abs(r->at.z-other->at.z)>=56000||abs(r->at.y-other->at.y)>=HALF)continue;
        if(!other->speed||other->yaw==r->yaw){
            steer_cart(other,face_yaw(r->yaw));other->speed=limit(r->speed+500,0,CRUISE);
            r->speed>>=1;
        }else r->speed=0;
        r->at=before;break;
    }
    if(driver&&r->speed&&!(g->ticks%10))play_sfx(FX_STEP);
}
static void on_foot(Game *g,int id,int driver,const unsigned char *keys){
    Ride *r=g->extra.rides+id;
    Mob *m=r->pad&&r->pad<=MAX_MOBS?g->mobs+r->pad-1:NULL;
    if(!driver||!m||!steed(m->type)||!(m->state&SHORN)){
        if(driver)g->extra.riding=0;
        *r=(Ride){0};return;
    }
    Level *w=g->world;
    int horse=traits[m->type]&EQUINE,hot=m->type==BEAST_STRIDER;
    Kind rod=hot?WARP_STICK:CARROT_STICK;
    int steering=horse||base_kind(selected(g)->kind)==rod||base_kind(g->extra.pack.offhand.kind)==rod;
    int d=((g->player.yaw-r->yaw+2048)&4095)-2048;
    if(steering)r->yaw=(r->yaw+limit(d,-120,120))&4095;
    if(horse)r->speed=keys[KEY_W]?limit(r->speed+2200,0,m->type==BEAST_DONKEY?17100:23200):
        keys[KEY_S]?-6300:0;
    else{
        r->speed=steering?limit(r->speed-125,8900,21800):0;
        if(keys[KEY_S])r->speed=0;
    }
    Vec before=r->at;
    m->vx=times(r->speed,sinq(r->yaw));m->vz=times(r->speed,cosq(r->yaw));
    r->at.x+=m->vx;r->at.z+=m->vz;
    if(horse&&keys[KEY_SPACE]&&!m->vy&&!(m->state&JUMPING)){m->vy=27000;m->state|=JUMPING;}
    int x=r->at.x>>16,y=r->at.y>>16,z=r->at.z>>16;
    int jump=horse&&(m->state&JUMPING);
    if(solid(block(w,x,y,z))||(hot&&magma(block(w,x,y,z))))y++;
    else if(!jump&&!solid(block(w,x,y-1,z))&&!(hot&&magma(block(w,x,y-1,z))))y--;
    if(jump){
        m->vy=limit(m->vy-2440,-32768,27000);r->at.y+=m->vy;y=r->at.y>>16;
        if(m->vy<=0&&solid(block(w,x,y,z))){
            r->at.y=UNIT(++y);m->vy=0;m->state&=~JUMPING;
        }
    }else r->at.y=UNIT(y);
    Kind below=block(w,x,y-1,z);
    if((!jump&&!solid(below)&&!(hot&&magma(below)))||solid(block(w,x,y,z))||collision(w,seat(g,r))||
       !within(w,x,y,z)||address(w,x,y,z)<0||solid(block(w,x,y+1,z))){
        r->at=before;m->vx=m->vz=0;
        if(m->vy>0)m->vy=0;
        if(jump&&m->vy<=0){
            // A wall may block horizontal travel without blocking the fall.
            int ax=before.x>>16,az=before.z>>16;
            r->at.y+=m->vy;int level=r->at.y>>16;
            if(solid(block(w,ax,level,az))){r->at.y=UNIT(level+1);m->state&=~JUMPING;m->vy=0;}
        }
    }else if(r->speed)m->phase=(m->phase+(abs(r->speed)>>4))&4095;
    m->at=r->at;m->yaw=r->yaw;if(!jump)m->vy=0;
}
void transport(Game *g,const unsigned char *keys){
    if(g->extra.riding&&(keys[KEY_LEFTSHIFT]||keys[KEY_RIGHTSHIFT]))detach(g);
    for(int i=0;i<MAX_RIDES;i++){
        Ride *r=g->extra.rides+i;if(!ride_here(g,r))continue;
        int driver=g->extra.riding==i+1;
        if(r->kind==SADDLE)on_foot(g,i,driver,keys);
        else if(is_boat(r->kind)){if(driver||r->speed)paddle(g,r,driver,keys);}
        else rail_move(g,i,driver,keys);
        if(r->speed)g->auto_save=1;
        if(g->extra.riding==i+1)g->player.at=seat(g,r);
    }
}

/* Initial cargo and the station's four real containers. Only called on
 * first visit. A reload uses the player's edited level and inventories. */
void open_depot(Game *g){
    Level *w=g->world;
    for(int y=35;y<=38;y++)for(int z=41;z<=78;z++)for(int x=47;x<=80;x++){
        int p=address(w,x,y,z);
        Kind k=w->blocks[p];
        if(component[k])device_change(w,p,0,k);
    }
    int a=store_at(w,address(w,56,38,44),1),b=store_at(w,address(w,58,38,44),1);
    int c=store_at(w,address(w,58,36,44),1);
    if(a>=0){
        Store *bin=w->stores+a;
        Kind kit[]={RAIL,BOOST_RAIL,SENSOR_RAIL,ACT_RAIL,RED_BLOCK,RED_LAMP,LEVER,DUST,CART,
                    STICKY_PISTON,HOPPER,DISPENSER,REPEATER,COMPARE,DRIVER,OBSERVER,CART_HOPPER};
        for(size_t j=0;j<sizeof kit/sizeof *kit;j++)
            bin->cells[j]=(Stack){.kind=kit[j],.n=limit(item[kit[j]].stack,1,j==0?32:4)};
    }
    if(b>=0)w->stores[b].cells[0]=(Stack){.kind=RAW_IRON,.n=6};
    if(c>=0)w->stores[c].cells[1]=(Stack){.kind=COAL,.n=2};
    g->extra.rides[0]=(Ride){.kind=CART,.at={UNIT(59)+HALF,UNIT(36)+4096,UNIT(50)+HALF},.dx=1,.yaw=1024};
    g->extra.rides[1]=(Ride){.kind=BOAT+1,.at={UNIT(59)+HALF,UNIT(35)+55000,UNIT(55)+HALF},.yaw=0};
    g->cargo[1].cells[1]=(Stack){.kind=ROD,.n=1};
    g->cargo[1].cells[2]=(Stack){.kind=BREAD,.n=3};
    g->cargo[1].cells[3]=(Stack){.kind=BOAT,.n=1};
    circuit_tick(g,0);
}
