#include "wizard.h"
#include "settings.h"
#include "config.h"
#include "saves.h"
#include "games.h"
#include "selfupd.h"
#include "home.h"
#include "sound.h"
#include "combo.h"
#include "ra.h"
#include "web_srv.h"
#include "net.h"
#include "qrcodegen.h"
#include "homemove.h"

// ---- setup panel (#15, roadmap v1.4): one tab per section of the settings model (settings.c), L1 / R1 between them;
// every config.ini key is a row. The panel edits a copy of cfg (w_cfg) and START saves it; the memory card rows
// put the boot stub on a chosen card and set how FreeMcBoot 1.966 starts it (fmcb.c). Opens by itself on the first
// boot (no config.ini) and with START; saving restarts NULD only when the sources or the network changed (read at
// boot). ponytail: free text (IPs, servers, combos) is shown, not edited: no keyboard on the pad (v1.5 web config) ----
enum { R_CARD = -1, R_FMCB = -2, R_UPD = -3, R_VER = -4, R_WEB = -5, R_HOME = -6, R_OLD = -7 }; // the panel's own rows, after (or before) the model's
static const char *const w_tabs[SET_N + 1] = {N_("GAMES"), N_("DISPLAY"), N_("NETWORK"), "JELLYFIN", "MEMORY CARD", N_("ACHIEVEMENTS"), N_("SYSTEM"),
	N_("PHONE")};
#define W_WEB SET_N // the web config's tab (roadmap v1.5-1): only with the network up, the server runs while it is open
static int w_ntabs(void) { return SET_N + (*net_ip() && !net_busy); }
static const char w_chip[] = {SRC_USB, SRC_HDD, SRC_MX4SIO, SRC_ILINK, SRC_MMCE, SRC_UDPBD, SRC_UDPFS}; // checkboxes
#define W_NCHIP (int)sizeof(w_chip)
static const char *const w_lk[] = {"Auto", "R1", "L1", "R2", "L2", N_("Triangle"), N_("Circle"), N_("Square"), N_("Cross"), "Start", "Select"};
#define W_NLK 11 // w_fmcb: 0 no change, 1 autoboot, 2..W_NLK a button, W_NLK + 1 an item in FMCB's menu
#define W_STUB "mc?:/BOOT/NULD.ELF"
#define FMCB_ROOM 1024
int wiz = -1;               // the selected row of the tab, -1 closed
ini w_cfg;                  // render thread while open; the icon thread reads it to save
static int w_tab, w_row[12], w_n; // the tab's rows: >= 0 an index of settings[], < 0 R_*
static int w_cur, w_card, w_card0, w_fmcb, w_lang0; // the source checkbox under the cursor; the stub's card (and at open); FMCB's choice; lang at open
static int w_hm, w_oldc; // "NULD on": the medium chosen (HM_*, -1 the home when it is none of them); the old copy: 0 keep, 1 delete, 2 asked
static const char hm_help[] = N_("where NULD lives (launcher.elf, nuld/). Choose another medium and press X: NULD itself (launcher.elf,\n"
	"its settings in nuld/ and neutrino/) is copied there and checked, BOOT/NULD.CNF on the memory card points\n"
	"to it and NULD starts again from there. Nothing is deleted. Covers ([portadas] carpeta), APPS, POPS and the\n"
	"games' saves (VMC/, next to each game) stay where they are");
static const char hm_old_help[] = N_("NULD now runs from here and its old copy is still there. Keep it, or choose Delete and press X\n"
	"twice: launcher.elf, nuld/ and neutrino/ go; covers/, APPS/, POPS/ and VMC/ stay");
volatile int w_job, w_done;       // for the icon thread (libmc): 1 read the FMCB configs, 2 save; w_done when over
static char *fmcb_txt[2];         // each card's FREEMCB.CNF with FMCB_ROOM bytes to grow, NULL if none
static int fmcb_len[2];
char w_ip[24], w_sum[UPD_MAXF + 2][100]; // the fixed IP config.ini has ("" none); what saving / updating did
int w_nsum;
int w_restart, w_quiet; // the save changed what is only read at boot (sources, network); nothing to report: just close

