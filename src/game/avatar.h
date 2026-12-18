/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Player joints in the same 1/256-block units as the supplied armor OBJ.
 * This pass is used only in the two third-person cameras. */
typedef struct {Vec root,up,forward;} Joint;
static Joint pivot(int y,int angle){
    Fx s=sinq(angle),c=cosq(angle);
    Vec up=plus(scale(ey,c),scale(ez,s));
    return (Joint){plus(origin,scale(minus(ey,up),y*256)),up,minus(scale(ez,c),scale(ey,s))};
}
static Vec joint_point(Joint j,int x,int y,int z){
    return plus(j.root,plus(scale(ex,x*256),plus(scale(j.up,y*256),scale(j.forward,z*256))));
}
#include "outfit.h"
/* The stand model faces -Z and its local right vector is reversed. */
static void rack_wear(int slot,unsigned metal,Stack stack){
    Vec right=ex,forward=ez;
    ex=scale(ex,-ONE);ez=scale(ez,-ONE);
    Joint joint[6];
    for(int i=0;i<6;i++)joint[i]=(Joint){origin,ey,ez};
    dressed(slot,metal,stack,joint);
    ex=right;ez=forward;
}
static void player_gear(const Stack *armor,const Joint *joint){
    int pieces[5]={0},worn=0;
    for(int i=0;i<4;i++)if(armor[i].kind){
        unsigned metal=rack_metal[base_kind(armor[i].kind)];
        if(metal&&metal<8)dressed(i,metal,armor[i],joint);
        else {pieces[i+1]=metal;worn|=metal;}
    }
    if(!worn)return;
    for(unsigned i=0;i<sizeof rack_faces/sizeof *rack_faces;i++){
        const RackFace *f=rack_faces+i;
        int suit=pieces[f->slot];if(!suit)continue;
        int tile=f->surface[suit-1];if(!tile)continue;
        int low=200,high=-200,top=0;
        for(int n=0;n<4;n++){
            const int16_t *v=rack_points[f->corners[n]];
            if(v[0]<low)low=v[0];
            if(v[0]>high)high=v[0];
            if(v[1]>top)top=v[1];
        }
        /* Armor models look down -Z. Rotate to the player's +Z. */
        int j=f->slot==1?1:(f->slot>=3&&top<=204)?2+(low<0):
            f->slot==2&&suit!=8&&(high<0||low>0)?4+(low<0):0;
        Joint p=joint[j];
        const int16_t *v=rack_points[f->corners[0]];
        if(((dot(p.root,ex)>>8)-v[0])*f->norm[0]+
           ((-dot(p.root,p.up)>>8)-v[1])*f->norm[1]+
           ((dot(p.root,p.forward)>>8)-v[2])*f->norm[2]<=0)continue;
        Vec q[4];
        for(int n=0;n<4;n++){
            v=rack_points[f->corners[n]];
            q[n]=joint_point(p,-v[0],v[1],-v[2]);
        }
        unsigned style=armor[f->slot-1].style;
        int mask=style?f->mask[(style-1)/MINERAL_COUNT]:0;
        extra=mask?inlay(tile,mask,(style-1)%MINERAL_COUNT):tile-1;
        face(q[0],q[1],q[2],q[3],0,f->shade);
    }
    extra=-1;
}
static void equipped_item(Joint j,int x,Kind k,Fx pull){
    int tile=icon_tile(k);
    if(!(scene->detail&1)||!k)return;
    Vec hand=joint_point(j,x-times(16,pull),202-times(30,pull),78-times(68,pull));
    if((item[k].flags&NODE)&&!(item[k].flags&PLANT)){
        int t=node_tile(k,3);if(!t)return;
        extra=t-1;Vec at=origin;origin=hand;
        box(0,0,0,9,9,9,TORSO,0);origin=at;
    }else if(tile){
        extra=tile-1;
        /* As the arm rises, keep the face of the held item upright.
         * Otherwise the fully extended icon turns edge-on to F5. */
        Vec across=plus(ex,scale(ez,ONE-pull));
        Vec up=plus(j.up,scale(minus(ey,j.up),pull));
        Vec l=scale(across,9300+times(5400,pull)),u=scale(up,15800+times(3400,pull));
        Vec h=plus(hand,u),b=minus(hand,u);
        face(plus(h,l),minus(h,l),minus(b,l),plus(b,l),0,0);
    }
    extra=-1;
}
static void avatar(Game *g){
    Vec feet=g->avatar_eye;feet.y-=EYE;
    if(!begin(feet,g->avatar_yaw,FRIEND))return;
    int begin_count=g->actor_spans+worker.folded;
    int walk=g->avatar_stride?sinq(g->walk)>>8:0;
    Joint joint[6];joint[0]=(Joint){origin,ey,ez};
    joint[1]=pivot(424,-g->avatar_pitch);
    int invisible=benefit(g,EF_INVISIBILITY);
    if(!invisible){
        Joint hold=joint[0];origin=joint[1].root;ey=joint[1].up;ez=joint[1].forward;
        box(0,53,0,14,14,14,FRONT,0);
        origin=hold.root;ey=hold.up;ez=hold.forward;
        box(0,35,0,13,22,7,TORSO,0);
    }
    ChargePose charge=charge_pose(g);
    for(int i=0;i<2;i++){
        int side=i?1:-1,stride=walk*side;
        int leg=g->extra.riding?-865:stride;
        Stack a=i?*selected(g):shown_left(g);
        int raised=g->blocking&&shield_item(a.kind)&&(i||!shield_item(selected(g)->kind));
        int arm=raised?-890:-stride-(a.kind?134:0);
        if(g->meal.left&&g->meal.off==!i)arm=-1230+(sinq((g->meal.ticks-g->meal.left)*512+(g->subtick>>7))>>9);
        else if(i&&charge.pull)arm+=times(-1024-g->avatar_pitch-arm,charge.pull);
        else if(!raised&&(i?g->swing:g->left_swing))arm+=times(-1060-arm,sinq(arm_phase(g,!i)));
        joint[2+i]=pivot(192,leg);joint[4+i]=pivot(376,arm);
        if(!invisible){
            box(4*side,12,0,7,24,7,LEG,leg);
            box(10*side,35,0,7,24,7,ARM,arm);
        }
        if(i&&g->casting&&base_kind(a.kind)==ROD){
            /* Keep the world-space line attached to the player's main
             * hand during the F5 walk and swing cycle. */
            Joint j=joint[4+i];
            Vec grip=joint_point(j,112,203,79);
            /* The hand holds texel (2.5,13.5). Keep the original angle
             * of the shaft, tilted slightly forward in the hand. */
            Vec u=scale(plus(ex,ez),3264),v=scale(ey,3712);
            Vec top=plus(minus(grip,scale(u,5*HALF)),scale(v,27*HALF));
            Vec right=plus(top,scale(u,UNIT(16))),down=scale(v,UNIT(16));
            rod_end=minus(plus(top,scale(u,27*HALF)),scale(v,3*HALF));
            if(icon_tile(ROD)){
                extra=CAST_SHAFT;
                face(top,right,minus(right,down),minus(top,down),0,0);
                extra=-1;
            }else{
                Vec half=scale(ex,1800);
                int save=bank;bank=0;extra=-1;
                face(minus(grip,half),plus(grip,half),plus(rod_end,half),minus(rod_end,half),174,0);
                bank=save;
            }
        }else equipped_item(joint[4+i],side*112,i?charge.icon:a.kind,i?charge.pull:0);
    }
    int first=active->actor_spans;
    player_gear(g->armor,joint);
    if(!portrait)remember_gear(first);
    if(g->actor_spans+worker.folded>begin_count)g->drawn++;
}
