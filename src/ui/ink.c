#include "ink.h"
#include <stdlib.h>
#include <string.h>
/* The atlas contains coverage only. Its enum is shared by the public drawing API. */
#include "atlas.h"
#include "compact.h"
int ink_ru;
const char *ui_copy(const char *s){
    if(!ink_ru||!s||!*s)return s;
    static const struct { const char *key,*value; } copy[]={
#include "ru.inc"
    };
    int l=0,r=NITEMS(copy);
    while(l<r){
        int m=l+(r-l)/2;
        int d=strcmp(s,copy[m].key);
        if(!d)return copy[m].value;
        if(d>0)l=m+1;else r=m;
    }
    return s;
}
int glass_mode;
void ink_theme(int use_glass){glass_mode=!!use_glass;}

Pixel *canvas;
Rect clip;
/* One compact square for each radius, summed i*i for i=1..32.
 * Most app launches use just the small radii. All 16 samples stay exact. */
static uint8_t arc_pixels[32*33*65/6],*arc[33];
static void prepare_arc(int r){
    uint8_t *p=arc_pixels+(r-1)*r*(2*r-1)/6;
    arc[r]=p;
    for(int j=0;j<r;j++)for(int i=0;i<=j;i++){
        int n=0;
        for(int v=1;v<8;v+=2)for(int u=1;u<8;u+=2){
            int x=(r-i)*8-u,y=(r-j)*8-v;
            n+=x*x+y*y<=64*r*r;
        }
        p[j*r+i]=p[i*r+j]=(uint8_t)(n*2);
    }
}
static uint8_t cursor[26][21];
static const char *const shape[]={
    "X","XX","XOX","XOOX","XOOOX","XOOOOX","XOOOOOX","XOOOOOOX",
    "XOOOOOOOX","XOOOOOOOOX","XOOOOOOOOOX","XOOOOOOOOOOX","XOOOOOOOOOOOX",
    "XOOOOOOOOOOOOX","XOOOOOOOOXXXXX","XOOOOXOOOX","XOOOX XOOOX",
    "XOOX  XOOOX","XOX    XOOOX","XX     XOOOX","X       XOOOX","        XOOX","         XX"};
void paint_init(Pixel *screen){
    canvas=screen;clip=(Rect){0,0,WIDTH,HEIGHT};
    if(cursor[0][0])return;
    for(int j=0;j<NITEMS(shape);j++)for(int i=0;shape[j][i];i++)if(shape[j][i]!=' '){
        cursor[j+2][i+2]=1;
    }
    for(int j=0;j<NITEMS(shape);j++)for(int i=0;shape[j][i];i++)if(shape[j][i]!=' '){
        cursor[j][i]=(shape[j][i]=='X')?2:3;
    }
}
Rect cut(Rect a,Rect b){
    int x=a.x>b.x?a.x:b.x,y=a.y>b.y?a.y:b.y;
    int r=a.x+a.w<b.x+b.w?a.x+a.w:b.x+b.w;
    int bot=a.y+a.h<b.y+b.h?a.y+a.h:b.y+b.h;
    return (Rect){x,y,r>x?r-x:0,bot>y?bot-y:0};
}
void dot(int x,int y,Pixel c){if(contains(clip,x,y))canvas[y*WIDTH+x]=c;}
static inline void span(Pixel *p,int n,Pixel c){
    if(n<=0)return;
    if(((uintptr_t)p&2)&&n){*p++=c;--n;}
    uint32_t pair=c|((uint32_t)c<<16);
    uint32_t *q=(uint32_t*)p;
    int k=0;
    for(;k+8<=n/2;k+=8){
        q[k]=pair;q[k+1]=pair;q[k+2]=pair;q[k+3]=pair;
        q[k+4]=pair;q[k+5]=pair;q[k+6]=pair;q[k+7]=pair;
    }
    for(;k<n/2;k++)q[k]=pair;
    if(n&1)p[n-1]=c;
}
void fill(int x,int y,int w,int h,Pixel c){
    Rect a=cut((Rect){x,y,w,h},clip);
    if(!a.w||!a.h)return;
    Pixel *p=canvas+a.y*WIDTH+a.x;
    for(int j=0;j<a.h;j++,p+=WIDTH)span(p,a.w,c);
}
void pane(int x,int y,int w,int h,int r,Pixel c,int k){
    Rect a=cut((Rect){x,y,w,h},clip);
    if(!a.w||!a.h||!k)return;
    r=bound(r,0,32);if(2*r>h)r=h/2;if(2*r>w)r=w/2;
    if(r&&!arc[r])prepare_arc(r);
    int left=bound(x+r,a.x,a.x+a.w),rightEdge=bound(x+w-r,a.x,a.x+a.w);
    for(int j=a.y;j<a.y+a.h;j++){
        int yi=j-y;if(yi>=h-r)yi=h-1-yi;
        Pixel *q=canvas+j*WIDTH;
        int u=yi<r?left:a.x,v=yi<r?rightEdge:a.x+a.w;
        if(yi<r){
            for(int i=a.x;i<u;i++){
                int t=arc[r][yi*r+i-x]*k>>5;
                if(t)q[i]=blend(q[i],c,t);
            }
            for(int i=v;i<a.x+a.w;i++){
                int t=arc[r][yi*r+x+w-1-i]*k>>5;
                if(t)q[i]=blend(q[i],c,t);
            }
        }
        if(k==32)span(q+u,v-u,c);
        else for(int i=u;i<v;i++)q[i]=blend(q[i],c,k);
    }
}
void roundbox(int x,int y,int w,int h,int r,Pixel c){pane(x,y,w,h,r,c,32);}
/* Separable falloff on the outside of a rounded rectangle. Use a single
 * multiply with rounding at each pixel to avoid repeated RGB565 truncation. */
