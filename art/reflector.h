/* The second photograph is the perspective reference for this construction.
 * The rim is defined by measured left and right silhouettes at successive
 * elevations. Its axis and depth make the bowl asymmetrical in this view.
 * Coordinates in this file are drawing units, not texture samples. */
static Col model[400][552];
static void steel(int x,int y,Col c){if(x>=0&&x<552&&y>=0&&y<400)model[y][x]=c;}
static void bar(int x,int y,int X,int Y,Col c,int w){
    int dx=abs(X-x),dy=abs(Y-y),steps=(dx>dy?dx:dy);
    if(!steps)steps=1;
    for(int i=0;i<=steps;i++)for(int j=0;j<w;j++)
        steel(x+(X-x)*i/steps+(dx<=dy?j:0),y+(Y-y)*i/steps+(dx>dy?j:0),c);
}
typedef struct {int y,l,r;} Edge;
static int section(const Edge *s,int y,int side){
    while(s[1].y<y)s++;
    return side?s[0].r+(s[1].r-s[0].r)*(y-s[0].y)/(s[1].y-s[0].y):
        s[0].l+(s[1].l-s[0].l)*(y-s[0].y)/(s[1].y-s[0].y);
}
/* Render the structural steel as painted metal. The pale edges see the
 * evening sky. Bearing grease, chipped paint and grating stay in shadow. */
