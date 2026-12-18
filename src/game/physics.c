/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Positions, velocities, player bounds and time are signed Q16.16. */
#include "play.h"
#include <stdlib.h>
static int intersect(const Box *box,Vec lo,Vec hi,int x,int y,int z){
    if(!box)return 1;
    return lo.x<UNIT(x)+box->hi[0]*4096&&hi.x>UNIT(x)+box->lo[0]*4096&&
        lo.y<UNIT(y)+box->hi[1]*4096&&hi.y>UNIT(y)+box->lo[1]*4096&&
        lo.z<UNIT(z)+box->hi[2]*4096&&hi.z>UNIT(z)+box->lo[2]*4096;
}
/* An intersecting box also supplies the exact eye height at which the
 * player's feet would rest on it. Bounds have no walkable surface. */
static int contact(Fx *top,int y,int sixteenths){
    if(top)*top=UNIT(y)+4096*sixteenths+EYE;
    return 1;
}
static int overlaps_world(const Level *w,Vec lo,Vec hi,Fx *top){
    if(lo.x<0||lo.z<0||hi.x>UNIT(w->w)||hi.z>UNIT(w->l)||hi.y>UNIT(w->h+8))return 1;
    const Land *l=w->land;
    if(l&&l->natural>=LAND_CLIMATE&&
       ((lo.x>>16)+l->ox< -WORLD_EDGE||(lo.z>>16)+l->oz< -WORLD_EDGE||
        ((hi.x-1)>>16)+l->ox>=WORLD_EDGE||((hi.z-1)>>16)+l->oz>=WORLD_EDGE))return 1;
    if(lo.y<0){
        if(!l||l->natural<LAND_CLIMATE)return 1;
        if(hi.y<=0)return 0;
        lo.y=0; /* Still collide with the underside of the lowest layer. */
    }
    int floor=lo.y>>16,extra=floor>0&&(lo.y&65535)<HALF;
    for(int y=floor-extra;y<=(hi.y-1)>>16;y++)
    for(int z=lo.z>>16;z<=(hi.z-1)>>16;z++)
    for(int x=lo.x>>16;x<=(hi.x-1)>>16;x++){
        Kind k=block(w,x,y,z);if(!solid(k))continue;
        const Item *d=item+k;
        int fence=(connects[k]&&connects[k]<=JO_WALL)||shape_of(k)->type==JO_GATE;
        if(y<floor&&!fence)continue;
        if(!d->count&&!connects[k])return contact(top,y,16);
        if(shaped(k)){
            Shape s;form_at(w,x,y,z,k,&s);
            for(int i=0;i<s.n;i++){
                Box b=s.box[i];
                if(fence){b.lo[1]=0;b.hi[1]=24;}
                if(intersect(&b,lo,hi,x,y,z))return contact(top,y,b.hi[1]);
            }
        }else if(component[k]==SW_HOPPER||(k>=PISTON&&k<=STICKY_ON)){
            int f=machine_face((Level*)w,x,y,z);
            for(int i=0;i<d->count;i++){
                Box b=rotate_box(boxes[d->box+i],f);
                if(intersect(&b,lo,hi,x,y,z))return contact(top,y,b.hi[1]);
            }
        }else for(int i=0;i<d->count;i++){
            const Box *b=boxes+d->box+i;
            if(intersect(b,lo,hi,x,y,z))return contact(top,y,b->hi[1]);
        }
    }
    return 0;
}
static int hits(const Level *w,Vec a,int height,Fx *top){
    Vec lo={a.x-RADIUS,a.y-EYE,a.z-RADIUS};
    Vec hi={a.x+RADIUS,a.y-EYE+height,a.z+RADIUS};
    return overlaps_world(w,lo,hi,top);
}
int body_blocked(const Level *w,Vec at,Fx radius,Fx height){
    Vec lo={at.x-radius,at.y,at.z-radius};
    Vec hi={at.x+radius,at.y+height,at.z+radius};
    return overlaps_world(w,lo,hi,NULL);
}
int collision(const Level *w,Vec a){return hits(w,a,BODY,NULL);}
static int touches(const Game *g,Vec p){
    return hits(g->world,p,g->crouched?ONE+HALF:BODY,NULL);
}
/* With the head flush against a low roof there is no takeoff. Retain
 * ground contact so the crouched ledge probe still guards this step. */
