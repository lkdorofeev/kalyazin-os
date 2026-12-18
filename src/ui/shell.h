#ifndef SMARTSHELL_H
#define SMARTSHELL_H
#include "ink.h"
#include "home-drive.h"
#include "desktop-prefs.h"
#include "glass.h"
#include <limits.h>
#include <sys/types.h>
#include <signal.h>

enum App {DESK,FILES,NOTES,GAME,CALC,SETTINGS,PROGRAMS,GUIDE,FINDER,MONITOR,ENERGY,WALL};
enum { DOCK_COUNT=8, SEARCH_COUNT=6, PLAY_LOCAL=500, PLAY_MINE=501, OPEN_INTERNAL=502 };
/* Program catalog indices. Workspace selections are one-based. */
enum { CAT_ARCADE=16, CAT_RIVET, CAT_SIGNAL, CAT_TUX, CAT_RACER, CAT_KART, CAT_DISCORD, CAT_TERMINAL, CAT_COUNT };
enum Action {
    HOME=1,WORKLOG,STATUS,POWER,ACCEPT,CANCEL,QUIT_DIALOG,CONFIRM_OFF,CONFIRM_RESTART,
    LAUNCH=20, FILE_UP=40,FILE_SD,FILE_USB,FILE_COPY,FILE_PASTE,FILE_TRASH,FILE_REMOVE,
    FILE_RESTORE,FILE_EJECT,FILE_PREV,FILE_NEXT,FILE_CANCEL,FILE_INTERNAL,FILE_ITEM=60,
    NOTE_NEW=80,NOTE_SAVE,NOTE_PREV,NOTE_NEXT,NOTE_UP,NOTE_DOWN,NOTE_TEXT,NOTE_ITEM=90,
    SLIDER_LIGHT=110,SLIDER_VOLUME,WIFI_SCAN,WIFI_EXIT,WIFI_CONNECT,WIFI_REVEAL,
    WIFI_PREV,WIFI_NEXT,WIFI_ITEM=120,CALC_KEY=140, CALC_END=166, APP_LIST=170,PROGRAM_ENTRY=180,GUIDE_ITEM=220,SEARCH=240,RESOURCES,BATTERY_VIEW,SHELL_LANGUAGE,COLOR_MODE,SEARCH_ROW=250, TASK_LIST=270,TASK_DISMISS,TASK_ROW=620,
    CALC_COPY=280,CALC_PASTE,CALC_CLEAR,CALC_HISTORY=284,CALC_MEM=296,
    NOTE_LANG=301,NOTE_WRITE,NOTE_COPY,NOTE_PASTE,NOTE_UNDO,WIFI_KEY,PANEL_SETTINGS,PANEL_LOG,WALL_EDIT,WALL_TWO,WALL_THREE,WALL_APPLY,WALL_BACK,
    CONTROL_PANE=330,CONTROL_OPTION=350,CONTROL_MUTE=370,CONTROL_FILES,CONTROL_DISKS,
    CONTROL_MONITOR,CONTROL_HELP,CONTROL_RESTORE,CONTROL_TEST,CONTROL_NETWORK,CONTROL_DONE,CONTROL_SLEEP
};
typedef struct {Rect r;int id;} Hit;
enum BatterySource {BAT_UNKNOWN,BAT_KERNEL,BAT_ESTIMATE,BAT_LAST};
enum Confirm {NONE,OFF,REBOOT,TRASH,ERASE,EJECT};
typedef struct {
    int free_kb,total_kb,signal,battery,ac,online,fps10,cpu_pct,ssh;
    int source,low,uv,ocv,calibrated,full_us,raw_us,avg_us,samples,est_uv,est_mean_uv;
    char charge[20],battery_detail[76];
    char clock[32],day[40],ip[32],iface[20],power[32];
} Status;
void glass_mark_status(const Status *old);
void settings_status(const Status *old);
typedef struct {uint64_t ticks,idle;} CpuSample;
int status_cpu(CpuSample *prior,const char *line);
typedef struct {
    Panel display;
    Seat seat;
    DesktopProfile prefs;
    DesktopMotion mouse;
    const Pixel *back;
    enum App app;
    enum HomeDrive drive;
    enum Confirm confirm;
    int mx,my,presentX,presentY,hover,down,focus,keyboard,dockselect,pressedKey;
    int preview,diagnostic,exit,game,log,need_cursor,changed,full,sleep_ms;
    int64_t toast_until,now,last_input,last_motion,last_clock,frame_due;
    int32_t lift[DOCK_COUNT],speed[DOCK_COUNT];
    char toast[112],prompt[128],home[PATH_MAX],media[PATH_MAX],runtime[PATH_MAX];
    Rect dirty[22];int count;
    Hit hit[104];int nhit;
    Status status;
    int program,resume,tasks,cursor_hidden,return_focus,before_confirm;
    char document[PATH_MAX];
    char movie[PATH_MAX];
} Shell;
extern Shell ui;
extern const char *const titles[];
void tasks_init(void);
void tasks_shutdown(void);
void tasks_sweep(void);
int task_run(const char *path,const char *option,int selection,int diagnostic,volatile sig_atomic_t *quit);
int task_count(void);
int switch_count(void);
void tasks_hidden(int app);
enum { RESUME_SHOW=1, RESUME_QUIT=2 };
int task_current(int index);
void task_request(int index,int close);
void tasks_open(int automatic);
void tasks_pointer(int id);
int tasks_key(unsigned code,int value);
void tasks_choose(int row);
void tasks_draw(void);
int tasks_check(void);
int game_tasks_check(void);
void catalog_scan(void);
int catalog_size(void);
const char *catalog_name(int i);
const char *catalog_title(int i);
const char *catalog_detail(int i);
const char *desktop_detail(int app);
void catalog_glyph(int x,int y,int index);
void catalog_open(int i);
void open_files(void);
extern const char *const work_folders[4];
int has_work_folder(int i);
void open_work_folder(int i);
void open_trash(void);
int trash_window(void);
int trash_test(const char *dir);
const char *glass_window_name(int app);
void open_place(int which);
void open_finder(int code);
int ui_finder(int event,int arg);
int ui_monitor(int event,int arg);
int ui_energy(int event,int arg);
int ui_wall(int event,int arg);
int artwork_load(void);
void artwork_release(void);
int artwork_choice(void);
int artwork_revision(void);
int ui_guide(int event,int arg);
int check_guide(void);
int ui_programs(int event,int arg);
int program_info(int selection,const char **path,const char **option,const char **title);
int pathjoin(char *dst,size_t n,const char *d,const char *leaf);
int save_text(const char *path,const void *buf,size_t n,int mode);
void invalidate(Rect r);
void redraw(void);
void notify(const char *msg);
void question(enum Confirm task,const char *detail);
void add(int id,Rect r);
void button(int id,int x,int y,int w,int h,const char *name,int glyph,int style);
int over(int id);
void mark(int id);
void go(enum App app);
void dispatch(int id);
int ui_files(int event,int arg);
int ui_notes(int event,int arg);
int ui_calc(int event,int arg);
int ui_settings(int event,int arg);
int settings_keys(const char *dir);
enum Event {BEGIN=1,DRAW,CLICK,KEY,WHEEL,TICK,LEAVE,CONFIRMED,DRAG,DISPOSE,PRESS,RESUME,ARROW};
int open_document(const char *path);
uint32_t note_days(int month);
void note_excerpt(int month,int day,char *out,size_t size);
void note_for_day(int month,int day);
void status_power(Status *st,int capacity,const char *level,const char *sample);
void sync_status(void);
void poll_status(void);
void screenshot(const char *file);
int boot_gui(int bits,int preview);
void gui_close(void);
void present(void);
void spring(void);
void ui_tick(void);
void shutdown_apps(void);
void settings_restore(void);
void settings_load(void);
void settings_flush(void);
void settings_wake(void);
int sleep_available(void);
void sleep_desktop(void);
void settings_clock(void);
void settings_changed(void);
void settings_update(void);
void settings_page(int page);
int settings_media(unsigned code,int repeat);
int preferences_test(void);
int settings_test(const char *dir);
int preferences_set(unsigned which,int value);
int preferences_repeat(int apply);
void preferences_init(void);
void preferences_save(void);
void preferences_resume(void);
const char *preferences_zone(void);
const char *zone_name(int value);
enum ControlPane {GENERAL,DISPLAY_CONTROL,SOUND_CONTROL,KEY_CONTROL,MOUSE_CONTROL,WIFI_CONTROL,POWER_CONTROL,STORAGE_CONTROL,ABOUT_CONTROL,PANE_COUNT};
int calc_check(void);
void pointer(int x,int y);
void input(void *,unsigned,unsigned,int);
int selftest(const char *dir);
int activity_frame(int key);
int activity_preview(const char *file,const char *prefix);
int benchmark(int live,int count);
int run_command(const char *path,char *const argv[],int background);
#endif
