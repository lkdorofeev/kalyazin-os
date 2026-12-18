/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Optional replay lab. Never fault these pages into the normal game. */
static const uint16_t tile_rank[32]={
    1866,44,1770,189,757,1148,1679,36,1900,69,70,2,35,1843,1279,1297,
    105,758,270,898,8,71,903,650,1514,0,762,1,1218,106,746,1183
};
static size_t extra;
static int set_bank(int *wall_mode){
    const char *v=getenv("MCL_BAKED");
    if(!v){extra=*wall_mode?sizeof scene->textures:0;return 0;}
    int n=atoi(v);
    if(*wall_mode||n<0||n>32)return -1;
    *wall_mode=128+n;
    extra=4096u+8192u*n;
    return 0;
}
static void lit_bank(unsigned count){
    unsigned char *map=(void *)(scene+1);
    uint16_t *lit=(void *)(map+4096);
    int64_t t=ns();
    int valid=0;
    for(unsigned j=0;j<count;j++){
        int k=tile_rank[j],ok=1;
        for(unsigned l=0;l<16;l++)for(unsigned i=0;i<256;i++){
            int index=scene->textures[k][i];
            uint16_t pixel=scene->ready.light[l][index];
            /* Color zero is the hole marker in the prelit fast path.
             * Keep the ordinary indexed path if a visible black maps to 0. */
            if(!pixel&&index)ok=0;
            lit[(j*16+l)*256+i]=pixel;
        }
        if(ok){map[k]=j+1;valid++;}
    }
    printf("prelit count=%u usable=%d tile_bytes=%u map_bytes=4096 startup_us=%ld\n",
        count,valid,count*8192,(long)((ns()-t)/1000));
}
