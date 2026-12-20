#include "config.h"
#include "views.h"
#include "games.h"
#include "saves.h"
#include "settings.h"

// ---- config (phase 7): mass0:/nuld/config.ini, created from this template when missing; per-game options in
// juegos.ini, one section per dash serial with only the keys that differ from the defaults ----
ini cfg, games;
volatile int cfg_volume = 100;
const char *src_why; // the first source that did not come up (toast after the splash)
volatile int ra_on;  // [logros] activos (phase 16); the setup panel's save (icon thread) rewrites it
int lang;                   // [ui] idioma: LANG_ES / EN / PT (phase 18, lang.h)
const char *const lang_key[LANG_N] = {"es", "en", "pt"};
int lang_of(const char *s) { return !strcasecmp(s, "en") ? LANG_EN : !strcasecmp(s, "pt") ? LANG_PT : LANG_ES; }
int w_first;         // no config.ini at boot: the setup wizard opens by itself (#15)
int crt;             // [video] pantalla = 480i: menu in 480i / 576i, games native by default
volatile unsigned igr_exit, igr_off, igr_menu; // libpad masks from config.ini [igr]; 0 = off; also the panel's save

void load_config(void) // loader thread, before the splash sound
{
	char dir[24], old[24];
	snprintf(dir, sizeof(dir), "%s/nuld", homedev), snprintf(old, sizeof(old), "%s/orbit", homedev);
	DIR *d = opendir(dir), *o = d ? NULL : opendir(old);
	if (d) closedir(d);
	if (o) { // v1.2: ORBIT's folder becomes NULD's; if the driver cannot move it, it is used where it is
		closedir(o);
		if (rename(old, dir)) home_dir = "orbit", home_paths();
	} else if (!d) mkdir(dir, 0777);
	if (!ini_load(&cfg, CONFIG)) { // Spanish, the default, until the user picks another idioma
		w_first = 1;               // the setup wizard opens on the home screen (#15)
		FILE *f = fopen(CONFIG, "wb");
		static char tpl[8192]; // settings.c makes it
		config_text(LANG_ES, tpl, sizeof(tpl));
		if (f) fputs(tpl, f), fclose(f);
		ini_parse(&cfg, tpl);
	}
	lang = lang_of(set_get(&cfg, "ui", "idioma")); // phase 18: first, the rest may show text
	char tdir[40];
	snprintf(tdir, sizeof(tdir), "%s/%s/themes", homedev, home_dir);
	themes_load(tdir); // the community's (docs/themes.md)
	theme_id = theme_of(set_get(&cfg, "ui", "tema"));
#ifdef THEME_FORCE
	theme_id = THEME_FORCE;
#endif
	// phase 18: the comments follow idioma. A file NULD (or ORBIT, until v1.1) wrote (its first line names the
	// language) in the other language is written again from that language's template with every value kept
	// (ini_render); a file the user wrote from scratch is left alone
	char first[48] = "";
	FILE *cf = fopen(CONFIG, "rb");
	if (cf) fgets(first, sizeof(first), cf), fclose(cf);
	const char *body = first + (!strncmp(first, "; NULD - ", 9) ? 9 : !strncmp(first, "; ORBIT - ", 10) ? 10 : 0);
	int file = body == first ? -1 : !strncmp(body, "configuration", 13) ? LANG_EN : !strncmp(body, "configuraci", 11) ? LANG_ES :
	           !strncmp(body, "configuração", 13) ? LANG_PT : -1;
	if (file >= 0 && file != lang) {
		static char out[16384];
		static char tpl[8192];
		int n = config_text(lang, tpl, sizeof(tpl)) > 0 ? ini_render(tpl, &cfg, out, sizeof(out)) : -1;
		if (n > 0 && (cf = fopen(CONFIG, "wb"))) {
			int ok = fwrite(out, 1, n, cf) == (size_t)n;
			ok &= fclose(cf) == 0;
			printf("config.ini rewritten in %s: %s\n", lang_key[lang], ok ? "ok" : "FAILED");
		}
	}
	int v = atoi(set_get(&cfg, "sonido", "volumen"));
	cfg_volume = v < 0 ? 0 : v > 100 ? 100 : v;
	igr_menu = combo_mask(set_get(&cfg, "igr", "menu")); // phase 13; OPL's exit combo
	igr_exit = combo_mask(set_get(&cfg, "igr", "reiniciar"));                     // phase 12
	igr_off = combo_mask(set_get(&cfg, "igr", "apagar"));
	stub_install = igr_exit || igr_menu; // the reboot ends in FMCB, which autoboots the stub
	ra_on = !strcasecmp(set_get(&cfg, "logros", "activos"), "si"); // phase 16
	crt = !strcasecmp(set_get(&cfg, "video", "pantalla"), "480i");
	src_want = src_mask(set_get(&cfg, "juegos", "origen")); // phase 14
	if (!src_want) src_want = 1u << SRC_USB, src_why = _("Unknown game source in config.ini: using USB");
	ini_load(&games, GAMES_INI);
	static ini state;
	ini_load(&state, STATE_INI);
	for (int v = 0; v < V_N; v++)
		if (!strcasecmp(ini_get(&state, "ui", "vista", ""), view_key[v])) view = v;
}