static int w_fmcb_card(void) // the FREEMCB.CNF to edit: the chosen card's, else the other's; -1 none
{
	int c = w_card;
	if (c >= 0 && fmcb_txt[c]) return c;
	return fmcb_txt[0] ? 0 : fmcb_txt[1] ? 1 : -1;
}

static const setting *w_set(void) { return wiz >= 0 && wiz < w_n && w_row[wiz] >= 0 ? &settings[w_row[wiz]] : NULL; }
static const char *w_get(const setting *s) { return set_get(&w_cfg, s->sec, s->key); }
static int is(const setting *s, const char *sec, const char *key) { return !strcmp(s->sec, sec) && !strcmp(s->key, key); }

static void w_tab_set(int t)
{
	w_tab = t, w_n = 0, wiz = 0, w_cur = 0;
	if (t == W_WEB) { w_row[w_n++] = R_WEB; return; }
	if (t == SET_UPDATES && upd_avail) w_row[w_n++] = R_UPD;
	for (int i = 0; i < settings_n && w_n < 9; i++) // the layout holds 6 (settings selftest), w_row 12
		if (settings[i].section == t) w_row[w_n++] = i;
	if (t == SET_CARDS) w_row[w_n++] = R_CARD, w_row[w_n++] = R_FMCB;
	if (t == SET_UPDATES) {
		w_row[w_n++] = R_HOME;
		if (hm_old_m >= 0) w_row[w_n++] = R_OLD;
		w_row[w_n++] = R_VER;
	}
}

void wiz_open(void)
{
	w_cfg = cfg, w_lang0 = lang;
	const char *ip = set_get(&cfg, "red", "ip");
	snprintf(w_ip, sizeof(w_ip), "%s", strcasecmp(ip, "dhcp") ? ip : "");
	w_card0 = w_card = mcn[0] >= 0 ? 0 : mcn[1] >= 0 ? 1 : -1, w_fmcb = 0;
	w_hm = hm_of_src(src[0].type), w_oldc = 0;
	w_tab_set(upd_avail ? SET_UPDATES : w_first ? SET_DISPLAY : SET_GAMES); // the first boot starts on the language
	w_nsum = 0, w_done = 0, w_job = 1;
	SignalSema(icon_sema);
}

void wiz_open_old(void) // NULD runs from a new home: the panel offers to delete the old copy (keep is the default)
{
	wiz_open();
	w_tab_set(SET_UPDATES);
	for (int r = 0; r < w_n; r++)
		if (w_row[r] == R_OLD) wiz = r;
}

volatile int cfg_write_req; // config.ini to be written from cfg (the phone's changes, L2+R2): the icon thread does it
static int w_boot;          // render thread: the phone changed a key read at boot (the next save asks for a restart)

static int boot_key(const setting *s, const char *v) // read at boot: changing it needs a restart
{ // the sources (a mask: "usb,hdd" = "usb, hdd"), the network, and the achievements worker if it is off
	return is(s, "juegos", "origen") ? src_mask(v) != src_want : is(s, "juegos", "servidor") || !strcmp(s->sec, "red") ||
	       (is(s, "logros", "activos") && ra_sema < 0 && !strcasecmp(v, "si"));
}

static void cfg_live(void) // what applies at once (load_config's)
{
	int vol = atoi(set_get(&cfg, "sonido", "volumen"));
	cfg_volume = vol < 0 ? 0 : vol > 100 ? 100 : vol;
	igr_menu = combo_mask(set_get(&cfg, "igr", "menu"));
	igr_exit = combo_mask(set_get(&cfg, "igr", "reiniciar"));
	igr_off = combo_mask(set_get(&cfg, "igr", "apagar"));
	ra_on = !strcasecmp(set_get(&cfg, "logros", "activos"), "si");
}

static int cfg_write(void) // icon thread: config.ini from cfg, in its own language; 1 if written
{
	static char out[16384], tpl[8192];
	int n = config_text(lang_of(set_get(&cfg, "ui", "idioma")), tpl, sizeof(tpl)) > 0 ? ini_render(tpl, &cfg, out, sizeof(out)) : -1;
	FILE *f = n > 0 && usb ? fopen(CONFIG, "wb") : NULL;
	int ok = f && fwrite(out, 1, n, f) == (size_t)n;
	if (f) ok &= fclose(f) == 0;
	return ok;
}