static void glass_shadow(int x,int y,int w,int h,int radius,int intensity){
    int r=bound(radius,0,14),left=x+r,right=x+w-1-r,top=y+r+3,bottom=y+h-r+2;
    int scale=bound(intensity,1,5);
    Rect q=cut(clip,(Rect){x-10,y-7,w+20,h+20});
    static const unsigned char falloff[12]={31,26,21,17,14,11,8,6,4,2,1,0};
    for(int j=q.y;j<q.y+q.h;j++){
        int dy=j<top?top-j:j>bottom?j-bottom:0;
        Pixel *p=canvas+j*WIDTH;
        for(int i=q.x;i<q.x+q.w;i++){
            if(j>=y&&j<y+h&&i>=left&&i<=right){i=right;continue;}
            int dx=i<left?left-i:i>right?i-right:0;
            int d=dx>dy?dx+(dy*3>>3):dy+(dx*3>>3);
            int shadow=falloff[bound(d-r,0,11)]*scale;
            if(!shadow)continue;
            int k=256-shadow;
            unsigned c=p[i],rounding=((i^j)&1)?172u:84u;
            p[i]=(Pixel)(((((c>>11)*k+rounding)>>8)<<11)|
                (((((c>>5)&63u)*k+rounding)>>8)<<5)|(((c&31u)*k+rounding)>>8));
        }
    }
}
void shadow(int x,int y,int w,int h,int radius,int intensity){
    if(glass_mode){glass_shadow(x,y,w,h,radius,intensity);return;}
    /* Only composite the shadow's exposed edge around large opaque panes. */
    Rect save=clip;
    Rect zones[]={{x-10,y-6,w+20,radius+6},{x-10,y+h-radius,w+20,radius+20},
        {x-10,y+radius,11,h-2*radius},{x+w-1,y+radius,12,h-2*radius}};
    for(int j=0;j<4;j++){
        clip=cut(save,zones[j]);if(!clip.w||!clip.h)continue;
        for(int i=7;i>=1;i-=2)pane(x-i,y-i+3,w+2*i,h+2*i,radius+i,DEEP,intensity+(i==1?2:0));
    }
    clip=save;
}
void line(int x,int y,int u,int v,Pixel c){
    int dx=abs(u-x),dy=-abs(v-y),step=x<u?1:-1,stepy=y<v?1:-1,e=dx+dy;
    for(;;){
        dot(x,y,c);if(x==u&&y==v)break;
        int d=2*e;if(d>=dy){e+=dy;x+=step;}if(d<=dx){e+=dx;y+=stepy;}
    }
}
void disc(int x,int y,int r,Pixel c){roundbox(x-r,y-r,2*r,2*r,r,c);}
void gradient(int x,int y,int w,int h,int r,Pixel from,Pixel to){
    Rect save=clip,q=cut(clip,(Rect){x,y,w,h});
    if(!q.w||!q.h)return;
    clip=q;clip.h=1;
    for(int j=q.y;j<q.y+q.h;j++){
        clip.y=j;roundbox(x,y,w,h,r,blend(from,to,(j-y)*32/h));
    }
    clip=save;
}
static void mask(int x,int y,InkMask m,Pixel c){
    x+=m.x;y+=m.y;
    Rect t=cut(clip,(Rect){x,y,m.w,m.h});
    if(!t.w||!t.h)return;
    for(int j=t.y;j<t.y+t.h;j++){
        Pixel *q=canvas+WIDTH*j+t.x;
        const uint8_t *start=m.off<sizeof alpha?alpha+m.off:compact_coverage+(m.off-sizeof alpha);
        const uint8_t *a=start+(j-y)*m.w+t.x-x;
        for(int i=0;i<t.w;i++){
            unsigned k=a[i];if(!k)continue;
            q[i]=k>=252?c:blend(q[i],c,(k+4)>>3);
        }
    }
}
static InkMask glyph(int f,unsigned c){
    int i=c<32||c>126?'?'-32:(int)c-32;
    return f>=MICRO&&f<=UI12_B?compact_faces[f-MICRO][i]:typeface[f][i];
}
/* Bound the continuation count and reject surrogate, overlong and
 * truncated scalars. A malformed name never advances past its NUL. */
