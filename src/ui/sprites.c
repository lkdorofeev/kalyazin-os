/* Artwork was drawn as vectors in art/desktop_icons.py and sd_art.py. Keep the
 * palette-independent edges and apply reflection falloff at draw time. */
#include "shell.h"
typedef struct {unsigned at;uint8_t first,end;} ArtSpan;
#include "glass-art.inc"
#include "sd-art.inc"
void glass_sd_card(int cx,int cy){
    int x=cx-25,y=cy-25;
    Rect q=cut(clip,(Rect){x,y,50,50});
    if(!q.w||!q.h)return;
    for(int j=q.y;j<q.y+q.h;j++){
        const ArtSpan row=sd_rows[j-y];
        int lo=x+row.first,hi=x+row.end;
        if(lo<q.x)lo=q.x;
        if(hi>q.x+q.w)hi=q.x+q.w;
        for(int i=lo;i<hi;i++){
            unsigned k=row.at+(i-x-row.first);
            Pixel *p=canvas+j*WIDTH+i;
            if(sd_alpha[k])*p=sd_alpha[k]==32?sd_color[k]:blend(*p,sd_color[k],sd_alpha[k]);
        }
    }
}
/* The large sprite atlas spans every asset up to and including Trash,
 * regardless of how many shortcuts are currently on the shelf. */
enum { LARGE_ICONS=ART_TRASH+1 };
_Static_assert(NITEMS(art_rows)==76*ART_COUNT+80*(LARGE_ICONS+1)+24,"desktop illustration mismatch");
void glass_fade(int art,int cx,int cy,int size,int light,int reflection){
    if((unsigned)art>=ART_COUNT||size<=0||size>96||light<=0)return;
    int x=cx-size/2,y=cy-size/2;
    if(reflection)y=cy;
    Rect q=cut(clip,(Rect){x,y,size,reflection?18:size});
    if(!q.w||!q.h)return;
    enum {LARGE_AT=56*ART_COUNT, SMALL_AT=LARGE_AT+80*(LARGE_ICONS+1), BADGE_AT=SMALL_AT+20*ART_COUNT};
    int small=size<=22,big=(art<LARGE_ICONS||art==ART_LAPTOP)&&size>61;
    int native=small?20:big?80:56;
    int first=small?SMALL_AT+20*art:big?LARGE_AT+80*(art==ART_LAPTOP?LARGE_ICONS:art):56*art;
    if(art==ART_DISH&&size==24){native=24;first=BADGE_AT;}
    /* At native size each destination pixel samples the same source
     * coordinate. Clip once per row and use the original 0..32 coverage
     * directly. Keep the general sampler for reflections and scaling. */
    if(size==native&&light==32&&!reflection){
        for(int j=q.y;j<q.y+q.h;j++){
            const ArtSpan r=art_rows[first+j-y];
            int lo=x+r.first,hi=x+r.end;
            if(lo<q.x)lo=q.x;
            if(hi>q.x+q.w)hi=q.x+q.w;
            if(lo>=hi)continue;
            unsigned n=r.at+(lo-x-r.first);
            Pixel *p=canvas+j*WIDTH+lo;
            const Pixel *c=art_color+n;
            const uint8_t *a=art_opacity+n;
            for(int i=0;i<hi-lo;i++){
                int k=a[i];
                if(k)p[i]=k==32?c[i]:blend(p[i],c[i],k);
            }
        }
        return;
    }
    int step=(native<<16)/size;
    for(int j=q.y;j<q.y+q.h;j++){
        int v=reflection?size-1-(j-y):j-y;
        if(v<0)break;
        int row=(step*v+(step>>1))>>16;
        const ArtSpan r=art_rows[first+row];
        if(!r.end)continue;
        Pixel *p=canvas+WIDTH*j;
        int k=reflection?light*(18-j+y)/18:light;
        int src=step*(q.x-x)+(step>>1);
        for(int i=q.x;i<q.x+q.w;i++,src+=step){
            int u=src>>16;
            if(u<r.first||u>=r.end)continue;
            int n=(int)r.at+u-r.first,alpha5=art_opacity[n]*k>>5;
            if(alpha5)p[i]=alpha5==32?art_color[n]:blend(p[i],art_color[n],alpha5);
        }
    }
}
void glass_art(int art,int cx,int cy,int size){glass_fade(art,cx,cy,size,32,0);}
void glass_label(int x,int y,int font,const char *title){
    label(x,y+1,font,WHITE,title);label(x,y,font,RGB(0x232326),title);
}
void glass_caption(int x,int y,int w,const char *name,int selected){
    if(selected){
        int s=bound(width(UI12_B,name)+10,20,w);
        roundbox(x-s/2,y-9,s,19,4,RGB(0x266bdd));
    }
    int f=width(UI12_B,name)+3>w?MICRO_B:UI12_B;
    if(!selected){
        for(int dy=-1;dy<=2;dy++)for(int dx=-1;dx<=1;dx+=2)
            center(x+dx,y+dy,f,RGB(0x394956),name);
        center(x,y+1,f,RGB(0x17212b),name);
    }
    center(x,y,f,WHITE,name);
}
