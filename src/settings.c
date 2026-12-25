// The settings model (settings.h). Pure: the host self-test checks the template it makes.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "settings.h"
#include "lang.h"

const setting settings[] = {
	{"ui", "idioma", "en", "es|en|pt", SET_DISPLAY, {"es", "en", "pt"}, N_("Language"),
	 N_("Menu language (also used for the config.ini comments): es = Spanish, en = English, pt = Portuguese")},
	{"ui", "tema", "torres", NULL, SET_DISPLAY, {NULL}, N_("Theme"),
	 N_("Menu theme: torres (light prisms on a blue night), nuld (black and acid green, from v1.2), cristal, aurora,\n"
	   "liquid, onda, orbit, techstep, wireframe, neuro, fosforo, papel, or a custom theme folder in nuld/themes\n"
	   "(see docs/themes.md)")},
	{"juegos", "origen", "usb", "usb,hdd,mx4sio,ilink,mmce,udpbd,udpfs", SET_GAMES, {NULL}, N_("Sources"),
	 N_("Where NULD looks for PS2 games (DVD and CD folders). Separate with commas: usb, hdd, mx4sio, ilink,\n"
	   "mmce, udpbd, udpfs. hdd = internal exFAT drive or HD Loader partitions. udpbd needs a static IP\n"
	   "(NETWORK tab); udpfs uses the game server. MX4SIO and MMCE can't be used together. Settings,\n"
	   "Neutrino, POPS and APPS always stay on the USB drive.")},
	{"juegos", "servidor", "", NULL, SET_NETWORK, {NULL}, N_("Game server"),
	 N_("IP of the UDPFS game server running nuld_catalog, which provides the game list, covers and\n"
	   "achievements. Leave empty to use any UDPFS server (needs a static IP under NETWORK; no online\n"
	   "covers or achievements)")},
	{"juegos", "logo", "no", "si|no", SET_DISPLAY, {NULL}, N_("PS2 logo"),
	 N_("si = show the PS2 logo before each game, like a real disc (adds a few seconds). Games from another\n"
	   "region (PAL on NTSC or vice versa) may not boot this way, so keep it at no for those")},
	{"memorycard", "modo", "juego", "juego|compartida|fisica", SET_CARDS, {NULL}, N_("Memory card"),
	 N_("Memory card for PS2 games. Per-game virtual (juego): one card file per game,\n"
	   "VMC/<serial>.bin on the game's drive, created on first play. Shared virtual (compartida): one card\n"
	   "file for all games (VMC/NULD.bin). Physical (fisica): the card in slot 1. Change it per game with triangle.\n"
	   "HD Loader games always use the real card; an MMCE switches to the game's own card.")},
	{"video", "modo", "480p", "nativo|480p|1080i", SET_DISPLAY, {NULL}, N_("Game video"),
	 N_("Game video mode: native (nativo), 480p or 1080i. Change it per game with triangle.")},
	{"video", "pantalla", "720p", "720p|480i", SET_DISPLAY, {NULL}, N_("Menu video"),
	 N_("Menu resolution: 720p, or 480i for CRT TVs (with 480i, games run in native mode unless changed\n"
	   "with triangle). Blank screen? Press L2+R2 together to switch and save")},
	{"sonido", "volumen", "100", "0-100", SET_DISPLAY, {NULL}, N_("Volume"),
	 N_("Menu sound volume (0-100)")},
	{"red", "ip", "dhcp", NULL, SET_NETWORK, {NULL}, N_("IP address"),
	 N_("dhcp, or a static IP with its mascara (netmask), puerta (gateway) and dns. dns also works with dhcp (e.g. 1.1.1.1)")},
	{"red", "mascara", "255.255.255.0", NULL, SET_NETWORK, {NULL}, N_("Netmask"),
	 NULL},
	{"red", "puerta", "", NULL, SET_NETWORK, {NULL}, N_("Gateway"),
	 NULL},
	{"red", "dns", "", NULL, SET_NETWORK, {NULL}, "DNS",
	 NULL},
	{"portadas", "descargar", "si", "si|no", SET_GAMES, {NULL}, N_("Download covers"),
	 N_("si = download missing covers from the internet (github xlenore/ps2-covers). Needs the network cable")},
	{"portadas", "carpeta", "usb", "usb|hdd|mx4sio|ilink|mmce|udpbd", SET_GAMES, {NULL}, N_("Covers in"),
	 N_("Where to store covers: usb, or a game source with its own drive (hdd, mx4sio, ilink, mmce, udpbd;\n"
	   "they load faster from an internal drive). Falls back to USB if unavailable. Existing covers aren't\n"
	   "moved: copy the covers folder yourself, or they'll be downloaded again")},
	{"actualizaciones", "buscar", "si", "si|no", SET_UPDATES, {NULL}, N_("Check for updates"),
	 N_("si = check for a new NULD version at boot (needs the network cable). Press START to install it")},
	{"actualizaciones", "omitir", "", NULL, SET_UPDATES, {NULL}, N_("Skipped version"),
	 N_("Version you won't be reminded about (set by \"Don't remind me of this version\"); empty = remind me of every version")},
	{"logros", "activos", "si", "si|no", SET_ACH, {NULL}, "RetroAchievements",
	 N_("si = ask the xeRAbora client on your network whether a game has RetroAchievements (needs the\n"
	   "network cable). no = no achievements")},
	{"logros", "servidor", "", NULL, SET_ACH, {NULL}, N_("Achievements client"),
	 N_("xeRAbora client IP; empty = search the network")},
	{"jellyfin", "servidor", "", NULL, SET_JELLYFIN, {NULL}, N_("Server"),
	 N_("Your Jellyfin server for movies (http://IP:8096), with its usuario (user name) and clave (password).\n"
	   "Leave empty to disable Jellyfin")},
	{"jellyfin", "usuario", "", NULL, SET_JELLYFIN, {NULL}, N_("User"),
	 NULL},
	{"jellyfin", "clave", "", NULL, SET_JELLYFIN, {NULL}, N_("Password"),
	 NULL},
	{"jellyfin", "subtitulos", "spa", NULL, SET_JELLYFIN, {"spa", "spa", "por"}, N_("Subtitles"),
	 N_("Subtitle languages in order of preference (spa, eng, por...), text subtitles only; no = off.\n"
	   "Press square during playback to switch tracks")},
	{"igr", "menu", "L1+L2+R1+R2+START+SELECT", NULL, SET_GAMES, {NULL}, N_("In-game menu"),
	 N_("In-game button combos (NULD's Neutrino): the menu combo pauses the game and opens a menu;\n"
	   "reiniciar (restart) and apagar (power off) act immediately. Restart reboots the console, and FMCB starts NULD again if\n"
	   "its autoboot points to mc?:/BOOT/NULD.ELF (NULD sets this up).\n"
	   "Buttons: L1 L2 R1 R2 L3 R3 START SELECT ARRIBA ABAJO IZQUIERDA DERECHA TRIANGULO CIRCULO X CUADRADO\n"
	   "(up down left right triangle circle x square), joined with +; empty = off")},
	{"igr", "reiniciar", "", NULL, SET_GAMES, {NULL}, N_("In-game restart"),
	 NULL},
	{"igr", "apagar", "L1+L2+R1+R2+L3+R3", NULL, SET_GAMES, {NULL}, N_("In-game power off"),
	 NULL},
};
const int settings_n = sizeof(settings) / sizeof(settings[0]);