static void wiz_save(void) // icon thread
{
	w_restart = w_boot;
	for (int i = 0; i < settings_n; i++) { // only what changed: other threads read cfg meanwhile
		const setting *s = &settings[i];
		char v[INI_VAL];
		snprintf(v, sizeof(v), "%s", set_get(&w_cfg, s->sec, s->key));
		if (!strcmp(v, set_get(&cfg, s->sec, s->key))) continue;
		w_restart |= boot_key(s, v);
		ini_set(&cfg, s->sec, s->key, v);
	}
	cfg_live();
	int ok = cfg_write();
	snprintf(w_sum[0], 100, "%s: %s", CONFIG, ok ? _("saved") : _("ERROR saving"));
	w_nsum = 1;
	w_quiet = ok && !w_restart && !w_fmcb;
	// the stub only when its rows changed: checking it on the card takes seconds, and the boot installs it anyway
	int c = w_card != w_card0 || w_fmcb ? w_card : -1, stub = c >= 0 && stub_write(c), v = w_fmcb, fp = w_fmcb_card();
	if (c >= 0) snprintf(w_sum[w_nsum++], 100, "mc%d:/BOOT/NULD.ELF: %s", c, stub ? "ok" : "ERROR"), w_quiet &= stub;
	if (v > 0 && fp >= 0 && stub) {
		char *t = fmcb_txt[fp], key[24];
		int bn, max = fmcb_len[fp] + FMCB_ROOM;
		void *bak = mc_read(fp, "/SYS-CONF/FREEMCB.CNF.bak", &bn); // the first original is the one kept
		ok = bak || mc_write(fp, "/SYS-CONF/FREEMCB.CNF.bak", t, strlen(t));
		free(bak);
		snprintf(key, sizeof(key), "LK_%s_E1", w_lk[v <= W_NLK ? v - 1 : 0]);
		ok = ok && (v <= W_NLK ? cnf_set(t, max, key, W_STUB) : cnf_menu_add(t, max, "NULD", W_STUB) > 0);
		ok = ok && mc_write(fp, "/SYS-CONF/FREEMCB.CNF", t, strlen(t));
		snprintf(w_sum[w_nsum++], 100, "mc%d:/SYS-CONF/FREEMCB.CNF: %s", fp, ok ? (v <= W_NLK ? key : _("menu + NULD")) : "ERROR");
	}
}

void wiz_job(void) // icon thread, woken by wiz_open, by Save and by cfg_write_req
{
	if (cfg_write_req) cfg_write_req = 0, cfg_write(); // cleared first: a change made meanwhile asks again
	int job = w_job;
	if (job == 1)
		for (int p = 0; p < 2; p++) {
			int n;
			free(fmcb_txt[p]), fmcb_txt[p] = NULL;
			char *b = mcn[p] >= 0 ? mc_read(p, "/SYS-CONF/FREEMCB.CNF", &n) : NULL;
			if (b && (fmcb_txt[p] = malloc(n + FMCB_ROOM))) memcpy(fmcb_txt[p], b, n), fmcb_txt[p][n] = 0, fmcb_len[p] = n;
			free(b);
		}
	else if (job == 2) wiz_save();
	else if (job == 3) update_install(), w_restart = 1, w_quiet = 0, job = 2; // its summary, like a save
	else if (job == 4) w_restart = hm_move(w_hm), w_quiet = 0, job = 2;       // "NULD on": the copy, then its summary
	else if (job == 5 || job == 6) hm_old_job(job == 6), w_restart = w_quiet = 0, job = 2;
	if (job) w_job = 0, w_done = job;
}

static int opt_k(const char *vals, int k, char *out, int n) // the k-th of "a|b|c" into out; how many there are
{
	int m = 0;
	for (const char *p = vals;; m++) {
		int l = strcspn(p, "|");
		if (m == k) snprintf(out, n, "%.*s", l, p);
		if (!p[l]) return m + 1;
		p += l + 1;
	}
}

static const char *const w_names[][2] = {{"si", N_("Yes")}, {"no", N_("No")}, {"juego", N_("Per-game virtual")},
	{"compartida", N_("Shared virtual")}, {"fisica", N_("Physical")}, {"nativo", N_("Native")}, {"dhcp", "DHCP"},
	{"es", "Español"}, {"en", "English"}, {"pt", "Português"}};