// video: 0 = default (config), 1 nativo, 2 480p (-gsm=fp2), 3 1080i (-gsm=1080ix2); Neutrino README for -gsm / -gc
static const char *vid_key[4] = {NULL, "nativo", "480p", "1080i"};
const char *const vid_labels[4] = {N_("Default"), N_("Native"), "480p", "1080i"};
const char gc_modes[] = "02357";
const char *const gc_name_l[5] = {N_("Fast reads (0)"), N_("Synchronous reads (2)"), N_("No syscall hooks (3)"),
                                  N_("Emulate DVD-DL (5)"), N_("Fix buffer overrun (7)")};
static const char *mc_key[MC_N] = {NULL, "juego", "compartida", "fisica"};
const char *const mc_labels[MC_N] = {N_("Default"), N_("Per-game virtual"), N_("Shared virtual"), N_("Physical (slot 1)")};
const char *const compat_labels[4] = {N_("Off"), N_("Type 1"), N_("Type 2"), N_("Type 3")};
const char compat_na[] = N_("Only with 480p/1080i");
// What each row does, in the player's terms. Sources: Neutrino's README, ee_core/src/gsm_api.c (field flipping:
// 1 = FIELD flips at each VSYNC with a forced ACK, as GSM/OPL; 2 = flips on the VSYNC edge; 3 = the GS's own
// FIELD), cdvdman_emu (FAST_READ: no drive timing; SYNC_READ: sceCdRead waits; DVD_DL: dual-layer info),
// ee_core main.c (UNHOOK: no GSM, so no 480p/1080i nor menu), config/compat.toml (MODE7 = patch_membo.irx, and
// the games each mode is listed for there: Neutrino already applies those by itself).
const char *const opt_help[OPT_ROWS] = {
	N_("Favourites carry the FAV tag and show in the list's FAV filter."),
	N_("Default: the one in NULD setup. Native: the game's own mode, as on a CRT. 480p and 1080i: forced, sharper on a "
	   "modern TV. Black screen or a broken picture? Try another."),
	N_("Only with 480p or 1080i. If the picture shakes, flickers or shows only half the lines, try Type 1 (the one "
	   "OPL uses), then 2 and 3."),
	N_("Per-game virtual: a card file of its own, made on first play. Shared virtual: one card file for all games. "
	   "Physical: the card in slot 1."),
	N_("Reads without the real drive's timing. Some games only run well this way from USB (Ratatouille, Spyro); "
	   "others break. Leave it off unless the game needs it."),
	N_("Each disc read finishes before the game goes on. Try it if the game freezes while loading."),
	N_("Takes Neutrino's hooks out while the game runs, for games that freeze with them (the Jak games). It also "
	   "turns off 480p/1080i and the in-game menu."),
	N_("Tells the game its disc is dual-layer. Only for the few games that need it (Rock Band 2)."),
	N_("Adds a safety margin to each IOP memory block, for games that write past their buffers and crash or freeze "
	   "(Treasure Planet)."),
};

static int vid_index(const char *s)
{
	for (int v = 1; v < 4; v++)
		if (!strcasecmp(s, vid_key[v])) return v;
	return 0;
}
int game_vid(int i) { return vid_index(ini_get(&games, cv[i].serial, "video", "")); }
int game_video(int i) // effective mode, 1..3
{
	int v = game_vid(i);
	if (!v) v = crt ? 1 : vid_index(set_get(&cfg, "video", "modo")); // a CRT shows neither 480p nor 1080i
	return v ? v : 2;
}
static int mc_index(const char *s)
{
	for (int m = 1; m < MC_N; m++)
		if (!strcasecmp(s, mc_key[m])) return m;
	return 0;
}
int game_mcv(int i) { return mc_index(ini_get(&games, cv[i].serial, "mc", "")); }
int game_mc(int i) // effective memory card mode (phase 14); HD Loader games only have the real one
{
	if (cv[i].kind == K_PS2 && src[(int)cv[i].src].type == SRC_HDL) return MC_REAL;
	int m = game_mcv(i);
	if (!m) m = mc_index(set_get(&cfg, "memorycard", "modo"));
	return m ? m : MC_GAME;
}
const char *game_key(int i) { return *cv[i].serial ? cv[i].serial : cv[i].title; } // ini_set cuts it to INI_SEC
int game_fav(int i) { return cv[i].kind != K_DISC && !strcasecmp(ini_get(&games, game_key(i), "favorito", ""), "si"); }
int opt_rows(int i) { return cv[i].kind == K_PS2 ? OPT_ROWS : 1; }
int game_compat(int i) { return atoi(ini_get(&games, cv[i].serial, "compat", "0")) & 3; }
int compat_applies(int i) { return game_video(i) > 1; }
int game_gc(int i, int k) { return strchr(ini_get(&games, cv[i].serial, "gc", ""), gc_modes[k]) != NULL; }

