/* The dock is drawn once with four samples per axis. Its scratch area is
 * the existing desktop canvas, before wallpaper composition. Cache only
 * 44x44 RGB565 and 5-bit coverage per icon. */
#include "shell.h"
#include <string.h>
enum { S=44, STEP=4, SZ=S*STEP };
static Pixel color[DOCK_COUNT][S][S];
static uint8_t opacity[DOCK_COUNT][S][S];
static void stroke(int x,int y,int a,int b,int thickness,Pixel c){
    for(int i=-thickness/2;i<=thickness/2;i++){
        line(x+i,y,a+i,b,c);line(x,y+i,a,b+i,c);
    }
}
static void face(int x,int y,int r,Pixel a,Pixel b){
    for(int j=-r;j<=r;j++){
        int k=0;
        while(k*k+j*j<r*r)k++;
        fill(x-k,y+j,2*k+1,1,blend(a,b,(j+r)*32/(2*r)));
    }
}
static void paper(int x,int y,int width,int height,Pixel rule){
    roundbox(x,y+4,width,height,9,RGB(0x6e8996));
    gradient(x,y,width,height,9,WHITE,RGB(0xe9eff1));
    for(int i=0;i<5;i++)fill(x+15,y+26+i*17,width-29-(i==4?22:0),4,rule);
}
static void paint(int id){
    switch(id){
    case 0: /* Manilla folder and two sheets */
        roundbox(12,36,79,50,12,RGB(0x429cc4));
        gradient(12,51,151,99,9,RGB(0x39abc7),RGB(0x225d91));
        roundbox(21,58,129,79,4,RGB(0xcde7ee));
        roundbox(28,64,125,62,5,SNOW);
        for(int j=0;j<72;j++){
            int x=20-j/10;
            fill(x,80+j,151,1,blend(RGB(0x93ebf6),RGB(0x2980b9),j*32/71));
            if(j<3)fill(x,80+j,151,1,WHITE);
        }
        break;
    case 1: /* Glass globe */
        face(88,90,73,RGB(0xd2fbff),RGB(0x688493));
        face(88,89,67,RGB(0x29d0d7),RGB(0x15447e));
        for(int i=-60;i<=60;i++){
            int w=0;while(w*w+i*i<4130)w++;
            for(int j=-1;j<=1;j+=2)fill(86+j*(w*49/100),89+i,4,1,SNOW);
            if(i%29>=-1&&i%29<=1)fill(88-w,89+i,2*w,1,SNOW);
        }
        for(int i=0;i<10;i++)stroke(62+i*8,39-i%5,68+i*8,52-i%5,2,RGB(0x6de7f0));
        for(int i=-13;i<=13;i++){
            stroke(89+i,93+i,125,42,2,RGB(0xe45a41));
            stroke(89+i,93+i,53,143,2,WHITE);
        }
        disc(89,93,8,DEEP);disc(89,93,5,SNOW);
        break;
    case 2:
        roundbox(24,22,132,138,10,RGB(0xd19b30));
        gradient(23,23,132,129,8,RGB(0xfff9d3),RGB(0xffe791));
        gradient(23,25,132,25,5,RGB(0xffc267),RGB(0xef9633));
        for(int i=0;i<5;i++)fill(23,66+i*16,132,2,RGB(0xb1bdad));
        fill(49,50,2,101,RGB(0xe59073));
        for(int i=0;i<5;i++){
            disc(39+25*i,33,5,RGB(0x8c5324));
            roundbox(36+25*i,14,6,21,3,RGB(0xf0f6f6));
        }
        break;
    case 3:
        paper(29,16,116,143,RGB(0x88a7c2));
        roundbox(15,66,75,70,9,RGB(0x234d88));
        gradient(15,62,75,70,9,RGB(0x47a5dc),RGB(0x1c599d));
        for(int i=0;i<4;i++)fill(30,78+i*10,i==3?29:45,5,WHITE);
        stroke(91,151,155,58,19,RGB(0x885126));
        stroke(91,149,155,56,16,AMBER);
        stroke(90,148,154,55,5,RGB(0xfdea92));
        for(int j=0;j<15;j++)fill(81+j,160-j,j,1,RGB(0xc9985f));
        stroke(82,160,88,152,4,DEEP);
        break;
    case 4:
        roundbox(29,19,122,144,8,SLATE);
        gradient(29,16,122,144,8,WHITE,RGB(0xdcefe9));
        roundbox(38,27,104,18,4,RGB(0x229979));
        for(int i=0;i<5;i++)fill(38+i*26,49,2,94,RGB(0x8bbdac));
        for(int i=0;i<6;i++)fill(38,49+i*19,106,2,RGB(0x8bbdac));
        roundbox(14,70,89,75,8,RGB(0x136549));
        gradient(14,65,89,76,8,RGB(0x4bc69b),RGB(0x127558));
        for(int i=0;i<3;i++)roundbox(29+i*21,104-i*10,13,20+i*10,2,i==2?RGB(0xffde91):WHITE);
        break;
    case 5:
        roundbox(28,14,120,151,16,RGB(0x67889a));
        gradient(29,12,118,146,14,RGB(0xf4f6f3),RGB(0xaebeca));
        roundbox(41,24,94,36,6,INK);
        roundbox(45,28,86,27,4,RGB(0xc2dfd9));
        for(int i=0;i<3;i++){
            int x=78+i*17;fill(x,33,12,3,SLATE);fill(x+9,33,3,17,SLATE);
            if(i!=2){fill(x,40,12,3,SLATE);fill(x,47,12,3,SLATE);}
        }
        for(int j=0;j<4;j++)for(int i=0;i<4;i++){
            int x=41+i*24,y=69+j*20;
            roundbox(x,y+2,21,16,4,SLATE);
            roundbox(x,y,21,15,4,i==3?RGB(0xe39432):j?WHITE:RGB(0x65808e));
        }
        break;
    case 6:
        for(int j=0;j<68;j++)for(int i=0;i<73;i++){
            Pixel c=j<12?RGB(0x419686):j<23?RGB(0x496754):RGB(0x704633);
            if((i/11+j/12)%3==0)c=blend(c,WHITE,3);
            dot(88+i,88+j-i/2,c);
            dot(87-i,88+j-i/2,blend(c,SNOW,9));
        }
        for(int j=0;j<74;j++){
            int d=j<37?j*2:(74-j)*2;
            fill(88-d,14+j,2*d,1,blend(RGB(0x63c09b),RGB(0x388264),j*32/74));
            if(j<12)fill(88-d,14+j,2*d,1,SNOW);
        }
        for(int k=0;k<3;k++){
            int x=k==0?51:k==1?119:86,y=k==0?59:k==1?60:73;
            fill(x-3,y-30,6,37,RGB(0x774b3b));
            for(int i=0;i<3;i++){
                for(int j=0;j<32;j++){
                    int w=j*2/3;
                    fill(x-w,y+j-35-i*11,2*w+1,1,RGB(0x195d53));
                    fill(x-w,y+j-35-i*11,w+1,1,RGB(0x8addaf));
                }
            }
        }
        break;
    default:
        for(int i=0;i<4;i++){
            Pixel c=i%2?RGB(0xe5eced):RGB(0xbacdd4);
            const int x[]={70,58,35,0},y[]={0,36,61,71};
            stroke(88-x[i],88-y[i],88+x[i],88+y[i],31,c);
            stroke(88+x[i],88-y[i],88-x[i],88+y[i],31,c);
        }
        face(88,88,64,WHITE,RGB(0x9eadbe));
        face(88,88,48,RGB(0x244456),RGB(0x6b8a99));
        face(88,88,42,RGB(0xbcd0d9),RGB(0xe6eff1));
        face(88,88,28,RGB(0x4b7886),RGB(0x123347));
        break;
    }
}
void dock_art(void){
    static int made;
    if(made)return;
    made=1;
    /* Reserve an otherwise unused key for a transparent sample. */
    static const Pixel key=0xf81f;
    Rect save=clip;clip=(Rect){0,0,SZ,SZ};
    for(int id=0;id<DOCK_COUNT;id++){
        fill(0,0,SZ,SZ,key);paint(id);
        for(int y=0;y<S;y++)for(int x=0;x<S;x++){
            int r=0,g=0,b=0,n=0;
            for(int v=0;v<STEP;v++)for(int u=0;u<STEP;u++){
                Pixel c=canvas[(y*STEP+v)*WIDTH+x*STEP+u];
                if(c==key)continue;
                r+=c>>11;g+=(c>>5)&63;b+=c&31;n++;
            }
            opacity[id][y][x]=2*n;
            if(n)color[id][y][x]=((r+n/2)/n<<11)|((g+n/2)/n<<5)|((b+n/2)/n);
        }
    }
    fill(0,0,SZ,SZ,0);clip=save;
}
void dock_image(int x,int y,int id){
    Rect a=cut((Rect){x,y,S,S},clip);
    if(!a.w||!a.h)return;
    for(int v=a.y;v<a.y+a.h;v++){
        Pixel *dst=canvas+WIDTH*v;
        for(int u=a.x;u<a.x+a.w;u++){
            unsigned k=opacity[id][v-y][u-x];
            if(!k)continue;
            Pixel c=color[id][v-y][u-x];
            dst[u]=k==32?c:blend(dst[u],c,k);
        }
    }
}