static int jump_clearance(const Game *g){
    Vec at=g->player.at;at.y++;
    return !touches(g,at);
}
static int motion(Game *g,int axis,Fx amount,int sneak){
    if(!amount)return 1;
    Player *p=&g->player;Vec *a=&p->at;
    Fx *dst=axis==0?&a->x:axis==1?&a->y:&a->z;
    Fx was=*dst,top=0;*dst+=amount;
    int height=g->crouched?ONE+HALF:BODY;
    if(!hits(g->world,*a,height,&top)){
        if(sneak&&axis!=1&&!p->fly){
            /* Descending a slab briefly clears ground. Keep the probe at
             * the original step depth until landing, so a diagonal can
             * slide along the slab without crossing its exposed side. */
            if(!p->ground&&(p->vel>=0||!p->fall||p->fall>HALF))return 1;
            Vec foot=*a;foot.y-=HALF+4096-(p->ground?0:p->fall);
            if(!touches(g,foot)){
                if(!p->ground){
                    /* With no support at either endpoint, allow air control. */
                    if(axis==0)foot.x=was;else foot.z=was;
                    if(!touches(g,foot))return 1;
                }
                *dst=was;return 0;
            }
        }
        return 1;
    }
    int step=axis!=1&&p->ground&&!p->fly;
    if(step||(axis==1&&amount<0)){
        /* Try only the rise actually needed, including a carpet under a
         * low ceiling. Adjacent boxes can raise the support in 1/16 steps.
         * A grounded downward probe normally returns in one contact. */
        Fx from=a->y,highest=step?from+HALF:was;
        while(top>a->y&&top<=highest){
            a->y=top;
            if(!step&&top==was)return 0;
            if(hits(g->world,*a,height,&top))continue;
            if(step&&(g->visuals&SOFT_STEPS))g->step_lift=limit(g->step_lift+a->y-from,0,HALF);
            return step;
        }
        a->y=from;
    }
    *dst=was;
    for(int i=0;i<10;i++){
        amount/=2;*dst+=amount;
        if(touches(g,*a))*dst-=amount;
    }
    return 0;
}
/* Probe the failed horizontal step at successive support heights. The
 * bank can be a slab or several boxes. Require room both to rise here
 * and to stand across the lip, at most one block above the waterline. */
static Fx bank_lift(const Level *w,Vec at,Fx x,Fx z,Fx surface){
    Vec edge={x,at.y,z};
    Fx top=0;
    while(hits(w,edge,BODY,&top)){
        if(top<=edge.y||top>surface+ONE+EYE)return 0;
        edge.y=top;
    }
    if(edge.y==at.y)return 0;
    at.y=edge.y;
    if(collision(w,at))return 0;
    /* Five blocks/s clears a level edge. Scale up to a normal jump at
     * a full bank. The normal vertical sweep still handles the ceiling. */
    return UNIT(5)+(limit(edge.y-EYE-surface,0,ONE)*9>>1);
}
/* Carry the signed fraction. Truncating each frame used to lose a full
 * angle unit between equal left and right turns. The same sum of dt has
 * the same result, even when the display cadence changes. */
static int arrow_delta(int dir,int rate,Fx dt,Fx *fraction){
    if(!dir)return 0;
    int sum=*fraction+dir*rate*dt;
    int delta=(sum+HALF)>>16;
    *fraction=sum-delta*ONE;
    return delta;
}
static int keyboard_look(Game *g,const unsigned char *keys,Fx dt,unsigned taps,int *pitch_rate){
    static const int scale[]={4,5,6,8,2,3};
    if(!(keys[KEY_LEFT]|keys[KEY_RIGHT]|keys[KEY_UP]|keys[KEY_DOWN])&&!(taps&~TAP_WALK))return 0;
    int n=scale[g->layout.speed<6?g->layout.speed:0];
    int divisor=(keys[KEY_LEFTALT]||keys[KEY_RIGHTALT])?20:4;
    int x=keys[KEY_RIGHT]-keys[KEY_LEFT],y=keys[KEY_UP]-keys[KEY_DOWN];
    Player *p=&g->player;
    int rate=1190*n/divisor,vertical=920*n/divisor;
    int turn=x*rate;*pitch_rate=y*vertical;
    Fx tx=dt,ty=dt;
    /* A released tap turns for one simulation step, never for the length
     * of a delayed frame. Held and opposing keys keep their normal rates. */
    if(!keys[KEY_LEFT]&&!keys[KEY_RIGHT]&&(taps&(TAP_LEFT|TAP_RIGHT))){
        x=!!(taps&TAP_RIGHT)-!!(taps&TAP_LEFT);tx=512;
        if(taps&TAP_FINE)rate=1190*n/20;
    }
    if(!keys[KEY_UP]&&!keys[KEY_DOWN]&&(taps&(TAP_UP|TAP_DOWN))){
        y=!!(taps&TAP_UP)-!!(taps&TAP_DOWN);ty=512;
        if(taps&TAP_FINE)vertical=920*n/20;
    }
    p->yaw=(p->yaw+arrow_delta(x,rate,tx,g->turn_frac))&4095;
    int a=p->pitch+arrow_delta(y,vertical,ty,g->turn_frac+1);
    p->pitch=bound(a,-1024,1024);if(p->pitch!=a)g->turn_frac[1]=0;
    return turn;
}
/* Carry the previous frame's rounding error in the nanosecond conversion.
 * Otherwise 60 equal frames add up to 65520 Q16 units instead of 65536. */