static void w_value(int r, char *a, int n, int *on) // the row's value in words; *on: it changes with left / right
{
	int k = w_row[r], fp = w_fmcb_card();
	char cur[64] = "";
	*on = 1;
	if (k >= 0) {
		const setting *s = &settings[k];
		const char *v = w_get(s);
		if (is(s, "ui", "tema")) { snprintf(a, n, "%s", themes[theme_id].name); return; }
		if (is(s, "jellyfin", "clave")) v = *v ? "****" : "";
		for (int i = 0; i < (int)(sizeof(w_names) / sizeof(w_names[0])); i++)
			if (!strcasecmp(v, w_names[i][0])) { snprintf(a, n, "%s", _(w_names[i][1])); goto done; }
		snprintf(a, n, "%s", *v ? v : "-");
	done:
		*on = s->vals || (is(s, "red", "ip") && *w_ip);
		return;
	}
	switch (k) {
	case R_CARD: if (w_card < 0) snprintf(a, n, _("No memory card")); else snprintf(a, n, "MC%d", w_card + 1); break;
	case R_FMCB:
		if (w_done < 1) snprintf(a, n, _("Reading..."));
		else if (fp < 0 || w_card < 0) snprintf(a, n, _("FreeMcBoot not found"));
		else if (!w_fmcb) snprintf(a, n, _("No change (auto: %s)"), cnf_get(fmcb_txt[fp], "LK_Auto_E1", cur, sizeof(cur)) ? cur : "-");
		else if (w_fmcb == 1) snprintf(a, n, _("Autoboot"));
		else if (w_fmcb <= W_NLK) snprintf(a, n, _("Button %s"), _(w_lk[w_fmcb - 1]));
		else snprintf(a, n, _("Item in FMCB's menu"));
		break;
	case R_UPD: snprintf(a, n, _("Update NULD to %s"), upd.version); break;
	case R_HOME:
		if (w_hm < 0) snprintf(a, n, "%s", src_label[(int)src[0].type]);
		else if (w_hm == hm_of_src(src[0].type)) snprintf(a, n, "%s", hm_label[w_hm]);
		else snprintf(a, n, _("%s - X: copy NULD there"), hm_label[w_hm]);
		break;
	case R_OLD: snprintf(a, n, "%s", w_oldc == 2 ? _("X again: delete") : w_oldc ? _("Delete") : _("Keep")); break;
	default: snprintf(a, n, "NULD %s", NULD_VERSION), *on = 0;
	}
}

static int wiz_change(int d) // left / right on the selected row; 0 if it does not change
{
	const setting *s = w_set();
	int k = wiz >= 0 && wiz < w_n ? w_row[wiz] : 0;
	if (!s) {
		if (k == R_CARD && mcn[0] >= 0 && mcn[1] >= 0) return w_card = !w_card, 1;
		if (k == R_FMCB && w_done >= 1 && w_fmcb_card() >= 0) return w_fmcb = (w_fmcb + d + W_NLK + 2) % (W_NLK + 2), 1;
		if (k == R_HOME) { // the four media, and the home itself when it is none of them (MMCE, APA)
			int m = HM_N + (hm_of_src(src[0].type) < 0), i = ((w_hm < 0 ? HM_N : w_hm) + d + m) % m;
			return w_hm = i == HM_N ? -1 : i, 1;
		}
		if (k == R_OLD) return w_oldc = !w_oldc, 1;
		return 0;
	}
	char v[INI_VAL];
	if (is(s, "ui", "tema")) { // shown at once behind the panel, as the language
		theme_set((theme_id + d + themes_n) % themes_n);
		return ini_set(&w_cfg, "ui", "tema", themes[theme_id].key), 1;
	}
	if (is(s, "red", "ip")) return *w_ip ? (ini_set(&w_cfg, "red", "ip", strcasecmp(w_get(s), "dhcp") ? "dhcp" : w_ip), 1) : 0;
	if (!s->vals) return 0;
	if (strchr(s->vals, ',')) { // the sources row: the cursor over its checkboxes
		int c = w_cur + d < 0 ? 0 : w_cur + d >= W_NCHIP ? W_NCHIP - 1 : w_cur + d;
		return c != w_cur ? (w_cur = c, 1) : 0;
	}
	if (strchr(s->vals, '|')) {
		int m = opt_k(s->vals, 0, v, sizeof(v)), i = 0;
		while (i < m && (opt_k(s->vals, i, v, sizeof(v)), strcasecmp(v, w_get(s)))) i++;
		opt_k(s->vals, ((i < m ? i : 0) + d + m) % m, v, sizeof(v));
		if (is(s, "ui", "idioma")) lang = lang_of(v); // the panel itself switches language at once
	} else { // "0-100": steps of 10
		int lo = atoi(s->vals), hi = atoi(strchr(s->vals, '-') + 1), x = atoi(w_get(s)) + d * 10;
		x = x < lo ? lo : x > hi ? hi : x;
		if (x == atoi(w_get(s))) return 0;
		snprintf(v, sizeof(v), "%d", x);
	}
	ini_set(&w_cfg, s->sec, s->key, v);
	return 1;
}