const setting *set_find(const char *sec, const char *key)
{
	for (int i = 0; i < settings_n; i++)
		if (!strcasecmp(settings[i].sec, sec) && !strcasecmp(settings[i].key, key)) return &settings[i];
	return NULL;
}

const char *set_get(const ini *c, const char *sec, const char *key)
{
	const setting *s = set_find(sec, key);
	return ini_get(c, sec, key, s ? (s->ldef[0] ? s->ldef[lang] : s->def) : "");
}

int config_text(int l, char *out, int max)
{
	int k = 0;
#define PUT(...) do { int m_ = snprintf(out + k, max - k, __VA_ARGS__); if (m_ < 0 || m_ >= max - k) return -1; k += m_; } while (0)
	PUT("; NULD - %s\n", tr_in(l, N_("configuration, read at boot"))); // load_config tells the language by this line
	for (int i = 0; i < settings_n; i++) {
		const setting *s = &settings[i];
		if (!i || strcmp(s->sec, settings[i - 1].sec)) PUT("\n[%s]\n", s->sec);
		for (const char *h = s->help ? tr_in(l, s->help) : ""; *h;) { // each line of the help, as a comment
			int n = strcspn(h, "\n");
			PUT("; %.*s\n", n, h);
			h += n + (h[n] == '\n');
		}
		const char *d = s->ldef[0] ? s->ldef[l] : s->def;
		PUT(*d ? "%s = %s\n" : "%s =\n", s->key, d);
	}
	return k;
#undef PUT
}

static int ip4(const char *v) // a dotted quad, each part 0-255
{
	for (int k = 0; k < 4; k++) {
		int x = 0, d = 0;
		for (; *v >= '0' && *v <= '9' && d < 4; v++, d++) x = x * 10 + *v - '0';
		if (!d || x > 255 || *v != (k < 3 ? '.' : 0)) return 0;
		v += k < 3;
	}
	return 1;
}

