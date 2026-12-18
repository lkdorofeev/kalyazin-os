/* Keep the foreground quiet. The foreground larches, the traveller's
 * track and the two long drift shadows lead the eye back to the dish. */
static void shadow_snow(int x,int y,int l,int h,int strength){
    for(int k=0;k<31;k++){
        int a=x+l*k/53+jitter(h);
        int b=y+k*l/540+jitter(h/2);
        int w=l*(98-2*k)/151;
        flake(a,b,w,1+rnd(h/2+1),w/7,0x516d86,strength*(32-k)/32);
    }
    ellipse(x,y,h,h/3+1,0x486075,102);
    flake(x-h/4,y+4,h*2,4,0,0xfff9e9,136);
}
static void grass(int x,int y,int h){
    for(int j=0;j<7;j++){
        int dx=jitter(h);
        int u=x+jitter(h/3);
        Col c=mix(0x775e4d,0xd4bfa9,rnd(195));
        int dy=(h/3+rnd(h))*4/5;
        bend(u,y,u+dx/4,y-dy*3/5,u+dx,y-dy,2,1,c,164);
        if(!rnd(3))ellipse(u+dx,y-dy,3,1,c,172);
    }
}
static void field(void){
    seed=570147;
    for(int x=0;x<W;x++){
        int edge=bank(x);
        for(int y=edge-2;y<H;y++){
            int t=y-edge;
            int broad=wash(x,y,155,49,42);
            int texture=wash(x,y,42,8,20)+wash(x,y,19,4,99)/2;
            int narrow=wash(x,y,32,3,54);
            int shade=98+(x-390)/7+t/7+texture/5+broad/3+narrow/10;
            int rise=wash(x,0,100,20,23)/10+wash(x,0,33,20,81)/25;
            int bank1=317+(x-463)/24+rise;
            int bank2=393+(x-268)/11-rise;
            int dip=y-bank1,two=y-bank2;
            if(dip>0&&dip<17)shade+=5*(17-dip);
            if(dip<=0&&dip>-7)shade-=7*(7+dip);
            if(two>0&&two<22)shade+=4*(22-two);
            if(two<=0&&two>-8)shade-=4*(8+two);
            Col c=mix(0xfff7e4,0xbac6d1,shade);
            c=mix(c,0xfffaf1,lim(79-broad/12-texture/4,20,110));
            if(t<15)c=mix(c,0x778ea1,lim((15-t)*7,0,166));
            c=tone(c,jitter(2));
            for(int i=0;i<S;i++){
                int start=(y-edge)*S+jitter(7);
                for(int j=0;j<S;j++)dab(x*S+i,y*S+j,c,lim((start+j+3)*48,0,256));
            }
        }
    }
    for(int j=0;j<6000;j++){
        int x=rnd(SW),y=(bank(x/S)+2)*S+rnd(800);
        int w=4+rnd(99),h=rnd(4);
        flake(x,y,w,h,jitter(8),rnd(3)?0xfffcf0:0x9aabb8,14+rnd(47));
    }
    for(int i=0;i<182;i++){
        int x=rnd(SW);
        grass(x,bank(x/S)*S+2+jitter(8),6+rnd(14));
    }
    for(int i=0;i<21;i++){
        int x=rnd(SW),y=(bank(x/S)+15+rnd(47))*S;
        if(x>600&&x<2700&&rnd(3))continue;
        grass(x,y,9+rnd(18));flake(x+4,y+2,28,5,1,0xfffbee,220);
    }
    /* Small groups breaking the far bank. */
    static const int places[][4]={
        {11,318,30,22},{145,329,36,25},{350,311,28,22},
        {717,330,47,24},{622,355,59,28},{230,370,93,31}};
    for(int i=0;i<6;i++){
        int x=places[i][0]*S,y=places[i][1]*S,h=places[i][2]*S;
        shadow_snow(x+12,y-3,h*7/8,h/8,56);
        spruce(x,y,h,grove[5],places[i][3],i<4?160:149);
        flake(x-12,y+1,h/5,5,-2,0xfff6ec,164);
    }
    seed=212122;
    shadow_snow(468*S,363*S,220,21,39);
    shadow_snow(566*S,355*S,169,14,29);
    twig(468*S,363*S,28,73,24,5,0x614537,1);
    twig(473*S,349*S,-4,46,13,4,0x795541,-1);
    twig(471*S,354*S,-49,42,15,4,0x674f43,-1);
    twig(468*S,357*S,3,30,6,2,0x90705a,1);
    twig(566*S,355*S,-27,72,18,4,0x694f41,-1);
    twig(561*S,334*S,5,47,9,4,0x614737,1);
    twig(564*S,345*S,36,44,9,4,0x826554,1);
    twig(564*S,347*S,-49,28,9,3,0x685249,-1);
    grass(458*S,363*S,26);grass(574*S,355*S,22);
    flake(468*S,364*S,69,7,3,0xfffaeb,206);flake(566*S,356*S,50,6,3,0xfffaef,173);
}
static void solitary(void){
    /* Marks recede from the lower left to the travel case. */
    seed=2814;
    for(int i=0;i<14;i++){
        int x=310-i*32+(i%2?13:-13)+jitter(6),y=1663+i*23+(i*i/5);
        int w=14+i;
        flake(x,y,w,5,0,0x718290,140);flake(x-3,y+4,w+4,3,-2,0xfffbea,211);
        flake(x+2,y-3,6,3,0,0x7d7874,126);
        flake(x-81,y-6,32,2,-20,0x82959e,102);
    }
    shadow_snow(327,1651,242,21,38);shadow_snow(233,1642,114,12,46);
    /* Folded trouser legs, gaiters, and boots. */
    SHAPE(0x5d6265,256,314,1560,343,1567,326,1602,305,1648,287,1643,300,1600);
    SHAPE(0x909292,248,314,1561,331,1578,305,1622,292,1638,301,1600);
    SHAPE(0x494e57,256,333,1562,367,1567,359,1610,359,1651,341,1652,336,1607);
    SHAPE(0x77787a,248,335,1571,355,1571,352,1597,355,1646,342,1648,337,1609);
    stroke(341,1600,354,1604,4,1,0x373e43,211);stroke(302,1597,315,1600,4,2,0x4a4843,229);
    SHAPE(0x2c323b,256,287,1633,304,1641,303,1647,317,1651,316,1657,282,1651);
    SHAPE(0x202935,256,341,1642,360,1640,364,1647,377,1653,373,1660,340,1658);
    flake(299,1654,20,4,-3,0xfffbf0,170);flake(362,1661,20,4,-1,0xfffbf0,185);
    /* The trailing case has a raised handle, wheels and a brass catch. */
    stroke(269,1554,241,1598,4,4,0x343942,255);
    stroke(277,1558,251,1602,3,3,0x505660,255);
    ellipse(225,1645,6,6,0x25323a,256);ellipse(254,1645,6,6,0x29313c,256);
    SHAPE(0x262d37,256,216,1589,254,1594,264,1601,261,1644,218,1641,211,1636);
    SHAPE(0x535860,256,218,1592,252,1596,247,1638,214,1634);
    stroke(219,1593,254,1597,3,3,0xbec1ba,202);stroke(220,1598,216,1626,3,3,0x838382,200);
    stroke(216,1610,250,1615,6,6,0x323e49,243);
    stroke(227,1611,235,1612,6,6,0xcfb897,256);
    /* Shoulders turned from the light. Body leans one stride uphill. */
    SHAPE(0x212d37,256,304,1506,325,1483,354,1476,378,1497,372,1536,373,1587,332,1584,301,1575,312,1540);
    SHAPE(0x354047,249,311,1507,326,1486,353,1481,359,1517,351,1547,354,1578,310,1572,316,1542);
    SHAPE(0x575758,221,311,1508,328,1487,335,1499,319,1543,311,1562);
    stroke(324,1542,349,1551,5,1,0x202b38,180);stroke(313,1558,341,1554,3,1,0x83817a,138);
    stroke(320,1508,292,1525,21,15,0x303743,255);stroke(293,1524,271,1555,16,11,0x262e37,256);
    stroke(366,1501,377,1530,22,17,0x2c343b,256);stroke(377,1527,380,1566,17,11,0x202c37,256);
    stroke(322,1498,286,1522,5,3,0x928a80,218);stroke(287,1522,271,1545,5,1,0xb4a896,166);
    ellipse(272,1556,8,9,0x232c36,256);ellipse(380,1566,7,11,0x202b36,256);
    /* Head, knitted cap, scarf with one loose end. */
    ellipse(348,1462,19,24,0x2c343c,256);
    SHAPE(0x9f7f67,256,356,1455,367,1455,368,1462,373,1468,368,1470,366,1478,354,1478);
    ellipse(346,1450,20,15,0x3b4246,256);
    stroke(325,1454,368,1451,10,9,0x26323b,256);
    bend(328,1449,331,1435,347,1436,6,2,0x89847c,170);
    stroke(329,1478,364,1484,14,11,0x654538,256);stroke(328,1474,359,1480,4,2,0xc78765,235);
    bend(328,1477,319,1493,303,1494,11,6,0x855043,239);
}