static int wiz_toggle(void) // X on the sources row; 0 if refused (the last one stays checked)
{
	const setting *s = w_set();
	unsigned b = 1u << w_chip[w_cur], m = src_mask(w_get(s)) ^ b;
	if (!m) return 0;
	if (m & b) { // MX4SIO and MMCE share slot 2's SIO2: checking one unchecks the other
		if (w_chip[w_cur] == SRC_MX4SIO) m &= ~(1u << SRC_MMCE);
		if (w_chip[w_cur] == SRC_MMCE) m &= ~(1u << SRC_MX4SIO);
	}
	char list[64] = ""; // hdd also covers HD Loader disks (src_mask)
	for (int k = 0; k < W_NCHIP; k++)
		if (m & 1u << w_chip[k]) snprintf(list + strlen(list), sizeof(list) - strlen(list), "%s%s", *list ? ", " : "", src_key[(int)w_chip[k]]);
	ini_set(&w_cfg, s->sec, s->key, list);
	return 1;
}

void wiz_input(unsigned pressed, unsigned rep) // render thread, while open and not saving
{
	if (wiz < 0 || wiz >= w_n || w_job >= 3) return; // a long job (update, home move) runs to its summary
	const setting *s = w_set();
	int k = w_row[wiz], src_row = s && s->vals && strchr(s->vals, ',');
	if (pressed & (PAD_UP | PAD_DOWN | PAD_L1 | PAD_R1) && w_oldc == 2) w_oldc = 1; // the delete is asked again
	if (pressed & (PAD_L1 | PAD_R1)) w_tab_set((w_tab + (pressed & PAD_R1 ? 1 : w_ntabs() - 1)) % w_ntabs()), play(S_MOVE, 70);
	else if (pressed & PAD_DOWN) { if (wiz < w_n - 1) wiz++, w_cur = 0, play(S_MOVE, 70); else if (!rep) play(S_EDGE, 80); }
	else if (pressed & PAD_UP) { if (wiz > 0) wiz--, w_cur = 0, play(S_MOVE, 70); else if (!rep) play(S_EDGE, 80); }
	else if (pressed & PAD_CROSS && src_row) play(wiz_toggle() ? S_MOVE : S_EDGE, 70);
	else if (pressed & PAD_CROSS && k == R_UPD) { if (w_job == 0) w_job = 3, SignalSema(icon_sema), play(S_CONFIRM, 80); }
	else if (pressed & PAD_CROSS && k == R_HOME) {
		if (w_job == 0 && w_hm >= 0 && w_hm != hm_of_src(src[0].type)) w_job = 4, SignalSema(icon_sema), play(S_CONFIRM, 80);
		else play(S_EDGE, 80);
	}
	else if (pressed & PAD_CROSS && k == R_OLD) {
		if (w_oldc == 1) w_oldc = 2, play(S_MOVE, 70);
		else if (w_job == 0) w_job = w_oldc ? 6 : 5, SignalSema(icon_sema), play(S_CONFIRM, 80);
	}
	else if (pressed & (PAD_RIGHT | PAD_CROSS)) play(wiz_change(1) ? S_MOVE : S_EDGE, 70);
	else if (pressed & PAD_LEFT) play(wiz_change(-1) ? S_MOVE : S_EDGE, 70);
	else if (pressed & PAD_START && w_job) play(S_EDGE, 80); // still reading the memory cards
	else if (pressed & PAD_START) w_job = 2, SignalSema(icon_sema), play(S_CONFIRM, 80);
	else if (pressed & PAD_CIRCLE) { // closed unsaved: the language and the theme as config.ini has them
		wiz = -1, lang = w_lang0, play(S_PANEL, 70);
		if (theme_id != theme_of(set_get(&cfg, "ui", "tema"))) theme_set(theme_of(set_get(&cfg, "ui", "tema")));
	}
}

