/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* 32 x 16 x 16 x 4 bits. Generated once on ARM. Four palettes share
 * the same 16-step haze and directional light table. */
#include "engine.h"
#define atlas (s->ready.small.tiles)
#define shades (s->ready.small.light)
static const uint16_t base[64]={
    0x49c5,0x6a87,0x8b88,0xa44c, 0x3bc4,0x54e5,0x6d87,0x96a9,
    0x12c4,0x23c6,0x4448,0x65aa, 0x6d06,0x8568,0x9e29,0xb6cb,
    0x1083,0x2106,0x31a7,0x4209, 0x632c,0x73ae,0x8c50,0x9cf3,
    0xad96,0xc69a,0xe77d,0xffff, 0x5246,0x836b,0xb4b1,0xee78,
    0x3143,0x51e5,0x7267,0x8b49, 0x9bca,0xbcac,0xd5ae,0xee52,
    0x7547,0x9608,0xae69,0xd70c, 0xb4ad,0xde34,0xf6d8,0xff5a,
    0x20cd,0x216f,0x2232,0x22d5, 0x3376,0x4c58,0x6d7b,0xa69d,
    0x68e3,0x9965,0xc205,0xf348, 0xe503,0xfe06,0xfeca,0xffb3
};
static uint32_t mix(uint32_t a,uint32_t b,int t){
    uint32_t r=16-t;
    return ((((a&0xf81f)*r+(b&0xf81f)*t)>>4)&0xf81f)|
           ((((a&0x07e0)*r+(b&0x07e0)*t)>>4)&0x07e0);
}
static unsigned texel(int k,unsigned x,unsigned y,unsigned h){
    unsigned j=(h>>6)&3,noise=(h&7)==0?2:(h&3)==1?0:1;
    unsigned cell=((x>>2)+(y>>2)*3)*37;
    unsigned ore=x+4*y+(h&1);ore-=19*((ore*3450u)>>16);
    switch(k){
    case 0:return (h&7)?12+noise:4+j;
    case 1:if(y<2+(h&3))return 4+j;
           if(y==5)return 1;
           return (h&15)?1+noise:j;
    case 2:return (h&15)?1+noise:j;
    case 3:return 4+((cell+noise)&3);
    case 4:return !((x+(y&4))&7)||!(y&3)?3:4+noise;
    case 5:case 30:
        if(!(y&3)||!((x+(y&4)*2)&15))return 1;
        return (k==5?4:2)+noise;
    case 6:return 1+((x*x+((h&15)==0)+(y>=9))&3);
    case 7:{
        unsigned a=x<8?x:15-x,b=y<8?y:15-y;
        return a&&b?3+((a<b?a:b)&3):1;}
    case 8:return (h&7)==0?0:8+j;
    case 9:return !x||!y||x==15||y==15?7:(x+y==7||x+y==11)?6:0;
    case 10:return 2+noise+((y&7)==(x>>2));
    case 11:return 12+noise;
    case 12:return 9+noise;
    case 13:return !(y&3)||!((x+(y&4))&7)?7:(k==13?8:4)+noise;
    case 14:return 4+noise;
    case 15:case 16:case 17:
        return ore<4&&x>1&&x<14&&y>1&&y<14?
            (k==15?1:k==16?12:5)+noise:4+noise;
    case 18:return 9+noise+((x^y)&3);
    case 19:{unsigned v=x*17+x*x*5;return y+v-15*((v*4370u)>>16)>=16?4+j:0;}
    case 20:return x>=5&&x<=10&&y>2&&y<8?9+j:(x==7||x==8)&&y>=7?2:0;
    case 21:return (x>6&&x<9&&y>4)?(y<8?15:9):0;
    case 22:return ((0x8421u>>x)|(0x8421u>>y))&1?1:4+noise;
    case 23:return (x>2&&x<13&&((y>2&&y<6)||(y>8&&y<14)))?1+noise:5+noise;
    case 24:return y==4||!x||x==15?1:x>6&&x<9&&y>=4&&y<=7?15:4+noise;
    case 25:{unsigned v=x*x+3*(y>>3);return y%8<2?8:1+v-14*((v*4682u)>>16);}
    case 26:return 8+noise;
    case 27:return 1+((h&7)==0?3:noise);
    case 28:return y%8==0?3:5+noise;
    case 29:return !(x&1)&&y>(x&7)?9+j:0;
    default:return x==0||y==0||x==15||y==15?8:13+noise;
    }
}
/* Filter from the canonical palette at a medium change. No extra
 * framebuffer pass, cumulative dye, or changes to the UI icons. */
