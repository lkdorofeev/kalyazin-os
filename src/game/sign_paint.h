/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Mounted text and frame contents use the actor depth pass, so both
 * disappear behind intervening blocks. Each visible line is broken into
 * 16x16 tiles of a 96x48 canvas. Empty tiles never enter the span queue. */
#include "glyphs.inc"
#include "lettering.inc"

static int pick_cell(uint32_t key){
    for(int i=0;i<INLAYS;i++){
        unsigned h=((key*2654435761u>>23)+i)&511;
        if(inlays[h].frame!=paint_frame){
            inlays[h].key=key;inlays[h].frame=paint_frame;
            return h+1;
        }
    }
    return 0;
}
static void draw_letters(const Lettering *b,uint8_t paper[48][96]){
    uint8_t dye=(b->glow?bright_index:ink_index)[b->tint];
    memset(paper,0,96*48);
    for(int j=0;j<4;j++){
        const char *row=b->line[j];
        int width=0;
        for(int i=0;row[i];i++)width+=1+gamefont[row[i]-32][8];
        int px=(97-width)/2;
        for(int i=0;row[i];i++){
            const uint8_t *font=gamefont[row[i]-32];
            for(int y=0;y<8;y++){
                unsigned bits=font[y];
                while(bits){
                    int x=px+__builtin_ctz(bits);bits&=bits-1;
                    if((unsigned)x>=96)continue;
                    paper[2+12*j+y][x]=dye;
                    if(b->glow&&x<95)paper[3+12*j+y][x+1]=ink_index[0];
                }
            }
            px+=font[8]+1;
        }
    }
}
static int needs_ink(const Lettering *b){
    return b->line[0][0]||b->line[1][0]||b->line[2][0]||b->line[3][0];
}
static void board_words(Level *w,Store *s,int back,Kind k){
    Plaque *p=sign_text(w,s);if(!p)return;
    const Lettering *b=p->side+back;
    if(!needs_ink(b))return;
    unsigned token=(s->heat<<1)|back;
    unsigned index=s-w->stores;
    uint16_t *tile=writing_cache[index].slot;
    unsigned key=0x80000000u|(token<<6);
    unsigned ready=0,mask=writing_cache[index].mask;
    if(writing_cache[index].token==token){
        for(unsigned cells=mask;cells;cells&=cells-1){
            int j=__builtin_ctz(cells);
            if(tile[j]&&inlays[tile[j]-1].key==key+(unsigned)j){
                inlays[tile[j]-1].frame=paint_frame;ready|=1u<<j;
            }
        }
    }else{mask=0;writing_cache[index].token=token;}
    if(!mask||mask!=ready){
        uint8_t paper[48][96];draw_letters(b,paper);
        for(int j=0;j<18;j++){
            if(ready>>j&1)continue;
            uint8_t *row=(uint8_t*)&paper+(j/6)*16*96+(j%6)*16;
            /* Test the 16 rows for ink, with no unaligned word access. */
            int visible=0;
            for(int y=0;y<16&&!visible;y++)
                if(memcmp(row+y*96,(uint8_t[16]){0},16))visible=1;
            if(!visible)continue;
            mask|=1u<<j;
            int h=pick_cell(key+j);tile[j]=h;
            if(!h)continue;
            uint8_t *dst=scene->textures[FIRST_INLAY+h-1];
            for(int y=0;y<16;y++)memcpy(dst+16*y,row+96*y,16);
            ready|=1u<<j;
        }
        writing_cache[index].mask=mask;
    }
    int hang=k<POST_SIGN,mid=hang?13:k<WALL_SIGN?24:16;
    /* 1/128 block offset from the board. The plate is already in the
     * cached terrain pass, this pass only contributes ink. */
    int z=k>=WALL_SIGN?12:back?2:-2;
    Vec center=plus(local(0,mid,z),scale(ez,back?512:-512));
    Vec step=scale(ex,(back?-1:1)*(hang?8704:10240));
    Vec drop=scale(ey,hang?-10922:-10240);
    Vec top=minus(minus(center,scale(step,3*ONE)),scale(drop,3*HALF));
    int save=light;
    if(b->glow)light=8;
    while(ready){
        int j=__builtin_ctz(ready);ready&=ready-1;
        Vec a=plus(top,plus(scale(step,UNIT(j%6)),scale(drop,UNIT(j/6))));
        Vec r=plus(a,step),lo=plus(a,drop);
        extra=FIRST_INLAY+tile[j]-1;
        face(a,r,plus(r,drop),lo,0,0);
    }
    light=save;extra=-1;
}
/* The 140 gallery tiles stay in the executable until requested. Hash
 * them into the same replaceable atlas as trims and lettering. */
