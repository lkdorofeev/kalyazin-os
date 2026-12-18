/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Nonblocking ALSA output. Ogg and sample rate conversion stay on the host.
 * Effects are PCM and nearby jukeboxes use a fixed-size IMA reader. */
#include "hud.h"
#include <sound/asound.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>

typedef struct {char tag[4];uint32_t offset[FX_COUNT+1];int16_t data[];} Bank;
static Bank *bank;
static size_t bytes;
static int pcm=-1,enabled,desktop_mute;
static unsigned at,end;
static int16_t samples[3072*4];
static int32_t bus[3072];
static unsigned capacity;
static int previous,pending,start,quiet;
static unsigned delivered,recoveries;
typedef struct {const int16_t *data;uint32_t phase,step,end;} Voice;
static const int16_t *tones;
static Voice channel[TONES];
static unsigned active;
static int load_keys(void){
    if(tones)return 0;
    int fd=asset_open("instrument.pcm");if(fd<0)return -1;
    struct stat st;
    if(fstat(fd,&st)||st.st_size!=note_offsets[44]*2){close(fd);return -1;}
    void *ptr=mmap(NULL,st.st_size,PROT_READ,MAP_PRIVATE,fd,0);close(fd);
    if(ptr==MAP_FAILED)return -1;
    madvise(ptr,st.st_size,MADV_RANDOM);tones=ptr;return 0;
}
static void play_key(unsigned n,unsigned id,unsigned pitch){
    if(load_keys()||n>=TONES||id>=21||pitch>=25)return;
    unsigned file=id?23+id:pitch<24?pitch:23;
    unsigned step=id?(id<16?note_rate[pitch]:ONE):pitch==24?note_rate[13]:ONE;
    unsigned length=note_offsets[file+1]-note_offsets[file];
    channel[n]=(Voice){tones+note_offsets[file],0,step,(length-1)<<16};
    active|=1u<<n;
}
static int music_bus(int n){
    int len=0;
    for(unsigned mask=active;mask;mask&=mask-1){
        unsigned key=__builtin_ctz(mask);
        Voice *v=&channel[key];int i=0;
        uint32_t phase=v->phase;
        for(;i<n&&phase<v->end;i++,phase+=v->step){
            const int16_t *p=v->data+(phase>>16);
            bus[i]+=p[0]+(((p[1]-p[0])*(int)((phase&65535)>>1))>>15);
        }
        v->phase=phase;if(phase>=v->end)active&=~(1u<<key);
        if(i>len)len=i;
    }
    return len;
}
#include "disc_player.h"
static void mask(struct snd_pcm_hw_params *p,int ix,int n){
    struct snd_mask *m=&p->masks[ix-SNDRV_PCM_HW_PARAM_FIRST_MASK];
    memset(m,0,sizeof *m);m->bits[n/32]=1u<<(n&31);
}
static void exact(struct snd_pcm_hw_params *p,int ix,unsigned n){
    struct snd_interval *i=&p->intervals[ix-SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];
    i->min=i->max=n;i->integer=1;
}
static int config(int fd,int period,int periods){
    struct snd_pcm_hw_params p={0};
    memset(p.masks,255,sizeof p.masks);
    for(unsigned i=0;i<sizeof p.intervals/sizeof p.intervals[0];i++)p.intervals[i].max=~0u;
    p.rmask=~0u;
    mask(&p,SNDRV_PCM_HW_PARAM_ACCESS,SNDRV_PCM_ACCESS_RW_INTERLEAVED);
    mask(&p,SNDRV_PCM_HW_PARAM_FORMAT,SNDRV_PCM_FORMAT_S16_LE);
    mask(&p,SNDRV_PCM_HW_PARAM_SUBFORMAT,SNDRV_PCM_SUBFORMAT_STD);
    exact(&p,SNDRV_PCM_HW_PARAM_CHANNELS,2);
    exact(&p,SNDRV_PCM_HW_PARAM_RATE,48000);
    exact(&p,SNDRV_PCM_HW_PARAM_PERIOD_SIZE,period);
    exact(&p,SNDRV_PCM_HW_PARAM_PERIODS,periods);
    if(ioctl(fd,SNDRV_PCM_IOCTL_HW_PARAMS,&p))return -1;
    unsigned ring=periods*period;
    struct snd_pcm_sw_params sw={.period_step=1,.avail_min=period,.xfer_align=1,
        .start_threshold=1,.stop_threshold=ring,.boundary=ring};
    while(sw.boundary<=((snd_pcm_uframes_t)LONG_MAX-ring)/2)sw.boundary*=2;
    if(ioctl(fd,SNDRV_PCM_IOCTL_SW_PARAMS,&sw))return -1;
    if(ioctl(fd,SNDRV_PCM_IOCTL_PREPARE))return -1;
    capacity=ring;return 0;
}
static int open_pcm(void){
    const int sizes[][2]={{1024,8},{1024,4},{512,8},{2048,4},{512,4}};
    for(unsigned i=0;i<sizeof sizes/sizeof sizes[0];i++){
        int fd=open("/dev/snd/pcmC0D0p",O_WRONLY|O_NONBLOCK|O_CLOEXEC);
        if(fd<0)return -1;
        if(!config(fd,sizes[i][0],sizes[i][1]))return fd;
        close(fd);
    }
    return -1;
}
static int load(void){
    int fd=asset_open("sound.pcm");
    if(fd<0)return -1;
    struct stat st;
    if(fstat(fd,&st)||st.st_size<=(off_t)sizeof(Bank)||st.st_size>400000){close(fd);return -1;}
    bytes=st.st_size;
    Bank *b=mmap(NULL,bytes,PROT_READ,MAP_PRIVATE,fd,0);close(fd);
    if(b==MAP_FAILED)return -1;
    if(memcmp(b->tag,"SND1",4)||b->offset[0])goto bad;
    for(unsigned i=1;i<=FX_COUNT;i++)
        if(b->offset[i]<=b->offset[i-1]||b->offset[i]>(bytes-sizeof(Bank))/2)goto bad;
    bank=b;return 0;
bad:munmap(b,bytes);return -1;
}
void audio_start(void){
    if(pcm>=0||!enabled||(!bank&&load()))return;
    pcm=open_pcm();
}
void audio_stop(void){
    if(pcm>=0){ioctl(pcm,SNDRV_PCM_IOCTL_DROP);close(pcm);pcm=-1;}
    if(bank){munmap(bank,bytes);bank=NULL;}
    if(tones){munmap((void*)tones,note_offsets[44]*2);tones=NULL;}
    active=0;
    at=end=0;enabled=0;previous=pending=start=0;disc_close();
}
/* Read only at game startup or after a deliberate settings change.
 * Do not reserve PCM or mix silent samples on a muted desktop. The saved
 * game preference is independent, and subtitle events are upstream.
 * The explicit silent device diagnostic has its own output policy. */