Fx movement_time(int64_t elapsed,int *remainder){
    if(elapsed<=0)return 0;
    if(elapsed>100000000)elapsed=100000000;
    int64_t scaled=elapsed*ONE+*remainder;
    Fx dt=(scaled+500000000)/1000000000;
    *remainder=scaled-(int64_t)dt*1000000000;
    return dt;
}
static inline Fx fall_velocity(Fx v){
    return limit(v-16384-times(v,206),PLAYER_MIN_VY,PLAYER_MAX_VY);
}
/* Forward climbs a backed ladder when facing its support. Facing a free
 * exit must permit walking through a two-block doorway without lifting
 * the player's feet into its lintel. Use the same half-block contact
 * probe for the 128 Hz step and fractional camera preview. */
static int ladder_support(const Game *g,int yaw){
    Vec at=g->player.at;
    at.x+=sinq(yaw)>>1;at.z+=cosq(yaw)>>1;
    return touches(g,at);
}
static Fx climb_velocity(int rising,int hold){
    return rising?154010:hold?0:-ONE;
}
static int free_air(Kind k){return !liquid(k)&&k!=WEB&&!(item[k].flags&CLIMB);}
static Kind medium(Kind k){return wet_plant(k)?WATER:k;}
void move_player(Game *g,const unsigned char *keys,Fx dt){
    Player *p=&g->player;
    dt=bound(dt,0,(ONE+9)/10);
    int left=keys[KEY_A],right=keys[KEY_D],up=keys[KEY_W],back=keys[KEY_S];
    int shift=keys[KEY_LEFTSHIFT]||keys[KEY_RIGHTSHIFT];
    int duck=!p->fly&&!g->extra.riding&&shift;
    int forced=!duck&&!g->extra.riding&&collision(g->world,p->at)&&!hits(g->world,p->at,ONE+HALF,NULL);
    g->crouched=duck||forced;
    int sneak=shift||forced;
    int fed_for_sprint=g->creative||p->hunger>6;
    if(!up||sneak||!fed_for_sprint)g->sprint_latch=0;
    int ctrl=keys[KEY_LEFTCTRL]||keys[KEY_RIGHTCTRL];
    int can_sprint=up&&!back&&!g->blocking&&!g->meal.left&&(ctrl||g->sprint_latch)&&fed_for_sprint;
    int sprint=can_sprint&&(!sneak||p->fly);
    g->run=sprint;
    unsigned taps=dt?movement_taps(keys,g->microtime+dt>=512):0;
    int tap_z=up||back?0:!!(taps&TAP_W)-!!(taps&TAP_S);
    int tap_x=left||right?0:!!(taps&TAP_D)-!!(taps&TAP_A);
    /* If Shift was lifted in the same poll as a careful nudge, keep the
     * edge probe through that nudge's inertia without latching crouch. */
    if(up||back||left||right||sneak||!p->ground||p->fly||g->extra.riding||keys[KEY_SPACE]||g->jump_pending)
        g->tap_guard=0;
    else if(tap_x||tap_z)g->tap_guard=!!(taps&TAP_CAUTIOUS);
    int pitch_start=p->pitch*ONE+g->turn_frac[1],pitch_rate=0;
    int turn=keyboard_look(g,keys,dt,taps,&pitch_rate);
    g->eye_dx=g->eye_dy=g->eye_dz=0;
    if(g->extra.riding){
        Kind head=medium(block(g->world,p->at.x>>16,p->at.y>>16,p->at.z>>16));
        g->underwater=liquid(head)?(magma(head)?2:1):0;
        g->jump_pending=0;
        g->eye_bob=g->step_lift=g->zoom_shift=g->hand_weight=0;
        g->eye_drop=g->motion_x=g->motion_z=g->microtime=0;return;
    }
    Stack wings=g->armor[1];
    int can_glide=!p->fly&&keys[KEY_SPACE]&&base_kind(wings.kind)==WINGS&&used(wings)+1<item[wings.kind].uses;
    int factor=20+4*benefit(g,EF_SWIFTNESS)-3*benefit(g,EF_SLOWNESS);
    int last_yaw=-1,last_surface=-1,forward=0,strafe=0;
    Fx sn=0,cs=0,target_x=0,target_z=0,speed=0,swim_y=0,along_speed=0;
    const int jet=g->vitals.jet&&!p->fly;
    const Fx jet_x=jet?times(g->vitals.impulse,sinq(g->vitals.jet_yaw)):0;
    const Fx jet_z=jet?times(g->vitals.impulse,cosq(g->vitals.jet_yaw)):0;
    int leap=benefit(g,EF_LEAPING),slow=benefit(g,EF_SLOW_FALLING);
    int lifted=lift_left(&g->extra.pack)!=0;
    /* Integrate in 1/128 s steps, exactly 512 ticks in Q16. Ground
     * velocity retains ~0.546 of its offset over 50 ms, air ~0.91.
     * A fractional remainder survives low-FPS and high-FPS frames. */
    g->microtime+=dt;
    Fx distance=p->distance&63;
    while(g->microtime>=512){
        g->microtime-=512;
        /* A fast fall can cross an entire pool between two frames.
         * Sample the feet and head on the simulation clock instead. */
        int ex=p->at.x>>16,ez=p->at.z>>16;
        Fx floor=p->at.y-EYE;
        Kind head=medium(block(g->world,ex,(p->at.y-g->eye_drop)>>16,ez));
        Kind feet=medium(block(g->world,ex,(floor+8192)>>16,ez));
        Kind ground=block(g->world,ex,(floor-1024)>>16,ez);
        int swimming=liquid(feet)||liquid(head);
        int ladder=(item[feet].flags|item[head].flags)&CLIMB;
        int web=head==WEB||feet==WEB;
        g->gliding=can_glide&&!p->ground&&!swimming&&(p->vel<0||g->trail.boost);
        if(!g->gliding)g->trail.boost=0;
        int rocket_flight=g->trail.boost!=0;
        /* Unwind the as-yet unconsumed time from the exact final yaw.
         * The rendered camera remains current, while steering and takeoff
         * use the heading at each 1/128 s boundary. */
        int yaw=p->yaw,pitch=p->pitch;
        if(turn)yaw=(yaw+((g->turn_frac[0]-turn*g->microtime+HALF)>>16))&4095;
        int jump=keys[KEY_SPACE]||g->jump_pending;
        g->jump_pending=0;
        /* A swimming stroke follows the look vector in water. Keep the
         * strafe axis level and give explicit vertical input priority.
         * Integrate pitch at the same instant as yaw, even in a slow frame. */
        int stroke=sprint&&!p->fly&&!jump&&!web&&water(feet)&&!magma(head);
        if((g->gliding||stroke)&&pitch_rate)
            pitch=bound((pitch_start+pitch_rate*(dt-g->microtime)+HALF)>>16,-1024,1024);
        if(stroke&&!water(head)&&pitch>=0)stroke=0;
        int soul=ground==SOUL_SAND||ground==SOUL_SOIL;
        int surface=swimming|(web<<1)|(soul<<2)|(g->gliding<<3)|(stroke<<4);
        if(surface!=last_surface||((rocket_flight||stroke)&&pitch_rate)){
            forward=g->gliding?1:up-back+tap_z;strafe=rocket_flight?0:right-left+tap_x;
            speed=p->fly?(sprint?1433600:715654):swimming?UNIT(sprint?4:2):
                sneak||g->tap_guard?84869:sprint?367788:282919;
            if(g->gliding)speed=rocket_flight?times(UNIT(32),cosq(pitch)):UNIT(12);
            if(!p->fly){
                if(swimming){
                    speed+=bonus(g->armor[3],EN_DEPTH_STRIDER)*43690;
                    /* mcl_potions' 1.6 movement factor is water only. */
                    if(g->extra.pack.dolphin_grace.time&&water(feet)&&!magma(head))
                        speed=times(speed,104858);
                }
                else if(soul){
                    int stride=bonus(g->armor[3],EN_SOUL_SPEED);
                    speed=times(speed,stride?78643+stride*6881:26214);
                }
            }
            if(factor!=20)speed=speed*limit(factor,1,36)/20;
            if(g->blocking)speed>>=1;
            if(g->meal.left&&!g->gliding&&!p->fly)speed=times(speed,19661);
            if(web&&!p->fly)speed>>=2;
            if(strafe&&forward)speed=times(speed,46341);
            along_speed=stroke?times(speed,cosq(pitch)):speed;
            swim_y=stroke?times(speed,sinq(pitch)):0;
            last_yaw=-1;last_surface=surface;
            if(tap_x||tap_z){tap_x=tap_z=0;last_surface=-1;}
        }
        if(yaw!=last_yaw){
            sn=sinq(yaw);cs=cosq(yaw);
            if(stroke){
                target_x=times(cs*strafe,speed)+times(sn,along_speed);
                target_z=times(cs,along_speed)-times(sn*strafe,speed);
            }else{
                target_x=times(cs*strafe+sn*forward,speed);
                target_z=times(cs*forward-sn*strafe,speed);
            }
            last_yaw=yaw;
        }
        int lower=sneak&&!p->fly&&!swimming&&!ladder&&!g->gliding;
        Fx drop=lower?UNIT(35)/100:0;
        g->eye_drop+=limit(drop-g->eye_drop,-2048,2048);
        if(g->crouched&&g->eye_drop<ONE/6&&collision(g->world,p->at))g->eye_drop=drop;
        g->step_lift-=limit((g->step_lift>>3)+256,0,g->step_lift);
        if(g->jump_delay)g->jump_delay--;
        if(!keys[KEY_SPACE])g->jump_delay=0;
        Fx response=(!p->fly&&!p->ground)?960:5913;
        if(p->fly)response=9250;
        else if(swimming)response=2480;
        else if(ladder)response=8192;
        else if(p->ground&&!sneak&&(ground==ICE||(unsigned)(ground-FROST)<4))response=1100;
        if(g->gliding){g->motion_x=target_x;g->motion_z=target_z;}
        else{
            g->motion_x+=times(target_x-g->motion_x,response);
            g->motion_z+=times(target_z-g->motion_z,response);
            if(abs(g->motion_x-target_x)<128)g->motion_x=target_x;
            if(abs(g->motion_z-target_z)<128)g->motion_z=target_z;
        }
        if(!p->fly&&!swimming&&!ladder&&p->ground&&jump&&!g->jump_delay&&jump_clearance(g)){
            /* Initial 9.43 blocks/s and gravity with drag give a normal
             * jump height of ~1.25 blocks. Only sprint jumps add thrust. */
            p->vel=618000+UNIT(2)*leap;p->ground=0;g->jump_delay=52;
            if(sprint){
                /* Give the normal four-block/s jump impulse once.
                 * Repeated takeoffs keep any existing carry but do
                 * not stack more than one impulse on the same heading. */
                Fx along=times(sn,g->motion_x)+times(cs,g->motion_z);
                Fx thrust=limit(speed+UNIT(4)-along,0,UNIT(4));
                g->motion_x+=times(sn,thrust);g->motion_z+=times(cs,thrust);
            }
            exert(g,sprint?COST_LEAP:COST_JUMP);
        }
        Fx dx=(g->motion_x+jet_x)/128,dz=(g->motion_z+jet_z)/128;
        Fx fx=p->at.x,fz=p->at.z;
        int blocked=0;
        int protect=sneak||g->tap_guard;
        if(dx&&!motion(g,0,dx,protect)){g->motion_x=0;blocked=1;}
        if(dz&&!motion(g,2,dz,protect)){g->motion_z=0;blocked|=2;}
        if(!g->motion_x&&!g->motion_z)g->tap_guard=0;
        if(p->fly){
            Fx target=(jump-sneak)*UNIT(6);
            p->vel+=times(target-p->vel,12288);
            if(abs(target-p->vel)<256)p->vel=target;
        }else if(jet){p->vel=g->vitals.vertical;p->fall=0;}
        else if(rocket_flight)p->vel=times(UNIT(30),sinq(pitch));
        else if(lifted){
            p->vel+=times(ONE-p->vel,2240);
            p->fall=0;
        }else if(g->gliding)p->vel=limit(3*sinq(pitch)-ONE,-UNIT(4),-ONE/3);
        else if(swimming){
            Fx target=jump?UNIT(3):sneak?-UNIT(3):stroke?swim_y:-ONE;
            /* Keep ordinary swimming and the instant at which a foot
             * leaves the water on the same 128 Hz integration clock.
             * Take the new X/Z after a lateral step into or out of a jet. */
            int jet_dir=source_water(feet)?water_jet(g->world,p->at.x>>16,
                            (p->at.y-EYE+8192)>>16,p->at.z>>16):0;
            if(jet_dir)target=jet_dir>0?UNIT(11):-UNIT(6);
            p->vel+=times(target-p->vel,jet_dir?3550:5040);
            /* Feet stop registering water 1/8 block below its surface.
             * Give a swimmer pushing against a bank a single upward
             * impulse just before gravity takes over. No wall climbing
             * underwater, in lava or on sideways drift after key-up. */
            if(blocked&&jump&&!sneak&&!web&&!p->ground&&water(feet)&&
               p->vel>0&&p->vel<=UNIT(3)&&(floor&65535)>=ONE-3*ONE/16){
                Fx waterline=UNIT((floor>>16)+1),lift=0;
                if(!liquid(medium(block(g->world,ex,waterline>>16,ez)))){
                    if((blocked&1)&&target_x&&((dx<0)==(target_x<0)))
                        lift=bank_lift(g->world,p->at,fx+dx,p->at.z,waterline);
                    if(!lift&&(blocked&2)&&target_z&&((dz<0)==(target_z<0)))
                        lift=bank_lift(g->world,p->at,p->at.x,fz+dz,waterline);
                    /* Give the feet time to cross the lip before held
                     * Space repeats. Releasing it still cancels the delay. */
                    if(lift){p->vel=lift;g->jump_delay=96;}
                }
            }
        }else if(ladder)p->vel=climb_velocity(jump||(up&&ladder_support(g,yaw)),sneak);
        else p->vel=fall_velocity(p->vel);
        if(web&&!p->fly){p->vel=limit(p->vel,-ONE,ONE);p->fall=0;}
        if(p->vel<0&&slow&&!p->fly&&!sneak){
            p->vel=limit(p->vel,-UNIT(2),0);p->fall=0;
        }
        Fx dy=p->vel/128,prior_y=p->at.y;
        int moved=motion(g,1,dy,0);
        if(p->at.y<EYE-UNIT(VOID_LIMIT))p->at.y=EYE-UNIT(VOID_LIMIT);
        /* A frontal stop ends a double-tap sprint, including touchdown.
         * Held jump clears ground again before the next horizontal step.
         * Keep the latch while clearing a low obstacle or sliding along it. */
        int running=sprint;
        g->run=sprint;
        if(sprint&&blocked&&!p->fly&&(p->ground||(g->sprint_latch&&!moved&&dy<0))&&
           abs(fx-p->at.x)<=8&&abs(fz-p->at.z)<=8){
            g->run=g->sprint_latch=0;
            if(!ctrl){sprint=0;last_surface=-1;}
        }
        Fx wide=(g->visuals&SPRINT_LENS)&&g->run?UNIT(12):0;
        g->zoom_shift+=limit(wide-g->zoom_shift,-49152,49152);
        if(swimming||p->fly||ladder||g->gliding||web||(slow&&!sneak))p->fall=0;
        else if(dy<0)p->fall+=prior_y-p->at.y;
        if(!moved){
            p->ground=dy<0;p->vel=0;
            if(p->ground&&p->fall>HALF){
                /* A brief camera dip uses the existing step smoothing
                 * option. The collision body remains exactly on the floor. */
                if(g->visuals&SOFT_STEPS)g->step_lift=limit(p->fall>>4,0,ONE/8);
                sound_event(g,FX_STEP,SUB_LAND,NULL);
            }
            if(p->ground&&p->fall>UNIT(3)){
                int hit=((p->fall-UNIT(3)+HALF)>>16)-leap;
                if(hit>0)take_hit(g,hit,ATTACK_FALL,NULL);
            }
            p->fall=0;
        }else if(dy)p->ground=0;
        int stride=0;
        if((p->ground||swimming)&&!p->fly){
            Fx x=abs(fx-p->at.x),z=abs(fz-p->at.z);
            Fx horizontal=x>z?x+times(z,27146):z+times(x,27146);
            /* Integrate actual motion at 128 Hz, even when a wall
             * cancels a sprint mid-frame. Walking is free. */
            if((running||swimming)&&!g->creative&&g->card.difficulty!=PEACEFUL){
                Fx travel=horizontal;
                int cost=swimming?COST_SWIM:COST_SPRINT;
                if(swimming){
                    Fx h=abs(prior_y-p->at.y);
                    travel=h>travel?h+times(travel,27146):travel+times(h,27146);
                }
                int partial=g->travel_cost+travel*cost;
                exert(g,partial>>16);g->travel_cost=partial&65535;
            }
            if(p->ground){
                distance+=horizontal;
                p->distance+=horizontal;
                if(horizontal&&p->distance>=UNIT(2)){
                    sound_event(g,FX_STEP,SUB_STEPS,NULL);p->distance-=UNIT(2);
                }
                stride=x>8||z>8;
            }
        }
        g->hand_weight+=limit((stride&&!sneak?ONE:0)-g->hand_weight,-512*9,512*9);
        g->avatar_stride=stride;
        /* After releasing Shift under a low ceiling, stand as soon as
         * the next physics step has room, even in a multi-step frame. */
        if(forced&&g->microtime>=512&&(fx!=p->at.x||fz!=p->at.z||prior_y!=p->at.y)&&
                !collision(g->world,p->at)){
            forced=g->crouched=0;
            sneak=shift;
            sprint=can_sprint;
            last_surface=-1;
        }
    }
    Kind head=medium(block(g->world,p->at.x>>16,(p->at.y-g->eye_drop)>>16,p->at.z>>16));
    g->underwater=liquid(head)?(magma(head)?2:1):0;
    /* The footstep counter retains the low six bits across frames. */
    g->walk=(g->walk+(distance>>6))&4095;
    g->eye_bob=(g->visuals&VIEW_BOB)?times(g->hand_weight,sinq(g->walk*2)>>5):0;
    /* Smooth the fractional 1/128 s remainder between simulation ticks.
     * Rendering and aiming share this offset. Collision, saves, lung
     * state and food still use only the exact simulated body position. */
    const int immersed=water(head)&&!p->fly&&!jet&&!g->crouched&&!sneak;
    /* Extrapolate a regular jump or fall through the fraction of a
     * tick already accumulated. The physics tick applies drag before
     * moving. Use its exact rounded step and leave the player alone. */
    int airborne=0,climbing=0;
    int foot=(p->at.y-EYE+8192)>>16;
    if(!p->fly&&g->microtime&&!jet&&!sneak&&!g->gliding&&!slow&&!lifted&&
       (!p->ground||(item[head].flags&CLIMB))&&!liquid(head)&&head!=WEB){
        Kind feet=medium(block(g->world,p->at.x>>16,foot,p->at.z>>16));
        airborne=!p->ground&&free_air(head)&&free_air(feet);
        climbing=!liquid(feet)&&feet!=WEB&&((item[head].flags|item[feet].flags)&CLIMB);
    }
    const int vertical=p->fly||immersed||airborne||climbing;
    if(g->microtime&&(vertical||(p->ground&&!jet&&!sneak&&!g->tap_guard))&&
       (g->motion_x||g->motion_z||airborne||climbing||(vertical&&p->vel))){
        Fx x=(g->motion_x/128)*g->microtime/512,z=(g->motion_z/128)*g->microtime/512;
        /* Rungs use the current inputs directly, even when a frame
         * lands between physics ticks. Shift holds the view in place. */
        Fx vy=airborne?fall_velocity(p->vel):climbing?
            climb_velocity(keys[KEY_SPACE]||g->jump_pending||(up&&ladder_support(g,p->yaw)),sneak):p->vel;
        Fx y=vertical?(vy/128)*g->microtime/512:0;
        Fx cap=p->fly?ONE/5:ONE/8;
        Vec point={p->at.x+x,p->at.y+y,p->at.z+z};
        Fx ycap=airborne?(-PLAYER_MIN_VY/128):cap;
        if(abs(x)<=cap&&abs(y)<=ycap&&abs(z)<=cap&&!collision(g->world,point)){
            if(airborne){
                int across=(point.x>>16)!=(p->at.x>>16)||(point.z>>16)!=(p->at.z>>16);
                int top=(point.y-g->eye_drop)>>16,bottom=(point.y-EYE+8192)>>16;
                if(point.y<EYE-UNIT(VOID_LIMIT))return;
                if((across||top!=((p->at.y-g->eye_drop)>>16))&&
                   !free_air(medium(block(g->world,point.x>>16,top,point.z>>16))))return;
                if((across||bottom!=foot)&&
                   !free_air(medium(block(g->world,point.x>>16,bottom,point.z>>16))))return;
            }
            if(climbing){
                int top=(point.y-g->eye_drop)>>16,bottom=(point.y-EYE+8192)>>16;
                int across=(point.x>>16)!=(p->at.x>>16)||(point.z>>16)!=(p->at.z>>16);
                if(across||top!=((p->at.y-g->eye_drop)>>16)||bottom!=foot){
                    Kind a=medium(block(g->world,point.x>>16,top,point.z>>16));
                    Kind b=medium(block(g->world,point.x>>16,bottom,point.z>>16));
                    if(liquid(a)||liquid(b)||a==WEB||b==WEB||!((item[a].flags|item[b].flags)&CLIMB))return;
                }
            }
            /* Don't visually cross the surface until air can refill.
             * Avoid a second world lookup within the same water cell. */
            if(immersed&&((point.x>>16)!=(p->at.x>>16)||(point.z>>16)!=(p->at.z>>16)||
               ((point.y-g->eye_drop)>>16)!=((p->at.y-g->eye_drop)>>16))&&
               !water(medium(block(g->world,point.x>>16,(point.y-g->eye_drop)>>16,point.z>>16))))return;
            g->eye_dx=x;g->eye_dy=y;g->eye_dz=z;
        }
    }
}
/* A mined-out entry block must not trap the player in repeated deaths.
 * Use adjacent solid ground before ever repairing an empty platform.
 * Creative can fly and must be free to keep a genuinely empty world. */
