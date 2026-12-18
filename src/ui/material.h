/* A narrow slice of the current painting supplies the light caught by
 * the rim. The grooves are cut across the width, not per-pixel noise.
 * Absolute coordinates make a partial repaint identical to a full one. */
static void cut_nickel(int x,int y,int w,int h,int reflection){
    Rect q=cut(clip,(Rect){x,y,w,h});
    if(!q.w||!q.h)return;
    for(int v=q.y;v<q.y+q.h;v++){
        int j=v-y;
        unsigned state=0x8b697113u*(unsigned)(j+1);
        int scan=reflection?68+(h-1-j)*6:v+((h-1-j)*2-h)+18;
        scan=bound(scan,0,HEIGHT-1);
        int begin=q.x,end=q.x+q.w;
        Pixel *dst=canvas+v*WIDTH;
        const Pixel *src=ui.back+scan*WIDTH;
        int weight=reflection?(j<h/2?3:5):2;
        for(int i=x;i<end;){
            state=state*1664525u+1013904223u;
            int stop=bound(i+6+(int)(state>>27),i,end);
            if(stop>begin){
                int light=(state>>20)&7;
                for(int k=i<begin?begin:i;k<stop;k++){
                    Pixel v0=blend(dst[k],src[k],weight);
                    if(light==2)v0=blend(v0,BLACK,1);
                    if(light==4)v0=blend(v0,WHITE,6);
                    dst[k]=v0;
                }
            }
            i=stop;
        }
    }
}
/* Specular line, a pair of diagonal reflections and a rolled lower edge. */
static void polished_window(int x,int y,int w,int h){
    Rect q=cut(clip,(Rect){x,y,w,h});
    if(!q.w||!q.h)return;
    for(int j=0;j<h-2;j++){
        int a=x+(w*3)/4-j;
        pane(a,y+j+1,8,1,0,WHITE,2);
        pane(a+11,y+j+1,2,1,0,WHITE,3);
    }
    fill(x+4,y,w-8,1,RGB(0xf9feff));
    pane(x+4,y+h-2,w-8,1,0,WHITE,9);
}
