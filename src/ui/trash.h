/* Windowed Trash shares the file manager's per-folder .Trash format.
 * Listing does not create folders or follow links. Inspect Home and its
 * immediate children only, never walk a large tree in the desktop loop. */
enum { BIN_LIMIT=2048, BIN_FOLDERS=128, BIN_HEADER=79, BIN_STEP=22, BIN_FOOT=24 };
typedef struct {
    char name[256],folder[256];
    dev_t device;
    ino_t inode;
    off_t bytes;
    struct timespec stamp;
    int folder_item;
} BinItem;
static struct {
    BinItem *items;
    int active,request,length,capacity,selected,offset,pending,incomplete;
    int last_click;
    int64_t when;
    dev_t selected_dev;
    ino_t selected_ino;
} binview={.selected=-1,.last_click=-1,.pending=-1};
static int bin_rows(void){
    return bound((glass_window().h-BIN_HEADER-BIN_FOOT)/BIN_STEP,1,NOTE_NEW-FILE_ITEM);
}
int trash_window(void){return glass_mode&&(binview.request||binview.active);}
void open_trash(void){
    if(!glass_mode||ui.confirm)return;
    if(fs.copying){notify("Finish the copy before opening Trash");return;}
    binview.request=1;go(FILES);binview.request=0;
}
static void bin_damage(void){
    Rect r=glass_window();
    ui.nhit=0;
    invalidate((Rect){r.x+1,r.y+24,r.w-2,r.h-25});
}
static BinItem *bin_choice(void){
    return (unsigned)binview.selected<(unsigned)binview.length?binview.items+binview.selected:NULL;
}
static void bin_free(void){
    free(binview.items);binview.items=NULL;
    binview.length=binview.capacity=0;
    binview.pending=binview.selected=binview.last_click=-1;
}
static int bin_sort(const void *p,const void *q){
    const BinItem *a=p,*b=q;
    int cmp=strcasecmp(a->name,b->name);
    if(cmp)return cmp;
    cmp=strcmp(a->name,b->name);
    return cmp?cmp:strcmp(a->folder,b->folder);
}
static const int bin_flags=O_DIRECTORY|O_RDONLY|O_CLOEXEC|O_NOFOLLOW;
static void bin_folder(int dir,const char *folder){
    int fd=openat(dir,".Trash",bin_flags);
    if(fd<0){
        if(errno!=ENOENT&&errno!=ENOTDIR&&errno!=ELOOP)binview.incomplete=1;
        return;
    }
    DIR *d=fdopendir(fd);
    if(!d){close(fd);binview.incomplete=1;return;}
    struct dirent *de;
    while((de=readdir(d))){
        if(!safe_name(de->d_name))continue;
        struct stat s;
        if(fstatat(fd,de->d_name,&s,AT_SYMLINK_NOFOLLOW)||
           (!S_ISREG(s.st_mode)&&!S_ISDIR(s.st_mode)))continue;
        if(binview.length==binview.capacity){
            int n=binview.capacity?binview.capacity*2:8;
            BinItem *a=n<=BIN_LIMIT?realloc(binview.items,(size_t)n*sizeof *a):NULL;
            if(!a){binview.incomplete=1;break;}
            binview.capacity=n;binview.items=a;
        }
        BinItem *it=binview.items+binview.length++;
        snprintf(it->name,sizeof it->name,"%s",de->d_name);
        snprintf(it->folder,sizeof it->folder,"%s",folder);
        it->device=s.st_dev;it->inode=s.st_ino;it->bytes=s.st_size;
        it->stamp=s.st_ctim;it->folder_item=S_ISDIR(s.st_mode);
    }
    closedir(d);
}
static void bin_select(int i,int with_keys){
    int rows=bin_rows();
    binview.selected=binview.length?bound(i,-1,binview.length-1):-1;
    int k=binview.selected;
    if(k>=0){
        if(k<binview.offset)binview.offset=k;
        if(k>=binview.offset+rows)binview.offset=k-rows+1;
    }
    binview.offset=bound(binview.offset,0,binview.length>rows?binview.length-rows:0);
    if(with_keys){
        ui.keyboard=1;ui.focus=k>=0?FILE_ITEM+k-binview.offset:FILE_TRASH;
    }
    bin_damage();
}
static void bin_load(int restore){
    bin_free();binview.incomplete=0;
    int root=open(ui.home,bin_flags);
    DIR *home=root<0?NULL:fdopendir(root);
    if(home){
        bin_folder(root,"");
        struct dirent *de;
        int folders=0;
        while((de=readdir(home))){
            if(!safe_name(de->d_name)||(de->d_type!=DT_DIR&&de->d_type!=DT_UNKNOWN))continue;
            if(++folders>BIN_FOLDERS||binview.length>=BIN_LIMIT){binview.incomplete=1;break;}
            int sub=openat(root,de->d_name,bin_flags);
            if(sub>=0){bin_folder(sub,de->d_name);close(sub);}
        }
        closedir(home);
    }else{
        if(root>=0)close(root);
        binview.incomplete=1;
    }
    if(binview.length>1)qsort(binview.items,binview.length,sizeof *binview.items,bin_sort);
    int k=-1;
    if(restore&&binview.selected_ino){
        for(int i=0;i<binview.length;i++){
            BinItem *p=binview.items+i;
            if(p->inode==binview.selected_ino&&p->device==binview.selected_dev){k=i;break;}
        }
    }
    if(!restore)binview.offset=0;
    bin_select(k,0);
}
static int bin_restore(int from,int dest,BinItem *it){
#ifdef SYS_renameat2
    if(!syscall(SYS_renameat2,from,it->name,dest,it->name,1u))return 0;
    if(errno!=ENOSYS&&errno!=EINVAL&&errno!=EOPNOTSUPP)return -1;
#endif
    if(it->folder_item){errno=ENOTSUP;return -1;}
    if(linkat(from,it->name,dest,it->name,0))return -1;
    return unlinkat(from,it->name,0);
}
/* Revalidate against the listed object after the confirmation dialog.
 * Deleting a folder is an rmdir, never recursive removal. */