static unsigned scalar_next(const char **p){
    const unsigned char *s=(const unsigned char *)*p;
    unsigned c=*s;
    if(!c)return 0;
    ++*p;
    if(c<128)return c;
    if(c<194||c>244)return 0xfffd;
    int n=c<224?1:c<240?2:3;
    unsigned val=c&(127u>>(n+1));
    for(int i=1;i<=n;i++){
        if((s[i]&192)!=128)return 0xfffd;
        val=(val<<6)|(s[i]&63);
    }
    *p+=n;
    return (n==2&&val<2048)||(n==3&&val<65536)||(val>=0xd800&&val<=0xdfff)||val>0x10ffff?0xfffd:val;
}
#ifdef SMART_DISCORD_EMOJI
#include "emoji-coverage.h"
enum { EMOJI_JOINED=0x110000 };
static const struct emoji_path *emoji_child(const struct emoji_path *parent,unsigned code){
    int lo=parent->first,hi=lo+parent->count,end=hi;
    while(lo<hi){int mid=(lo+hi)/2;if(emoji_nodes[mid].code<code)lo=mid+1;else hi=mid;}
    return lo<end&&emoji_nodes[lo].code==code?&emoji_nodes[lo]:NULL;
}
#endif
unsigned text_next(const char **p){
    unsigned c=scalar_next(p);
#ifdef SMART_DISCORD_EMOJI
    /* Longest complete substitution wins. Never synthesize a join for
     * ordinary adjacent emoji or consume an incomplete trailing sequence. */
    if(c&&((unsigned char)**p>=0xe0)&&(c>=0x2000||c=='#'||c=='*'||(c>='0'&&c<='9'))){
        const struct emoji_path *node=emoji_child(emoji_nodes,c);
        const char *s=*p;
        if((unsigned char)s[0]==0xef&&(unsigned char)s[1]==0xb8&&(unsigned char)s[2]==0x8f){
            s+=3;*p=s;
        }
        while(node&&node->count&&*s){
            unsigned ch=scalar_next(&s);
            node=emoji_child(node,ch);
            if(!node)break;
            if((unsigned char)s[0]==0xef&&(unsigned char)s[1]==0xb8&&(unsigned char)s[2]==0x8f)s+=3;
            if(node->glyph!=65535){c=EMOJI_JOINED+node->glyph;*p=s;}
        }
    }
#endif
    return c;
}
#ifdef SMARTSHELL_TEXT
typedef struct {uint16_t offset;uint8_t page,w,h,step;int8_t dx,dy;} Letter;
#include "text-glyphs.inc"
static const Letter *lookup(int f,unsigned ch){
    int lo=0,hi=NITEMS(extra_codes);
    while(lo<hi){int m=(hi+lo)/2;if(extra_codes[m]<ch)lo=m+1;else hi=m;}
    if(lo==NITEMS(extra_codes)||extra_codes[lo]!=ch)return NULL;
    if(f>=MICRO)f=f==MICRO_B||f==UI12_B?SB:SM;
    return extra_faces[f==MONO?5:f==HEAD?TITLE:f]+lo;
}
#ifdef SMART_DISCORD_EMOJI
/* Cache eight recently painted glyphs. Measuring text never unpacks
 * tiles. A cache miss only reads the words for the requested glyph. */
