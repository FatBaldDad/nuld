#pragma once
// the memory cards: boot scan (loader), virtual cards (phase 14), the saves card and 3D icons (phase 9), the IGR
// boot stub (phase 12). The icon thread is the only libmc user after the boot scan
#include "launcher.h"

#define MAXDIR 128
extern sceMcTblGetDir mcdir[2][MAXDIR]; // loader (scan_cards), read-only after
extern int mcn[2];
void scan_cards(void);
int uses_vmc(int i);
extern sceMcTblGetDir *vdir[MAXC]; // icon / loader thread before vmc_state = 2; the render thread frees it (△)
extern int vmc_n[MAXC];
extern volatile char vmc_state[MAXC];
extern volatile int vmc_busy; // a card's HTTP in flight (icon thread or worker): launch waits for it before net_down
void vmc_name(int i, char *out, int n);
void vmc_file(int i, char *out, int n);
void vmc_load(int i);
const char *newest_save(int i, int *port);
int save_info(int i, char *line1, char *line2, int n);
extern icon *gicon[MAXC];             // icon / loader thread before gicon_state = 2
extern volatile char gicon_state[MAXC];
extern volatile int icon_want;        // render thread asks
extern int icon_sema;                 // created by the loader; render thread and wizard signal it
void *mc_read(int port, const char *path, int *size);
icon *load_icon(int i);
extern volatile int stub_install, stub_new; // install: load_config; new: icon thread, cleared by the render thread
int mc_write(int port, const char *path, const void *data, int n);
int stub_write(int port);
int stub_home(void); // NULD.CNF names self_arg0 (a moved home); a bit per card that has it
extern u8 icon_stack[0x10000];
void icon_thread(void *arg);
