#ifndef SHELL_INK_H
#define SHELL_INK_H
#include "panel.h"
/* Translate interface copy only. Never pass documents, user names,
 * messages, identifiers, search terms or paths through the catalogue. */
extern int ink_ru;
#define KL(en,ru) (ink_ru?(ru):(en))
const char *ui_copy(const char *english);
#define NITEMS(t) ((int)(sizeof(t)/sizeof((t)[0])))
enum {SM,SB,REG,BOLD,TITLE,HEAD,MONO,MICRO,MICRO_B,UI12,UI12_B};
enum {I_CODE,I_MAC,I_LOCAL,I_FOLDER,I_WIFI,I_SYS,I_LINK,I_POWER,I_HOME,I_CROSS,I_KEYS,I_ENTER,I_BACK,I_RIGHT,I_LEFT,I_UP,I_DOWN,I_NEXT,I_EXPAND,I_MORE,I_PIN,I_COPY,I_PASTE,I_RISE};
#define NAVY RGB(0x122a37)
#define DEEP RGB(0x0b202d)
#define MIST RGB(0xe3edf0)
#define INK RGB(0x172f40)
#define SLATE RGB(0x496376)
#define FAINT RGB(0xd3dfe3)
#define LIGHT RGB(0xf2f5f5)
#define WHITE RGB(0xffffff)
#define SNOW RGB(0xfffaf0)
#define SEA RGB(0x006b74)
#define AQUA RGB(0x77e0d2)
#define DARKAQUA RGB(0x15515c)
#define COOL RGB(0xb7cdd6)
#define AMBER RGB(0xf0bc6e)
#define ROSE RGB(0xb63c39)
#define BLUSH RGB(0xffe5df)
#define POND RGB(0xd4efe9)
#define BLACK RGB(0x000000)
extern Pixel *canvas;
extern Rect clip;
void paint_init(Pixel *screen);
extern int glass_mode;
void ink_theme(int use_glass);
void glass_ramp(int x,int y,int w,int h,int r,Pixel from,Pixel to);
void glass_ramp_scrolled(int x,int y,int w,int h,int r,Pixel from,Pixel to,int scroll);
void glass_bevel(Rect rect,int selected,int down,int enabled,int focused);
void glass_lamp(int x,int y,int type,int hover);
void glass_track(int x,int y,int w,int n,int value,int focus);
void glass_check(int x,int y,int on,int hot,int radio);
void glass_scroll(int x,int y,int h,int length,int start,int count);
Rect cut(Rect a,Rect b);
void fill(int x,int y,int w,int h,Pixel color);
void roundbox(int x,int y,int w,int h,int radius,Pixel c);
void pane(int x,int y,int w,int h,int radius,Pixel c,int opacity);
void shadow(int x,int y,int w,int h,int radius,int intensity);
void line(int x,int y,int u,int v,Pixel c);
void dot(int x,int y,Pixel color);
void disc(int x,int y,int r,Pixel color);
void gradient(int x,int y,int w,int h,int radius,Pixel from,Pixel to);
unsigned text_next(const char **p);
int text_input(int key,int russian,char *out);
int advance(int font,unsigned ch);
int width(int font,const char *s);
void label(int x,int y,int font,Pixel c,const char *s);
void elide(int x,int y,int font,Pixel c,int max,const char *s);
void center(int x,int y,int font,Pixel c,const char *s);
void right(int x,int y,int font,Pixel c,const char *s);
void icon(int x,int y,int glyph,Pixel color);
void draw_cursor(int x,int y);
void frame_cursor(Panel *p,int x,int y);
void cursor_style(int style);
void tile(int x,int y,int app);
void dock_art(void);
void dock_image(int x,int y,int index);
static inline Pixel blend(Pixel a,Pixel b,int k){
    /* Blue, red, green separated by five spare bits for the 0..32
     * weight. The largest weighted sum fits in an unsigned word.
     * This is the same component-wise floor, with one multiply. */
    const uint32_t lanes=0x07e0f81fu;
    uint32_t x=((uint32_t)a|((uint32_t)a<<16))&lanes;
    uint32_t y=((uint32_t)b|((uint32_t)b<<16))&lanes;
    uint32_t t=(((x<<5)+(y-x)*(uint32_t)k)>>5)&lanes;
    return (Pixel)(t|(t>>16));
}
#endif
