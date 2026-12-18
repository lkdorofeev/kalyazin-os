/* Shared RGB565 controls. Included by ink.c for the desktop and apps.
 * A partially repainted button must have exactly the same pixels as a full
 * one. Fixed elements use screen coordinates. Inside a vertically scrolling
 * page, advance the stipple by the displaced rows to keep it on the page. */
void glass_ramp_scrolled(int x,int y,int w,int h,int r,Pixel a,Pixel b,int scroll){
    Rect s=clip,q=cut(s,(Rect){x,y,w,h});
    if(!q.w||!q.h)return;
    static const uint8_t dither[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
    int den=h>1?h-1:1;
    r=bound(r,0,32);if(2*r>h)r=h/2;if(2*r>w)r=w/2;
    if(r&&!arc[r])prepare_arc(r);
    for(int j=q.y;j<q.y+q.h;j++){
        int t=j-y,k=t<r?t:(y+h-1-j);
        int f=t*512/den;
        int red=((a>>11)*(512-f)+(b>>11)*f+16)>>5;
        int green=(((a>>5)&63)*(512-f)+((b>>5)&63)*f+16)>>5;
        int blue=((a&31)*(512-f)+(b&31)*f+16)>>5;
        Pixel shade[4];
        for(int i=0;i<4;i++){
            int d=dither[((j+(scroll&3))&3)*4+i];
            shade[i]=(Pixel)((red+d)/16<<11|(green+d)/16<<5|(blue+d)/16);
        }
        Pixel *row=canvas+j*WIDTH;
        /* Only the corners need per-pixel alpha or an edge test. */
        int i=q.x,end=q.x+q.w;
        int flat=k<r?bound(x+w-r,q.x,end):end;
        if(k<r){
            for(;i<end&&i<x+r;i++)
                row[i]=blend(row[i],shade[i&3],arc[r][k*r+i-x]);
        }
        if(i<flat&&((uintptr_t)(row+i)&2)){row[i]=shade[i&3];i++;}
#if !defined(__BYTE_ORDER__) || __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        if(flat-i>=8){
            uint32_t a0=shade[i&3]|((uint32_t)shade[(i+1)&3]<<16);
            uint32_t b0=shade[(i+2)&3]|((uint32_t)shade[(i+3)&3]<<16);
            uint32_t *dst=(uint32_t *)(row+i);
            for(;i+8<=flat;i+=8,dst+=4){
                dst[0]=a0;dst[1]=b0;dst[2]=a0;dst[3]=b0;
            }
        }
#endif
        for(;i<flat;i++)row[i]=shade[i&3];
        for(;i<end;i++)
            row[i]=blend(row[i],shade[i&3],arc[r][k*r+x+w-1-i]);
    }
}
void glass_ramp(int x,int y,int w,int h,int r,Pixel a,Pixel b){
    glass_ramp_scrolled(x,y,w,h,r,a,b,0);
}
void glass_bevel(Rect t,int selected,int down,int enabled,int focused){
    int x=t.x,y=t.y,w=t.w,h=t.h,r=bound((h+1)/4,3,7);
    Rect vis=cut(clip,(Rect){x-4,y-4,w+8,h+8});if(!vis.w||!vis.h)return;
    if(focused){
        pane(x-3,y-3,w+6,h+6,r+3,RGB(0x4f9bff),10);
        pane(x-2,y-2,w+4,h+4,r+2,RGB(0x3a91f6),20);
        roundbox(x-1,y-1,w+2,h+2,r+1,RGB(0x94cdff));
    }else pane(x,y+1,w,h+1,r,BLACK,5);
    if(!enabled){
        roundbox(x,y,w,h,r,RGB(0xbcbcbc));
        glass_ramp(x+1,y+1,w-2,h-2,r-1,RGB(0xf8f8f8),RGB(0xe7e7e7));return;
    }
    if(selected){
        roundbox(x,y,w,h,r,down?RGB(0x163779):RGB(0x2166ae));
        glass_ramp(x+1,y+1,w-2,h-2,r-1,RGB(0x75b2fc),RGB(0x99e8ff));
        Rect prev=clip;
        int half=(h-2)/2;
        clip=cut(prev,(Rect){x,y+1,w,half});
        glass_ramp(x+1,y+1,w-2,h-2,r-1,RGB(0xeafaff),RGB(0x287cf8));
        clip=cut(prev,(Rect){x,y+1+half,w,h-2-half});
        glass_ramp(x+1,y+1,w-2,h-2,r-1,RGB(0x0065fa),RGB(0x81d8ff));
        clip=prev;fill(x+r,y+1,w-2*r,1,RGB(0xd2eaff));
        fill(x+r,y+2,w-2*r,1,RGB(0xc5e5ff));
        if(down)pane(x+1,y+1,w-2,h-2,r-1,RGB(0x00346e),10);
    }else{
        roundbox(x,y,w,h,r,RGB(0x8c8c8c));
        glass_ramp(x+1,y+1,w-2,h-2,r-1,WHITE,RGB(0xd1d1d1));
        pane(x+1,y+2,w-2,h/2-1,r-1,WHITE,12);
        fill(x+r,y+1,w-2*r,1,WHITE);
        if(down)pane(x+1,y+1,w-2,h-2,r-1,BLACK,8);
    }
}
/* Metal keys sit in a recessed socket. The symbol remains visible even
 * without a pointer. Color gives a second cue while the key is armed. */
