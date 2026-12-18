#ifndef SMART_HOME_DRIVE_H
#define SMART_HOME_DRIVE_H

#include "panel.h"
#include <string.h>

/* PID 1 publishes this after checking the Home bind mount. A recovery
 * card can remain inserted during a NAND boot, so device presence alone
 * cannot tell us where files are being saved. Cache the result at launch. */
enum HomeDrive { DRIVE_SD, DRIVE_NAND, DRIVE_TRIAL };
static inline enum HomeDrive home_drive_mode(const char *mode){
    if(!strcmp(mode,"nand"))return DRIVE_NAND;
    if(!strcmp(mode,"trial"))return DRIVE_TRIAL;
    return DRIVE_SD;
}
static inline enum HomeDrive home_drive_detect(void){
#ifdef __linux__
    char mode[24];
    if(!read_line("/run/boot-mode",mode,sizeof mode))return home_drive_mode(mode);
#endif
    return DRIVE_SD;
}
static inline const char *home_drive_name(enum HomeDrive drive){
    return drive==DRIVE_SD?"SD card":"Internal flash";
}
static inline const char *restart_message(enum HomeDrive drive){
    if(drive==DRIVE_TRIAL)return "Restarting ends the internal flash trial.";
    if(drive==DRIVE_NAND)return "Save your work before restarting Smartbook.";
    return "Smartbook will start again from the SD card.";
}
#endif
