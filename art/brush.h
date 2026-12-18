/* All brush coordinates are in quarter-pixel units. The compound strokes
 * are described in physical drawing space, down to the tips of twigs. */
static inline void dab(int x,int y,Col color,int a){
    if((unsigned)x<SW&&(unsigned)y<SH)paper[y][x]=a>=256?color:mix(paper[y][x],color,a);
}
static void ellipse(int x,int y,int w,int h,Col c,int alpha){
    w=larger(w,1);h=larger(h,1);
    int w2=w*w,h2=h*h;
    for(int j=-h;j<=h;j++){
        int l=w;
        while(l>0&&(int64_t)l*l*h2>(int64_t)w2*(h2-j*j))l--;
        for(int i=-l;i<=l;i++)dab(x+i,y+j,c,alpha);
    }
}
static void stroke(int x,int y,int X,int Y,int d,int e,Col c,int alpha){
    int w=X-x,h=Y-y,n=larger(abs(w),abs(h));if(!n)n=1;
    int vert=abs(h)>abs(w);
    for(int i=0;i<=n;i++){
        int u=x+w*i/n,v=y+h*i/n,z=larger(d+(e-d)*i/n,1);
        for(int j=-(z/2);j<(z+1)/2;j++)dab(u+(vert?j:0),v+(vert?0:j),c,alpha);
    }
}
static void bend(int x,int y,int midx,int midy,int X,int Y,int d,int e,Col c,int a){
    int u=x,v=y,size=d;
    for(int i=1;i<=8;i++){
        int j=8-i;
        int U=(x*j*j+2*midx*i*j+X*i*i+32)/64;
        int V=(y*j*j+2*midy*i*j+Y*i*i+32)/64;
        int w=(d*j+e*i+4)/8;
        stroke(u,v,U,V,size,w,c,a);u=U;v=V;size=w;
    }
}
/* Irregular dry-brush snow streaks. */
static void flake(int x,int y,int w,int h,int dy,Col c,int a){
    for(int j=-h;j<=h;j++){
        int k=w-abs(j)*w/(h+1);
        int i0=-k+rnd(k/2+1),i1=k-rnd(k/3+1),opacity=a*(80+rnd(174))>>8;
        for(int i=i0;i<i1;i++)dab(x+i,y+j+i*dy/(w*2+1),c,opacity);
    }
}
static void silhouette(Col c,int alpha,const int *p,int n){
    int lo=SH,hi=0;
    for(int i=0;i<n;i+=2){lo=smaller(lo,p[i+1]);hi=larger(hi,p[i+1]);}
    for(int y=lo;y<hi;y++){
        int hit[64],cnt=0;
        for(int i=0,j=n-2;i<n;j=i,i+=2){
            int y0=p[i+1],y1=p[j+1];
            if((y0<=y && y1>y)||(y1<=y && y0>y)){
                int x=p[i]+(y-y0)*(p[j]-p[i])/(y1-y0),m=cnt++;
                while(m>0&&hit[m-1]>x){hit[m]=hit[m-1];m--;}hit[m]=x;
            }
        }
        for(int i=1;i<cnt;i+=2)for(int x=hit[i-1];x<=hit[i];x++)dab(x,y,c,alpha);
    }
}
#define SHAPE(c,a,...) do{const int p[]={__VA_ARGS__};silhouette(c,a,p,sizeof(p)/sizeof(int));}while(0)