Vec return_spawn(Game *g){
    Level *w=g->world;
    Vec pos=g->spawn[g->region];
    if(!w->land||w->land->natural<LAND_CLIMATE)return pos;
    int x=pos.x>>16,z=pos.z>>16,y=((pos.y-EYE)>>16)-1;
    if(solid(block(w,x,y,z)))return pos;
    for(int r=0;r<=16;r++)for(int a=x-r;a<=x+r;a++)for(int b=z-r;b<=z+r;b++){
        if(abs(a-x)!=r&&abs(b-z)!=r)continue;
        for(int j=y+1;j>=y-3&&j>=0;j--){
            Kind k=block(w,a,j,b);
            if(!solid(k)||k==CACTUS||magma(k)||liquid(block(w,a,j+1,b)))continue;
            Vec q={UNIT(a)+HALF,UNIT(j+1)+EYE,UNIT(b)+HALF};
            if(!collision(w,q))return q;
        }
    }
    if(g->creative)g->player.fly=1;
    else if(block(w,x,y,z)==AIR)place(w,x,y,z,COBBLE);
    return pos;
}
void respawn_player(Game *g){
    /* Gear stays where it fell. A Nether anchor spends a charge only
     * after a free landing with solid footing was found. */
    Vec target={0};
    int anchored=0;
    if(!g->creative){
        if(g->world->personal.anchor.active){
            if(g->region!=NETHER&&switch_region(g,NETHER))return;
            anchored=anchor_return(g,&target);
        }
        if(!anchored&&g->region&&switch_region(g,OVERWORLD))return;
    }
    g->extra.riding=0;
    g->motion_x=g->motion_z=g->eye_drop=g->microtime=g->jump_delay=g->jump_pending=0;
    g->eye_dx=g->eye_dy=g->eye_dz=g->dig_repeat=g->tap_guard=0;
    g->crouched=g->eye_bob=g->step_lift=g->zoom_shift=g->hand_weight=0;
    Player *p=&g->player;
    if(!anchored&&frontier_return(g))return;
    p->at=anchored?target:return_spawn(g);p->vel=p->fall=0;p->pitch=-70;
    for(int i=0;i<g->world->h&&collision(g->world,p->at);i++)p->at.y+=ONE;
    if(p->at.y>UNIT(g->world->h+4)){
        p->at.y=UNIT(g->world->h+1)+EYE;p->fly=g->creative;
    }
    p->hp=20;p->air=300;p->hunger=20;p->saturation=5;p->recovery=40;
    g->food_tick=g->travel_cost=g->extra.pack.sat10=0;
    g->extra.pack.lift_tag=g->extra.pack.lift_ticks=0;
    g->vitals.meal_timer=g->vitals.no_air=0;
    g->left_swing=g->swing=g->damage=g->dig_time=0;g->menu=PLAY;g->auto_save=1;
}
