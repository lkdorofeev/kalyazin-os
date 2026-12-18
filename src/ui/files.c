#include "shell.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>

enum {ROWS=6};
typedef struct {char name[256];off_t size;int dir;} File;
static struct {
    File *items;int count,cap,cursor,page,usb,trash,loaded,failed;
    char path[PATH_MAX],copy[PATH_MAX],partial[PATH_MAX],final[PATH_MAX];
    dev_t source_dev;ino_t source_ino;off_t size,done;struct timespec modified;
    int from,to,copying;int64_t refresh;
} fs={.from=-1,.to=-1,.cursor=-1};
static const char *base(void){return fs.usb?ui.media:ui.home;}
static int is_root(void){return !strcmp(fs.path,base());}
static void go_root(int usb){
    fs.usb=usb;fs.trash=0;snprintf(fs.path,sizeof fs.path,"%s",base());
}
static int compare_file(const void *a,const void *b){
    const File *x=a,*y=b;
    if(x->dir!=y->dir)return y->dir-x->dir;
    return strcasecmp(x->name,y->name);
}
static int accessible(const char *p){
    char real[PATH_MAX];
    return realpath(p,real)&&!strcmp(p,real);
}
static int safe_name(const char *name){
    if(!*name||name[0]=='.'||strchr(name,'/'))return 0;
    for(const char *p=name;*p;p++)if((unsigned char)*p<32)return 0;
    return 1;
}
static int drive_name(const char *s){
    if(strncmp(s,"sd",2)||s[2]<'a'||s[2]>'z')return 0;
    for(s+=3;*s;s++)if(*s<'0'||*s>'9')return 0;
    return 1;
}
static int add_file(const char *name,const struct stat *st){
    if(fs.count==fs.cap){
        int cap=fs.cap?fs.cap*2:32;
        if(cap>8192)return -1;
        void *more=realloc(fs.items,(size_t)cap*sizeof(File));
        if(!more)return -1;
        fs.items=more;fs.cap=cap;
    }
    File *f=fs.items+fs.count++;f->dir=S_ISDIR(st->st_mode);
    f->size=st->st_size;snprintf(f->name,sizeof f->name,"%s",name);return 0;
}
static void reload_files(int keep){
    fs.count=0;fs.failed=0;fs.loaded=1;
    DIR *d=accessible(fs.path)?opendir(fs.path):NULL;
    if(!d){go_root(fs.usb);d=opendir(fs.path);}
    if(!d){fs.failed=1;fs.cursor=-1;return;}
    struct dirent *e;
    while((e=readdir(d))){
        if(!safe_name(e->d_name))continue;
        if(fs.usb&&is_root()&&!drive_name(e->d_name))continue;
        struct stat st;
        if(fstatat(dirfd(d),e->d_name,&st,AT_SYMLINK_NOFOLLOW))continue;
        if(!S_ISREG(st.st_mode)&&!S_ISDIR(st.st_mode))continue;
        if(add_file(e->d_name,&st)){fs.failed=1;break;}
    }
    closedir(d);
    if(fs.count>1)qsort(fs.items,(size_t)fs.count,sizeof(File),compare_file);
    if(!keep){fs.cursor=-1;fs.page=0;}
    if(fs.cursor>=fs.count)fs.cursor=fs.count-1;
    if(fs.page>=fs.count)fs.page=fs.count?(fs.count-1)/ROWS*ROWS:0;
    invalidate((Rect){16,52,768,411});
}
static File *current(void){return fs.cursor>=0&&fs.cursor<fs.count?fs.items+fs.cursor:NULL;}
static int fullpath(char *path){
    File *f=current();if(!f||!accessible(fs.path)||pathjoin(path,PATH_MAX,fs.path,f->name))return -1;
    struct stat st;
    if(lstat(path,&st)||(!S_ISREG(st.st_mode)&&!S_ISDIR(st.st_mode)))return -1;
    return 0;
}
static int rename_safe(const char *src,const char *dest){
#ifdef SYS_renameat2
    if(!syscall(SYS_renameat2,AT_FDCWD,src,AT_FDCWD,dest,1))return 0;
    if(errno!=ENOSYS&&errno!=EINVAL&&errno!=EOPNOTSUPP)return -1;
#endif
    if(link(src,dest))return -1;
    return unlink(src);
}
static void up(void){
    if(!is_root()){
        char *sep=strrchr(fs.path,'/');if(sep)*sep=0;
        fs.trash=0;reload_files(0);
    }
}
static void open_file(void){
    char path[PATH_MAX];
    if(fullpath(path)){notify("This item is no longer available");reload_files(0);return;}
    if(current()->dir){
        if(fs.trash)return;
        snprintf(fs.path,sizeof fs.path,"%s",path);reload_files(0);return;
    }
    if(fs.trash){notify("Restore this file to open it");return;}
    char *ext=strrchr(path,'.');
    if(ext&&(!strcasecmp(ext,".txt")||!strcasecmp(ext,".md"))){
        if(open_document(path)==0)go(NOTES);else notify("This file could not be opened in Notes");
    }else if(ext&&(!strcasecmp(ext,".mp4")||!strcasecmp(ext,".m4v"))){
        struct stat st;
        if(fs.copying||!accessible(path)||lstat(path,&st)||!S_ISREG(st.st_mode)){
            notify("Video file is unavailable");return;
        }
        if(!ui.preview&&access("/usr/bin/smart-play",X_OK)){
            notify("Video player is unavailable");return;
        }
        if(task_current(PLAY_LOCAL-1)){
            notify("Close the paused video in F11 before opening another");return;
        }
        strcpy(ui.movie,path);ui.program=PLAY_LOCAL;
    }else{
        struct stat st;
        if(fs.copying||!accessible(path)||lstat(path,&st)||!S_ISREG(st.st_mode)){
            notify("This file is no longer available");return;
        }
        catalog_open(4);
        if(ui.program==5)strcpy(ui.document,path);
    }
}
static void copy_pick(void){
    char path[PATH_MAX];
    if(fullpath(path)||current()->dir||fs.copying||fs.trash)return;
    struct stat st;
    if(lstat(path,&st)||!S_ISREG(st.st_mode))return;
    fs.source_dev=st.st_dev;fs.source_ino=st.st_ino;fs.modified=st.st_mtim;fs.size=st.st_size;
    strcpy(fs.copy,path);notify("Select a destination, then click Paste");
    invalidate((Rect){28,390,737,65});
}
static int same_source(void){
    struct stat st;
    return fstat(fs.from,&st)==0&&S_ISREG(st.st_mode)&&st.st_dev==fs.source_dev&&
        st.st_ino==fs.source_ino&&st.st_size==fs.size&&fs.modified.tv_sec==st.st_mtim.tv_sec&&
        fs.modified.tv_nsec==st.st_mtim.tv_nsec;
}
static void copy_finish(int ok){
    if(fs.from>=0)close(fs.from);
    if(fs.to>=0&&close(fs.to))ok=0;
    if(ok&&rename_safe(fs.partial,fs.final))ok=0;
    if(!ok&&fs.partial[0])unlink(fs.partial);
    fs.from=fs.to=-1;fs.copying=0;fs.partial[0]=0;
    if(ok)fs.copy[0]=0;
    notify(ok?"Copied successfully":"Copy stopped. The original is safe.");
    ui.sleep_ms=0;reload_files(0);
}
static void paste(void){
    if(!fs.copy[0]||fs.copying||fs.trash||(fs.usb&&is_root()))return;
    if(!accessible(fs.path)||!accessible(fs.copy)){notify("The source or destination is unavailable");return;}
    fs.from=open(fs.copy,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fs.from<0||!same_source()){copy_finish(0);return;}
    const char *name=strrchr(fs.copy,'/')+1;
    if(pathjoin(fs.final,sizeof fs.final,fs.path,name)){copy_finish(0);return;}
    struct stat st;
    if(!lstat(fs.final,&st)){
        int k=1;
        for(;k<=99;k++){
            char dest[256];
            int len=snprintf(dest,sizeof dest,"Copy %d - %s",k,name);
            if(len<0||len>255||pathjoin(fs.final,sizeof fs.final,fs.path,dest)){copy_finish(0);return;}
            if(lstat(fs.final,&st)&&errno==ENOENT)break;
        }
        if(k>99){copy_finish(0);return;}
    }
    if(pathjoin(fs.partial,sizeof fs.partial,fs.path,".copy.XXXXXX")){copy_finish(0);return;}
    fs.to=mkstemp(fs.partial);
    if(fs.to<0){fs.partial[0]=0;copy_finish(0);return;}
    fcntl(fs.to,F_SETFD,FD_CLOEXEC);
    fs.done=0;fs.copying=1;ui.sleep_ms=1;
    invalidate((Rect){28,392,740,63});
}
static void copy_step(void){
    char buf[32768];
    int64_t deadline=ns()+4500000;
    do{
        ssize_t n=read(fs.from,buf,sizeof buf);
        if(n<0&&errno==EINTR)continue;
        if(n<0){copy_finish(0);return;}
        if(!n){
            copy_finish(fs.done==fs.size&&same_source()&&!fsync(fs.to));return;
        }
        for(ssize_t i=0;i<n;){
            ssize_t got=write(fs.to,buf+i,(size_t)(n-i));
            if(got<0&&errno==EINTR)continue;
            if(got<=0){copy_finish(0);return;}
            i+=got;fs.done+=got;
        }
    }while(ns()<deadline);
    if(ui.now>fs.refresh){fs.refresh=ui.now+95;invalidate((Rect){26,391,742,65});}
}
static void move_trash(int restore){
    char src[PATH_MAX],dir[PATH_MAX],dst[PATH_MAX];
    if(fullpath(src)||current()->dir||!!fs.trash!=!!restore)return;
    if(restore){
        strcpy(dir,fs.path);*strrchr(dir,'/')=0;
    }else{
        if(pathjoin(dir,sizeof dir,fs.path,".Trash"))return;
        if(mkdir(dir,0700)&&errno!=EEXIST){notify("Can't create Trash in this folder");return;}
    }
    if(!accessible(dir)||pathjoin(dst,sizeof dst,dir,current()->name)||rename_safe(src,dst)){
        notify(errno==EEXIST?"An item with that name already exists":"Couldn't move that item");return;
    }
    reload_files(0);notify(restore?"Restored to its folder":"Moved to this folder's Trash");
}
static void on_confirm(int what){
    char src[PATH_MAX];
    if(fullpath(src))return;
    if(what==TRASH)move_trash(0);
    if(what==ERASE&&fs.trash&&!current()->dir){
        if(unlink(src))notify("Could not delete the item");else notify("Deleted");
        reload_files(0);
    }
    if(what==EJECT&&fs.usb&&is_root()&&drive_name(current()->name)){
        char *cmd[]={"sudo","-n","/usr/sbin/smart-eject",current()->name,NULL};
        if(run_command("/usr/bin/sudo",cmd,0))notify("Close open files and try again");
        else notify("Safe to unplug");
        reload_files(0);
    }
}
static void page(int d){
    int p=fs.page+d*ROWS;
    if(p>=0&&p<fs.count){fs.page=p;fs.cursor=-1;invalidate((Rect){18,52,766,409});}
}
static void click(int id){
    if(fs.copying){if(id==FILE_CANCEL)copy_finish(0);return;}
    if(id>=FILE_ITEM&&id<FILE_ITEM+ROWS){
        int k=fs.page+id-FILE_ITEM;if(k>=fs.count)return;
        int selected=fs.cursor==k;fs.cursor=k;
        if(selected||(current()->dir&&!(fs.usb&&is_root())))open_file();
        else invalidate((Rect){20,102,760,353});
        return;
    }
    switch(id){
        case FILE_UP:up();break;
        case FILE_SD:case FILE_USB:go_root(id==FILE_USB);reload_files(0);break;
        case FILE_PREV:case FILE_NEXT:page(id==FILE_PREV?-1:1);break;
        case FILE_COPY:copy_pick();break;
        case FILE_PASTE:paste();break;
        case FILE_TRASH:{
            if(fs.trash){up();break;}
            char path[PATH_MAX];
            if(pathjoin(path,sizeof path,fs.path,".Trash")||!accessible(path)){notify("Trash is empty here");break;}
            strcpy(fs.path,path);fs.trash=1;reload_files(0);break;
        }
        case FILE_RESTORE:move_trash(1);break;
        case FILE_EJECT:if(current())question(EJECT,current()->name);break;
        case FILE_REMOVE:
            if(current()&&!current()->dir)question(fs.trash?ERASE:TRASH,current()->name);
            break;
    }
}
static void describe_size(char *dst,size_t len,off_t bytes){
    if(bytes<1024)snprintf(dst,len,"%ld B",(long)bytes);
    else if(bytes<1048576)snprintf(dst,len,"%lld KB",(long long)bytes/1024);
    else snprintf(dst,len,"%lld.%lld MB",(long long)bytes/1048576,((long long)bytes%1048576)*10/1048576);
}
static void draw_files(void){
    int removable=is_root()&&fs.usb;
    button(FILE_SD,29,66,104,39,ui.drive==DRIVE_SD?"SD card":ui_copy("Internal"),I_FOLDER,fs.usb?0:1);
    button(FILE_USB,141,66,92,39,"USB",I_LINK,fs.usb?1:0);
    button(is_root()?0:FILE_UP,246,66,45,39,"",I_UP,0);
    const char *dir=is_root()?(fs.usb?"USB drives":"My files"):fs.trash?"Trash":strrchr(fs.path,'/')+1;
    elide(305,85,TITLE,INK,236,dir);
    char counter[28];
    snprintf(counter,sizeof counter,"%d / %d",fs.count?fs.page/ROWS+1:0,(fs.count+ROWS-1)/ROWS);
    right(659,86,SB,SLATE,counter);
    button(fs.page?FILE_PREV:0,672,66,42,39,"",I_UP,0);
    button(fs.page+ROWS<fs.count?FILE_NEXT:0,721,66,42,39,"",I_DOWN,0);
    fill(30,116,732,1,FAINT);
    if(!fs.count){
        icon(400,219,I_FOLDER,SEA);
        center(400,254,TITLE,SLATE,fs.failed?"Storage is unavailable":removable?"Connect a USB drive":fs.trash?"Trash is empty":"This folder is empty");
    }
    for(int row=0;row<ROWS&&row+fs.page<fs.count;row++){
        int i=fs.page+row,id=FILE_ITEM+row,y=123+row*44;
        File *f=&fs.items[i];add(id,(Rect){30,y,733,42});
        if(fs.cursor==i||over(id))roundbox(30,y,733,42,10,fs.cursor==i?POND:LIGHT);
        if(f->dir)icon(55,y+21,removable?I_LINK:I_FOLDER,SEA);
        else {roundbox(46,y+9,18,24,3,MIST);for(int k=0;k<3;k++)fill(50,y+15+5*k,10,1,SLATE);}
        elide(81,y+21,REG,INK,510,f->name);
        if(f->dir)icon(736,y+21,I_RIGHT,SLATE);
        else {char amount[32];describe_size(amount,sizeof amount,f->size);right(739,y+21,SM,SLATE,amount);}
    }
    if(fs.failed&&fs.count)label(34,386,SM,ROSE,"Folder listing truncated");
    fill(30,393,732,1,FAINT);
    if(fs.copying){
        char info[64];snprintf(info,sizeof info,"Copying %lld%%",fs.size?(long long)fs.done*100/fs.size:0LL);
        label(38,424,SB,INK,info);roundbox(189,420,383,8,4,MIST);
        roundbox(189,420,(int)(fs.size?383LL*fs.done/fs.size:0),8,4,SEA);
        button(FILE_CANCEL,609,404,151,43,ui_copy("Cancel"),I_CROSS,0);return;
    }
    int file=current()&&!current()->dir;
    if(removable){
        label(35,426,SM,SLATE,"Click a drive twice to open it. Select Eject before unplugging.");
        button(current()?FILE_EJECT:0,621,404,142,43,ui_copy("Eject"),I_UP,0);return;
    }
    if(fs.trash){
        button(FILE_UP,30,404,151,43,ui_copy("Back"),I_LEFT,0);
        button(file?FILE_RESTORE:0,193,404,145,43,ui_copy("Restore"),I_BACK,1);
        button(file?FILE_REMOVE:0,557,404,206,43,"Delete forever",I_CROSS,2);return;
    }
    button(file?FILE_COPY:0,30,404,124,43,ui_copy("Copy"),I_COPY,0);
    button(fs.copy[0]?FILE_PASTE:0,163,404,125,43,ui_copy("Paste"),I_PASTE,1);
    button(FILE_TRASH,461,404,120,43,ui_copy("Trash"),-1,0);
    button(file?FILE_REMOVE:0,591,404,172,43,ui_copy("Move to Trash"),I_CROSS,2);
}
#include "trash.h"
int ui_files(int event,int arg){
    if(event==DISPOSE){bin_free();binview.active=0;}
    if(event==BEGIN)binview.active=glass_mode&&(binview.request||
        (binview.active&&glass_restoring(FILES)));
    if(trash_window())return bin_event(event,arg);
    if(event==BEGIN){if(!fs.loaded)go_root(0);reload_files(1);}
    if(event==DRAW)draw_files();
    if(event==CLICK)click(arg);
    if(event==WHEEL&&!fs.copying)page(arg>0?-1:1);
    if(event==CONFIRMED)on_confirm(arg);
    if(event==TICK){
        if(fs.copying)copy_step();
        else if(fs.usb&&is_root()&&!ui.confirm&&ui.now>fs.refresh){
            fs.refresh=ui.now+3000;reload_files(1);
        }
    }
    if(event==KEY){
        if(fs.copying){if(arg==KEY_ESC)copy_finish(0);return 1;}
        int ctrl=ui.seat.down[KEY_LEFTCTRL]||ui.seat.down[KEY_RIGHTCTRL];
        if(arg==KEY_UP||arg==KEY_DOWN){
            if(fs.count){
                fs.cursor=bound(fs.cursor+(arg==KEY_DOWN?1:-1),0,fs.count-1);
                fs.page=fs.cursor/ROWS*ROWS;
                if(ui.keyboard)ui.focus=FILE_ITEM+fs.cursor-fs.page;
                invalidate((Rect){16,52,768,411});
            }
        }else if(arg==KEY_BACKSPACE||arg==KEY_LEFT)up();
        else if(arg==KEY_ENTER||arg==KEY_KPENTER||arg==KEY_RIGHT){if(current())open_file();}
        else if(arg==KEY_DELETE)click(FILE_REMOVE);
        else if(arg==KEY_C&&ctrl)copy_pick();
        else if(arg==KEY_V&&ctrl)paste();
        else if(arg==KEY_PAGEUP||arg==KEY_PAGEDOWN)page(arg==KEY_PAGEUP?-1:1);
        else return 0;
        return 1;
    }
    if(event==LEAVE&&fs.copying){notify("Wait for the copy or click Cancel");return -1;}
    if(event==DISPOSE){if(fs.copying)copy_finish(0);free(fs.items);fs.items=NULL;fs.cap=fs.count=fs.loaded=0;}
    return 0;
}
