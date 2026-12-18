/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Development replay only. The real game does not read these variables. */
enum { MOVING_LIMIT=3456 };
static int trial_range,trial_bits;
static void fog_bank(void){
    for(int i=1;i<256;i++)if(scene->ready.light[15][i]!=0xbe7d)abort();
    for(int k=0;k<MOVING_LIMIT;k++){
        const uint8_t *tile=scene->textures[k];
        if(memchr(tile,0,256))continue;
        int r=0,g=0,b=0;
        for(int i=0;i<256;i++){
            unsigned c=scene->palette[tile[i]];
            r+=c>>11;g+=(c>>5)&63;b+=c&31;
        }
        int score=INT_MAX,chosen=0;
        for(int i=0;i<256;i++){
            unsigned c=scene->palette[tile[i]];
            int dr=(int)(c>>11)*256-r,dg=(int)((c>>5)&63)*256-g,db=(int)(c&31)*256-b;
            unsigned diff=4*dr*dr+dg*dg+4*db*db;
            if(diff<(unsigned)score){chosen=tile[i];score=diff;}
        }
        scene->fog_index[k]=chosen;
    }
}
static void motion_begin(Game *g){
    trial_range=getenv("MCL_LIMIT")?atoi(getenv("MCL_LIMIT")):22;
    if(trial_range<14||trial_range>22)abort();
    trial_bits=(getenv("MCL_ROWS")?TRIAL_ROWS:0)|(getenv("MCL_HAZE")?TRIAL_FOG:0);
    if(trial_bits&TRIAL_FOG)fog_bank();
    log_line("moving range=%d raster_rows=%d haze=%d stationary_range=%d\n",
        trial_range,(trial_bits&TRIAL_ROWS)?120:240,!!(trial_bits&TRIAL_FOG),g->range);
    /* Start from a full-quality warmed view. Include the cost of the
     * transition into motion in the measured interval. */
    g->range=trial_range;
    scene->bits|=trial_bits;
}
static void motion_resolve(void){
    if(trial_bits&TRIAL_ROWS){
        for(int y=0;y<240;y+=2)memcpy(view+(y+1)*400,view+y*400,800);
    }
}
static int motion_end(Display *d,Game *g){
    /* The first still picture uses the last camera and simulation tick.
     * Force one ordinary full redraw before any frame can be retained. */
    int64_t t=ns();
    scene->bits&=~(TRIAL_ROWS|TRIAL_FOG);
    g->range=22;worker.last.rev=0;
    if(step(g)||present(d)||wait_present(d))return -1;
    int first=(ns()-t)/1000;
    if(d->flip==2&&verify_page(d,-2))return -1;
    Pixel *stopped=malloc(sizeof scene->surface);
    if(!stopped)return -1;
    memcpy(stopped,view,sizeof scene->surface);
    if(getenv("MCL_STOP")&&dump_bytes(getenv("MCL_STOP"),view,sizeof scene->surface)){
        free(stopped);return -1;
    }
    uint32_t crc=crc32_data(view,sizeof scene->surface);
    worker.last.rev=0;g->dirty=1;
    int fail=step(g)||memcmp(stopped,view,sizeof scene->surface)!=0;
    log_line("stopped first_present_us=%d full_crc=%08x fresh_equal=%d pixels=%d\n",
        first,crc,!fail,400*240);
    free(stopped);
    return fail?-1:0;
}
