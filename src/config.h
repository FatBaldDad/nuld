#pragma once
// config.ini and juegos.ini (phase 7): read by the loader thread (load_config) before stage 1; per-game
// options read by the render thread and changed by its △ panel; the setup wizard rewrites config.ini (icon thread)
#include "launcher.h"

enum { MC_DEFAULT, MC_GAME, MC_SHARED, MC_REAL, MC_N };
#define vid_label(i) _(vid_labels[i])
#define gc_names(i) _(gc_name_l[i])
enum { OPT_FAV, OPT_VIDEO, OPT_COMPAT, OPT_MC, OPT_GC, OPT_ROWS = OPT_GC + 5 }; // a PS1 game or an app: OPT_FAV only
// config.ini's template: config_text() in settings.h
extern ini cfg, games;
extern volatile int cfg_volume;
extern const char *src_why; // the first source that did not come up: load_config, loader, catalog_load (loader)
extern volatile int ra_on;
extern const char *const lang_key[LANG_N];
int lang_of(const char *s);
extern int w_first;
extern int crt; // load_config; the render thread toggles it (L2+R2)
extern volatile unsigned igr_exit, igr_off, igr_menu;
void load_config(void);
extern const char *const vid_labels[4];
extern const char gc_modes[];
extern const char *const gc_name_l[5];
extern const char *const mc_labels[MC_N];
#define mc_label(i) _(mc_labels[i])
extern const char *const compat_labels[4]; // Off, Type 1-3: Neutrino's -gsm=v:c field flipping
extern const char *const opt_help[OPT_ROWS]; // each △ row's help (N_()): the panel's foot and the web config
extern const char compat_na[]; // the compat row's value when it does not apply (N_())
int game_video(int i);
int game_mc(int i);
int game_compat(int i);
int compat_applies(int i); // the game's video is 480p or 1080i: launch.c only then adds c to -gsm
int game_gc(int i, int k);
const char *game_key(int i); // its juegos.ini section: the serial, else the title (PS1 without one, apps)
int game_fav(int i);
int opt_rows(int i);
void opt_change(int i, int row, int dir);
void opt_value(int i, int row, char *out, int n);
int game_vid(int i);  // the game's own choice, 0 = the default: video 0-3, mc 0-3 (vid_labels, MC_*)
int game_mcv(int i);
int game_set(int i, const char *k, const char *v); // the web config: fav 0|1, video / mc / compat 0-3, gc "0237"; 1 if set
int games_save(void); // juegos.ini to the USB; 0 if it failed (or no USB)
