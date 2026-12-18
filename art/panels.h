/* Inverse projection of a tiled parabolic surface. 4096 units per turn and
 * 4096 units per radius. The lip is closer to the viewer than the focus.
 * Neighbouring rings have different numbers of facets, like the actual dish. */
static int bearing(int x,int y){
    int ax=abs(x),ay=abs(y),rev=ay>ax;
    int t=(rev?ax:ay)*1024/((rev?ay:ax)+1);
    int a=(t*(512+178*(1024-t)/1024))>>10;
    if(rev)a=1024-a;
    if(x<0)a=2048-a;
    return (y<0?4096-a:a)&4095;
}
static int chip(unsigned i,unsigned j) {
    unsigned n=i*35891u+j*88037u+214013u;
    n=(n^(n>>15))*0x21f0aaadU;
    return (n^(n>>16))%119;
}
static Col panel(int x,int y,int left,int right){
    int lo=0,hi=4096,dx=0,dy=0;
    for(int n=0;n<12;n++){
        int t=(lo+hi)/2;
        int f=(t*t)>>12;
        dy=(y-244)*16+18*f/256;
        dx=((x-345)*16+54*f/256+dy/9)*192/105;
        if(dx*dx+dy*dy<(t*3/4)*(t*3/4))hi=t;else lo=t;
    }
    int a=bearing(dx,dy);
    static const int edge[]={0,408,710,972,1196,1456,1680,1912,2136,2376,2600,2816,3024,3232,3432,3656,3912,4097};
    static const int counts[]={12,16,20,24,24,32,32,40,40,48,48,48,56,56,64,64,72};
    static const int tones[]={-6,-3,9,34,2,22,-12,4,32,-12,6,24,30,-5,37,13,-17};
    int row=0;
    while(row<16&&hi>=edge[row+1])++row;
    int id=a*counts[row]+((row%3)==2?2048:0);
    int index=(id>>12)%counts[row],u=id&4095;
    int v=4096*(hi-edge[row])/(edge[row+1]-edge[row]);
    int material=chip(row+617,index);
    int daylight=lim(117+(y-198)/3+(268-x)/3,55,195);
    int glint=tones[row]/2+(material-60)*3/5;
    // Smaller infill panels and patchwork repairs share the primary ribs.
    glint+=chip(row*3+v/1450,index*2+u/2048)/4-15;
    if(v>1940 && v<2220)glint-=21;
    if((index+row)%3==1&&u>1900&&u<2150)glint-=23;
    if(material<18)glint-=11;
    if(material>87)glint+=20;
    if(hi<700)glint-=32;
    if(y>257 && x<330)glint+=(y-257)/2;
    if(x<240&&y>203)glint+=19;
    if(x>350)glint=glint*2/3;
    int shade=daylight+glint;
    // Seams, little hinge points and alternating weathered surfaces.
    if(u<177||v<286)shade-=57;
    if(v>3640)shade+=18;
    if(u>3600&&v>2660&&v<3100)shade+=34;
    if(chip(3*x+7,y+7)%13==0)shade+=29;
    if(hi>3880)shade-=28;
    if(x-left<=2)shade=58;
    if(right-x<3)shade=238;
    /* At low altitude a sheet of light crosses the far wall of the
     * paraboloid. Its edges break at different angles on each mirror.
     * Near the bottom the individual facets pick up light off the snow. */
    int height=y+(x-240)*3/8;
    int bow=abs(height-151-(x-280)*(x-280)/235);
    int silver=lim(96-bow+wash(x,y,48,33,743)/8,0,96);
    int blue=lim(164-abs(height-222),0,164);
    int ground=lim(height-258,0,116);
    int tilt=(int)chip(index*7,row*11)-61;
    int brushed=wash(u/39,v/43,55,14,index+88)/11+
                wash(x+y/5,y,31,37,54)/8+wash(x,y,5,9,124)/15;
    /* Broad, broken vertical strokes of sky among the cooler rings. */
    brushed+=wash(x+y/8,y,12,75,155)/9+wash(x-y/3,y,26,21,97)/9;
    int value=105+(shade-105)*4/5+brushed+silver*(69+tilt/2)/136-blue/10+ground*5/8;
    if(hi<966)value-=17;
    if(hi>3570)value+=22;
    if(hi>3820&&x<283)value+=17;
    if(row>=8&&material>86&&silver>24)value+=silver*(material-79)/99;
    if(row>=6&&material<12)value-=9;
    Col base=mix(0x1d4053,0x8397a1,value*5/4-23);
    if(value>122)base=mix(base,0xe1dfd3,(value-122)*11/10);
    if(value>235)base=mix(base,0xfff4dc,value-226);
    /* Per-sheet tint, slender bright bevels and the seams in their lee. */
    if(tilt>0)base=mix(base,0xe7bc92,tilt/2);
    else base=mix(base,0x036276,-tilt/2);
    if(v>3790&&hi>1030)base=mix(base,0xf9f3da,37+silver/2);
    if(u<126||v<133)base=mix(base,0x0d2231,55);
    if(hi>3250&&chip(3*row,index)%7==0)
        base=mix(base,0xefdaab,lim((v-1400)/38,0,43));
    int grain=hash(x,y,451);
    int scuff=wash(x-y/7,y,3,17,9);
    if(scuff>57)base=mix(base,0xf5e6c6,(scuff-47)/2);
    if(scuff< -66)base=mix(base,0x12576a,(-scuff-60)*2/3);
    base=tone(base,(grain+wash(x,y,3,12,3))/18);
    if(x-left<=2)base=mix(0x314857,0xb2bbb7,lim((195-y)*2,0,193));
    if(right-x<4)base=mix(base,0xd1dde0,lim(223-28*(right-x),0,247));
    if(right-x<=1)base=mix(0x9eb3b7,0xfffbeb,lim(139+wash(x,y,3,12,8)/2,31,247));
    return base;
}
