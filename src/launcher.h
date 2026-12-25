#pragma once
// NULD launcher, split along launcher.c's sections (phase 20, step 4.3a). Every piece includes this first: the
// SDK and module headers launcher.c had (so each piece compiles as that one file did), the shared types and the
// state no single piece owns. Each extern says who writes it and from which thread; the pieces own the rest.
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <malloc.h>
#include <dirent.h>
#include <time.h>
#include <kernel.h>
#include <sifrpc.h>
#include <tamtypes.h>
#include <libpad.h>
#include <libmc.h>
#include <libcdvd.h>
#include <unistd.h>
#include <audsrv.h>
#include "gfx.h"
#include "ui_data.h"
#include "iop.h"
#include "iso.h"
#include "ini.h"
#include "net.h"
#include "cover.h"
#include "icon.h"
#include "exec.h"
#include "combo.h"
#include "vmc.h"
#include "sources.h"
#include "fmcb.h"
#include "update.h"
#include "splash.h"
#include "torres.h"
#include "theme.h"

#define NULD_VERSION "v1.5.2" // tools/make_release.py checks it against the release tag
#include "lang.h"
#include "achievements.h"
#include "third_party/neutrino-igr/raagent/ra_watch.h"
#include <sys/stat.h>
#define NEWLIB_PORT_AWARE // fileXio for the 64-bit ISO seek only; the rest goes through stdio
#include <fileXio_rpc.h>
#include <io_common.h>


#define BG thm.bg
#define PANEL thm.panel // panels, cards
#define ROW thm.row     // the selected row
#define EDGE thm.edge   // 1 px frames
#define DIM thm.dim     // off, unchecked
#define TEXT thm.text
#define TEXT2 thm.text2
#define LABEL thm.label
#define ACID thm.accent // the accent: NULD's acid, Torres's ice
#define STEEL thm.steel // filled chips, bar tracks
#define INV thm.inv     // text over TEXT or the accent

#define LW 256 // selected cover = <serial>.c16
#define LH 368
#define SW 184 // carousel cover = <serial>_s.c16
#define SH 264
#define D (SW + 28)            // centre-to-centre distance of small covers
#define E ((LW - SW) / 2)      // extra room around the selected one
#define CY 376                 // carousel centre line (design: Inicio board)
#define MAXC 1024 // #3: 306 games on one HDD; covers stay COVER_CACHE at a time

// one entry per runnable thing (phase 11): cv[0] is the disc drive; then PS2 ISOs (DVD/, CD/ of every source, OPL
// layout; HD Loader partitions, phase 14), PS1 VCDs (mass0:/POPS) and apps (mass0:/APPS), sorted by title.
// serial = "SLUS-20946" (dash form, as cover files and save dirs use it; "" if none); path relative to the source's
// root (src[e.src].root; the USB is mass0:), or the partition name for HD Loader; big/small = covers/<serial>.c16 /
// _s.c16 on the USB, NULL = drawn card
enum { K_PS2, K_PS1, K_APP, K_DISC };
typedef struct {
	char title[64], serial[16], path[160], boot[64]; // boot: disc only, the SYSTEM.CNF BOOT2 path / PS1 file name
	char hash[33];                                     // RetroAchievements hash: the catalog's (phase 17) or computed
	char kind, cd, disc, src;                          // cd: PS2 CD media; disc: K_DISC's content (D_*); src: src[]
	unsigned size;                                     // a server app's ELF bytes (catalog, launch downloads it)
	void *big, *small, *half;                          // half: grid
} entry;
enum { D_NONE, D_READING, D_PS2, D_PS1, D_OTHER };

// the theme in use (lstate.c): render thread; load_config (loader thread) picks theme_id before the splash starts
extern palette thm;
extern int theme_id;
extern const theme_def *T;
void theme_set(int id);
int theme_of(const char *key);
float clampf(float v);
float ease(float v);
float span(int t, int a, int b);

// the games (lstate.c): cv[1..ncv) filled by the loader thread (load_games) before stage 3; after that only their
// covers change (cover and loader threads under cover_lock, render thread evicting) and hash (achievements worker).
// cv[0] (the disc) is written by the render thread alone, from disc_stage
extern entry cv[MAXC];
int is_ps2(int i);
int is_ps1(int i);
int sq_e(const entry *e);
int kind_icon(int i);
const char *kind_label(int i);

// the launcher's own device and its files (lstate.c): set by main; load_config (loader) may fall back to "orbit"
extern char homedev[12];
extern char STATE_INI[32], NEUTRINO[40], CONFIG[32], GAMES_INI[32], RA_DIR[24], NDIR[24], LOG_TXT[28], COVERS[24];
extern const char *home_dir;
void home_paths(void);

// the loader thread's progress and findings, read by the render thread (lstate.c)
extern volatile int ncv, stage, done_n, total_n, usb, load_ms, neutrino;
extern volatile int neutrino_igr, neutrino_menu, neutrino_ra, neutrino_lang; // the USB's neutrino.elf is the NULD fork
int exists(const char *path);
int vmc_net_ask(int i); // launcher.c: a server game's card for the loader thread (icon thread asks); 0 if no worker