static Col structural(int x,int y,Col c){
    int value=((c>>16)*3+(c>>8&255)*5+(c&255)*2)/10;
    int streak=wash(x+y/18,y,5,57,481);
    int veil=wash(x,y,35,25,447);
    int tooth=hash(x,y,770);
    int hand=wash(x,y,4,9,242);
    int lit=(value-80)*2+lim((y-240)/3,-10,22);
    Col dark=mix(0x122d3c,0x607d90,lim(value*2-39,4,240));
    Col silver=mix(0x94a3a4,0xfffae8,value*2-233);
    Col base=mix(dark,silver,lim(lit+streak/6,0,249));
    if(value>199)base=mix(base,0xfff7df,71);
    if(value<67)base=mix(base,0x2a3343,66);
    if(streak>54&&x>407)base=mix(base,0xbc8566,(streak-45)/2);
    return tone(base,streak/18+veil/16+tooth/23+hand/14);
}
static void dish(void){
    static const Edge face[]={
        {34,309,320},{36,298,329},{41,286,340},{49,274,350},
        {60,261,360},{73,250,369},{90,238,376},{110,227,382},
        {130,218,387},{150,210,391},{170,203,394},{190,197,395},
        {210,192,395},{230,188,394},{250,186,391},{270,185,387},
        {290,185,382},{310,186,376},{330,188,369},{350,192,360},
        {370,199,349},{394,211,332}};
    static const Edge cage[]={
        {40,330,335},{60,350,360},{80,356,382},{100,364,394},
        {120,365,404},{140,365,413},{165,362,423},{185,350,431},
        {215,345,437},{239,337,440},{260,332,438},{285,324,429},
        {309,316,412},{337,315,381},{360,303,361},{390,283,332}};
    static const Edge ring[]={
        {195,489,495},{198,467,502},{204,457,513},{214,451,520},
        {233,451,528},{255,450,533},{276,450,530},{295,450,524},
        {318,445,513},{340,430,499},{360,421,480}};
    const Col pale=0xe4e5de,gleam=0xf6f6ed,slate=0x495e70,iron=0x304656,ice=0xaebec5;
    // Rear bearing ring, negative space inside it, and pier.
    for(int y=195;y<359;y++){
        int l=section(ring,y,0),r=section(ring,y,1);
        for(int x=l;x<=r;x++)if(y<213 ||x>r-16||y>313||x<l+9){
            Col c=x>r-3?slate:x>r-14?0x81909c:0xa1aeb3;
            if(y==210||y==231||y==260||y==287||y==311)c=pale;
            steel(x,y,c);
        }
    }
    bar(439,203,489,263,0x516875,24);
    bar(454,203,501,257,0x97a7ae,7);
    bar(455,204,498,198,pale,2);bar(476,227,459,196,pale,1);
    bar(459,217,514,363,slate,14);bar(477,254,529,346,iron,2);
    bar(471,235,471,385,0x405261,30);bar(475,229,475,376,0x7e929e,19);
    bar(476,232,476,365,ice,5);bar(454,230,454,337,0x4a6270,17);
    bar(451,351,528,351,0x31475a,13);bar(447,350,528,350,ice,2);
    bar(464,335,531,335,slate,2);
    for(int i=470;i<531;i+=9)bar(i,335,i,349,slate,1);
    bar(470,219,488,219,pale,11);bar(469,218,492,214,gleam,6);
    bar(492,216,500,225,pale,4);bar(470,229,499,229,0x58697a,16);
    bar(469,231,496,231,0x83939c,3);
    bar(461,246,461,358,ice,2);bar(470,249,470,358,ice,1);
    for(int i=253;i<357;i+=8)bar(461,i,471,i+1,ice,1);
    // The cradle under the drive is in deep shadow behind the forest.
    for(int y=248;y<387;y++)for(int x=372;x<=469;x++){
        if(y<282&&x>446)continue;
        steel(x,y,x<430?0x304b5f:0x415b6a);
    }
    bar(460,252,460,360,ice,1);
    for(int y=251;y<357;y+=8)bar(461,y,471,y,ice,1);
    bar(471,235,471,374,0x405261,10);
    bar(477,236,477,374,0xa4aeb0,7);
    bar(485,231,486,371,0x788d9d,7);
    bar(493,236,493,372,0x394e60,2);
    bar(463,247,463,353,0x6b8491,2);
    bar(469,249,469,353,0x8197a3,1);
    for(int i=249;i<353;i+=8)bar(461,i,470,i,0x9db0b7,1);
    bar(462,248,478,238,slate,1);
    bar(499,308,526,308,slate,1);
    for(int i=300;i<345;i+=7)bar(495,i,506,i+1,ice,1);
    bar(485,356,534,356,slate,5);
    bar(499,335,535,335,slate,1);
    for(int i=496;i<=534;i+=7)bar(i,335,i,355,0x7e969d,1);
    // Bearing cap and tapered lattice behind the rim.
    for(int y=176;y<=356;y++){
        int edge=section(cage,y,1);
        for(int k=0;k<17;k++){
            Col c=y<218?pale:y<253?0x97a9b3:y<288?slate:iron;
            if(y%17==0&&k>=4)c=0x607986;
            if(k==8&&y%18<4)c=iron;
            if(k<2||k==15)c=ice;
            steel(edge+k,y,c);
        }
    }
    for(int y=54;y<=381;y++){
        int l=section(cage,y,0),r=section(cage,y,1);
        for(int x=l;x<=r;x++){
            Col c=mix(0x788893,iron,lim(y-64,0,190));
            if((x+2*y)%17==1||(x-y*2)%21==2)c=0x96a7b0;
            steel(x,y,c);
        }
        steel(r,y,0x425360);
        for(int k=1;k<=3;k++)steel(r-k,y,0xb2bfc1);
    }
    for(int y=68;y<=367;y+=22){
        int x=section(face,y,1),e=240+(y-240)*55/100,x1=section(cage,e,1);
        bar(x,y,x1,e,pale,2);bar(x,y+2,x1,e+2,iron,1);
        bar(x,y,x1-3,e+10,0xb3bec2,1);
        if(y<325)bar(x,y+21,x1-1,e,0x9eafb4,1);
    }
    for(int n=1;n<5;n++){
        int old=0;
        for(int y=63;y<356;y++){
            int x=((5-n)*section(face,y,1)+n*section(cage,y,1))/5;
            if(old)bar(old,y-1,x,y,n==1?ice:0x8199a7,1);
            old=x;
        }
    }
    /* Narrow diagonal struts under the heel and the channels down the
     * service pier. Cap each top edge separately with a light stroke. */
    for(int i=0;i<3;i++){
        int y=283+i*23;
        bar(430,y,454,y+19,0x223842,3);
        bar(430,y-1,454,y+18,0x839294,1);
        bar(454,y,433,y+20,0x1d3545,2);
        bar(430,y,453,y,0x708894,2);
        bar(453,y,455,y+22,0x18374b,3);
    }
    for(int i=0;i<3;i++){
        int x=482+i*4;
        bar(x,244,x,343,0x657e82,1);
        bar(x+1,263,x+1,333,0xa0acac,1);
    }
    bar(482,249,494,249,0x294658,2);
    bar(482,251,494,251,0xa7b3af,1);
    bar(449,233,456,257,0xe4d8bc,1);
    bar(477,248,478,350,0xd4cfb7,2);
    // The front surface has graded panel rings about a recessed central feed.
    for(int y=34;y<392;y++){
        int l=section(face,y,0),r=section(face,y,1);
        for(int x=l;x<=r;x++){
            Col c=panel(x,y,l,r);
            steel(x,y,c);
        }
    }
    // The short cylinder inside the reflector lies below the cables.
    for(int x=284;x<=358;x++){
        int top=222+(x-284)*6/74,bot=249+(x-284)*16/74;
        for(int y=top;y<=bot;y++){
            Col c=y-top<3?gleam:y-top<7?0xc2cbca:y-top<11?0x81929e:
                  y-top<14?0xd5d9d5:y<bot-4?0x687c89:0x42576a;
            if(x==357)c=slate;
            steel(x,y,c);
        }
    }
    for(int y=-14;y<=14;y++)for(int x=-8;x<=8;x++){
        int t=x*x*3+y*y;if(t<=196)steel(x+285,y+236,t>146?ice:t>85?slate:t>43?0x85959f:iron);
    }
    // The thin tension lines sit in front of the dish. They do not form solid struts.
    int cables[][4]={{187,204,300,164},{195,211,351,166},{207,209,353,173},
                     {209,216,352,178},{199,244,305,318},{198,249,276,336},
                     {216,242,333,306},{226,232,364,248}};
    for(int j=0;j<8;j++){
        const int *v=cables[j];bar(v[0],v[1]+1,v[2],v[3]+1,iron,1);
        bar(v[0],v[1],v[2],v[3],j<4?pale:0xa4b3b9,1);
    }
    // Receiver cabin, railings, small service platform.
    bar(185,210,209,214,iron,31);bar(189,209,209,212,0x597481,26);
    bar(194,211,194,239,0x334c60,8);bar(211,214,211,241,0x233d52,8);
    bar(186,207,212,210,pale,2);bar(185,237,210,242,slate,4);
    bar(187,202,187,246,ice,1);bar(180,204,180,236,ice,1);
    bar(179,203,205,207,0x79919d,2);bar(175,232,196,238,0x516d79,2);
    bar(179,220,206,222,ice,1);bar(185,244,209,247,iron,1);
    bar(206,209,206,242,ice,1);bar(221,214,225,226,pale,2);
    bar(225,226,221,240,ice,2);bar(211,212,222,214,0xc0ced2,2);
    bar(209,239,220,240,ice,2);
    for(int i=0;i<4;i++)bar(189,214+6*i,206,215+6*i,i%2?0x678894:0x344957,1);
    bar(200,208,200,243,ice,1);bar(184,242,222,250,0x394f61,1);
    bar(318,33,332,32,slate,1);bar(319,34,319,28,slate,1);bar(329,35,329,31,slate,2);
    /* Snow caught along the cap, front platform and cables. */
    for(int i=0;i<6;i++){
        int x=290+i*11,y=228+i;
        bar(x,y,x+1,y+21,0x586c78,1);
        bar(x+1,y-3,x+1,y+9,0xc7c3b9,1);
    }
    bar(282,230,286,231,0x395063,1);
    bar(282,237,286,237,0xd8d7cd,1);
    bar(294,230,351,235,0xf6f2df,1);
    bar(307,258,346,265,0x466070,1);
    bar(188,206,212,209,0xfdf3da,2);
    bar(188,207,181,202,0xc5d5da,1);
    bar(191,209,192,235,0x9cb2bb,1);
    bar(463,209,498,203,0xd0cbbc,2);
    bar(467,217,499,214,0xf4ecd0,3);
    for(int j=0;j<9;j++)bar(298+6*j,225+j/2,302+6*j,225+j/2,pale,1);
    for(int y=28;y<391;y++)for(int x=170;x<541;x++){
        Col c=model[y][x];if(!c)continue;
        if(y>=34&&x>=section(face,y,0)&&x<=section(face,y,1)&&
           !(x<=227&&y>=202&&y<=250)&&!(x>=277&&x<=358&&y>=222&&y<=265))continue;
        model[y][x]=structural(x,y,c);
    }
    // Project the hand-drawn structures at native screen resolution. A
    // weighted 3:2 area sample preserves cables narrower than a picture pixel.
    for(int y=0;y<262;y++)for(int x=0;x<366;x++){
        unsigned R=0,G=0,B=0,n=0;
        for(int j=0;j<2;j++)for(int i=0;i<2;i++){
            Col c=model[(3*y)/2+j][(3*x)/2+i];if(!c)continue;
            unsigned w=(i==x%2?2:1)*(j==y%2?2:1);
            R+=(c>>16)*w;G+=(c>>8&255)*w;B+=(c&255)*w;n+=w;
        }
        if(!n)continue;
        Col c=(R/n<<16)|(G/n<<8)|(B/n);
        Col *dest=&pix[28+y][232+x];
        int look=lim(14+(y-164)/3,0,54);
        c=mix(c,0xdad9d3,look);
        *dest=mix(*dest,c,n>=7?256:n*35);
    }
}