static const uint16_t *emoji_tile(unsigned index){
    static uint16_t cache[8][256] __attribute__((aligned(32)));
    static unsigned tags[8],next;
    for(unsigned i=0;i<8;i++)if(tags[i]==index+1)return cache[i];
    unsigned slot=next++&7u;
    const uint16_t *table=emoji_tiles+emoji_offsets[index];
    const uint16_t *raw=table+15+64;
    uint16_t *dst=cache[slot];
    for(int i=0;i<64;i++){
        unsigned codes=table[15+i];
        for(int j=0;j<4;j++,codes>>=4){
            unsigned k=codes&15;
            *dst++=k==15?*raw++:table[k];
        }
    }
    tags[slot]=index+1;
    return cache[slot];
}
static int emoji_glyph(int x,int y,unsigned code,int draw){
    if(code==0x200d||code==0xfe0f||code==0xfe0e||code==0x20e3)return 0;
    if(code<0x2300)return -1;
    int lo=0;
    if(code>=EMOJI_JOINED){
        if(code-EMOJI_JOINED>=NITEMS(emoji_offsets))return -1;
        lo=(int)(code-EMOJI_JOINED);
    }else{
        int hi=NITEMS(emoji_codes);
        while(lo<hi){int m=(hi+lo)/2;if(emoji_codes[m]<code)lo=m+1;else hi=m;}
        if(lo>=NITEMS(emoji_codes)||emoji_codes[lo]!=code)return -1;
    }
    if(draw){
        const uint16_t *tile=emoji_tile((unsigned)lo);
        x++;y-=8;
        Rect q=cut(clip,(Rect){x,y,16,16});
        for(int j=q.y;j<q.y+q.h;j++)for(int i=q.x;i<q.x+q.w;i++){
            unsigned pix=tile[16*(j-y)+(i-x)];
            int opacity=pix>>12;
            if(!opacity)continue;
            unsigned red=(pix>>8)&15,green=(pix>>4)&15,blue=pix&15;
            Pixel rgb=(Pixel)(((red*17>>3)<<11)|((green*17>>2)<<5)|(blue*17>>3));
            Pixel *out=canvas+j*WIDTH+i;
            *out=opacity==15?rgb:blend(*out,rgb,2*opacity+(opacity>>3));
        }
    }
    return 18;
}
#endif
static int character(int x,int y,int f,Pixel color,unsigned code,int draw){
    if(code>=128){
#ifdef SMART_DISCORD_EMOJI
        if(code>=0x200d){int step=emoji_glyph(x,y,code,draw);if(step>=0)return step;}
#endif
        const Letter *g=lookup(f,code);
        if(g){
            if(draw){
                x+=g->dx;y+=g->dy;
                Rect r=cut(clip,(Rect){x,y,g->w,g->h});
                const uint8_t *src=coverage4+((unsigned)g->page<<16)+g->offset;
                if(r.w>0)for(int j=r.y;j<r.y+r.h;j++){
                    int i=(j-y)*g->w+r.x-x;
                    Pixel *dst=canvas+j*WIDTH+r.x;
                    for(int a=0;a<r.w;a++,i++){
                        unsigned k=(src[i>>1]>>((i&1)*4))&15;
                        if(k)dst[a]=k==15?color:blend(dst[a],color,k*2+(k>>3));
                    }
                }
            }
            return f==MONO?glyph(f,'0').advance:g->step;
        }
    }
#else
/* The file editor and network clients already own a compressed Cyrillic
 * typeface. Reuse it for controls instead of linking another font. */
extern int ink_extended(int,int,int,Pixel,unsigned,int) __attribute__((weak));
static int character(int x,int y,int f,Pixel color,unsigned code,int draw){
    if(code>=128&&ink_extended){
        int n=ink_extended(x,y,f,color,code,draw);
        if(n>=0)return n;
    }
#endif
    InkMask g=glyph(f,code);
    if(draw)mask(x-3,y-17,g,color);
    return g.advance;
}
int advance(int font,unsigned ch){return character(0,0,font,0,ch,0);}
int width(int f,const char *s){int w=0;while(*s)w+=advance(f,text_next(&s));return w;}
void label(int x,int y,int f,Pixel c,const char *s){
    if(y+18<clip.y||y-18>=clip.y+clip.h)return;
    while(*s&&x<clip.x+clip.w)x+=character(x,y,f,c,text_next(&s),1);
}
void elide(int x,int y,int f,Pixel c,int max,const char *s){
    if(width(f,s)<=max){label(x,y,f,c,s);return;}
    int rightEdge=x+max-width(f,"...");
    while(*s){
        unsigned ch=text_next(&s);
        if(x+advance(f,ch)>rightEdge)break;
        x+=character(x,y,f,c,ch,1);
    }
    label(x,y,f,c,"...");
}
int text_input(int key,int russian,char *out){
    if(russian&&key>0&&key<=127){
        static const char us[]="\x60qwertyuiop[]asdfghjkl;'zxcvbnm,.";
        static const char shifted[]="~QWERTYUIOP{}ASDFGHJKL:\"ZXCVBNM<>";
        static const char ru[]="ёйцукенгшщзхъфывапролджэячсмитьбю";
        static const char caps[]="ЁЙЦУКЕНГШЩЗХЪФЫВАПРОЛДЖЭЯЧСМИТЬБЮ";
        _Static_assert(sizeof ru==sizeof us*2-1&&sizeof caps==sizeof shifted*2-1,"keymap");
        const char *p=strchr(us,key),*q=strchr(shifted,key);
        if(p||q){memcpy(out,p?ru+(p-us)*2:caps+(q-shifted)*2,2);return 2;}
        if(key=='/')key='.';else if(key=='?')key=',';
    }
    out[0]=(char)key;return 1;
}

void center(int x,int y,int f,Pixel c,const char *s){label(x-width(f,s)/2,y,f,c,s);}
void right(int x,int y,int f,Pixel c,const char *s){label(x-width(f,s),y,f,c,s);}
void icon(int x,int y,int which,Pixel c){
    if(which>=0&&which<NITEMS(signs))mask(x-12,y-12,signs[which],c);
}
static int pointer_style;
void cursor_style(int style){pointer_style=style;}
void draw_cursor(int x,int y){
    static const Pixel arrow[]={WHITE,RGB(0x07222c),RGB(0xffdb46)};
    static const Pixel edge[]={RGB(0x09141e),WHITE,BLACK};
    for(int j=0;j<26;j++)for(int i=0;i<21;i++)if(cursor[j][i]&&contains(clip,x+i,y+j)){
        Pixel *p=canvas+(y+j)*WIDTH+x+i;
        *p=cursor[j][i]==3?arrow[pointer_style]:cursor[j][i]==2?edge[pointer_style]:blend(*p,DEEP,10);
    }
}
/* During window motion the background is in flight. Write the opaque
 * outline and face, leaving its one-pixel translucent shadow to present(). */
void frame_cursor(Panel *p,int x,int y){
    static const Pixel face[]={WHITE,RGB(0x07222c),RGB(0xffdb46)};
    static const Pixel edge[]={RGB(0x09141e),WHITE,BLACK};
    int written=0;
    for(int j=0;j<26&&y+j<HEIGHT;j++)for(int i=0;i<21&&x+i<WIDTH;i++){
        int v=cursor[j][i];
        if(v<2||x+i<0||y+j<0)continue;
        Pixel c=v==3?face[pointer_style]:edge[pointer_style];
        uint8_t *row=p->base+p->pitch*(y+j);
        if(p->bpp==16)((Pixel*)row)[x+i]=c;
        else ((uint32_t*)row)[x+i]=p->expand[c];
        written++;
    }
    p->bytes+=(unsigned)written*(p->bpp/8);
}
static void blockmark(int x,int y){
    for(int j=0;j<15;j++)for(int i=0;i<16;i++){
        int t=bound(j/6,0,2);
        dot(x+i,y+j+8-i/2,t==0?RGB(0x2c7771):t==1?RGB(0x225954):RGB(0x264a43));
        dot(x+i-16,y+j+i/2,t==0?RGB(0x60a485):t==1?RGB(0x579b77):RGB(0x42765f));
    }
    for(int yy=0;yy<16;yy++){
        int dx=yy<8?yy*2:(16-yy)*2;
        fill(x-dx,y-8+yy,dx*2,1,yy%4?SNOW:RGB(0xe3f3ee));
    }
    for(int j=0;j<6;j++)for(int i=0;i<16;i++){
        int d=(i/3)%3;
        if(j<2+d)dot(x+i,y+8-i/2+j,RGB(0x98caca));
        if(j<2+(d?1:3))dot(x-16+i,y+i/2+j,RGB(0xc9e7e2));
    }
    fill(x+1,y-10,3,10,RGB(0x826347));
    for(int i=0;i<3;i++){
        int r=6-i;
        for(int j=0;j<3;j++){
            fill(x+2-r+j,y-6-i*4-j*2,2*r-2*j+1,2,RGB(0x1a5f5c));
            fill(x+2-r+j,y-6-i*4-j*2,r-j+1,2,RGB(0x328875));
        }
    }
    fill(x+1,y-20,3,3,SNOW);
}
/* Five original dock glyphs. The ice, slate and pine greens echo the background. */
void tile(int x,int y,int app){
    static const Pixel a[]={RGB(0x67d5eb),RGB(0xffda80),RGB(0xa0e6d5),RGB(0x617588),RGB(0xedf3f2)};
    static const Pixel b[]={RGB(0x176f9e),RGB(0xe69c37),RGB(0x387779),RGB(0x213d4e),RGB(0x94acb6)};
    Rect t=cut(clip,(Rect){x-9,y-8,72,74});
    if(!t.w||!t.h)return;
    shadow(x,y,52,52,13,3);
    gradient(x,y,52,52,13,a[app],b[app]);
    if(app==0){
        roundbox(x+7,y+12,17,11,3,SNOW);
        roundbox(x+7,y+15,37,24,4,RGB(0xb9ebf6));
        roundbox(x+10,y+18,32,15,2,WHITE);
        gradient(x+7,y+21,38,20,4,WHITE,RGB(0xd4f1ff));
    }else if(app==1){
        roundbox(x+7,y+7,38,38,6,SNOW);
        roundbox(x+7,y+7,38,9,4,RGB(0xf6b543));
        fill(x+7,y+12,38,4,RGB(0xf6b543));
        for(int j=0;j<4;j++)fill(x+8,y+22+6*j,36,1,RGB(0xb7caca));
        fill(x+15,y+16,1,29,RGB(0xec9581));
    }else if(app==2)blockmark(x+26,y+22);
    else if(app==3){
        roundbox(x+9,y+7,34,11,3,POND);
        right(x+40,y+12,SB,NAVY,"42");
        for(int j=0;j<3;j++)for(int i=0;i<4;i++)disc(x+12+9*i,y+24+9*j,4,i==3?AMBER:WHITE);
    }else{
        for(int j=0;j<3;j++){
            int cy=y+14+12*j,cx=x+(j==1?33:19);
            roundbox(x+9,cy-2,34,5,2,SLATE);
            disc(cx,cy+1,7,SLATE);disc(cx,cy,6,WHITE);disc(cx,cy,3,j==1?SEA:RGB(0x7392a1));
        }
    }
}

#include "controls.h"