void opt_change(int i, int row, int dir)
{
	const char *s = cv[i].serial;
	char v[8];
	if (row == OPT_FAV) ini_set(&games, game_key(i), "favorito", game_fav(i) ? NULL : "si");
	else if (row == OPT_VIDEO) ini_set(&games, s, "video", vid_key[(game_vid(i) + dir + 4) % 4]); // NULL = default
	else if (row == OPT_MC) {
		if (src[(int)cv[i].src].type != SRC_HDL) ini_set(&games, s, "mc", mc_key[(game_mcv(i) + dir + MC_N) % MC_N]);
	}
	else if (row == OPT_COMPAT) {
		if (!compat_applies(i)) return; // kept for when the video is 480p / 1080i again
		int c = (game_compat(i) + dir + 4) % 4;
		snprintf(v, sizeof(v), "%d", c);
		ini_set(&games, s, "compat", c ? v : NULL);
	} else {
		int n = 0;
		for (int k = 0; k < 5; k++)
			if (game_gc(i, k) != (k == row - OPT_GC)) v[n++] = gc_modes[k];
		v[n] = 0;
		ini_set(&games, s, "gc", n ? v : NULL);
	}
}

int game_set(int i, const char *k, const char *v)
{
	if (i <= 0 || i >= ncv || cv[i].kind == K_DISC) return 0;
	int x = atoi(v);
	const char *s = cv[i].serial;
	char b[8];
	if (!strcmp(k, "fav")) return ini_set(&games, game_key(i), "favorito", x ? "si" : NULL), 1;
	if (cv[i].kind != K_PS2 || x < 0 || x > 3) return 0;
	if (!strcmp(k, "video")) ini_set(&games, s, "video", vid_key[x]);
	else if (!strcmp(k, "mc") && src[(int)cv[i].src].type != SRC_HDL) ini_set(&games, s, "mc", mc_key[x]);
	else if (!strcmp(k, "compat")) snprintf(b, sizeof(b), "%d", x), ini_set(&games, s, "compat", x ? b : NULL);
	else if (!strcmp(k, "gc")) { // the modes in gc_modes' order, whatever order they came in
		int n = 0;
		for (const char *p = v; *p; p++)
			if (!strchr(gc_modes, *p)) return 0;
		for (int m = 0; m < 5; m++)
			if (strchr(v, gc_modes[m])) b[n++] = gc_modes[m];
		b[n] = 0;
		ini_set(&games, s, "gc", n ? b : NULL);
	} else return 0;
	return 1;
}

int games_save(void)
{
	return usb && ini_save(&games, GAMES_INI, _("; NULD - per-game options (triangle menu)\n"
	                       "; video = nativo | 480p | 1080i, compat = 1-3, gc = Neutrino modes (0 2 3 5 7),\n"
	                       "; mc = juego | compartida | fisica, favorito = si (PS1 games and apps too, by title)\n"));
}

void opt_value(int i, int row, char *out, int n)
{
	if (row == OPT_FAV) snprintf(out, n, "%s", game_fav(i) ? _("Yes") : _("No"));
	else if (row == OPT_VIDEO) {
		int v = game_vid(i);
		if (v) snprintf(out, n, "%s", vid_label(v));
		else snprintf(out, n, _("Default (%s)"), vid_label(game_video(i)));
	} else if (row == OPT_MC) {
		int m = game_mcv(i);
		if (src[(int)cv[i].src].type == SRC_HDL) snprintf(out, n, _("Physical (HD Loader)"));
		else if (m) snprintf(out, n, "%s", mc_label(m));
		else snprintf(out, n, _("Default (%s)"), mc_label(game_mc(i)));
	} else if (row == OPT_COMPAT) {
		snprintf(out, n, "%s", compat_applies(i) ? _(compat_labels[game_compat(i)]) : _(compat_na));
	} else snprintf(out, n, "%s", game_gc(i, row - OPT_GC) ? _("Yes") : _("No"));
}