static unsigned immersed(unsigned v,unsigned sky,unsigned medium){
    if(medium==2)return mix(v,0xf280,7);
    unsigned r=((v>>11)*10+(sky>>11)*6+8)>>4;
    unsigned g=(((v>>5)&63)*13+((sky>>5)&63)*3+8)>>4;
    unsigned b=((v&31)*12+(sky&31)*4+8)>>4;
    return (r<<11)|(g<<5)|(b+(31-b)/4);
}
static unsigned shade(unsigned v,int level){
    return level<6?mix(v,0x0823,12-2*level):v;
}
/* Reuse the same daylight, distance and camera-medium calculation on
 * the close materials which retain RGB565 outside the indexed atlas.
 * Only the game links atlas.c. These samples are cached between frames. */
uint16_t material_light(unsigned color,unsigned level,unsigned haze){
    unsigned ambient=haze?((haze>>16)&15)-1:6;
    unsigned sky=haze?haze&65535:0xbe7d,medium=haze>>20;
    unsigned v=shade(color,level>6?ambient:level);
    if(medium)v=immersed(v,sky,medium);
    return level>6?mix(v,sky,((level-6)*228)>>7):v;
}
void tint_atlas(Shared *s,unsigned sky,int ambient,unsigned medium,unsigned previous){
    for(int c=0;c<256;c++){
        unsigned raw=s->palette[c];
        if(medium||previous)for(int k=0;k<=6;k++){
            unsigned v=shade(raw,k);
            if(medium)v=immersed(v,sky,medium);
            s->ready.light[k][c]=c?(uint16_t)v:0;
        }
        unsigned v=shade(raw,ambient);
        if(medium)v=immersed(v,sky,medium);
        for(int k=7;k<16;k++)
            s->ready.light[k][c]=c?(uint16_t)mix(v,sky,((k-6)*228)>>7):0;
    }
}
void make_atlas(Shared *s){
    if(s->detail&1){
        for(int k=0;k<16;k++)for(int c=0;c<256;c++){
            unsigned v=shade(s->palette[c],k);
            if(k>6)v=mix(v,0xbe7d,((k-6)*228)>>7);
            s->ready.light[k][c]=c?(uint16_t)v:0;
        }
        for(int t=0;t<128;t++)for(int i=0;i<64;i++)
            s->icons[t][i]=s->palette[s->textures[t][(i>>3)*32+(i&7)*2]];
        return;
    }
    uint32_t h=0x9268505u;
    for(int k=0;k<32;k++)for(int i=0;i<256;i++){
        h^=h<<13;h^=h>>17;h^=h<<5;
        uint8_t *b=&atlas[k][i>>1];unsigned v=texel(k,i&15,i>>4,h);
        if(i&1)*b|=(uint8_t)(v<<4);else *b=(uint8_t)v;
    }
    for(int k=0;k<16;k++)for(int c=0;c<64;c++){
        unsigned v=base[c];
        if(k<6)v=mix(v,0x0823,12-2*k);
        if(k>6)v=mix(v,0xbe7d,((k-6)*228)>>7);
        shades[k][c]=(uint16_t)v;
    }
    for(int t=0;t<128;t++)for(int i=0;i<64;i++){
        unsigned p=atlas[t&31][(i>>3)*16+(i&7)]&15;
        s->icons[t][i]=p?base[(t>>5)*16+p]:0;
    }
}
