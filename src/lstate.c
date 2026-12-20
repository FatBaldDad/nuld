// shared state (launcher.h): what no single piece of the launcher owns
#include "launcher.h"

// ---- themes (v1.3, theme.h): a palette each, and what only that theme draws behind the same layout (T). Torres
// is the default; NULD is the look of v1.2 ----
palette thm;              // the colours in use: set in main before the first frame that is not black
int theme_id = TH_TORRES; // [ui] tema (load_config)
const theme_def *T = &themes[TH_TORRES];
void theme_set(int id) // render thread; a theme with a backdrop to dither takes about a second
{
	theme_id = id, T = &themes[id], thm = T->pal;
	themes_enter(id);
}
int theme_of(const char *key)
{
	for (int i = 0; i < themes_n; i++)
		if (!strcasecmp(key, themes[i].key)) return i;
	return TH_TORRES;
}

float clampf(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
float ease(float v) { v = clampf(v); return 1 - (1 - v) * (1 - v) * (1 - v); } // ease-out cubic
float span(int t, int a, int b) { return clampf((float)(t - a) / (b - a)); }  // 0..1 between frames a, b

entry cv[MAXC];
int is_ps2(int i) { return cv[i].kind == K_PS2 || (cv[i].kind == K_DISC && cv[i].disc == D_PS2); }
int is_ps1(int i) { return cv[i].kind == K_PS1 || (cv[i].kind == K_DISC && cv[i].disc == D_PS1); }
// PS1 (CD case) and apps: square covers, LW x LW / SW x SW / 128x128 (cover.h COVER_TALL); PS2: the DVD case
int sq_e(const entry *e) { return e->kind == K_PS1 || e->kind == K_APP || (e->kind == K_DISC && e->disc == D_PS1); }
int kind_icon(int i) { return cv[i].kind == K_APP ? UI_CHIP_18 : cv[i].cd || is_ps1(i) ? UI_CD_18 : UI_DVD_18; }
const char *kind_label(int i)
{
	return cv[i].kind == K_DISC ? _("DISC") : cv[i].kind == K_APP ? "APP" : cv[i].kind == K_PS1 ? "PS1" : cv[i].cd ? "CD" : "DVD";
}

// the launcher's own device (#8, phase 19): mass0: (the USB), ata0:, pfs0:, mx4sio0:, ilink0:, mmce0: / mmce1:, as
// homeroot.c found it from argv[0] (loader thread, before config.ini); its files live there
char homedev[12] = "mass0:";
char STATE_INI[32], NEUTRINO[40], CONFIG[32], GAMES_INI[32], RA_DIR[24], NDIR[24], LOG_TXT[28];
char COVERS[24]; // <homedev>/covers, or the [portadas] carpeta source's (covers_dir, loader thread, before any cover)
const char *home_dir = "nuld"; // the settings folder; ORBIT's "orbit" when load_config could not move it
void home_paths(void)
{
	snprintf(STATE_INI, sizeof(STATE_INI), "%s/%s/estado.ini", homedev, home_dir);
	snprintf(CONFIG, sizeof(CONFIG), "%s/%s/config.ini", homedev, home_dir);
	snprintf(GAMES_INI, sizeof(GAMES_INI), "%s/%s/juegos.ini", homedev, home_dir);
	snprintf(RA_DIR, sizeof(RA_DIR), "%s/%s/ra", homedev, home_dir);
	snprintf(NDIR, sizeof(NDIR), "%s/neutrino", homedev);
	snprintf(COVERS, sizeof(COVERS), "%s/covers", homedev);
	snprintf(NEUTRINO, sizeof(NEUTRINO), "%s/neutrino.elf", NDIR);
	snprintf(LOG_TXT, sizeof(LOG_TXT), "%s/launcher.txt", homedev);
}

volatile int ncv, stage, done_n, total_n, usb, load_ms, neutrino; // written by the loader thread
volatile int neutrino_igr, neutrino_menu, neutrino_ra, neutrino_lang; // the USB's neutrino.elf is the NULD fork (knows -igrexit / -igrmenu / -ra=)

int exists(const char *path) { FILE *f = fopen(path, "rb"); if (f) fclose(f); return f != NULL; }