int sound_muted(void){return desktop_mute;}
void sound_enabled(int on){
    desktop_mute=on&&!quiet&&(audio_pcm(PCM_FADER,-1)==0||audio_pcm(PCM_ENABLE,-1)==0);
    if(!on||desktop_mute)audio_stop();
    else{enabled=1;audio_start();}
}
void audio_follow(Game *g){
    if(pcm<0||!bank)return;
    if(g->world_ready&&g->menu==PLAY&&g->note_count)for(int i=0;i<TONES;i++){
        Tone *t=g->tones+i;
        if(!t->trigger)continue;
        t->trigger=0;
        if(t->region==g->region&&g->ticks-t->born<6)play_key(i,t->instrument,t->pitch);
    }
    if(!g->world_ready)active=0;
    if(!g->world_ready||!g->turntable||(unsigned)(g->turntable-1)>=MAX_STORES||g->menu!=PLAY)goto stop;
    Store *s=g->world->stores+g->turntable-1;
    if((unsigned)(s->pos-1)>=(unsigned)g->world->count||g->world->blocks[s->pos-1]!=JUKEBOX||!s->progress)goto stop;
    const Song *r=song(s->cells[0].kind);
    if(!r)goto stop;
    if(disc.song!=r||s->pos!=disc.source||disc.region!=g->region){
        if(disc_open(r,s->heat*1200u))last_message(g,"Cannot read this music disc");
        disc.source=s->pos;disc.region=g->region;previous=0;
    }
    disc.volume=g->volume;
    return;
stop:
    if(disc.song)disc_close();
}
static int flush_samples(void){
    if(!pending)return 1;
    ssize_t n=write(pcm,(unsigned char*)samples+start,pending);
    if(n<0&&errno==EPIPE&&!ioctl(pcm,SNDRV_PCM_IOCTL_PREPARE)){
        recoveries++;n=write(pcm,(unsigned char*)samples+start,pending);
    }
    if(n>0){start+=n;pending-=n;delivered+=n/4;}
    else if(n<0&&errno!=EAGAIN&&errno!=EINTR){audio_stop();return 0;}
    return !pending;
}
void audio_pump(void){
    if(pcm<0||!bank||!flush_samples())return;
    int playing=disc.fd>=0&&disc.position<disc.song->frames;
    if(!playing&&!active&&at>=end)return;
    /* Fill up to 170 ms for a disc, 85 ms for isolated effects. A short write retains the tail
     * until the kernel has room, even when the next frame has a new effect. */
    snd_pcm_sframes_t queued=0;
    if(ioctl(pcm,SNDRV_PCM_IOCTL_DELAY,&queued)||queued<0)queued=0;
    int target=playing?8192:4096;
    if(target>(int)capacity)target=capacity;
    if(queued>=target)return;
    int n=(target-(int)queued)>>1;
    if(n<128)return;
    if(n>3072)n=3072;
    int count=playing?read_samples(samples,n,4):0;
    if(count<0){disc_close();count=0;}
    int fx=limit((int)(end-at),0,n);
    int chord=0;
    if(active){memset(bus,0,n*sizeof bus[0]);chord=music_bus(n);}
    n=fx>count?fx:count;if(chord>n)n=chord;
    for(int i=0;i<n;i++){
        int val=i<count?(samples[i*4]*disc.volume)>>8:0;
        if(i<fx)val+=bank->data[at++];
        if(i<chord)val+=bus[i];
        int mix=limit(val,-32768,32767);
        samples[i*4]=samples[i*4+1]=(previous+mix)>>1;
        samples[i*4+2]=samples[i*4+3]=mix;
        previous=mix;
    }
    if(quiet)memset(samples,0,n*8);
    pending=n*8;start=0;flush_samples();
}
void play_sfx(int which){
    if(!bank||pcm<0||(unsigned)which>=FX_COUNT)return;
    if(which==FX_STEP&&at<end)return;
    at=bank->offset[which];end=bank->offset[which+1];audio_pump();
}
void silent_session(int on){
    if(!on){audio_stop();quiet=0;return;}
    quiet=1;delivered=recoveries=0;sound_enabled(1);
}
int mixer_ok(void){
    printf("music_device=%d played=%u ac97_frames=%u gaps=%u voices=%u ring=%u\n",
        pcm>=0,disc.position,delivered,recoveries,active,capacity);
    return pcm>=0&&disc.position&&delivered&&tones!=NULL&&!recoveries;
}
int audio_check(void){
    if(load()){fprintf(stderr,"Invalid PCM bank\n");return 1;}
    printf("S16LE sound bank %lu bytes, %d effects\n",(unsigned long)bytes,FX_COUNT);
    pcm=open_pcm();
    if(pcm<0){perror("PCM");audio_stop();return 1;}
    memset(samples,0,sizeof samples);
    ssize_t n=write(pcm,samples,1024*4);
    if(n<0)perror("write");
    else printf("AC97 prepared, 48 kHz stereo, silent frames=%ld\n",(long)(n/4));
    usleep(30000);
    if(n!=4096||disc_open(records+6,0)){audio_stop();return 1;}
    /* Exercise the actual 48 kHz AC97 device without audible playback. */
    quiet=1;disc.volume=256;delivered=recoveries=0;
    for(int i=0;i<110;i++){
        if(i%13==4)play_sfx(FX_WOOD);
        if(!(i%5))play_key((i/5)%TONES,(i/5)%21,i%25);
        audio_pump();
        if(i==5)recoveries=0;
        usleep(i%3?16700:39500);
    }
    printf("Silent mixer, AC97 stereo frames=%u xrun=%u stream=%u\n",delivered,recoveries,disc.position);
    int ok=delivered>=100000&&disc.position>=50000&&!recoveries&&pcm>=0;
    quiet=0;audio_stop();return !ok;
}
