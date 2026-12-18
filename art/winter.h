/* Layers are anchored to the owner's tree line. Each spruce grows from a
 * single irregular spine with alternating boughs. The sun catches their
 * upper, left-hand sprays, leaving blue undersides against the deep green. */
typedef struct {Col low,lit,ice;} Needle;
static const Needle grove[]={
    {0x466777,0x789aa4,0xcfd6d8},{0x264b5c,0x5f8c96,0xbccbd0},
    {0x183c4c,0x49818e,0xafc5c8},{0x153847,0x3c858c,0xb5cbcb},
    {0x113944,0x29949a,0xb2dada},{0x093746,0x1692a6,0xe2e6e5}};
static void spruce(int x,int base,int h,Needle pal,int spread,int snow){
    int top=base-h,lean=jitter(h/25),radius=h*spread/100;
    int shift=jitter(22);
    Col bark=mix(pal.low,0x876c57,88);
    stroke(x,base,x+lean,top,h/24+2,1,bark,240);
    stroke(x-2,base,x+lean,top+h/3,h/88+1,1,mix(bark,pal.ice,92),176);
    int rows=lim(h/14,6,27);
    for(int j=rows-1;j>=0;j--){
        int height=(j+1)*h/(rows+1);
        if(spread>=24)height=height*87/100;
        int cx=x+lean-lean*height/h,cy=top+height;
        int thick=3+h/53+height/25;
        int bw=radius*(height*3+h)/(4*h);
        if(j<2)bw=bw*(j+1)/3;
        if(j>=rows-2)bw=bw*(11+rows-j)/14;
        for(int k=0;k<3;k++){
            int sign=k==0?1:k==1?-1:(rnd(2)?1:-1);
            int w=larger(2,bw*(73+rnd(56))/100);
            if(k==2)w=w*(27+rnd(34))/100;
            int v=cy+jitter(h/42),rise=rnd(larger(1,w/4));
            int down=(w*(14+rnd(36)))/100 + h/(rows*2)+(k==2?thick:0);
            if(spread>=24)down=smaller(down,larger(3,base-v-h/13));
            int ey=smaller(v+down-rise/2,base-3);
            int light=(sign<0?101:54)+shift+jitter(29)-(k==2?31:0);
            Col dark=mix(pal.low,pal.lit,lim(light-86,0,110));
            Col lit=mix(pal.low,pal.lit,light+46);
            bend(cx,v,cx+sign*w/2,v+down,cx+sign*w,ey,thick+4,2,dark,252);
            int flakes=(!rnd(spread>=24?3:6)||j%7==2)&&snow;
            for(int t=0;t<w;t+=2+rnd(3)){
                int q=256*t/w;
                int X=cx+sign*t,Y=v+down*(q*(512-q)>>8)/256-rise*q*q/131072;
                int fan=thick*(432-q)/324+2+rnd(5);
                if(spread>=24)fan=fan*4/5;
                int length=fan*(5+rnd(5))/7;
                int k1=rnd(2);
                Col c=mix(dark,lit,rnd(176));
                stroke(X,Y,X+sign*(length/2+rnd(4)),Y+length,fan/2+1,1,c,224);
                stroke(X,Y+1,X+sign*fan,Y+fan/4+jitter(3),fan/2,2,c,229);
                int fx=X+(fan/2+rnd(4))*sign,fy=Y-(fan*(3+rnd(6)))/9;
                c=mix(dark,lit,73+rnd(183));
                stroke(X,Y,fx,fy,fan/2+1,1,c,251);
                if(k1||j<2)stroke(X,Y-2,X+sign*rnd(6),fy-2,2,1,lit,205);
                if(flakes&&rnd(4)){
                    if(spread>23&&rnd(6)==1)flake(X+sign*3,Y-fan/3,fan/2+1,2,-sign*2,pal.ice,143);
                    Col white=mix(lit,pal.ice,snow);
                    stroke(X,Y-fan/3,fx+sign*3,fy+1,2+fan/3,1,white,174+rnd(80));
                }
            }
        }
    }
    for(int i=1;i<h/9;i+=3){
        int dx=(rnd(2)?1:-1)*(2+rnd(i/3+1));
        stroke(x+lean,top+i,x+lean+dx,top+i-3,3,1,mix(pal.low,pal.lit,72+rnd(156)),241);
    }
}
static void twig(int x,int y,int dx,int rise,int w,int depth,Col color,int side){
    int midx=x+dx/2+jitter(rise/(depth>2?6:4)+1),midy=y-rise/2;
    int X=x+dx,Y=y-rise,cut=larger(w*7/12,1);
    Col bark=tone(color,jitter(10));
    bend(x,y,midx,midy,X,Y,w,cut,bark,239);
    if(w>=4){
        bend(x-w/3,y,midx-w/3,midy,X-cut/3,Y,w/3,1,mix(bark,0xe3d0b1,118),215);
        if(w>7)stroke(x+w/4,y,x+dx/2+w/4,midy,w/4,1,mix(bark,0x25313d,113),188);
    }
    if(depth<=0||rise<5)return;
    int d=rise*(67+rnd(22))/100,fork=rise*(38+rnd(49))/100;
    int fl=smaller(abs(dx),rise);
    int hx=(dx*2/3)+jitter(rise*2/3);
    int dir=rnd(2)?1:-1;
    twig(X,Y,hx,larger(3,d+fl/9),cut,depth-1,bark,side);
    int h=larger(2,fork*(48+rnd(72))/100);
    twig(X,Y,dx/6+side*(d/2+rnd(d/2+4)),h,larger(1,cut*4/5),depth-1,bark,-side);
    if(depth>=2&&rnd(4)){
        int r=d*(34+rnd(31))/100;
        twig((2*midx+x+X)/4,midy,dx/4+dir*r,r,larger(1,w/3),depth-2,bark,-dir);
    }
}
static int rim(int x){
    static const int y[]={186,189,210,224,228,213,214,222,248,251,268,260,245,221,223,216,230};
    int u=lim(x,0,799);
    return lerp(y[u/50],y[u/50+1],(u%50)*256/50);
}
static int bank(int x){
    return 296+abs(x-587)/32+wash(x,0,136,64,81)/26+wash(x,3,28,12,23)/47;
}
static void woods(void){
    seed=30740913;
    for(int layer=0;layer<5;layer++){
        Needle p=grove[layer];
        for(int x=0;x<SW;x++){
            int u=x/S;
            int crest=lerp(rim(u),bank(u)-14,layer*53);
            int g=wash(x,layer*43,198,47,6)/17+wash(x,layer*15,46,36,7)/27;
            int y0=(crest+g+18-layer)*S+jitter(7);
            Col base=mix(p.low,p.lit,lim(39+wash(x,95,40,64,21)/2+jitter(9),0,97));
            if(y0>SH)y0=SH;
            for(int y=y0;y<330*S;y++)
                paper[y][x]=mix(base,p.low,lim((y-y0)*2,0,202));
        }
        for(int x=-34;x<W+30;){
            int level=lerp(rim(x),bank(x)-17,layer*53);
            int h=larger(55, (52+rnd(51)-layer*6)*S);
            int y=(level+12+jitter(4))*S+h*17/24;
            if(x>347&&x<602)y+=6*S;
            spruce(x*S,y,h,p,13+rnd(10),105-layer*10);
            x+=7+rnd(11-layer);
        }
        if(layer==1||layer==3){
            for(int i=0;i<(layer==1?51:33);i++){
                int x=rnd(SW),h=14+rnd(20);
                int base=lerp(rim(x/S),bank(x/S)-6,layer==1?148:235)*S;
                Col bark=mix(0x5f7982,0xe6e3d7,layer==1?75+rnd(125):111+rnd(143));
                twig(x,base,jitter(12),h*S/2,3+rnd(3),3,bark,rnd(2)?1:-1);
            }
        }
        /* Shallow light between the belts of trees. */
        for(int j=0;j<380;j++){
            int x=rnd(SW),y=lerp(rim(x/S),bank(x/S)-4,layer*56)*S+rnd(146);
            int w=12+rnd(146);
            flake(x,y,w,1+rnd(8),jitter(6),j%3?0xbae0e2:0x24596a,18+rnd(53));
        }
    }
    /* Yellow-white rifts of exposed birch in the turquoise understorey. */
    for(int i=0;i<27;i++){
        int xx=rnd(SW);
        for(int j=0;j<1+i%3;j++){
            int x=xx+jitter(26);
            int y=bank(x/S)*S-rnd(71);
            int strength=64+rnd(185);
            if((i+1)%3==0||(x>=338*S&&x<=584*S))strength=strength*4/9;
            Col birch=mix(0x456570,0xede1c7,strength);
            int h=45+rnd(64);
            twig(x,y,jitter(12),h,4+rnd(4),3,birch,j%2?1:-1);
            flake(x,y,39+rnd(100),8,jitter(11),0x78c0c3,60);
        }
    }
    for(int i=0;i<168;i++){
        int x=rnd(SW);
        int y=bank(x/S)*S+jitter(21);
        spruce(x,y,22+rnd(80),grove[4],15+rnd(17),66);
    }
}