void glass_lamp(int x,int y,int type,int hover){
    int enabled=type<3,close=type==0;
    Pixel rim=close?RGB(0x793e32):RGB(0x5d6a74);
    Pixel hi=close?RGB(0xfc9a7d):hover?RGB(0x87daff):RGB(0xeaf3f8);
    Pixel lo=close?RGB(0xbb4234):hover?RGB(0x428bce):RGB(0xa4b3bf);
    if(!enabled){hi=RGB(0xd9dbe0);lo=RGB(0xbac1c6);rim=RGB(0x929ba3);}
    if(close&&hover){hi=RGB(0xff8a5a);lo=RGB(0xe22a19);}
    roundbox(x-10,y-7,20,17,3,RGB(0xf5f9fc));
    roundbox(x-10,y-8,20,17,3,rim);
    glass_ramp(x-9,y-7,18,15,2,hi,lo);
    pane(x-9,y-7,18,7,2,WHITE,12);pane(x-8,y-7,16,1,0,WHITE,22);
    if(!enabled)return;
    for(int i=1;i>=0;i--){
        Pixel color=close?(i?RGB(0x933420):WHITE):i?RGB(0xf4f7f8):RGB(0x1a3549);
        if(close){
            line(x-4,y-3+i,x+2,y+3+i,color);line(x-3,y-3+i,x+3,y+3+i,color);
            line(x-4,y+3+i,x+2,y-3+i,color);line(x-3,y+3+i,x+3,y-3+i,color);
        }else if(type==1)fill(x-5,y+2+i,9,2,color);
        else{
            fill(x-5,y-4+i,10,2,color);fill(x-5,y+3+i,10,1,color);
            fill(x-5,y-2+i,1,5,color);fill(x+4,y-2+i,1,5,color);
        }
    }
}
void glass_track(int x,int y,int w,int n,int value,int focus){
    int count=n>1?n-1:1;
    int knob=x+bound(value,0,count)*w/count;
    roundbox(x,y-3,w,8,4,WHITE);
    roundbox(x,y-3,w,7,3,RGB(0x727779));
    glass_ramp(x+1,y-2,w-2,5,2,RGB(0x858a93),RGB(0xd1d4d5));
    if(n<=13)for(int i=0;i<n;i++){
        int u=x+i*w/count;
        fill(u,y+10,1,5,RGB(0x727272));fill(u+1,y+10,1,5,WHITE);
    }
    if(focus)roundbox(knob-10,y-11,20,22,6,RGB(0x73b7fa));
    pane(knob-8,y-7,17,18,4,BLACK,6);
    roundbox(knob-8,y-9,16,18,4,RGB(0x646b73));
    glass_ramp(knob-7,y-8,14,16,3,WHITE,RGB(0xa9b4be));
    pane(knob-7,y-7,14,6,2,WHITE,12);
    for(int j=-3;j<=3;j+=3){
        fill(knob+j,y-4,1,8,RGB(0x93989e));fill(knob+j+1,y-4,1,8,WHITE);
    }
}
void glass_check(int x,int y,int on,int hot,int radio){
    int r=radio?7:3;
    if(hot)roundbox(x-10,y-10,20,20,r+3,RGB(0x78bbff));
    roundbox(x-7,y-6,14,14,r,WHITE);
    roundbox(x-7,y-7,14,14,r,on?RGB(0x296bb3):RGB(0x737373));
    glass_ramp(x-6,y-6,12,12,r-1,on?RGB(0x5596f2):RGB(0xdadada),on?RGB(0x81daff):WHITE);
    if(on){
        pane(x-5,y-5,10,5,2,WHITE,18);
        if(radio)disc(x,y,3,RGB(0x10345a));
        else for(int i=0;i<2;i++){
            line(x-4+i,y-1,x-1+i,y+3,RGB(0x152b42));
            line(x-1+i,y+3,x+5+i,y-6,RGB(0x152b42));
        }
    }
}
void glass_scroll(int x,int y,int h,int length,int start,int count){
    if(length<=count||h<24)return;
    int tall=bound(h*count/length,18,h);
    int at=(h-tall)*bound(start,0,length-count)/(length-count);
    pane(x,y+at,7,tall,3,BLACK,15);
}
