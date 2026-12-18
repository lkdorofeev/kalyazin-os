#ifndef SMART_SEARCH_TEXT_H
#define SMART_SEARCH_TEXT_H
#include "ink.h"
#include <string.h>
/* The keyboard only gives us printable US keys. Save one byte per key,
 * including its input layout, so editing never divides a UTF-8 character.
 * A Russian query can still fall back to a physical spelling like "term"
 * for installed applications whose names or shortcuts are in English. */
static inline char search_key(int c){
    return (char)(c|(ink_ru?0x80:0));
}
static inline int search_text(char *out,const char *keys,int latin){
    int converted=0;
    while(*keys){
        unsigned char k=(unsigned char)*keys++;
        int n=text_input(k&127,!latin&&(k&128),out);
        converted|=n==2||*out!=(char)(k&127);
        out+=n;
    }
    *out=0;
    return converted;
}
static inline unsigned search_fold(unsigned c){
    if(c>='A'&&c<='Z')return c+32;
    if(c>=0x410&&c<=0x42f)c+=32;
    /* People commonly type е in place of ё in Russian filenames. */
    return c==0x401||c==0x451?0x435:c;
}
/* Match whole titles before prefixes, then substrings. Preserve the libc
 * fast path for ASCII. No locale tables or folded filename buffers. */
static inline int search_score(const char *title,const char *q){
    const unsigned char *s=(const unsigned char*)q;
    while(*s&&*s<128)++s;
    if(!*s){
        const char *p=strcasestr(title,q);
        return !p?0:p!=title?5:title[s-(const unsigned char*)q]?6:7;
    }
    const char *start=title;
    while(*start){
        const char *p=start,*k=q;
        while(*p&&*k){
            if(search_fold(text_next(&p))!=search_fold(text_next(&k)))break;
            if(!*k)return start!=title?5:*p?6:7;
        }
        text_next(&start);
    }
    return 0;
}
#endif