int set_valid(const setting *s, const char *v)
{
	int n = strlen(v);
	if (n >= INI_VAL) return 0;
	for (const char *p = v; *p; p++)
		if ((unsigned char)*p < 0x20 || *p == ';' || *p == '#') return 0; // one line, and not a comment in config.ini
	// addresses: a typo from the phone would leave the console off the network, and the pad cannot fix text
	if (!strcmp(s->sec, "red") || (!strcmp(s->key, "servidor") && strcmp(s->sec, "jellyfin"))) {
		if (!strcmp(s->key, "ip")) return !strcasecmp(v, "dhcp") || ip4(v);
		return !*v || ip4(v);
	}
	if (!s->vals) return 1;
	if (strchr(s->vals, '|') || strchr(s->vals, ',')) { // one of "a|b", or a non-empty list of "a,b"
		int list = strchr(s->vals, ',') != NULL, k = 0;
		for (const char *p = v;; k++) {
			while (*p == ' ') p++;
			int l = strcspn(p, list ? ", " : "");
			if (!l) return 0;
			const char *a = s->vals;
			while (*a && !(!strncasecmp(a, p, l) && (!a[l] || a[l] == '|' || a[l] == ','))) a += strcspn(a, "|,"), a += !!*a;
			if (!*a) return 0;
			p += l;
			while (*p == ' ') p++;
			if (!*p) return 1;
			if (!list || *p++ != ',') return 0;
		}
	}
	char *e;
	long x = strtol(v, &e, 10), lo = atol(s->vals), hi = atol(strchr(s->vals, '-') + 1);
	return n && !*e && x >= lo && x <= hi; // "lo-hi"
}

#ifdef SELFTEST // host check: make test (ini.c and lang.c linked in, ini.c built with SELFTEST_LIB)
#include <assert.h>
int lang;
int main(void)
{
	static char t[8192];
	static ini c;
	for (int l = 0; l < 3; l++) {
		lang = l;
		int n = config_text(l, t, sizeof(t));
		assert(n > 0);
		ini_parse(&c, t);
		for (int i = 0; i < settings_n; i++) { // every key, with its default
			const setting *s = &settings[i];
			assert(set_find(s->sec, s->key) == s); // no key twice
			assert(!strcmp(ini_get(&c, s->sec, s->key, "?"), set_get(&c, s->sec, s->key)));
			assert(s->section >= 0 && s->section < SET_N && (i || s->help) && s->label);
		}
		for (char *p = t; *p; p += strcspn(p, "\n") + 1) assert(strcspn(p, "\n") <= 128); // comment lines stay short
	}
	for (int sec = 0; sec < SET_N; sec++) { // the setup panel's tab holds 6 rows (plus its own 2 in MEMORY CARD, SYSTEM)
		int k = 0;
		for (int i = 0; i < settings_n; i++) k += settings[i].section == sec;
		assert(k <= 6 - 2 * (sec == SET_CARDS || sec == SET_UPDATES));
	}
	assert(!strncmp(t, "; NULD - configura", 18)); // the language line load_config reads
	assert(config_text(1, t, 100) == -1);           // too small: refused, not cut
	static ini e;
	lang = 0, assert(!strcmp(set_get(&e, "ui", "idioma"), "es")), lang = 2, assert(!strcmp(set_get(&e, "ui", "idioma"), "pt"));
	assert(!strcmp(set_get(&e, "video", "modo"), "480p") && !*set_get(&e, "nada", "nada"));
	const setting *o = set_find("juegos", "origen"), *m = set_find("memorycard", "modo"), *vol = set_find("sonido", "volumen");
	assert(set_valid(m, "fisica") && set_valid(m, "Juego") && !set_valid(m, "jueg") && !set_valid(m, "") && !set_valid(m, "juego|x"));
	assert(set_valid(o, "usb") && set_valid(o, "usb, hdd,udpfs") && !set_valid(o, "usb,") && !set_valid(o, "usb,,hdd"));
	assert(!set_valid(o, "") && !set_valid(o, "usb,floppy") && !set_valid(o, "us"));
	assert(set_valid(vol, "0") && set_valid(vol, "100") && !set_valid(vol, "101") && !set_valid(vol, "5x") && !set_valid(vol, ""));
	assert(set_valid(set_find("red", "dns"), "") && set_valid(set_find("red", "dns"), "1.1.1.1"));
	const setting *ip = set_find("red", "ip"), *gs = set_find("juegos", "servidor");
	assert(set_valid(ip, "dhcp") && set_valid(ip, "192.168.1.20") && !set_valid(ip, "") && !set_valid(ip, "192.168.1"));
	assert(!set_valid(ip, "192.168.1.256") && !set_valid(ip, "192.168.1.2.3") && !set_valid(ip, "a.b.c.d") && !set_valid(ip, "1..2.3"));
	assert(set_valid(gs, "") && set_valid(gs, "10.0.0.5") && !set_valid(gs, "nas.local"));
	assert(set_valid(set_find("jellyfin", "servidor"), "http://10.0.0.5:8096")); // a URL there
	assert(!set_valid(set_find("red", "dns"), "a\nb") && !set_valid(set_find("red", "dns"), "x ; y"));
	printf("settings selftest ok\n");
	return 0;
}
#endif
