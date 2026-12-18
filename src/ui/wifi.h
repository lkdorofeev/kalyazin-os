#ifndef SMART_WIFI_H
#define SMART_WIFI_H
#include <sys/types.h>
typedef struct {char name[33];int db,locked,unsupported,saved;} Network; /* supplicant ID + 1 */
typedef struct {int n,ok,connected;Network a[32];} Scan; /* connected is one-based, zero if unknown */
typedef struct {int fd;pid_t pid;int join;Scan data;int filled;} Job;
int wifi_start(Job *job,const char *interface,const Network *network,const char *password);
int wifi_poll(Job *job);
void wipe(void *s,size_t len);
int wifi_check(void);
const Scan *settings_nearby(int start);
const char *settings_scan_status(void);
void settings_choose(int row);
#endif
