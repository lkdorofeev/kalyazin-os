/* Wi-Fi subprocess. Never invoke a shell and never expose the password
 * or derived key in a command line or a log. */
#include "shell.h"
#include "wifi.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

void wipe(void *p,size_t n){volatile unsigned char *q=p;while(n--)*q++=0;}
static int run(char *const argv[],const char *input,char *dst,size_t cap){
    int out[2],in[2];
    if(pipe2(out,O_CLOEXEC))return -1;
    if(pipe2(in,O_CLOEXEC)){close(out[0]);close(out[1]);return -1;}
    pid_t child=fork();
    if(child==0){
        dup2(out[1],1);dup2(in[0],0);
        int dev=open("/dev/null",O_WRONLY);if(dev>=0)dup2(dev,2);
        execv(argv[0],argv);_exit(127);
    }
    close(out[1]);close(in[0]);
    if(child<0){close(in[1]);close(out[0]);return -1;}
    if(input){
        size_t n=strlen(input);ssize_t r=write(in[1],input,n);
        if(r==(ssize_t)n){r=write(in[1],"\n",1);(void)r;}
    }
    close(in[1]);size_t len=0;
    while(len<cap-1){
        ssize_t n=read(out[0],dst+len,cap-1-len);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)break;
        len+=(size_t)n;
    }
    dst[len]=0;close(out[0]);
    int status;
    while(waitpid(child,&status,0)<0)if(errno!=EINTR)return -1;
    return WIFEXITED(status)&&WEXITSTATUS(status)==0?0:-1;
}
static int cli(const char *ifn,char *action,char *dst,size_t n){
    char *args[]={"/usr/sbin/wpa_cli","-p","/run/wpa_supplicant","-i",(char*)ifn,action,NULL};
    return run(args,NULL,dst,n);
}
static int dbcmp(const void *a,const void *b){return ((const Network*)b)->db-((const Network*)a)->db;}
static int decode(char *dest,const char *src){
    int j=0;
    while(*src&&j<32){
        unsigned char c=(unsigned char)*src++;
        if(c=='\\'){
            if(src[0]=='x'&&isxdigit((unsigned char)src[1])&&isxdigit((unsigned char)src[2])){
                char hex[3]={src[1],src[2],0};c=(unsigned char)strtol(hex,NULL,16);src+=3;
            }else if(*src=='\\'||*src=='"')c=(unsigned char)*src++;
            else return 0;
        }
        if(c<32||c==127)return 0;
        dest[j++]=(char)c;
    }
    dest[j]=0;return *src?0:j;
}
/* Only mark an access point the supplicant has actually associated with.
 * Scan order and signal strength do not identify the active network. */
static void association(char out[18],char *status){
    char *line;int ready=0;out[0]=0;
    while((line=strsep(&status,"\n"))){
        if(!strcmp(line,"wpa_state=COMPLETED"))ready=1;
        if(!strncmp(line,"bssid=",6)&&strlen(line+6)==17)
            memcpy(out,line+6,18);
    }
    if(!ready)out[0]=0;
}
static void parse(Scan *s,char *data,const char *ap){
    char connected[33]={0};
    s->connected=0;
    char *line;
    while((line=strsep(&data,"\n"))){
        char *mac=strsep(&line,"\t"),*freq=strsep(&line,"\t"),*db=strsep(&line,"\t"),*flags=strsep(&line,"\t");
        if(!mac||!freq||!db||!flags||!line||strlen(mac)!=17)continue;
        Network item={0};if(!decode(item.name,line))continue;
        if(!strcasecmp(ap,mac))strcpy(connected,item.name);
        item.db=bound(atoi(db),-130,0);
        item.locked=strstr(flags,"WPA")||strstr(flags,"WEP")||strstr(flags,"RSN")||strstr(flags,"OWE");
        item.unsupported=item.locked&&!strstr(flags,"PSK");
        int k=0;
        while(k<s->n&&strcmp(item.name,s->a[k].name))k++;
        if(k==s->n){if(k<NITEMS(s->a)){s->n++;s->a[k]=item;}}
        else if(item.db>s->a[k].db)s->a[k]=item;
    }
    qsort(s->a,(size_t)s->n,sizeof s->a[0],dbcmp);
    for(int i=0;i<s->n;i++)if(!strcmp(s->a[i].name,connected)){
        /* Make an associated network visible in the tray's three rows. */
        Network current=s->a[i];
        memmove(s->a+1,s->a,(size_t)i*sizeof *s->a);
        s->a[0]=current;s->connected=1;break;
    }
}
/* LIST_NETWORKS exposes IDs and names only. A profile may be disabled
 * after switching APs. Prefer a current one, then an enabled copy. */
