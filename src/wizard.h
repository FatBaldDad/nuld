#pragma once
// setup wizard (#15): the render thread drives it, the icon thread reads and writes the cards and config.ini
#include "launcher.h"
#include "settings.h"

extern int wiz;   // render thread: the selected row of the panel's tab, -1 closed
extern ini w_cfg; // the panel's copy of cfg (render thread; the icon thread saves it)
extern volatile int w_job, w_done;
extern char w_sum[UPD_MAXF + 2][100];
extern int w_nsum;
extern int w_restart, w_quiet;
void wiz_open(void);
void wiz_open_old(void); // on the SYSTEM tab's old-copy row (a moved home, at boot)
void wiz_job(void);
void wiz_input(unsigned pressed, unsigned rep); // rep: the held direction repeating this frame (no edge sound)
void wiz_panel(void);
int wrap(const char *t, int w, char lines[][128], int max); // word wrap in the mono font; the number of lines
extern volatile int cfg_write_req; // set it (then SignalSema(icon_sema)): the icon thread writes config.ini from cfg
// the web config (web_srv.c), render thread: its tab is open; a change from the phone (into cfg at once)
int wiz_web(void);
int wiz_web_set(const setting *s, const char *v);
