/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Each 4 KiB page carries the IMA predictor and index at the page boundary.
 * A seek to a different part of the world never decodes preceding pages.
 * Only the AC97 mixer owns this reader. */
enum { MUSIC_PAGE=4096, IMA_SAMPLES=2*(MUSIC_PAGE-4) };
typedef struct {
    int16_t initial;
    uint8_t step,track,data[MUSIC_PAGE-4];
} MusicPage;
_Static_assert(sizeof(MusicPage)==MUSIC_PAGE,"one SD page");
typedef struct {
    MusicPage page;
    const Song *song;
    int fd,index,predictor,source,region,volume;
    unsigned position,offset;
} DiscReader;
static DiscReader disc={.fd=-1};
static const uint16_t steps[]={
    7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,
    50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,
    230,253,279,307,337,371,408,449,494,544,598,658,724,796,
    876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,
    2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,
    8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,
    22385,24623,27086,29794,32767
};
static void disc_close(void){
    if(disc.fd>=0)close(disc.fd);
    disc.fd=-1;disc.song=NULL;disc.position=disc.offset=0;
}
static int next_page(void){
    size_t n=0;
    while(n<sizeof disc.page){
        ssize_t len=read(disc.fd,(unsigned char*)&disc.page+n,sizeof disc.page-n);
        if(len<0&&errno==EINTR)continue;
        if(len<=0)return -1;
        n+=len;
    }
    if(disc.page.step>88||disc.page.track!=disc.song->track)return -1;
    disc.predictor=disc.page.initial;disc.index=disc.page.step;disc.offset=0;return 0;
}
static inline int delta4(int code,int *value,int *index){
    static const signed char shift[]={-1,-1,-1,-1,2,4,6,8};
    int step=steps[*index];
    int a=step>>3;
    if(code&4)a+=step;
    if(code&2)a+=step>>1;
    if(code&1)a+=step>>2;
    int next=*value+((code&8)?-a:a);
    *value=limit(next,-32768,32767);
    *index=limit(*index+shift[code&7],0,88);return *value;
}
/* Decode to an interleaved stereo bus (4 shorts per pair of 48 kHz
 * frames) or to a packed mono array for the reference checksum. */
static int read_samples(int16_t *out,int n,int stride){
    int m=0,pred=disc.predictor,index=disc.index;
    while(m<n&&disc.position<disc.song->frames){
        if(disc.offset==IMA_SAMPLES){
            if(next_page())return -1;
            pred=disc.predictor;index=disc.index;
        }
        unsigned left=disc.song->frames-disc.position;
        if(left>IMA_SAMPLES-disc.offset)left=IMA_SAMPLES-disc.offset;
        if(left>(unsigned)(n-m))left=n-m;
        unsigned stop=disc.offset+left;
        for(unsigned j=disc.offset;j<stop;j++){
            int both=disc.page.data[j>>1],code=(j&1)?(both&15):(both>>4);
            *out=delta4(code,&pred,&index);out+=stride;
        }
        disc.offset=stop;disc.position+=left;m+=left;
    }
    disc.index=index;disc.predictor=pred;return m;
}
static int disc_open(const Song *r,unsigned first){
    disc_close();
    char file[]="track-1.ima";
    file[6]='0'+r->track;
    disc.song=r;
    int fd=asset_open(file);if(fd<0)return -1;
    unsigned blocks=(r->frames+IMA_SAMPLES-1)/IMA_SAMPLES;
    unsigned page=first/IMA_SAMPLES;
    struct stat st;
    if(first>=r->frames||fstat(fd,&st)||!S_ISREG(st.st_mode)||
       st.st_size!=blocks*MUSIC_PAGE||lseek(fd,page*MUSIC_PAGE,SEEK_SET)<0){
        close(fd);return -1;
    }
    disc.fd=fd;disc.position=page*IMA_SAMPLES;
    if(next_page())goto failed;
    for(unsigned i=0;i<first-disc.position;i++){
        unsigned b=disc.page.data[i>>1];
        delta4((i&1)?(b&15):(b>>4),&disc.predictor,&disc.index);
    }
    disc.offset=first-disc.position;disc.position=first;return 0;
failed:
    close(disc.fd);disc.fd=-1;return -1;
}
int music_check(void){
    if(load_keys()||crc32_data(tones,note_offsets[44]*2)!=note_crc)return 1;
    unsigned heard=0;
    for(unsigned patch=0;patch<21;patch++)for(unsigned pitch=0;pitch<25;pitch++){
        play_key(0,patch,pitch);
        int audible=0;
        while(active){
            memset(bus,0,sizeof bus);
            int n=music_bus(2048);
            for(int j=0;j<n;j++)audible|=bus[j];
        }
        if(!audible)return 1;
        heard++;
    }
    printf("PASS %u instrument and pitch combinations, bank_crc=%08x\n",heard,note_crc);
    uint64_t count=0;
    for(int i=0;i<SONGS;i++){
        const Song *r=records+i;
        if(disc_open(r,0))return 1;
        uint32_t crc=0,seek=0;unsigned halfway=0;
        for(unsigned j=0;disc.position<r->frames;j++){
            unsigned first=disc.position;
            int n=read_samples(samples,3071,1);
            if(n<=0)return 1;
            crc=crc32_add(crc,samples,n*2);
            if(j==11){seek=crc32_data(samples,n*2);halfway=first;}
        }
        count+=disc.position;
        printf("disc=%u signal=%u frames=%u crc=%08x reference=%08x %s\n",
            r->track,r->signal,disc.position,crc,r->crc,r->title);
        fflush(stdout);
        if(crc!=r->crc||disc_open(r,halfway)||read_samples(samples,3071,1)!=3071||
           crc32_data(samples,3071*2)!=seek)return 1;
        disc_close();
    }
    printf("PASS 8 tracks, %llu samples, 8 random access checks, %u-byte stream state\n",
        (unsigned long long)count,(unsigned)sizeof(DiscReader));
    return 0;
}
