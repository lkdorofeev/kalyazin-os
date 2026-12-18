#ifndef SMART_PANEL_H
#define SMART_PANEL_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <linux/input.h>
#include <poll.h>

typedef uint16_t Pixel;
enum { WIDTH=800, HEIGHT=480, LOW_W=400, LOW_H=240, MAX_INPUTS=10 };
static inline int bound(int a,int lo,int hi){return a<lo?lo:a>hi?hi:a;}
#define RGB(hex) (Pixel)((((unsigned)(hex)>>8)&0xf800u)|(((unsigned)(hex)>>5)&0x7e0u)|(((unsigned)(hex)>>3)&31u))
typedef struct {int x,y,w,h;} Rect;
static inline int contains(Rect r,int x,int y){return (unsigned)(x-r.x)<(unsigned)r.w&&(unsigned)(y-r.y)<(unsigned)r.h;}
typedef struct {
    int fd,bpp,pitch,memlen,swapped;
    uint8_t *base,*map;
    uint32_t *expand;
    uint64_t frames,bytes;
    bool simulated;
} Panel;

int panel_open(Panel *d,int simulated_bits);
void panel_close(Panel *d);
void panel_share(Panel *d);
int panel_colors(Panel *d,int steady);
int panel_steady(const Panel *d);
int panel_color_file(char *name,size_t capacity,const char *home);
void panel_offer(void);
/* Only after all borrowing panels have been closed. */
void panel_unshare(void);
void panel_rect(Panel *d,const Pixel *s,Rect box);
void panel_zoom(Panel *d,const Pixel *src,int stride,int w,int h,Rect box);
void panel_2x(Panel *d,const Pixel *s,int y0,int y1);
int dump_bytes(const char *path,const void *data,size_t bytes);
int dump_panel(Panel *p,const char *path);
int64_t ns(void);
static inline int64_t msec(void){return ns()/1000000;}
void wait_until(int64_t target);
int number(const char *path,int missing);
int read_line(const char *path,char *s,size_t n);
int write_number(const char *path,int num);
int audio_level(int value);
enum { PCM_FADER, PCM_ENABLE };
int audio_pcm(int which,int value);
/* Raw PWM steps, confirmed on this LCD. Steps 1 through 11 can leave
 * the lamp completely dark while the driver still reports it as on. */
enum { PANEL_DIM=12, PANEL_BRIGHT=16 };
static inline int panel_step(int pct){
    return PANEL_DIM+(bound(pct,0,100)*(PANEL_BRIGHT-PANEL_DIM)+50)/100;
}
int backlight_level(int value);
int device_probe(void);
typedef struct { const Pixel *pixels; void *mapping; } Wallpaper;
int wallpaper_open(Wallpaper *view,const char *path);
void wallpaper_close(Wallpaper *view);
int wallpaper(Pixel *out,const char *file);

typedef struct {
    unsigned char index,keyboard,pointer,trackpad,desync;
    unsigned char held[(KEY_CNT+7)/8];
} InputDevice;
typedef struct {
    int tty,keyboard_mode,kd_mode,num,id,active;
    struct pollfd fds[MAX_INPUTS+1]; /* last poll slot watches /dev/input */
    InputDevice device[MAX_INPUTS];
    int watch;
    int64_t retry;
    unsigned char down[KEY_CNT];
    int has_keys,has_pointer;
    unsigned char entered;
} Seat;
typedef void (*InputHandler)(void *,unsigned,unsigned,int);
int seat_open(Seat *s,int vt);
void seat_close(Seat *s);
void seat_park(Seat *s);
int seat_resume(Seat *s);
int seat_pump(Seat *s,int timeout_ms,InputHandler fn,void *user);
/* Wake for co-owned workers as well as input. Only real input reaches fn.
 * The caller retains and consumes all worker descriptors on the next tick. */
enum { SEAT_PEERS=16 };
int seat_wait(Seat *s,int timeout_ms,InputHandler fn,void *user,const struct pollfd *peers,int count);
int seat_worklog(Seat *s,int (*present_log)(int));
int key_ascii(unsigned key,int shift);
#endif
