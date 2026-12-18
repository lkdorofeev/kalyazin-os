#include "shell.h"
#include "workspace.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum {MAX_NOTE=32768,MAX_NOTES=128, NOTE_LINES=15,NOTE_COL=228,LINE_H=22,LIST_ROWS=10};
typedef struct {int len,pos,anchor;char s[MAX_NOTE+1];} Page;
static struct {
    Page p,undo;
    char clip[MAX_NOTE+1],dir[PATH_MAX],path[PATH_MAX],names[MAX_NOTES][256];
    struct stat stamp;
    int exists,dirty,note_count,first,skip,rows,caret,blink,ready,undoable,problem;
    int russian,dragged,last_pos,joined,dated;
    int64_t flush_at,next_blink,clicked,typed;
    int wrap_width,visible_lines,characters;
    int start[MAX_NOTE+2];
} nt;
static int note_windowed(void){return glass_mode&&ui.app==NOTES;}
static int note_lines(void){return note_windowed()?(glass_window().h-127)/20:NOTE_LINES;}
static int note_height(void){return note_windowed()?20:LINE_H;}
static int note_column(void){return note_windowed()?glass_window().x+203:NOTE_COL;}
static int note_top(void){return note_windowed()?glass_window().y+98:123;}
static int note_width(void){return note_windowed()?glass_window().w-227:532;}
static void area(void){
    if(!note_windowed())invalidate((Rect){207,39,593,441});
    else{
        Rect r=glass_window();
        invalidate((Rect){r.x+171,r.y+24,r.w-171,r.h-24});
    }
}
static void list_area(void){
    if(!note_windowed())invalidate((Rect){0,82,206,398});
    else{
        Rect r=glass_window();
        invalidate((Rect){r.x,r.y+57,173,r.h-57});
    }
}
static int nextch(int pos){
    if(pos>=nt.p.len)return nt.p.len;
    while(++pos<nt.p.len&&(nt.p.s[pos]&0xc0)==0x80){}
    return pos;
}
static int prevch(int pos){
    if(!pos)return 0;
    while(--pos>0&&(nt.p.s[pos]&0xc0)==0x80){}
    return pos;
}
static int charwidth(int i){
    const char *s=nt.p.s+i;
    unsigned c=text_next(&s);return c=='\n'||c=='\r'?0:c=='\t'?26:advance(REG,c);
}
static int line_end(int r){
    int n=nt.start[r+1];
    if(n>nt.start[r]&&nt.p.s[n-1]=='\n')n--;
    return n;
}
static void layout(void){
    nt.rows=1;nt.start[0]=0;nt.caret=nt.characters=0;
    nt.wrap_width=note_width();nt.visible_lines=note_lines();
    int w=0;
    for(int i=0;i<nt.p.len;i=nextch(i)){
        int a=charwidth(i);nt.characters++;
        if(w+a>nt.wrap_width){nt.start[nt.rows++]=i;w=0;}
        if(nt.p.s[i]=='\n'){nt.start[nt.rows++]=i+1;w=0;}
        else w+=a;
    }
    nt.start[nt.rows]=nt.p.len;
    while(nt.caret+1<nt.rows&&nt.start[nt.caret+1]<=nt.p.pos)nt.caret++;
    nt.skip=bound(nt.skip,0,nt.rows>nt.visible_lines?nt.rows-nt.visible_lines:0);
}
static void show_caret(void){
    if(nt.caret<nt.skip)nt.skip=nt.caret;
    if(nt.caret>=nt.skip+nt.visible_lines)nt.skip=nt.caret-nt.visible_lines+1;
    nt.blink=1;nt.next_blink=ui.now+550;
}
static int xpos(int row,int pos){
    int x=note_column();
    for(int i=nt.start[row];i<pos;i=nextch(i))x+=charwidth(i);
    return x;
}
static int nearest(int row,int x){
    int p=note_column(),i=nt.start[row];
    for(;i<line_end(row);i=nextch(i)){
        int w=charwidth(i);if(p+w/2>=x)break;p+=w;
    }
    return i;
}
static void move_to(int pos,int extend){
    nt.joined=0;nt.p.pos=bound(pos,0,nt.p.len);if(!extend)nt.p.anchor=nt.p.pos;
    layout();show_caret();area();
}
static void select_range(int *a,int *b){
    *a=nt.p.anchor;*b=nt.p.pos;if(*b<*a){int tmp=*b;*b=*a;*a=tmp;}
}
static void changed(void){
    nt.dirty=1;nt.flush_at=ui.now+1000;nt.problem=0;
    layout();show_caret();area();
}
static void replace(int a,int b,const char *s,int n){
    if(nt.p.len-(b-a)+n>MAX_NOTE){notify("Note full. Start a new note.");return;}
    int typing=n>0&&n<=2&&s&&*s!='\n'&&*s!=' '&&a==b&&a==nt.p.pos;
    if(!typing||!nt.joined||ui.now-nt.typed>650)nt.undo=nt.p;
    nt.joined=typing;nt.typed=ui.now;nt.undoable=1;
    memmove(nt.p.s+a+n,nt.p.s+b,(size_t)(nt.p.len-b+1));
    if(n)memcpy(nt.p.s+a,s,n);
    nt.p.len+=n-b+a;nt.p.anchor=nt.p.pos=a+n;
    changed();
}
static int cmp_name(const void *a,const void *b){return strcmp(a,b);}
static void list_notes(void){
    nt.note_count=0;
    DIR *d=opendir(nt.dir);if(!d)return;
    struct dirent *e;
    while(nt.note_count<MAX_NOTES&&(e=readdir(d))){
        char *ext=strrchr(e->d_name,'.');struct stat st;
        if(e->d_name[0]=='.'||!ext||strcmp(ext,".txt"))continue;
        if(fstatat(dirfd(d),e->d_name,&st,AT_SYMLINK_NOFOLLOW)||!S_ISREG(st.st_mode))continue;
        snprintf(nt.names[nt.note_count++],256,"%s",e->d_name);
    }
    closedir(d);
    qsort(nt.names,nt.note_count,sizeof nt.names[0],cmp_name);
    nt.first=bound(nt.first,0,nt.note_count>LIST_ROWS?nt.note_count-LIST_ROWS:0);
}
static int setup(void){
    if(nt.dir[0])return 0;
    if(pathjoin(nt.dir,sizeof nt.dir,ui.home,"Documents"))return -1;
    struct stat st;
    if(mkdir(nt.dir,0700)&&errno!=EEXIST)goto fail;
    if(lstat(nt.dir,&st)||!S_ISDIR(st.st_mode))goto fail;
    list_notes();return 0;
fail:
    nt.dir[0]=0;return -1;
}
static void blank(void){
    memset(&nt.p,0,sizeof nt.p);
    nt.path[0]=0;nt.dated=nt.exists=nt.problem=nt.dirty=nt.undoable=nt.skip=nt.joined=0;
    nt.ready=1;layout();show_caret();redraw();
}
static const char *note_leaf(void){
    const char *slash=strrchr(nt.path,'/');
    return slash?slash+1:nt.path;
}
static int unchanged(void){
    struct stat st;
    return !lstat(nt.path,&st)&&S_ISREG(st.st_mode)&&st.st_dev==nt.stamp.st_dev&&
        st.st_ino==nt.stamp.st_ino&&st.st_size==nt.stamp.st_size&&
        st.st_mtim.tv_sec==nt.stamp.st_mtim.tv_sec&&st.st_mtim.tv_nsec==nt.stamp.st_mtim.tv_nsec;
}
static int save(void){
    if(!nt.dirty)return 0;
    nt.flush_at=0;
    if(!nt.exists){
        if(setup())goto error;
        for(int i=1;i<=9999;i++){
            if(!nt.dated){
                char name[64];snprintf(name,sizeof name,"Note %03d.txt",i);
                if(pathjoin(nt.path,sizeof nt.path,nt.dir,name))goto error;
            }
            int fd=open(nt.path,O_CREAT|O_EXCL|O_WRONLY|O_CLOEXEC|O_NOFOLLOW,0600);
            if(fd>=0){
                int e=fstat(fd,&nt.stamp);close(fd);
                if(e)goto error;
                nt.exists=1;break;
            }
            if(errno!=EEXIST)goto error;
            if(nt.dated){
                nt.problem=1;area();
                notify(KL("This date now has a note. Press Ctrl+Shift+S to save a copy.",
                          "Запись уже есть. Ctrl+Shift+S сохранит копию."));
                return -1;
            }
        }
        if(!nt.exists)goto error;
    }
    if(!unchanged()){
        nt.problem=1;notify("File changed. Use Ctrl+Shift+S to save a new copy.");area();return -1;
    }
    if(save_text(nt.path,nt.p.s,nt.p.len,nt.stamp.st_mode&0777)||lstat(nt.path,&nt.stamp))goto error;
    nt.dirty=nt.problem=0;list_notes();
    const char *n=note_leaf();
    for(int i=0;i<nt.note_count;i++)if(!strcmp(nt.names[i],n))nt.first=i/LIST_ROWS*LIST_ROWS;
    redraw();return 0;
error:
    nt.problem=1;area();notify("Couldn't save. Your text is still open.");return -1;
}
int open_document(const char *path){
    if(save()<0||setup()<0||strlen(path)>=sizeof nt.path)return -1;
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0)return -1;
    struct stat st;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size>MAX_NOTE){close(fd);return -1;}
    char *text=malloc((size_t)st.st_size+1);if(!text){close(fd);return -1;}
    ssize_t n=0;
    while(n<st.st_size){
        ssize_t k=read(fd,text+n,(size_t)(st.st_size-n));
        if(k<0&&errno==EINTR)continue;
        if(k<=0)break;
        n+=k;
    }
    close(fd);
    if(n!=st.st_size||memchr(text,0,(size_t)n)){free(text);return -1;}
    text[n]=0;blank();nt.stamp=st;
    strcpy(nt.path,path);nt.exists=1;memcpy(nt.p.s,text,n+1);free(text);
    nt.p.len=nt.p.pos=nt.p.anchor=(int)n;
    layout();show_caret();redraw();return 0;
}
/* Dated pages use ordinary Documents files. Do not touch the disk when
 * a user merely moves over a day, or create a file for an empty draft. */