static void profiles(Network *a,int count,char *text){
    int rank[32]={0};
    char *p;
    while((p=strsep(&text,"\n"))){
        char *num=strsep(&p,"\t"),*name=strsep(&p,"\t"),*bssid=strsep(&p,"\t");
        if(!p||!bssid||!name||!num||!num[0]||strlen(num)>9||num[strspn(num,"0123456789")])continue;
        char decoded[33];
        if(!decode(decoded,name))continue;
        int weight=strstr(p,"[CURRENT]")?3:strstr(p,"[DISABLED]")?1:2;
        for(int i=0;i<count&&i<NITEMS(rank);i++)
            if(a[i].locked&&!a[i].unsupported&&rank[i]<weight&&!strcmp(a[i].name,decoded)){
                a[i].saved=atoi(num)+1;rank[i]=weight;
            }
    }
}
static int scan_wifi(const char *iface,Scan *s){
    char output[24576];
    if(cli(iface,"scan",output,sizeof output))return -1;
    if(strncmp(output,"OK",2)&&!strstr(output,"BUSY"))return -1;
    sleep(3);
    char ap[18]={0};
    if(!cli(iface,"status",output,sizeof output))association(ap,output);
    if(cli(iface,"scan_results",output,sizeof output)||!strstr(output,"bssid"))return -1;
    parse(s,output,ap);
    if(!cli(iface,"list_networks",output,sizeof output))profiles(s->a,s->n,output);
    return 0;
}
/* A control datagram is used for the private SET_NETWORK transaction. */
static int command(int fd,const char *request,char *out,int cap){
    size_t n=strlen(request);if(send(fd,request,n,0)!=(ssize_t)n)return -1;
    struct pollfd p={.fd=fd,.events=POLLIN};
    if(poll(&p,1,2300)<=0)return -1;
    ssize_t r=recv(fd,out,cap-1,0);if(r<=0)return -1;
    out[r]=0;return !strncmp(out,"FAIL",4)||!strncmp(out,"UNKNOWN",7)?-1:0;
}
static int ask(int fd,const char *q){
    char result[128];return command(fd,q,result,sizeof result)||strncmp(result,"OK",2)?-1:0;
}
static int network_id(const char *s){
    const char *p=strstr(s,"\nid=");
    if(!p||!isdigit((unsigned char)p[4]))return -1;
    return atoi(p+4);
}
static int index_command(int fd,const char *name,int id){
    char cmd[80];snprintf(cmd,sizeof cmd,"%s %d",name,id);return ask(fd,cmd);
}
static int configure(int fd,const Network *network,const char *password){
    char reply[2048],cmd[272],encoded[67];int old=-1,added=-1,ok=-1;
    if(network->unsupported)return -1;
    if(!command(fd,"STATUS",reply,sizeof reply))old=network_id(reply);
    int reuse=network->saved&&network->locked&&!password[0];
    if(reuse){
        /* A wake can recreate the supplicant between scan and Join.
         * Revalidate the ID, name and authentication before selecting. */
        Network current=*network;
        current.saved=0;
        char ids[4096];
        if(command(fd,"LIST_NETWORKS",ids,sizeof ids))return -1;
        profiles(&current,1,ids);
        if(current.saved!=network->saved)return -1;
        added=current.saved-1;
        snprintf(cmd,sizeof cmd,"GET_NETWORK %d key_mgmt",added);
        if(command(fd,cmd,reply,sizeof reply)||!strstr(reply,"WPA-PSK"))return -1;
        goto select_profile;
    }
    if(command(fd,"ADD_NETWORK",reply,sizeof reply)||!isdigit((unsigned char)reply[0]))return -1;
    added=atoi(reply);
    for(size_t i=0;i<strlen(network->name);i++)snprintf(encoded+2*i,3,"%02x",(unsigned char)network->name[i]);
    snprintf(cmd,sizeof cmd,"SET_NETWORK %d ssid %s",added,encoded);
    if(ask(fd,cmd))goto rollback;
    if(network->locked){
        char *args[]={"/usr/sbin/wpa_passphrase",(char*)network->name,NULL};
        char private_buf[768]={0};
        int failed=run(args,password,private_buf,sizeof private_buf);
        char *p=strstr(private_buf,"\tpsk=");
        if(failed||!p||strspn(p+5,"abcdefABCDEF0123456789")!=64){wipe(private_buf,sizeof private_buf);goto rollback;}
        snprintf(cmd,sizeof cmd,"SET_NETWORK %d psk %.64s",added,p+5);
        wipe(private_buf,sizeof private_buf);
        failed=ask(fd,cmd);wipe(cmd,sizeof cmd);
        if(failed)goto rollback;
    }
    snprintf(cmd,sizeof cmd,"SET_NETWORK %d key_mgmt %s",added,network->locked?"WPA-PSK":"NONE");
    if(ask(fd,cmd))goto rollback;
    snprintf(cmd,sizeof cmd,"SET_NETWORK %d priority 5",added);
    if(ask(fd,cmd))goto rollback;
select_profile:
    if(index_command(fd,"SELECT_NETWORK",added))goto rollback;
    for(int i=0;i<40;i++){
        usleep(i<20?150000:600000);
        if(command(fd,"STATUS",reply,sizeof reply))break;
        if(network_id(reply)==added&&strstr(reply,"wpa_state=COMPLETED")){
            if((!reuse||old!=added)&&ask(fd,"SAVE_CONFIG"))goto rollback;
            ok=0;break;
        }
    }
rollback:
    if(ok){
        if(!reuse)index_command(fd,"REMOVE_NETWORK",added);
        if(old>=0)index_command(fd,"SELECT_NETWORK",old);
        else ask(fd,"REASSOCIATE");
    }
    wipe(cmd,sizeof cmd);wipe(reply,sizeof reply);
    return ok;
}
static int join_wifi(const char *ifn,const Network *net,const char *pw){
    if(!net->name[0]||net->unsupported||!ifn[0]||strlen(ifn)>18||strchr(ifn,'/'))return -1;
    int fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);if(fd<0)return -1;
    struct sockaddr_un here={.sun_family=AF_UNIX},remote={.sun_family=AF_UNIX};
    snprintf(here.sun_path,sizeof here.sun_path,"/run/smart/wlan-%d",(int)getpid());
    snprintf(remote.sun_path,sizeof remote.sun_path,"/run/wpa_supplicant/%s",ifn);
    unlink(here.sun_path);
    int r=-1;
    if(!bind(fd,(struct sockaddr*)&here,sizeof here)&&!connect(fd,(struct sockaddr*)&remote,sizeof remote))
        r=configure(fd,net,pw);
    close(fd);unlink(here.sun_path);return r;
}
int wifi_start(Job *j,const char *ifn,const Network *network,const char *pw){
    if(ui.preview||ui.diagnostic||j->pid)return -1;
    int p[2];if(pipe2(p,O_CLOEXEC))return -1;
    pid_t pid=fork();if(pid<0){close(p[0]);close(p[1]);return -1;}
    if(pid==0){
        close(p[0]);signal(SIGPIPE,SIG_IGN);
        Scan result={0};
        result.ok=(network?join_wifi(ifn,network,pw):scan_wifi(ifn,&result))==0;
        ssize_t r=write(p[1],&result,sizeof result);(void)r;
        close(p[1]);_exit(0);
    }
    close(p[1]);fcntl(p[0],F_SETFL,O_NONBLOCK);
    memset(j,0,sizeof *j);j->join=network!=NULL;j->fd=p[0];j->pid=pid;return 0;
}
int wifi_poll(Job *j){
    if(!j->pid)return 0;
    ssize_t n=read(j->fd,(char*)&j->data+j->filled,sizeof(j->data)-j->filled);
    if(n>0)j->filled+=(int)n;
    if(n<0&&(errno==EAGAIN||errno==EINTR))return 0;
    if(n>0&&j->filled<(int)sizeof j->data)return 0;
    int status;
    while(waitpid(j->pid,&status,0)<0&&errno==EINTR){}
    close(j->fd);j->pid=0;
    return j->filled==(int)sizeof j->data&&j->data.ok?1:-1;
}
int wifi_check(void){
    char sample[]="00:00:00:00:00:01\t2462\t-80\t[WPA2-PSK-CCMP][ESS]\tIce Field\n"
        "00:00:00:00:00:02\t2412\t-38\t[WPA2-PSK-CCMP][ESS]\tIce Field\n"
        "00:00:00:00:00:03\t2462\t-54\t[ESS]\tSnow\\x20pine\n"
        "00:00:00:00:00:04\t2462\t-58\t[WPA2-EAP-CCMP][ESS]\tPublic\n";
    char active[]="bssid=00:00:00:00:00:03\nssid=Snow pine\nwpa_state=COMPLETED\n";
    char absent[]="bssid=00:00:00:00:00:03\nwpa_state=DISCONNECTED\n";
    char ap[18],copy[sizeof sample];memcpy(copy,sample,sizeof sample);
    Scan s={0};association(ap,active);parse(&s,copy,ap);
    if(s.n!=3||s.connected!=1||strcmp(s.a[0].name,"Snow pine")||s.a[1].db!=-38)return 1;
    s=(Scan){0};association(ap,absent);parse(&s,sample,ap);
    if(s.connected)return 1;
    char configured[]="network id / ssid / bssid / flags\n"
        "1\tIce Field\tany\t[DISABLED]\n2\tIce\\x20Field\tany\t\n"
        "0\tIce Field\tany\t[CURRENT]\n3\tIce Field\tany\t[DISABLED]\n"
        "4\tSnow pine\tany\t[CURRENT]\n5\tPublic\tany\t\n";
    profiles(s.a,s.n,configured);
    if(s.a[0].saved!=1||s.a[1].saved||s.a[2].saved)return 1;
    return !(s.n==3&&s.a[0].locked&&s.a[0].db==-38&&!s.a[1].locked&&
        !strcmp(s.a[1].name,"Snow pine")&&s.a[2].unsupported&&network_id("bssid=none\nid=8\n")==8);
}