static void wiz_chips(int x, int ry, int sel, unsigned mask) // the sources row's checkboxes, right-aligned
{
	int w = 0;
	for (int k = 0; k < W_NCHIP; k++) w += gfx_text_width(&gfx_font_mono, src_label[(int)w_chip[k]]) + 24 + (k ? 6 : 0);
	for (int k = 0; k < W_NCHIP; k++) {
		const char *t = src_label[(int)w_chip[k]];
		int on = mask & 1u << w_chip[k], cw = gfx_text_width(&gfx_font_mono, t) + 24, cur = sel && k == w_cur;
		if (on) gfx_rect(x - w, ry + 5, cw, 30, cur ? ACID : STEEL); // checked: solid; unchecked: a frame, dim text
		else frame1(x - w, ry + 5, cw, 30, cur ? ACID : ROW);
		gfx_text(&gfx_font_mono, x - w + 12, ry + 11, t, on ? (cur ? INV : TEXT) : cur ? TEXT2 : DIM);
		w -= cw + 6;
	}
}

int wrap(const char *t, int w, char lines[][128], int max) // greedy word wrap in the mono font; lines made
{
	int n = 0;
	char word[128];
	while (*t && n < max) {
		lines[n][0] = 0;
		while (*t) { // config.ini's line breaks are not kept: the help flows as one paragraph
			int l = strcspn(t, " \n");
			int full = snprintf(word, sizeof(word), "%s%s%.*s", lines[n], *lines[n] ? " " : "", l, t) >= (int)sizeof(word);
			if (*lines[n] && (full || gfx_text_width(&gfx_font_mono, word) > w)) break;
			snprintf(lines[n], 128, "%.127s", word);
			t += l;
			while (*t == ' ' || *t == '\n') t++;
		}
		n++;
	}
	return n;
}

int wiz_web(void) { return wiz >= 0 && w_tab == W_WEB && w_job != 2 && w_done != 2; }

int wiz_web_set(const setting *s, const char *v) // render thread (web_poll): into cfg and the panel's copy at once
{
	if (!set_valid(s, v) || (is(s, "ui", "tema") && strcasecmp(themes[theme_of(v)].key, v)) || // a theme NULD has
	    (!strcmp(s->sec, "igr") && *v && !combo_mask(v)))
		return 0;
	if (is(s, "jellyfin", "clave") && !*v) return 1; // the page never has the password: empty = keep it
	w_boot |= boot_key(s, v); // before cfg changes: it compares with what NULD booted with
	ini_set(&w_cfg, s->sec, s->key, v), ini_set(&cfg, s->sec, s->key, v); // a later circle or START keeps it
	if (is(s, "ui", "tema")) theme_set(theme_of(v));
	if (is(s, "ui", "idioma")) lang = w_lang0 = lang_of(v);
	if (is(s, "video", "pantalla") && crt != !strcasecmp(v, "480i")) gfx_crt(crt = !crt);
	cfg_live();
	return 1;
}

