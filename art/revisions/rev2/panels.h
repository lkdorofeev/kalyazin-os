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
    int glint=tones[row]*2/3+(material-60)*3/5;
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
    Col base=mix(0x284b60,0xa3aba8,lim(shade,0,240));
    if(shade>200)base=mix(base,0xe3ded1,lim(shade-165,0,165));
    if(right-x<=1)base=0xd3dce0;
    return base;
}
