#ifndef KALYAZIN_PAPER_VIEW_H
#define KALYAZIN_PAPER_VIEW_H
#include <stdint.h>
enum {
    BOOK_MAGIC=0x4b505632, BOOK_FILE_LIMIT=16*1024*1024, BOOK_MARKS=96,
    BOOK_MAX_WIDTH=1152, BOOK_MAX_HEIGHT=1552, BOOK_MAX_PIXELS=1152*1088,
    BOOK_PAGE_LIMIT=12000, BOOK_SIDE_LIMIT=32760,
    BOOK_OK=0, BOOK_PARSE, BOOK_PASSWORD, BOOK_LIMIT, BOOK_INVALID
};
/* One outstanding request. Page numbers start at 1. Center is page-relative
 * in 16.16 so zoom doesn't snap back to the top of a document. */
typedef struct { uint32_t magic,page,width,height,cx,cy; char find[256]; } BookRequest;
typedef struct { uint16_t left,top,right,bottom; } BookMark;
typedef struct {
    uint32_t magic,error,count,page,width,height,x,y,w,h;
    uint32_t matches;
    BookMark mark[BOOK_MARKS];
} BookTile;
static inline int valid_book_tile(const BookTile *p,unsigned page){
    return p->magic==BOOK_MAGIC&&!p->error&&p->count>0&&p->count<=BOOK_PAGE_LIMIT&&
        page&&page<=p->count&&p->page==page&&p->width<=BOOK_SIDE_LIMIT&&p->height<=BOOK_SIDE_LIMIT&&
        p->w&&p->h&&p->w<=BOOK_MAX_WIDTH&&p->h<=BOOK_MAX_HEIGHT&&p->w*p->h<=BOOK_MAX_PIXELS&&
        p->x<=p->width&&p->y<=p->height&&p->w<=p->width-p->x&&p->h<=p->height-p->y;
}
#endif