static void wiz_web_panel(int x, int y, int w, int h) // the address and its QR code
{
	static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(4)];
	static char url[48];
	static int ok;
	if (strcmp(url, web_url())) { // a new session (token): encoded once, not every frame
		uint8_t tmp[sizeof(qr)];
		snprintf(url, sizeof(url), "%s", web_url());
		ok = *url && qrcodegen_encodeText(url, tmp, qr, qrcodegen_Ecc_MEDIUM, 1, 4, qrcodegen_Mask_AUTO, 1);
	}
	int qs = ok ? qrcodegen_getSize(qr) : 0, m = qs ? 232 / (qs + 8) : 0, side = m * (qs + 8); // 4 modules of quiet zone
	int qx = x + 28, qy = y + 4;
	if (qs) {
		gfx_rect(qx, qy, side, side, 0xFFFFFF);
		for (int r = 0; r < qs; r++) // dark runs of a row as one rectangle each
			for (int c = 0; c < qs;) {
				int e = c;
				while (e < qs && qrcodegen_getModule(qr, e, r)) e++;
				if (e > c) gfx_rect(qx + (4 + c) * m, qy + (4 + r) * m, (e - c) * m, m, 0x000000), c = e;
				else c++;
			}
	}
	int tx = qx + side + 36, ty = qy + 8;
	gfx_text(&gfx_font_ui, tx, ty, _("Settings from your phone or PC"), TEXT);
	gfx_text(&gfx_font_ui, tx, ty + 44, *url ? url : _("Starting..."), ACID);
	static char lines[6][128];
	static int n, last_lang = -1, last_w;
	int tw = x + w - 28 - tx; // it changes once the QR is there (not in the first frames): wrapped again then
	if (lang != last_lang || tw != last_w)
		n = wrap(_("Scan the code, or open the address in a browser on the same network. It works while this tab is "
		           "open; every change is saved at once."), tw, lines, 6), last_lang = lang, last_w = tw;
	for (int i = 0; i < n; i++) gfx_text(&gfx_font_mono, tx, ty + 96 + i * 20, lines[i], TEXT2);
	char a[64];
	snprintf(a, sizeof(a), _("Requests: %d"), web_hits);
	gfx_text(&gfx_font_mono, tx, qy + side - 20, a, LABEL);
	(void)h;
}