static int art_cell(unsigned tile){
    unsigned key=0x90000000u|tile;
    for(unsigned i=0;i<INLAYS;i++){
        unsigned h=((key*2654435761u>>23)+i)&511;
        if(inlays[h].key==key){
            inlays[h].frame=paint_frame;return FIRST_INLAY+h;
        }
        if(!inlays[h].key)break;
    }
    int n=pick_cell(key);
    if(!n)return -1;
    memcpy(scene->textures[FIRST_INLAY+n-1],canvas_tiles[tile],256);
    return FIRST_INLAY+n-1;
}
static void wall_picture(Vec at,const Store *s){
    if(!s->recipe||s->recipe>PICTURES||s->progress>3)return;
    int yaw=s->progress*1024;
    const Picture *a=collection+s->recipe-1;
    int wide=(a->width-1)*HALF;
    at.x+=times(wide,cosq(yaw));at.z-=times(wide,sinq(yaw));
    at.y+=a->height*HALF;
    if(!begin(at,yaw,1)||dot(origin,ez)<-28672)return;
    int first=active->actor_spans+worker.folded;
    /* Plane is inset one sixteenth from the supporting wall. Copying
       shared corners avoids seams between adjacent 16x16 source tiles. */
    Vec start=local(-16*a->width,16*a->height,14);
    int width=a->width*a->density,height=a->height*a->density;
    Vec h=a->density==1?ex:scale(ex,HALF),v=a->density==1?ey:scale(ey,HALF);
    for(int j=0;j<height;j++){
        Vec endrow=minus(start,v);
        Vec left=start,lower=endrow;
        for(int i=0;i<width;i++){
            Vec right=plus(left,h),under=plus(lower,h);
            extra=art_cell(a->first+i+j*width);
            if(extra>=0)face(left,right,under,lower,0,1);
            left=right;lower=under;
        }
        start=endrow;
    }
    extra=-1;
    if(active->actor_spans+worker.folded>first)active->drawn++;
}
/* Six demand-loaded tiles cover the entire 20x40 banner. The margins
 * leave room for a two-pixel stave and a horizontal rail. A design is
 * immutable until the next level load, so identical copies share tiles. */
static int flag_tile(Level *w,Stack flag,int hanging,unsigned cell){
    unsigned id=flag.style;
    int color=flag.kind-BANNER;
    unsigned key=0xa0000000u|(hanging<<16)|(id<<8)|(color<<4)|cell;
    for(unsigned i=0;i<INLAYS;i++){
        unsigned h=((key*2654435761u>>23)+i)&511;
        if(inlays[h].key==key){
            inlays[h].frame=paint_frame;return FIRST_INLAY+h;
        }
        if(!inlays[h].key)break;
    }
    int n=pick_cell(key);
    if(!n)return -1;
    const Silk *s=silk_of(w,flag);
    uint8_t *dest=scene->textures[FIRST_INLAY+n-1];
    int ox=(cell&1)*16-6,oy=(cell>>1)*16-4;
    for(int y=oy;y<oy+16;y++)for(int x=ox;x<ox+16;x++){
        int stave=y>=-2&&y<0&&x>=-2&&x<22;
        *dest++=stave?ink_index[2]:fabric_pixel(s,color,x,y,1);
    }
    return FIRST_INLAY+n-1;
}
static void draw_flag(Level *w,Stack flag,Kind k){
    if(!banner(flag.kind))return;
    int first=active->actor_spans+worker.folded;
    int hanging=k==HANGING_FLAG,top=hanging?30:56;
    Fx swing=(sinq((active->ticks*23+flag.kind*107)&4095)>>4);
    int back=hanging?13:-2;
    Vec step=scale(ex,HALF),v=scale(ey,HALF);
    Vec start=local(-16,top+4,back);
    int shade=dot(ez,origin)<0?2:0;
    for(int j=0;j<3;j++){
        Vec endrow=plus(minus(start,v),scale(ez,times(swing,4096*(j+1))-512));
        Vec left=start,lower=endrow;
        for(int i=0;i<2;i++){
            Vec right=plus(left,step),under=plus(lower,step);
            extra=flag_tile(w,flag,hanging,2*j+i);
            if(extra>=0)face(left,right,under,lower,0,shade);
            left=right;lower=under;
        }
        start=endrow;
    }
    extra=-1;
    if(active->actor_spans+worker.folded>first)active->drawn++;
}
static void wall_art(Level *w,Store *s,Kind k){
    if(flag_node(k)){draw_flag(w,s->cells[0],k);return;}
    unsigned turn=heading(w,s->pos-1);
    int first=active->actor_spans+worker.folded;
    if(in_frame(k)){
        Stack a=s->cells[0];
        if(!a.kind)return;
        if(turn>=4){
            Vec tmp=ez;
            ez=scale(ey,turn==4?-ONE:ONE);
            ey=scale(tmp,turn==4?ONE:-ONE);
        }
        Vec mid=plus(origin,plus((Vec){0,cp>>1,sp>>1},scale(ez,28032)));
        if(dot(ez,mid)<=0)return;
        if(k==GLOW_FRAME)light=8;
        if(a.kind==FILLED_MAP&&wall_survey(a,mid,s->progress)){
            if(active->actor_spans+worker.folded>first)active->drawn++;
            return;
        }
        int img=icon_tile(a.kind);if(!img)img=node_tile(a.kind,4);
        if(!img)return;
        int theta=(s->progress&7)*512;
        Fx u=times(cosq(theta),17920),v=times(sinq(theta),17920);
        Vec right=minus(scale(ex,u),scale(ey,v)),up=plus(scale(ey,u),scale(ex,v));
        Vec top=plus(mid,up),bt=minus(mid,up);
        extra=img-1;
        face(minus(top,right),plus(top,right),plus(bt,right),minus(bt,right),0,0);
        extra=-1;
    }else{
        Fx distance=dot(origin,ez);
        if(k>=WALL_SIGN){
            if(distance<=-24576)return;
            board_words(w,s,0,k);
        }else if(abs(distance)>4096)board_words(w,s,distance<0,k);
    }
    if(active->actor_spans+worker.folded>first)active->drawn++;
}
