/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "material.h"
#include <fcntl.h>
#include <errno.h>
#include <limits.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "catalog.inc"
#include "spells.inc"
#include "alchemy.inc"
int asset_open(const char *file){
    char path[PATH_MAX];const char *root=getenv("MCL_DATA");
    if(!root)root="/usr/share/mineclonia";
    if(snprintf(path,sizeof path,"%s/%s",root,file)>=(int)sizeof path){errno=ENAMETOOLONG;return -1;}
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if(fd<0)perror(path);
    return fd;
}