void wiz_panel(void) // design: the claude.ai canvas of roadmap v1.5-1 (TV board)
{
	char a[128];
	const setting *cs = w_set();
	int x = 190, y = 72, w = 900, h = 540;
	panel_dim = cs && is(cs, "ui", "tema") ? 0x20 : 0x60; // on the theme's row the home stays in sight: it is the preview
	panel(x, y, w, h, UI_GEAR_18, _("NULD setup"));
	panel_dim = 0x60;
	int ry = y + 70;
	if (w_job == 2) { // queued behind the icon thread's current job (a VMC, the network): seconds at times
		gfx_text(&gfx_font_ui, x + 28, ry + 10, _("Saving..."), ACID);
		return;
	}
	if (w_done == 2 || w_job >= 3) { // the summary (an update or a home move fills it as it goes)
		for (int k = 0; k < w_nsum; k++, ry += 40) gfx_text(&gfx_font_mono, x + 28, ry + 10, w_sum[k], TEXT);
		if (w_job < 3) gfx_text(&gfx_font_ui, x + 28, y + h - 50, w_restart ? _("X: restart NULD") : _("X: close"), ACID);
		else if (w_job >= 4) { // the home move: what it is on, and its bar
			int pct = hm_total > 0 ? (int)(100 * hm_done / hm_total) : 0, by = y + h - 70, bw = w - 56 - 70;
			pct = pct > 100 ? 100 : pct;
			if (w_job == 4 && hm_phase == 1) snprintf(a, sizeof(a), _("Checking %s..."), hm_label[w_hm]);
			else snprintf(a, sizeof(a), "%s %s", w_job == 4 ? _("Copying") : _("Deleting"), hm_cur);
			gfx_text(&gfx_font_mono, x + 28, by - 34, a, TEXT2);
			if (w_job == 4 && hm_phase == 2) {
				gfx_rect(x + 28, by + 4, bw, 6, STEEL);
				gfx_rect(x + 28, by + 4, bw * pct / 100, 6, ACID);
				snprintf(a, sizeof(a), "%d%%", pct);
				gfx_text(&gfx_font_mono, x + w - 28 - gfx_text_width(&gfx_font_mono, a), by - 3, a, TEXT);
			}
		}
		else if (upd_phase && upd_k >= 0) { // the current file: its download, then its write to the USB
			int size = upd.f[upd_k].size, got = upd_phase == 1 ? net_got : upd_done, pct = size > 0 ? (int)(100LL * got / size) : 0;
			pct = pct > 100 ? 100 : pct;
			int bx = x + 28, by = y + h - 70, bw = w - 56 - 70;
			gfx_rect(bx, by + 4, bw, 6, STEEL);
			gfx_rect(bx, by + 4, bw * pct / 100, 6, upd_phase == 1 ? ACID : TEXT);
			snprintf(a, sizeof(a), "%d%%", pct);
			gfx_text(&gfx_font_mono, x + w - 28 - gfx_text_width(&gfx_font_mono, a), by - 3, a, TEXT);
		}
		return;
	}
	int tx = x + 24; // the tabs, as the home's filters: L1 [GAMES] DISPLAY ... R1
	for (int t = -1, nt = w_ntabs(); t <= nt; t++) {
		if (t < 0 || t == nt) {
			const char *key = t < 0 ? "L1" : "R1";
			int kw = gfx_text_width(&gfx_font_mono, key) + 12;
			frame1(tx, ry + 4, kw, 22, LABEL);
			gfx_text(&gfx_font_mono, tx + 6, ry + 7, key, TEXT2);
			tx += kw + 6;
			continue;
		}
		int pw = gfx_text_width(&gfx_font_mono, _(w_tabs[t])) + 18;
		if (t == w_tab) gfx_rect(tx, ry + 4, pw, 22, ACID);
		gfx_text(&gfx_font_mono, tx + 9, ry + 7, _(w_tabs[t]), t == w_tab ? INV : TEXT2);
		tx += pw + 6;
	}
	ry += 44;
	if (w_tab == W_WEB) { wiz_web_panel(x, ry, w, y + h - ry); return; }
	for (int r = 0; r < w_n; r++, ry += 46) {
		int k = w_row[r], on;
		const setting *s = k >= 0 ? &settings[k] : NULL;
		if (r == wiz) sel_row(x + 12, ry, w - 24, 40);
		if (k == R_UPD) {
			w_value(r, a, sizeof(a), &on);
			gfx_text(&gfx_font_ui, x + (w - gfx_text_width(&gfx_font_ui, a)) / 2, ry + 8, a, r == wiz ? TEXT : ACID);
			continue;
		}
		char ol[48];
		if (k == R_OLD) snprintf(ol, sizeof(ol), _("Old copy on %s"), hm_old_m >= 0 ? hm_label[hm_old_m] : "-");
		const char *lab = s ? _(s->label) : k == R_CARD ? _("Boot stub on") : k == R_FMCB ? "FreeMcBoot" : k == R_HOME ? _("NULD on") :
		                  k == R_OLD ? ol : _("Version");
		gfx_text(&gfx_font_ui, x + 28, ry + 8, lab, r == wiz ? TEXT : TEXT2);
		if (s && s->vals && strchr(s->vals, ',')) { wiz_chips(x + w - 24, ry, r == wiz, src_mask(w_get(s))); continue; }
		w_value(r, a, sizeof(a), &on);
		value_tag(x + w - 24, ry, a, r == wiz, on, on);
	}
	const char *help = NULL; // the selected key's help (config.ini's comment), at the bottom
	if (cs) for (int i = w_row[wiz]; i >= 0 && !(help = settings[i].help); i--) {}
	if (wiz < w_n && w_row[wiz] == R_HOME) help = hm_help;
	if (wiz < w_n && w_row[wiz] == R_OLD) help = hm_old_help;
	if (wiz < w_n && w_row[wiz] == R_FMCB && w_fmcb > 1 && w_fmcb <= W_NLK && w_fmcb_card() >= 0) { // what that button runs now
		char key[24], cur[64];
		snprintf(key, sizeof(key), "LK_%s_E1", w_lk[w_fmcb - 1]);
		snprintf(a, sizeof(a), _("That button now runs: %s"), cnf_get(fmcb_txt[w_fmcb_card()], key, cur, sizeof(cur)) ? cur : "-");
		help = a;
	}
	if (help) {
		static char lines[6][128];
		static const char *last;
		static int n, last_lang = -1, last_fmcb = -1;
		int key = w_fmcb * 4 + w_card + 1; // the FMCB line changes with these
		if (help != last || lang != last_lang || key != last_fmcb) // wrapped once, not every frame
			n = wrap(_(help), w - 56, lines, 6), last = help, last_lang = lang, last_fmcb = key;
		int hy = y + h - 20 - n * 20;
		gfx_rect(x + 24, hy - 12, w - 48, 1, ROW);
		for (int i = 0; i < n; i++) gfx_text(&gfx_font_mono, x + 28, hy + i * 20, lines[i], LABEL);
	}
}
