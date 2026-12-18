/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The player can take a full-resolution screenshot without pulling in
 * libpng. Write a stored DEFLATE block per pair of lines. RGB565 expands
 * by bit replication and each game pixel becomes a 2x2 square. */
#include "hud.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static void be(uint8_t *d,uint32_t n){
    d[0]=n>>24;d[1]=n>>16;d[2]=n>>8;d[3]=n;
}
static int output(int fd,const void *data,size_t size){
    const uint8_t *p=data;
    while(size){
        ssize_t done=write(fd,p,size);
        if(done<0&&errno==EINTR)continue;
        if(done<=0)return -1;
        size-=(size_t)done;p+=done;
    }
    return 0;
}
static int png(int fd){
    static const uint8_t signature[8]={137,80,78,71,13,10,26,10};
    static const uint8_t last[]={0,0,0,0,'I','E','N','D',174,66,96,130};
    uint8_t header[25]={0,0,0,13,'I','H','D','R',0,0,3,32,0,0,1,224,8,2,0,0,0};
    be(header+21,crc32_data(header+4,17));
    if(output(fd,signature,8)||output(fd,header,sizeof header))return -1;
    enum { ROW=1+800*3, N=ROW*2 };
    uint8_t data[8+2+5+N+4+4];
    memcpy(data+4,"IDAT",4);
    unsigned a=1,b=0;
    for(int y=0;y<240;y++){
        uint8_t *p=data+8;
        if(!y){*p++=0x78;*p++=0x01;}
        *p++=y==239;
        *p++=N&255;*p++=N>>8;*p++=(~N)&255;*p++=(~(N>>8))&255;
        uint8_t *raw=p;*p++=0;
        for(int x=0;x<400;x++,p+=6){
            unsigned c=view[400*y+x],r=c>>11,g=(c>>5)&63,l=c&31;
            p[0]=p[3]=(r<<3)|(r>>2);p[1]=p[4]=(g<<2)|(g>>4);p[2]=p[5]=(l<<3)|(l>>2);
        }
        memcpy(p,raw,ROW);p+=ROW;
        for(int j=0;j<N;j++){a+=raw[j];b+=a;}
        a%=65521;b%=65521;
        if(y==239){be(p,(b<<16)|a);p+=4;}
        be(data,(uint32_t)(p-data-8));be(p,crc32_data(data+4,p-data-4));
        if(output(fd,data,p-data+4))return -1;
    }
    return output(fd,last,sizeof last);
}
int game_photo(Game *g){
    if(!*g->profile)return -1;
    int dir=open(g->profile,O_RDONLY|O_CLOEXEC|O_DIRECTORY|O_NOFOLLOW);
    if(dir<0)return -1;
    char name[80],stamp[40];
    struct tm now;time_t t=time(NULL);
    if(!localtime_r(&t,&now)||!strftime(stamp,sizeof stamp,"%Y-%m-%d_%H.%M.%S",&now)){
        close(dir);return -1;
    }
    int fd=-1;
    for(int i=1;i<=99;i++){
        snprintf(name,sizeof name,"Screenshot_%s_%02d.png",stamp,i);
        fd=openat(dir,name,O_CREAT|O_EXCL|O_WRONLY|O_NOFOLLOW|O_CLOEXEC,0600);
        if(fd>=0||errno!=EEXIST)break;
    }
    if(fd<0){close(dir);return -1;}
    /* F2 can run immediately after a paired display. Materialize the
     * untouched DMA tiles before the PNG writer walks the CPU view. */
    narrow_all();
    int err=png(fd)||fsync(fd);
    if(close(fd))err=1;
    if(err)unlinkat(dir,name,0);
    else{fsync(dir);last_message(g,name);}
    close(dir);return err?-1:0;
}