static void bin_apply(int erase){
    BinItem *it=bin_choice();
    if(!it){notify("Select an item first");return;}
    int root=open(ui.home,bin_flags);
    int parent=root<0?-1:!it->folder[0]?root:openat(root,it->folder,bin_flags);
    int trash=parent<0?-1:openat(parent,".Trash",bin_flags);
    struct stat s;
    const char *message="This item changed. Check Trash again.";
    if(trash>=0&&!fstatat(trash,it->name,&s,AT_SYMLINK_NOFOLLOW)&&
       (it->folder_item?S_ISDIR(s.st_mode):S_ISREG(s.st_mode))&&
       it->device==s.st_dev&&it->inode==s.st_ino&&it->bytes==s.st_size&&
       it->stamp.tv_sec==s.st_ctim.tv_sec&&it->stamp.tv_nsec==s.st_ctim.tv_nsec){
        int fail=erase?unlinkat(trash,it->name,it->folder_item?AT_REMOVEDIR:0):bin_restore(trash,parent,it);
        if(!fail){
            fsync(trash);if(!erase)fsync(parent);
            message=erase?"Permanently deleted":"Restored to the original folder";
        }else if(!erase&&errno==EEXIST)message="A file with this name already exists";
        else if(erase&&it->folder_item&&errno==ENOTEMPTY)message="Only empty folders can be deleted";
        else message=erase?"Could not delete this item":"Could not restore this item";
    }
    if(trash>=0)close(trash);
    if(parent>=0&&parent!=root)close(parent);
    if(root>=0)close(root);
    bin_load(0);ui.focus=0;ui.keyboard=0;notify(message);
}
static int bin_art(const BinItem *it){
    if(it->folder_item)return ART_FOLDER;
    const char *e=strrchr(it->name,'.');
    if(e){
        if(!strcasecmp(e,".png")||!strcasecmp(e,".bmp"))return ART_PAINT;
        if(!strcasecmp(e,".ods")||!strcasecmp(e,".csv"))return ART_SHEET;
        if(!strcasecmp(e,".mp4")||!strcasecmp(e,".m4v"))return ART_VIDEO;
        if(!strcasecmp(e,".txt"))return ART_NOTES;
    }
    return ART_WRITE;
}
static void bin_rim(int x,int y,int w,int h){
    glass_ramp(x,y,w,h,0,RGB(0xe4ebef),RGB(0xa4b4c1));
    Rect vis=cut(clip,(Rect){x,y,w,h});
    if(!vis.w||!vis.h)return;
    /* Fine horizontal brush marks, stable under a repeated dirty draw. */
    for(int j=vis.y;j<vis.y+vis.h;j++){
        unsigned state=(unsigned)(j-y+33)*65537u;
        for(int a=x+3;a<x+w-4;){
            state=1664525u*state+1013904223u;
            int n=bound(2+(int)(state>>27),1,x+w-1-a);
            if((state&3)==0)pane(a,j,n,1,0,WHITE,4);
            if((state&3)==2)pane(a,j,n,1,0,BLACK,1);
            a+=n;
        }
    }
    fill(x,y,w,1,WHITE);fill(x,y+h-1,w,1,RGB(0x798995));
}
static void bin_button(int id,int x,int y,int w,const char *text,int art){
    Rect r={x,y,w,23};
    if(id)add(id,r);
    int hot=id&&over(id),down=hot&&ui.down==id;
    glass_bevel(r,id==FILE_RESTORE,down,!!id,hot&&ui.keyboard);
    if(hot&&!down&&!ui.keyboard)pane(x+1,y+1,w-2,21,4,WHITE,7);
    if(art>=0)glass_fade(art,x+14,y+11+down,18,id?32:16,0);
    center(x+w/2+(art>=0?9:0),y+11+down,UI12,id?INK:RGB(0x777e82),text);
}
static void bin_draw(void){
    Rect r=glass_window();
    int x=r.x+1,y=r.y,w=r.w-2,rows=bin_rows(),size=x+w-87,place=size-133;
    int chosen=bin_choice()!=NULL,foot=y+r.h-BIN_FOOT;
    int last=binview.length>rows?binview.length-rows:0;
    binview.offset=bound(binview.offset,0,last);
    if(chosen){
        if(binview.selected<binview.offset)binview.offset=binview.selected;
        if(binview.selected>=binview.offset+rows)binview.offset=binview.selected-rows+1;
    }
    bin_rim(x,y+24,w,34);
    bin_button(chosen?FILE_RESTORE:0,x+9,y+29,80,"Restore",-1);
    bin_button(chosen?FILE_REMOVE:0,x+96,y+29,91,"Delete...",ART_TRASH);
    bin_button(chosen?FILE_UP:0,x+195,y+29,126,"Show Folder",ART_FOLDER);
    bin_button(FILE_TRASH,x+w-88,y+29,79,"Refresh",-1);
    glass_ramp(x,y+58,w,21,0,WHITE,RGB(0xd8dfe4));
    fill(x,y+78,w,1,RGB(0x9da9b1));
    fill(place,y+59,1,19,RGB(0xb5c3cc));fill(place+1,y+59,1,19,WHITE);
    fill(size,y+59,1,19,RGB(0xb5c3cc));fill(size+1,y+59,1,19,WHITE);
    glass_label(x+12,y+68,UI12_B,"Name");
    glass_label(place+10,y+68,UI12_B,"Original folder");
    right(x+w-17,y+68,UI12_B,INK,"Size");
    for(int n=0;n<4;n++)fill(place-15-n,y+66+n,2*n+1,1,SLATE);
    fill(x,y+BIN_HEADER,w,foot-y-BIN_HEADER,WHITE);
    if(!binview.length){
        int cy=(y+BIN_HEADER+foot)/2;
        glass_art(ART_TRASH,x+w/2,cy-16,56);
        center(x+w/2,cy+29,SB,SLATE,binview.incomplete?"Could not read all folders":"Trash is empty");
    }
    for(int j=0;j<rows&&j+binview.offset<binview.length;j++){
        int i=j+binview.offset,id=FILE_ITEM+j,v=y+BIN_HEADER+j*BIN_STEP;
        BinItem *it=binview.items+i;
        add(id,(Rect){x,v,w,BIN_STEP});
        int select=i==binview.selected;
        Pixel fg=select?WHITE:INK,muted=select?WHITE:SLATE;
        if(select)glass_ramp(x,v,w,BIN_STEP,0,RGB(0x5397bf),RGB(0x245f86));
        else if(over(id)||(i&1))fill(x,v,w,BIN_STEP,over(id)?RGB(0xe0f1f8):RGB(0xf1f6fa));
        glass_art(bin_art(it),x+17,v+11,20);
        elide(x+34,v+11,UI12,fg,place-x-43,it->name);
        elide(place+10,v+11,UI12,muted,size-place-17,it->folder[0]?it->folder:ui_copy("Home"));
        char amount[32];if(it->folder_item)strcpy(amount,"Folder");
        else describe_size(amount,sizeof amount,it->bytes);
        right(x+w-17,v+11,UI12,muted,amount);
    }
    glass_scroll(x+w-10,y+BIN_HEADER+1,foot-y-BIN_HEADER-2,binview.length,binview.offset,rows);
    bin_rim(x,foot,w,BIN_FOOT-1);fill(x,foot,w,1,RGB(0x8d9ba5));
    char count[48];
    snprintf(count,sizeof count,"%d item%s",binview.length,binview.length==1?"":"s");
    label(x+10,foot+11,UI12_B,INK,count);
    if(last){
        int n=binview.offset;
        snprintf(count,sizeof count,"%d - %d",n+1,n+rows);
        right(x+w-82,foot+11,UI12,INK,count);
        for(int j=0;j<2;j++){
            int id=j?FILE_NEXT:FILE_PREV;
            int active=j?n<last:n>0;
            Rect hit={x+w-73+j*34,foot+2,29,18};
            if(active)add(id,hit);
            glass_bevel(hit,0,active&&ui.down==id,active,active&&over(id));
            for(int k=0;k<4;k++)fill(hit.x+14-k,hit.y+(j?10-k:7+k),1+2*k,1,active?INK:SLATE);
        }
    }
    const char *msg=binview.incomplete?"Some folders are missing":
        chosen?"Enter to restore":"Home and its folders";
    elide(x+94,foot+11,UI12,SLATE,last?w-255:w-104,msg);
}
static void bin_scroll(int pages,int keyboard){
    int step=bin_rows(),n=binview.length;
    if(!n)return;
    if(keyboard){
        int k=binview.selected<0?binview.offset:binview.selected;
        bin_select(bound(k+pages*step,0,n-1),1);
    }else{
        binview.offset=bound(binview.offset+pages*step,0,n>step?n-step:0);
        bin_select(-1,0);
    }
    binview.last_click=-1;
}
static void bin_remember(void){
    BinItem *it=bin_choice();
    binview.selected_dev=it?it->device:0;
    binview.selected_ino=it?it->inode:0;
}
static void bin_action(int id){
    if(id>=FILE_ITEM&&id<NOTE_NEW){
        int k=binview.offset+id-FILE_ITEM;
        if(k>=binview.length)return;
        int twice=binview.selected==k&&binview.last_click==k&&ui.now>=binview.when&&ui.now-binview.when<=420;
        binview.last_click=k;binview.when=ui.now;
        bin_select(k,ui.keyboard);
        if(twice||ui.keyboard)bin_apply(0);
        return;
    }
    binview.last_click=-1;
    BinItem *it=bin_choice();
    switch(id){
        case FILE_RESTORE:bin_apply(0);break;
        case FILE_REMOVE:
            if(it){binview.pending=binview.selected;question(ERASE,it->name);}
            else notify("Select an item first");
            break;
        case FILE_UP:
            if(!it){notify("Select an item first");break;}
            if(it->folder[0]&&pathjoin(ui.document,sizeof ui.document,ui.home,it->folder)){
                notify("Folder path is too long");break;
            }
            if(!it->folder[0])strcpy(ui.document,ui.home);
            catalog_open(4);if(ui.program!=5)ui.document[0]=0;
            break;
        case FILE_TRASH:
            bin_remember();bin_load(1);
            if(ui.keyboard)bin_select(binview.selected,1);
            break;
        case FILE_PREV:case FILE_NEXT:bin_scroll(id==FILE_PREV?-1:1,ui.keyboard);break;
    }
}
static int bin_event(int event,int arg){
    if(event==BEGIN){
        bin_load(glass_restoring(FILES));return 0;
    }
    if(event==LEAVE){bin_remember();bin_free();return 0;}
    if(event==DRAW){bin_draw();return 0;}
    if(event==WHEEL&&arg)bin_scroll(arg>0?-1:1,0);
    if(event==CLICK)bin_action(arg);
    if(event==CONFIRMED&&arg==ERASE&&binview.pending>=0&&binview.pending==binview.selected){
        binview.pending=-1;bin_apply(1);
    }
    if(event!=KEY)return 0;
    int row=ui.keyboard&&ui.focus>=FILE_ITEM&&ui.focus<NOTE_NEW;
    int k=row?ui.focus-FILE_ITEM+binview.offset:binview.selected;
    switch(arg){
        case KEY_UP:case KEY_DOWN:
            bin_select(k<0?binview.offset:bound(k+(arg==KEY_UP?-1:1),0,binview.length-1),1);break;
        case KEY_PAGEUP:case KEY_PAGEDOWN:
            bin_scroll(arg==KEY_PAGEUP?-1:1,1);break;
        case KEY_LEFT:case KEY_RIGHT:
            if(bin_choice()){ui.keyboard=1;ui.focus=arg==KEY_LEFT?FILE_RESTORE:FILE_UP;bin_damage();}
            break;
        case KEY_ENTER:case KEY_KPENTER:
            if(bin_choice())bin_apply(0);else if(binview.length)bin_select(binview.offset,1);
            break;
        case KEY_BACKSPACE:case KEY_DELETE:
            if(row)bin_select(k,1);
            bin_action(arg==KEY_DELETE?FILE_REMOVE:FILE_UP);break;
        case KEY_R:
            if(!ui.seat.down[KEY_LEFTCTRL]&&!ui.seat.down[KEY_RIGHTCTRL])return 0;
            bin_action(FILE_TRASH);break;
        case KEY_ESC:glass_close(0);break;
        default:return 0;
    }
    return 1;
}
static void bin_key(int code){
    input(NULL,EV_KEY,code,1);input(NULL,EV_KEY,code,0);present();
}
static int bin_shot(const char *dir,const char *name){
    char path[PATH_MAX];
    if(pathjoin(path,sizeof path,dir,name))return -1;
    present();if(dump_panel(&ui.display,path))return -1;
    size_t n=WIDTH*HEIGHT*2u;
    void *p=malloc(n);if(!p)return -1;
    memcpy(p,ui.display.base,n);redraw();present();
    int diff=memcmp(p,ui.display.base,n);
    if(diff){
        Pixel *a=p,*b=(Pixel *)ui.display.base;
        for(int i=0;i<WIDTH*HEIGHT;i++)if(a[i]!=b[i]){
            fprintf(stderr,"%s incremental difference at %d,%d\n",name,i%WIDTH,i/WIDTH);break;
        }
    }
    free(p);return diff;
}
int trash_test(const char *dir){
    if(!ui.preview||!ui.diagnostic||ui.app!=FILES||!trash_window())return -1;
    /* All mutations below occur in a newly allocated test profile. */
    char saved[PATH_MAX],root[PATH_MAX],doc[PATH_MAX],trash[PATH_MAX],file[PATH_MAX],restored[PATH_MAX];
    if(pathjoin(root,sizeof root,ui.home,".bin-test.XXXXXX")||!mkdtemp(root))return -1;
    strcpy(saved,ui.home);strcpy(ui.home,root);
    int result=1;
#define BIN_CHECK(test) do{if(!(test)){fprintf(stderr,"Trash test failed at %d: %s\n",__LINE__,#test);goto done;}}while(0)
    ui.cursor_hidden=ui.need_cursor=1;
    bin_load(0);BIN_CHECK(!binview.length&&!bin_shot(dir,"MTrashEmpty.raw"));
    BIN_CHECK(!pathjoin(doc,sizeof doc,root,"Documents")&&!mkdir(doc,0700));
    BIN_CHECK(!pathjoin(trash,sizeof trash,doc,".Trash")&&!mkdir(trash,0700));
    BIN_CHECK(!pathjoin(file,sizeof file,trash,"Bird survey.csv")&&!save_text(file,"one",3,0600));
    BIN_CHECK(!pathjoin(file,sizeof file,trash,"Field notes.odt")&&!save_text(file,"two",3,0600));
    BIN_CHECK(!pathjoin(file,sizeof file,trash,"Sketches")&&!mkdir(file,0700));
    BIN_CHECK(!pathjoin(file,sizeof file,trash,"ignore")&&!symlink("../",file));
    bin_action(FILE_TRASH);present();BIN_CHECK(binview.length==3);
    bin_key(KEY_DOWN);bin_key(KEY_DOWN);
    BIN_CHECK(binview.selected==1&&!bin_shot(dir,"MTrash.raw"));
    glass_close(1);present();BIN_CHECK(ui.app==DESK&&glass_is_hidden(FILES));
    glass_restore_window(FILES);present();
    BIN_CHECK(ui.app==FILES&&binview.selected==1&&trash_window());
    BIN_CHECK(!pathjoin(file,sizeof file,trash,"Field notes.odt"));
    BIN_CHECK(!pathjoin(restored,sizeof restored,doc,"Field notes.odt")&&!save_text(restored,"old",3,0600));
    bin_key(KEY_ENTER);BIN_CHECK(!access(file,F_OK)&&binview.length==3);
    char value[16];BIN_CHECK(!read_line(restored,value,sizeof value)&&!strcmp(value,"old"));
    BIN_CHECK(!unlink(restored));bin_key(KEY_DOWN);bin_key(KEY_DOWN);bin_key(KEY_ENTER);
    BIN_CHECK(access(file,F_OK)&&!read_line(restored,value,sizeof value)&&!strcmp(value,"two"));
    bin_key(KEY_DOWN);bin_key(KEY_DELETE);BIN_CHECK(ui.confirm==ERASE);
    bin_key(KEY_ESC);BIN_CHECK(!ui.confirm&&binview.length==2);
    bin_key(KEY_DELETE);BIN_CHECK(ui.confirm==ERASE);
    BIN_CHECK(!pathjoin(file,sizeof file,trash,"Bird survey.csv")&&!save_text(file,"updated",7,0600));
    bin_key(KEY_RIGHT);bin_key(KEY_ENTER);BIN_CHECK(!access(file,F_OK)&&binview.length==2);
    bin_key(KEY_DOWN);bin_key(KEY_DELETE);BIN_CHECK(ui.confirm==ERASE);
    bin_key(KEY_RIGHT);bin_key(KEY_ENTER);BIN_CHECK(access(file,F_OK)&&binview.length==1);
    bin_key(KEY_DOWN);bin_key(KEY_ENTER);BIN_CHECK(!binview.length);
    BIN_CHECK(!pathjoin(file,sizeof file,doc,"Sketches")&&!access(file,F_OK));
    bin_key(KEY_ESC);BIN_CHECK(ui.app==DESK&&!glass_is_hidden(FILES));
    puts("PASS compact Trash, hidden window, symlink exclusion, file and folder restore, duplicate, cancel, confirmed delete and stale file");
    result=0;
done:
    strcpy(ui.home,saved);return result;
#undef BIN_CHECK
}
