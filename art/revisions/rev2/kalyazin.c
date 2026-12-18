/*
 * Winter at Kalyazin. C drawing for the 800 x 480 Smartbook display.
 * Composition, paint tones and traveller from the owner's original canvas.
 * No raster input. The large working surface is used only on the build host.
 */
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

enum {W=800,H=480,S=4,SW=W*S,SH=H*S};
typedef uint32_t Col;
static Col pix[H][W],paper[SH][SW];
static uint32_t seed=64050291;
static int rnd(unsigned n){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return (int)(seed%n);}
static int jitter(int n){return rnd(2*n+1)-n;}
static int lim(int x,int l,int h){return x<l?l:x>h?h:x;}
static Col mix(Col a,Col b,int k){
    unsigned t=lim(k,0,256);
    return (((a&0xff00ff)*(256-t)+(b&0xff00ff)*t)>>8&0xff00ff)|
           (((a&0xff00)*(256-t)+(b&0xff00)*t)>>8&0xff00);
}
static Col tone(Col a,int d){
    return (Col)lim((a>>16)+d,0,255)<<16|(Col)lim((a>>8&255)+d,0,255)<<8|lim((a&255)+d,0,255);
}
static int larger(int a,int b){return a>b?a:b;}
static int smaller(int a,int b){return a<b?a:b;}
static int lerp(int a,int b,int t){return a+((b-a)*t+128)/256;}
static int cubic(int a){return (a*a*(768-2*a)+32768)>>16;}
static int hash(int x,int y,unsigned s){
    uint32_t k=(unsigned)x*62473u+(unsigned)y*36912u+s*199973u;
    k^=k>>16;k*=0x7feb352du;k^=k>>15;k*=0x846ca68bu;k^=k>>16;
    return (k&255)-127;
}
/* Low-frequency washes. Long fibres follow the horizon in the two pale
 * bands of the painting. Keep the cold upper sky away from the sun. */
static int wash(int x,int y,int w,int h,unsigned s){
    x+=4096;y+=4096;
    int u=x/w,v=y/h,a=cubic(x%w*256/w),b=cubic(y%h*256/h);
    return lerp(lerp(hash(u,v,s),hash(u+1,v,s),a),
                lerp(hash(u,v+1,s),hash(u+1,v+1,s),a),b);
}
static void sky(void){
    for(int y=0;y<332;y++)for(int x=0;x<W;x++){
        int Y=y+wash(x,y,154,42,3)/17+wash(x,y,31,28,37)/18;
        int a=wash(x,Y,240,85,2),b=wash(x,Y,95,29,5);
        int haze=a/2+b/2+wash(x,Y,52,13,7)/3+wash(x,Y,26,5,13)/5;
        Col c=mix(0x91a6b9,0xf8f0e7,cubic(lim(16+Y+Y/4+a/5,0,256)));
        int dx=x-226,dy=(y-175)*2,d=dx*dx+dy*dy;
        int gold=(int)(256*57000/(d+57000));
        c=mix(c,0xffefd2,gold*7/8);
        c=mix(c,0xfffbec,256*12630/(d+12630));
        c=mix(c,haze>0?0xfff9eb:0x747c90,lim(abs(haze)*3/5-8,0,100));
        c=mix(c,0xfff6e0,lim((y-179)*2,0,85));
        pix[y][x]=tone(c,wash(x,Y,61,5,43)/28+wash(x,y,11,2,27)/43+jitter(1));
    }
}
#include "panels.h"
#include "reflector.h"
#include "brush.h"
#include "winter.h"
#include "walk.h"

/* Average fine strokes before packing. A small, seeded threshold variation
 * lets a very light snow gradient survive the panel's five-bit channels. */
static unsigned rgb565(int x,int y){
    unsigned r=0,g=0,b=0;
    for(int j=y*S;j<(y+1)*S;j++)for(int i=x*S;i<(x+1)*S;i++){
        Col c=paper[j][i];r+=c>>16;g+=c>>8&255;b+=c&255;
    }
    unsigned threshold=(unsigned)lim(127+hash(x,y,18)*5/6,0,254);
    int m=S*S;
    r=(r*31u+threshold*m)/(255u*m);
    g=(g*63u+threshold*m)/(255u*m);
    b=(b*31u+threshold*m)/(255u*m);
    return lim(r,0,31)<<11|lim(g,0,63)<<5|lim(b,0,31);
}
static void run(FILE *r,unsigned count,unsigned last){
    fputc(count&255,r);fputc(count>>8,r);fputc(last&255,r);fputc(last>>8,r);
}
int main(int argc,char **argv){
    if(argc!=3)return 2;
    sky();dish();
    for(int y=0;y<SH;y++)for(int x=0;x<SW;x++)paper[y][x]=pix[y/S][x/S];
    woods();field();solitary();
    FILE *r=fopen(argv[1],"wb"),*p=fopen(argv[2],"wb");
    if(!r||!p)return 1;
    unsigned last=0,count=0;
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        unsigned v=rgb565(x,y);
        fputc(v&255,p);fputc(v>>8,p);
        if(count&&(last!=v||count==65535)){run(r,count,last);count=0;}
        last=v;++count;
    }
    run(r,count,last);
    int error=ferror(r)||ferror(p);
    if(fclose(r)||fclose(p))error=1;
    return error;
}
