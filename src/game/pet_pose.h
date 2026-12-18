/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Articulate the original BB3D boxes in model space, before projection.
 * Forepaws stay planted, the pelvis rolls down, rear feet fold forward
 * and the muzzle stays level. Units are 1/256 of a block. */
static void seated_point(int t,int i,int joint,int *y,int *z){
    int wolf=t==BEAST_WOLF,h=*y,d=*z;
    if(joint==1||joint==2){
        *y=wolf?(h*77910+HALF)>>16:h;
        *z=d-(wolf?13:23);
    }else if(joint==3||joint==4){
        *y=d+(wolf?106:105);
        *z=(wolf?38:24)-h;
    }else if(joint==9){
        /* Keep the tail's original thickness. Rotate the wolf's single
         * box; translate both cat segments together at their shared bend. */
        if(wolf){
            *y=17+(((h-74)*55151-(d+172)*35403+HALF)>>16);
            *z=-188+(((h-74)*35403+(d+172)*55151+HALF)>>16);
        }else{
            *y=h-65;*z=d+16;
        }
    }else if(wolf?(i<8||(i>=40&&i<48)):(i>=32&&i<40)){
        int a=h-(wolf?145:105),b=d+(wolf?90:80);
        *y=(wolf?70:64)+((a*52429+b*39322+HALF)>>16);
        *z=(wolf?-70:-57)+((b*52429-a*39322+HALF)>>16);
    }else{
        *y=h+(wolf?44:70);
        *z=d-(wolf?26:40);
    }
}
