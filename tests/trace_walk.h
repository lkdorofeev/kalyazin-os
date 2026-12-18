/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Test controller only. Never format text or do filesystem I/O in-frame.
 * All columns with a _us suffix are elapsed time. They are intentionally
 * separate from the two whole-process CPU-time measurements. */
typedef struct {
    int sim,actors,mesh,render,hud,present,total,wait,rest;
    unsigned batch,cold,edit,sort,kept,count,faces,spans,hidden,hiz;
} TraceRow;
static TraceRow trace_rows[3600];
static void trace_flush(int frames){
    log_line("curve i sim_us actors_us select_us draw_us hud_us show_us total_us blocked_us other_us selections cold remesh sort kept active faces spans hidden hiz\n");
    for(int i=0;i<frames;i++){
        const TraceRow *r=trace_rows+i;
        log_line("curve %d %d %d %d %d %d %d %d %d %d %u %u %u %u %u %u %u %u %u %u\n",
            i,r->sim,r->actors,r->mesh,r->render,r->hud,r->present,r->total,r->wait,r->rest,
            r->batch,r->cold,r->edit,r->sort,r->kept,r->count,r->faces,r->spans,r->hidden,r->hiz);
    }
}