static void plan_name(char *s,size_t size,int month,int day){
    snprintf(s,size,"Plan %04d-%02d-%02d.txt",month/12,month%12+1,day);
}
static int plan_dir(void){
    char dir[PATH_MAX];
    if(pathjoin(dir,sizeof dir,ui.home,"Documents"))return -1;
    return open(dir,O_DIRECTORY|O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
}
/* Match only the canonical spelling used by plan_name. */
static int plan_day(const char *leaf,const char *pattern){
    enum { PREFIX=sizeof("Plan YYYY-MM-")-1 };
    if(strncmp(leaf,pattern,PREFIX))return 0;
    const char *s=leaf+PREFIX;
    if(s[0]<'0'||s[0]>'3'||s[1]<'0'||s[1]>'9'||strcmp(s+2,".txt"))return 0;
    int d=10*(s[0]-'0')+s[1]-'0';
    return d<=31?d:0;
}
/* Files can also open text on removable media. A coincidentally named
 * draft there must not appear in the local calendar. */
static const char *pending_plan(void){
    if(!nt.dirty||(!nt.exists&&!nt.dated))return "";
    const char *leaf=note_leaf();
    size_t len=strlen(nt.dir);
    return leaf==nt.path+len+1&&!strncmp(nt.path,nt.dir,len)?leaf:"";
}
uint32_t note_days(int month){
    char pattern[40];plan_name(pattern,sizeof pattern,month,1);
    uint32_t marked=0;
    int fd=plan_dir();if(fd<0)return 0;
    DIR *dir=fdopendir(fd);if(!dir){close(fd);return 0;}
    struct dirent *e;
    while((e=readdir(dir))){
        struct stat st;
        const char *s=e->d_name;
        int d=plan_day(s,pattern);
        if(d&&!fstatat(fd,s,&st,AT_SYMLINK_NOFOLLOW)&&S_ISREG(st.st_mode)&&st.st_size>0)
            marked|=1u<<d;
    }
    closedir(dir);
    int pending=plan_day(pending_plan(),pattern);
    if(pending){
        if(nt.p.len)marked|=1u<<pending;
        else marked&=~(1u<<pending);
    }
    return marked;
}
void note_excerpt(int month,int day,char *out,size_t size){
    if(!size)return;
    char name[40];plan_name(name,sizeof name,month,day);
    *out=0;
    if(!strcmp(pending_plan(),name)){
        size_t n=(size_t)nt.p.len<size?(size_t)nt.p.len:size-1;
        memcpy(out,nt.p.s,n);out[n]=0;
    }else{
        int dir=plan_dir();if(dir<0)return;
        int fd=openat(dir,name,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);close(dir);
        if(fd<0)return;
        struct stat st;
        if(!fstat(fd,&st)&&S_ISREG(st.st_mode)){
            ssize_t n=read(fd,out,size-1);
            if(n>0)out[n]=0;
        }
        close(fd);
    }
    char *p=out+strspn(out," \t\r\n");
    size_t n=strcspn(p,"\t\r\n");
    memmove(out,p,n);out[n]=0;
}
void note_for_day(int month,int day){
    glass_open(NOTES);
    if(ui.app!=NOTES)return;
    char name[40],path[PATH_MAX];struct stat st;
    plan_name(name,sizeof name,month,day);
    if(setup()||lstat(nt.dir,&st)||!S_ISDIR(st.st_mode)||pathjoin(path,sizeof path,nt.dir,name))goto fail;
    if(!strcmp(nt.path,path)&&(nt.dirty||(nt.exists&&unchanged()))){
        nt.dated=1;show_caret();area();glass_key_focus(NOTE_TEXT);return;
    }
    /* Save before replacing the active page. A stale-file or disk error
     * keeps the user's existing selection, undo history and text intact. */
    if(save()<0)return;
    if(!lstat(path,&st)){
        if(!S_ISREG(st.st_mode)||open_document(path))goto fail;
        list_notes();
        for(int i=0;i<nt.note_count;i++)if(!strcmp(nt.names[i],name))nt.first=i/LIST_ROWS*LIST_ROWS;
    }else{
        if(errno!=ENOENT)goto fail;
        blank();strcpy(nt.path,path);
    }
    nt.dated=1;glass_key_focus(NOTE_TEXT);return;
fail:
    notify(KL("Cannot open this date. Your current note is unchanged.",
              "Запись недоступна. Заметка не изменена."));
}
static const char *note_title(void){
    return nt.exists||nt.dated?note_leaf():ui_copy("Untitled");
}
static void paper_notes(void){
    Rect w=glass_window();
    int x=w.x,y=w.y,width=w.w,h=w.h,ox=x+172;
    int rows=note_lines(),sheet_y=note_top(),left=note_column();
    Pixel type=RGB(0x1c2a37),sep=RGB(0x9ba7b2);
    glass_ramp(x+1,y+24,width-2,34,0,RGB(0xeff2f4),RGB(0xc6d0d7));
    fill(x+1,y+58,width-2,1,sep);
    button(NOTE_NEW,x+10,y+28,108,24,ui_copy("New note"),-1,1);
    button(NOTE_SAVE,x+124,y+28,65,24,ui_copy("Save"),-1,4);
    button(nt.undoable?NOTE_UNDO:0,x+201,y+28,63,24,ui_copy("Undo"),-1,4);
    button(NOTE_COPY,x+268,y+28,63,24,ui_copy("Copy"),-1,4);
    button(NOTE_PASTE,x+335,y+28,65,24,ui_copy("Paste"),-1,4);
    button(NOTE_LANG,x+width-212,y+28,59,24,nt.russian?"RU":"EN",-1,4);
    button(NOTE_WRITE,x+width-147,y+28,137,24,ui_copy("Open in Write"),I_RIGHT,4);
    /* Punched edge of the writing pad, a worn leather binding, and
     * ruled paper. Keep ornament out of the glyphs' ink area. */
    fill(x+1,y+59,171,h-63,RGB(0xe1e8ed));fill(ox-1,y+59,1,h-63,sep);
    int step=(h-90)/LIST_ROWS;
    for(int i=0;i<LIST_ROWS&&nt.first+i<nt.note_count;i++){
        int t=y+59+i*step,id=NOTE_ITEM+i,index=nt.first+i;
        char b[256];strcpy(b,nt.names[index]);size_t len=strlen(b);
        int chosen=nt.exists&&!strcmp(note_leaf(),b);
        if(len>=4)b[len-4]=0;
        add(id,(Rect){x+1,t,170,step});
        if(over(id)||chosen)glass_ramp(x+1,t,170,step,0,over(id)?RGB(0x579fd0):RGB(0x6992ad),over(id)?RGB(0x2d6c9e):RGB(0x3f657b));
        else fill(x+2,t+step-1,168,1,RGB(0xcbd3d9));
        int u=x+10,v=t+step/2;
        roundbox(u,v-7,12,15,1,RGB(0x5d6871));fill(u+1,v-6,10,13,RGB(0xfffae4));
        for(int d=-3;d<6;d+=3)fill(u+3,v+d,6,1,RGB(0xabb8bb));
        elide(u+20,v,chosen?UI12_B:UI12,chosen||over(id)?WHITE:type,134,b);
    }
    if(!nt.note_count)label(x+13,y+77,UI12,SLATE,ui_copy("No saved notes"));
    if(nt.note_count>LIST_ROWS){
        button(nt.first?NOTE_PREV:0,x+9,y+h-29,73,24,"",I_UP,0);
        button(nt.first+LIST_ROWS<nt.note_count?NOTE_NEXT:0,x+89,y+h-29,73,24,"",I_DOWN,0);
    }else{
        char summary[32];
        snprintf(summary,sizeof summary,"%d note%s",nt.note_count,nt.note_count==1?"":"s");
        label(x+12,y+h-16,UI12,SLATE,summary);
    }
    int end=x+width-1,paper=ox+3,edge=end-5,deck=y+h-29;
    fill(ox,y+59,end-ox,h-83,RGB(0x6b5541));
    glass_ramp(ox,y+59,end-ox,12,0,RGB(0x5c3e2b),RGB(0xa87545));
    for(int k=ox+4;k<end-3;k+=6)fill(k,y+63,3,1,RGB(0xe4bd83));
    fill(paper+1,deck,edge-paper-1,3,RGB(0xd7bf91));fill(paper+1,deck+1,edge-paper-1,1,RGB(0xfff9df));
    fill(paper,y+70,edge-paper,deck-y-70,RGB(0xfff9df));
    fill(paper,y+70,edge-paper,1,RGB(0xdbbb84));
    for(int i=paper+9;i<edge-7;i+=16){
        disc(i,y+72,2,RGB(0x766349));
        fill(i-1,y+67,2,6,RGB(0x373733));fill(i,y+67,1,5,RGB(0xd6dfde));
    }
    const char *title=note_title();
    elide(left,y+85,SB,type,edge-left-100,title);
    right(edge-10,y+85,UI12,nt.problem?ROSE:RGB(0x746341),nt.problem?ui_copy("Unsaved"):nt.dirty?ui_copy("Saving..."):nt.exists?ui_copy("Saved"):ui_copy("Auto-save"));
    fill(left-9,y+76,1,deck-y-76,RGB(0xebb6a5));
    fill(left-6,y+76,1,deck-y-76,RGB(0xf4c5ad));
    fill(paper,sheet_y-1,edge-paper,1,RGB(0xc1c4b7));
    add(NOTE_TEXT,(Rect){paper,sheet_y,edge-paper,deck-sheet_y});
    int a,b;select_range(&a,&b);
    for(int j=0;j<rows;j++){
        int index=nt.skip+j,v=sheet_y+j*20+10;
        if(v+10<clip.y||v-10>=clip.y+clip.h)continue;
        fill(paper,v+9,edge-paper,1,RGB(0xc8d5d8));
        if(index>=nt.rows)continue;
        int stop=line_end(index),u=left;
        for(int pos=nt.start[index];pos<stop;pos=nextch(pos)){
            int delta=charwidth(pos),bytes=nextch(pos)-pos;char letter[5]="?";
            if(bytes<=4){memcpy(letter,nt.p.s+pos,(size_t)bytes);letter[bytes]=0;}
            if(pos>=a&&pos<b)fill(u,v-9,delta,19,RGB(0xa9d5f8));
            if((unsigned char)*letter>=32)label(u,v,REG,type,letter);
            u+=delta;
        }
        if(index==nt.caret&&nt.blink)fill(xpos(index,nt.p.pos),v-9,2,18,RGB(0x163f60));
    }
    glass_scroll(edge-9,sheet_y+2,deck-sheet_y-4,nt.rows,nt.skip,rows);
    char stats[60];snprintf(stats,sizeof stats,ink_ru?"Строка %d из %d":"Line %d of %d",nt.caret+1,nt.rows);
    glass_ramp(ox,y+h-24,end-ox,20,0,RGB(0xe0e7eb),RGB(0xcbd2d8));
    label(ox+12,y+h-13,UI12,SLATE,stats);
    int chars=nt.characters;
    snprintf(stats,sizeof stats,"%d character%s",chars,chars==1?"":"s");
    right(edge-6,y+h-13,UI12,SLATE,stats);
}
static void draw_notes(void){
    if(nt.wrap_width!=note_width()||nt.visible_lines!=note_lines()){layout();show_caret();}
    if(note_windowed()){paper_notes();return;}
    fill(0,39,206,441,LIGHT);fill(206,39,1,441,FAINT);
    fill(0,39,800,43,MIST);fill(0,81,800,1,FAINT);
    button(NOTE_NEW,12,45,179,30,ui_copy("New note"),-1,1);
    button(NOTE_SAVE,217,45,69,30,ui_copy("Save"),-1,4);
    button(nt.undoable?NOTE_UNDO:0,291,45,69,30,ui_copy("Undo"),-1,4);
    button(NOTE_COPY,365,45,74,30,ui_copy("Copy"),-1,4);
    button(NOTE_PASTE,444,45,74,30,ui_copy("Paste"),-1,4);
    button(NOTE_LANG,565,45,65,30,nt.russian?"RU":"EN",-1,4);
    button(NOTE_WRITE,637,45,150,30,ui_copy("Open in Write"),I_RIGHT,4);
    for(int i=0;i<LIST_ROWS&&nt.first+i<nt.note_count;i++){
        int y=90+35*i,id=NOTE_ITEM+i;
        char b[256];strcpy(b,nt.names[nt.first+i]);size_t n=strlen(b);
        int selected=nt.exists&&!strcmp(note_leaf(),b);
        if(n>=4)b[n-4]=0;
        add(id,(Rect){0,y,206,34});
        if(selected||over(id))fill(0,y,206,34,selected?POND:WHITE);
        if(selected)fill(0,y,3,34,SEA);
        elide(17,y+17,selected?SB:SM,selected?SEA:INK,175,b);
    }
    if(!nt.note_count)label(16,110,SM,SLATE,ui_copy("No saved notes"));
    if(nt.note_count>LIST_ROWS){
        button(nt.first?NOTE_PREV:0,12,446,86,27,"",I_UP,0);
        button(nt.first+LIST_ROWS<nt.note_count?NOTE_NEXT:0,104,446,86,27,"",I_DOWN,0);
    }
    const char *title=note_title();
    elide(228,102,BOLD,INK,411,title);
    right(780,101,SM,nt.problem?ROSE:SLATE,nt.problem?ui_copy("Unsaved"):nt.dirty?ui_copy("Saving..."):nt.exists?ui_copy("Saved"):ui_copy("Auto-save"));
    fill(226,119,554,1,FAINT);
    add(NOTE_TEXT,(Rect){215,121,566,327});
    int a,b;select_range(&a,&b);
    for(int j=0;j<NOTE_LINES&&nt.skip+j<nt.rows;j++){
        int row=nt.skip+j,y=134+j*LINE_H,p=nt.start[row],end=line_end(row),x=NOTE_COL;
        if(y+12<clip.y||y-13>=clip.y+clip.h)continue;
        for(;p<end;p=nextch(p)){
            int w=charwidth(p),bytes=nextch(p)-p;char str[5]="?";
            if(bytes<=4){memcpy(str,nt.p.s+p,(size_t)bytes);str[bytes]=0;}
            if(p>=a&&p<b)fill(x,y-10,w,22,POND);
            if((unsigned char)*str>=32)label(x,y,REG,INK,str);
            x+=w;
        }
        if(row==nt.caret&&nt.blink)fill(xpos(row,nt.p.pos),y-9,2,19,SEA);
    }

    if(nt.rows>NOTE_LINES){
        int len=bound(322*NOTE_LINES/nt.rows,10,322);
        roundbox(789,125,4,322,2,LIGHT);
        roundbox(789,125+(322-len)*nt.skip/(nt.rows-NOTE_LINES),4,len,2,SLATE);
    }
    char lineNo[64];snprintf(lineNo,sizeof lineNo,ink_ru?"Строка %d из %d":"Line %d of %d",nt.caret+1,nt.rows);
    fill(207,450,593,30,LIGHT);fill(207,450,593,1,FAINT);
    label(225,465,SM,SLATE,lineNo);
    char stats[48];snprintf(stats,sizeof stats,"%d bytes  /  32 KiB",nt.p.len);
    center(489,465,SM,SLATE,"Alt+Left  Notes    Alt+Right  Edit");
    right(779,465,SM,SLATE,stats);
}
static int type(int code){
    int ctrl=ui.seat.down[KEY_LEFTCTRL]||ui.seat.down[KEY_RIGHTCTRL];
    int shift=ui.seat.down[KEY_LEFTSHIFT]||ui.seat.down[KEY_RIGHTSHIFT];
    int a,b;select_range(&a,&b);
    if(ctrl){
        nt.joined=0;
        if(code==KEY_S){if(shift){nt.dated=nt.exists=0;nt.path[0]=0;nt.dirty=1;}save();return 1;}
        if(code==KEY_N){if(!save())blank();return 1;}
        if(code==KEY_A){nt.p.anchor=0;move_to(nt.p.len,1);return 1;}
        if((code==KEY_Z||code==KEY_Y)&&nt.undoable){
            Page *tmp=malloc(sizeof(Page));if(!tmp)return 1;
            *tmp=nt.p;nt.p=nt.undo;nt.undo=*tmp;free(tmp);changed();return 1;
        }
        if(code==KEY_C||code==KEY_X){
            memcpy(nt.clip,nt.p.s+a,(size_t)(b-a));nt.clip[b-a]=0;
            if(b>a)workspace_copy(nt.clip,(size_t)(b-a));
            if(code==KEY_X&&b>a)replace(a,b,NULL,0);
            return 1;
        }
        if(code==KEY_V){
            struct stat st;
            if(workspace_file(&st)>=0&&workspace_paste(nt.clip,sizeof nt.clip)<0){
                if(st.st_size>MAX_NOTE)notify("The selection is too large for Notes");
                return 1;
            }
            if(nt.clip[0])replace(a,b,nt.clip,(int)strlen(nt.clip));
            return 1;
        }
        if(code==KEY_END){move_to(nt.p.len,shift);return 1;}
        if(code==KEY_HOME){move_to(0,shift);return 1;}
        return 0;
    }
    int pos=nt.p.pos;
    switch(code){
        case KEY_LEFT:move_to(!shift&&a!=b?a:prevch(pos),shift);return 1;
        case KEY_RIGHT:move_to(!shift&&a!=b?b:nextch(pos),shift);return 1;
        case KEY_HOME:move_to(nt.start[nt.caret],shift);return 1;
        case KEY_END:move_to(line_end(nt.caret),shift);return 1;
        case KEY_UP:case KEY_DOWN:case KEY_PAGEUP:case KEY_PAGEDOWN:{
            int d=code==KEY_UP?-1:code==KEY_DOWN?1:code==KEY_PAGEUP?-note_lines():note_lines();
            int r=bound(nt.caret+d,0,nt.rows-1);
            move_to(nearest(r,xpos(nt.caret,pos)),shift);return 1;
        }
        case KEY_DELETE:case KEY_BACKSPACE:
            if(a==b){if(code==KEY_BACKSPACE)a=prevch(pos);else b=nextch(pos);}
            if(a!=b)replace(a,b,NULL,0);
            return 1;
        default:break;
    }
    char c=(code==KEY_ENTER||code==KEY_KPENTER)?'\n':(char)key_ascii(code,shift);
    if(c){char out[3]={0};int n=text_input(c,nt.russian,out);replace(a,b,out,n);return 1;}
    return 0;
}
int ui_notes(int e,int arg){
    if(e==BEGIN){
        if(!nt.ready)nt.russian=ui.prefs.v[PREF_LANGUAGE];
        if(setup())notify("Documents is unavailable");
        list_notes();
        if(!nt.ready){blank();if(nt.note_count){
            char buf[PATH_MAX];if(!pathjoin(buf,sizeof buf,nt.dir,nt.names[nt.note_count-1]))open_document(buf);
        }}
        else if(nt.exists&&!nt.dirty&&!unchanged())blank();
    }
    if(e==LEAVE||e==DISPOSE)return save();
    if(e==RESUME&&arg==NOTE_LANG)nt.russian=ui.prefs.v[PREF_LANGUAGE];
    if(e==RESUME&&nt.exists&&!nt.dirty&&!unchanged()){
        char path[PATH_MAX];strcpy(path,nt.path);
        if(open_document(path))notify("Document changed outside Notes. The current view is unchanged.");
        else list_notes();
    }
    if((e==PRESS||e==DRAG)&&arg==NOTE_TEXT){
        int row=bound((ui.my-note_top())/note_height()+nt.skip,0,nt.rows-1);
        int pos=nearest(row,ui.mx);
        if(e==PRESS){
            nt.dragged=0;
            if(nt.clicked&&ui.now-nt.clicked<340&&nt.last_pos==pos&&pos<nt.p.len){
                int a=pos,b=pos;
                while(a>0&&(unsigned char)nt.p.s[prevch(a)]>32)a=prevch(a);
                while(b<nt.p.len&&(unsigned char)nt.p.s[b]>32)b=nextch(b);
                nt.p.anchor=a;move_to(b,1);nt.clicked=0;nt.dragged=1;
            }else{
                move_to(pos,ui.seat.down[KEY_LEFTSHIFT]||ui.seat.down[KEY_RIGHTSHIFT]);
                nt.last_pos=pos;nt.clicked=ui.now;
            }
        }else if(pos!=nt.p.pos){move_to(pos,1);nt.dragged=1;nt.clicked=0;}
        ui.keyboard=0;return 1;
    }
    if(e==ARROW&&ui.focus>=NOTE_ITEM&&ui.focus<NOTE_ITEM+LIST_ROWS){
        if(arg==KEY_UP&&nt.first&&ui.focus==NOTE_ITEM){
            nt.first--;list_area();return 1;
        }
        if(arg==KEY_DOWN&&nt.first+LIST_ROWS<nt.note_count&&ui.focus==NOTE_ITEM+LIST_ROWS-1){
            nt.first++;list_area();return 1;
        }
    }
    if(e==KEY)return type(arg);
    if(e==DRAW)draw_notes();
    if(e==CLICK){
        if(arg==NOTE_NEW&&!save()){blank();if(ui.keyboard)ui.focus=NOTE_TEXT;}
        if(arg==NOTE_SAVE){if(!save())notify(nt.exists?ui_copy("Saved to Documents"):"Type something to save a note");}
        if(arg==NOTE_LANG){nt.russian^=1;nt.joined=0;area();}
        if(arg==NOTE_WRITE&&!save()){
            catalog_open(2);if(ui.program==3&&nt.exists)strcpy(ui.document,nt.path);
        }
        if(arg==NOTE_COPY||arg==NOTE_PASTE||arg==NOTE_UNDO){
            int old=ui.seat.down[KEY_LEFTCTRL];ui.seat.down[KEY_LEFTCTRL]=1;
            type(arg==NOTE_COPY?KEY_C:arg==NOTE_PASTE?KEY_V:KEY_Z);ui.seat.down[KEY_LEFTCTRL]=old;
        }
        if(arg==NOTE_PREV||arg==NOTE_NEXT){
            nt.first=bound(nt.first+(arg==NOTE_PREV?-LIST_ROWS:LIST_ROWS),0,nt.note_count>LIST_ROWS?nt.note_count-LIST_ROWS:0);
            list_area();
        }
        if(arg>=NOTE_ITEM&&arg<NOTE_ITEM+LIST_ROWS&&nt.first+arg-NOTE_ITEM<nt.note_count){
            char path[PATH_MAX];if(pathjoin(path,sizeof path,nt.dir,nt.names[nt.first+arg-NOTE_ITEM])||open_document(path))notify("This note could not be opened");
            else if(ui.keyboard)ui.focus=NOTE_TEXT;
        }
    }
    if(e==WHEEL&&nt.rows>note_lines()){nt.skip=bound(nt.skip-arg*3,0,nt.rows-note_lines());area();}
    if(e==TICK){
        if(nt.flush_at&&ui.now>=nt.flush_at)save();
        if(ui.now>=nt.next_blink&&!ui.confirm){
            nt.blink=!nt.blink;nt.next_blink=ui.now+550;
            if(nt.caret>=nt.skip&&nt.caret<nt.skip+note_lines())
                invalidate((Rect){xpos(nt.caret,nt.p.pos)-1,note_top()-1+(nt.caret-nt.skip)*note_height(),5,24});
        }
    }
    return 0;
}
