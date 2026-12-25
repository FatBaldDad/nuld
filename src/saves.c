#include "saves.h"
#include "settings.h"
#include "config.h"
#include "games.h"
#include "ra.h"
#include "views.h"
#include "wizard.h"
#include "launch.h"

// ---- saves: root dirs of both cards, read once by the loader (design: phase-3-ui). mcn[p] < 0: no card ----
sceMcTblGetDir mcdir[2][MAXDIR];
int mcn[2] = {-1, -1};

void scan_cards(void)
{
	if (mcInit(MC_TYPE_MC) < 0) return;
	for (int p = 0; p < 2; p++) {
		int type, free, format, ret;
		for (int i = 0; i < 2; i++) { // the first call after boot reports "new card" (mc_example.c)
			mcGetInfo(p, 0, &type, &free, &format);
			mcSync(0, NULL, &ret);
		}
		if ((ret != 0 && ret != -1) || type != MC_TYPE_PS2 || !format) continue;
		mcGetDir(p, 0, "/*", 0, MAXDIR, mcdir[p]);
		mcSync(0, NULL, &ret);
		mcn[p] = ret < 0 ? 0 : ret;
	}
}

// ---- virtual memory cards (phase 14): the default for PS2 games. Per game (VMC/<serial>.bin) or shared
// (VMC/NULD.bin), on the game's own source, created at the first launch; Neutrino -mc0 serves it as the card in slot
// 1 (its mc_emu emulates port 0 only). HD Loader cannot hold one (Neutrino README: hdl is read-only, DVD only), and
// an MMCE switches its own per-game card instead. The saves card reads it: the icon thread lists its root once ----
int uses_vmc(int i) { int m = game_mc(i); return cv[i].kind == K_PS2 && (m == MC_GAME || m == MC_SHARED) &&
	src[(int)cv[i].src].type != SRC_HDL && src[(int)cv[i].src].type != SRC_MMCE; }
sceMcTblGetDir *vdir[MAXC];  // the card's root; written by the icon thread before vmc_state = 2
int vmc_n[MAXC];             // entries in vdir, -1: no card file yet
volatile char vmc_state[MAXC]; // 0 not read, 1 reading, 2 done

void vmc_name(int i, char *out, int n) // the shared card was VMC/ORBIT.bin until v1.1: used where it is (the
{                                             // catalog server renames its own, tools/nuld_catalog.py)
	char old[64];
	if (game_mc(i) != MC_SHARED) { snprintf(out, n, "VMC/%s.bin", cv[i].serial); return; }
	snprintf(old, sizeof(old), "%s/VMC/ORBIT.bin", src[(int)cv[i].src].root);
	snprintf(out, n, "VMC/%s.bin", !on_catalog(i) && exists(old) ? "ORBIT" : "NULD");
}
void vmc_file(int i, char *out, int n) // the launcher's path to it
{
	char name[40];
	vmc_name(i, name, sizeof(name));
	snprintf(out, n, "%s/%s", src[(int)cv[i].src].root, name);
}


volatile int vmc_busy;

static void *vmc_remote(int i, const char *what, int *size) // GET /vmc/<card>/<what> from the catalog
{
	vmc_busy = 1; // set before ra_launching is read: launch either sees it busy or this sees the launch
	if (ra_launching) return vmc_busy = 0, NULL; // no new socket once a launch takes the network down (#70)
	char name[40], path[160], *buf = net_res == 0 ? malloc(256 << 10) : NULL, *out = NULL; // network up at boot
	int body, len;
	vmc_name(i, name, sizeof(name)); // "VMC/<serial>.bin"
	snprintf(path, sizeof(path), "/vmc/%.*s/%s", (int)strlen(name) - 8, name + 4, what);
	for (char *s = path; *s; s++)
		if (*s == ' ') memmove(s + 3, s + 1, strlen(s)), memcpy(s, "%20", 3); // save names may hold spaces
	FILE *lf = fopen(LOG_TXT, "a"); // before the request: a hang here shows as the last line (v1.2.6 froze once)
	if (lf) fprintf(lf, "nuld vmc remote: %s (network %d)\n", path, net_res), fclose(lf);
	int st = buf ? http_get(set_get(&cfg, "juegos", "servidor"), 18290, path, buf, 256 << 10, &body, &len) : -1;
	if (st == 200 && (out = memalign(64, len + 1))) memcpy(out, buf + body, len), out[len] = 0, *size = len;
	if ((lf = fopen(LOG_TXT, "a"))) fprintf(lf, "nuld vmc remote: %s -> %d, %d bytes\n", path, st, out ? len : 0), fclose(lf);
	free(buf);
	vmc_busy = 0;
	return out;
}

void vmc_load(int i) // icon thread
{
	static vmc_ent e[MAXDIR];
	char path[64];
	int n = 0;
	if (on_catalog(i)) { // on the server: its catalog lists the card (phase 20; phase 17 did not read it)
		char *t = vmc_remote(i, "list", &n), *l = t, *nl;
		for (n = 0; l && *l && n < MAXDIR; l = nl ? nl + 1 : l + strlen(l)) {
			if ((nl = strchr(l, '\n'))) *nl = 0;
			char *tab = strchr(l, '\t');
			unsigned mode, b[8];
			if (!tab || tab - l > 32 || sscanf(tab + 1, "%u\t%2x%2x%2x%2x%2x%2x%2x%2x", &mode, &b[0], &b[1], &b[2], &b[3],
			                                   &b[4], &b[5], &b[6], &b[7]) != 9)
				continue;
			memset(&e[n], 0, sizeof(e[n]));
			memcpy(e[n].name, l, tab - l);
			e[n].mode = mode;
			for (int k = 0; k < 8; k++) e[n].modified[k] = b[k];
			n++;
		}
		free(t);
		snprintf(path, sizeof(path), "server");
	} else {
		vmc_file(i, path, sizeof(path));
		n = vmc_list(path, e, MAXDIR);
	}
	sceMcTblGetDir *d = n > 0 ? calloc(n, sizeof(sceMcTblGetDir)) : NULL;
	for (int k = 0; d && k < n; k++) {
		memcpy(d[k].EntryName, e[k].name, 32);
		d[k].AttrFile = e[k].mode;
		memcpy(&d[k]._Modify, e[k].modified, 8); // same 8-byte layout as sceMcStDateTime
	}
	vdir[i] = d, vmc_n[i] = d || n <= 0 ? n : 0;
	printf("vmc %s: %d entries\n", path, n);
}

typedef struct { const sceMcTblGetDir *d; int n, port; } dirlist; // port 2 = the virtual card
static int save_lists(int i, dirlist *l) // where entry i's saves live
{
	if (uses_vmc(i)) { l[0].d = vdir[i], l[0].n = vmc_n[i], l[0].port = 2; return 1; }
	for (int p = 0; p < 2; p++) l[p].d = mcdir[p], l[p].n = mcn[p], l[p].port = p;
	return 2;
}

static u64 when(const sceMcStDateTime *t)
{
	return (u64)t->Year << 40 | (u64)t->Month << 32 | (u64)t->Day << 24 | t->Hour << 16 | t->Min << 8 | t->Sec;
}

const char *newest_save(int i, int *port) // the save save_info describes, or NULL
{
	const sceMcTblGetDir *best = NULL;
	dirlist l[2];
	for (int k = save_lists(i, l) - 1; k >= 0; k--)
		for (int j = 0; j < l[k].n; j++) {
			const sceMcTblGetDir *e = &l[k].d[j];
			if (!(e->AttrFile & MC_ATTR_SUBDIR) || !strstr((const char *)e->EntryName, cv[i].serial)) continue;
			if (!best || when(&e->_Modify) > when(&best->_Modify)) best = e, *port = l[k].port;
		}
	return best ? (const char *)best->EntryName : NULL;
}

int save_info(int i, char *line1, char *line2, int n) // returns the save count; vmc_state[i] == 2 if virtual
{
	int count = 0, port = -1, m = game_mc(i), vm = uses_vmc(i);
	dirlist l[2];
	for (int k = save_lists(i, l) - 1; k >= 0; k--)
		for (int j = 0; j < l[k].n; j++)
			count += (l[k].d[j].AttrFile & MC_ATTR_SUBDIR) && strstr((const char *)l[k].d[j].EntryName, cv[i].serial);
	const char *v = m == MC_SHARED ? _("SHARED VIRTUAL") : _("PER-GAME VIRTUAL");
	if (cv[i].kind == K_PS2 && src[(int)cv[i].src].type == SRC_MMCE && m == MC_GAME)
		snprintf(line1, n, _("MMCE memory card")), snprintf(line2, n, _("SWITCHES TO GAME CARD ON PLAY"));
	else if (vm && on_catalog(i)) // phase 17: its card is on the server, not read here
		snprintf(line1, n, _("Virtual memory card")), snprintf(line2, n, _("ON THE SERVER"));
	else if (vm && vmc_n[i] < 0) snprintf(line1, n, _("Virtual memory card")), snprintf(line2, n, _("CREATED ON FIRST PLAY (8 MB)"));
	else if (!vm && mcn[0] < 0 && mcn[1] < 0) snprintf(line1, n, _("No memory card")), snprintf(line2, n, _("INSERT A CARD (MC1/MC2)"));
	else if (!count) snprintf(line1, n, _("No saves")), snprintf(line2, n, "%s", vm ? v : _("NO CARD IN MC1/MC2"));
	else {
		const sceMcStDateTime *bd = NULL;
		const char *name = newest_save(i, &port);
		for (int k = save_lists(i, l) - 1; k >= 0; k--)
			for (int j = 0; j < l[k].n; j++)
				if ((const char *)l[k].d[j].EntryName == name) bd = &l[k].d[j]._Modify;
		snprintf(line1, n, "%d save%s", count, count > 1 ? "s" : "");
		if (vm) snprintf(line2, n, "%s · %02d/%02d/%04d", m == MC_SHARED ? _("SHARED") : "VIRTUAL", bd->Day, bd->Month, bd->Year);
		else snprintf(line2, n, "MEMORY CARD %d · %02d/%02d/%04d", port + 1, bd->Day, bd->Month, bd->Year); // ponytail: JST
	}
	return count;
}

// ---- 3D save icons (phase 9): newest save's icon.sys + list icon, loaded by the icon thread on first selection ----
icon *gicon[MAXC];
volatile char gicon_state[MAXC]; // 0 not asked, 1 loading, 2 done (gicon NULL if it failed)
volatile int icon_want = -1;
int icon_sema = -1;

void *mc_read(int port, const char *path, int *size) // whole file, 64-aligned; NULL if missing
{
	int fd, n, r;
	mcOpen(port, 0, path, FIO_O_RDONLY); // the IOP's mode bits: newlib's O_RDONLY is 0, and mcRead then gives -5
	mcSync(0, NULL, &fd);
	if (fd < 0) return NULL;
	mcSeek(fd, 0, SEEK_END);
	mcSync(0, NULL, &n);
	mcSeek(fd, 0, SEEK_SET);
	mcSync(0, NULL, &r);
	void *buf = n > 0 && n < (2 << 20) ? memalign(64, (n + 63) & ~63) : NULL;
	if (buf) {
		mcRead(fd, buf, n);
		mcSync(0, NULL, &r);
		if (r != n) free(buf), buf = NULL;
	}
	mcClose(fd);
	mcSync(0, NULL, &r);
	*size = n;
	return buf;
}

static void *save_read(int i, int port, const char *dir, const char *file, int *size) // physical card or VMC
{
	char path[128], card[64];
	if (port < 2) return snprintf(path, sizeof(path), "/%s/%s", dir, file), mc_read(port, path, size);
	if (on_catalog(i)) return snprintf(path, sizeof(path), "file/%s/%s", dir, file), vmc_remote(i, path, size);
	vmc_file(i, card, sizeof(card));
	snprintf(path, sizeof(path), "%s/%s", dir, file);
	return vmc_read(card, path, size);
}

icon *load_icon(int i)
{
	int port, n;
	char name[65];
	const char *dir = newest_save(i, &port);
	if (!dir) return NULL;
	unsigned char *sys = save_read(i, port, dir, "icon.sys", &n), *ico = NULL;
	icon *ic = calloc(1, sizeof(icon));
	int ok = ic && sys && icon_sys_parse(sys, n, ic, name, sizeof(name));
	if (ok) {
		ico = save_read(i, port, dir, name, &n);
		ok = ico && icon_parse(ico, n, ic);
	}
	free(sys), free(ico);
	if (!ok) {
		printf("icon %s: %s not loaded (icon.sys or its list icon missing or invalid)\n", cv[i].serial, dir);
		free(ic);
		return NULL;
	}
	if (ic->tex) SyncDCache(ic->tex, ic->tex + 128 * 128); // gfx_mesh DMAs it
	printf("icon %s: %s/%s, %d vertices, %d shapes\n", cv[i].serial, dir, name, ic->nv, ic->shapes);
	return ic;
}

// ---- In Game Reset (phase 12): the NULD Neutrino fork reboots through rom0:OSDSYS, and FMCB autoboots
// mc?:/BOOT/NULD.ELF (boot.c, embedded here), which runs the launcher NULD.CNF next to it names (phase 19: the
// home, wherever it is). The icon thread (the libmc owner) installs both, rewriting each only when it differs ----
extern unsigned char boot_elf[];
extern unsigned int size_boot_elf;
volatile int stub_install, stub_new;  // install wanted; just written (toast)

int mc_write(int port, const char *path, const void *data, int n) // whole file; 1 if every byte went
{
	int r, fd;
	void *buf = memalign(64, (n + 63) & ~63);
	if (!buf) return 0;
	memcpy(buf, data, n);
	mcDelete(port, 0, path), mcSync(0, NULL, &r);
	mcOpen(port, 0, path, FIO_O_WRONLY | FIO_O_CREAT);
	mcSync(0, NULL, &fd);
	r = -1;
	if (fd >= 0) mcWrite(fd, buf, n), mcSync(0, NULL, &r), mcClose(fd), mcSync(0, NULL, &fd);
	free(buf);
	return r == n;
}

// 1 if written now, 0 already that (or absent and !create), -1 failed
static int stub_file(int port, const char *path, const void *data, int size, int create)
{
	int n;
	u8 *old = mc_read(port, path, &n);
	int same = old && n == size && !memcmp(old, data, n);
	free(old);
	if (same || (!old && !create)) return 0;
	int ok = mc_write(port, path, data, size);
	printf("boot stub to mc%d:%s: %s\n", port, path, ok ? "ok" : "FAILED");
	return ok ? 1 : -1;
}

int stub_write(int port) // 1 if mc<port>:/BOOT/NULD.ELF is this launcher's stub (already, or written now)
{
	int r;
	char cnf[160];
	mcMkDir(port, 0, "/BOOT"), mcSync(0, NULL, &r);
	stub_file(port, "/BOOT/ORBIT.ELF", boot_elf, size_boot_elf, 0); // ORBIT's (until v1.1): updated only where it is
	r = stub_file(port, "/BOOT/NULD.ELF", boot_elf, size_boot_elf, 1);
	if (r > 0) stub_new = 1;
	if (usb) // the home is up, so self_arg0 names it (D5); the stub reads one line
		stub_file(port, "/BOOT/NULD.CNF", cnf, snprintf(cnf, sizeof(cnf), "home = %s\n", self_arg0), 1);
	return r >= 0;
}

static void install_stub(void)
{
	int port = -1;
	for (int p = 0; p < 2 && port < 0; p++) // a card that already has BOOT/ (OSDMenu, FMCB), else the first card
		for (int i = 0; i < mcn[p]; i++)
			if (mcdir[p][i].AttrFile & MC_ATTR_SUBDIR && !strcmp((const char *)mcdir[p][i].EntryName, "BOOT")) port = p;
	for (int p = 0; p < 2 && port < 0; p++)
		if (mcn[p] >= 0) port = p;
	if (port >= 0) stub_write(port); // no memory card: no way back from a game (the launcher still works)
}

int stub_home(void) // the home moved (homemove_io.c): NULD.CNF from self_arg0 on each card; a bit per card that has it
{
	char cnf[160];
	int n = snprintf(cnf, sizeof(cnf), "home = %s\n", self_arg0), ok = 0;
	install_stub(); // the stub and its NULD.CNF on the card it goes to
	for (int p = 0; p < 2; p++) {
		if (mcn[p] < 0) continue;
		stub_file(p, "/BOOT/NULD.CNF", cnf, n, 0); // the other card's too, where it has one
		int k;
		char *b = mc_read(p, "/BOOT/NULD.CNF", &k);
		ok |= (b && k == n && !memcmp(b, cnf, n)) << p;
		free(b);
	}
	return ok;
}


u8 icon_stack[0x10000] __attribute__((aligned(16)));
void icon_thread(void *arg) // the only libmc user after the boot scan; woken by the render thread
{
	(void)arg;
	for (;;) {
		WaitSema(icon_sema);
		if (stub_install) stub_install = 0, install_stub(); // phase 12, first job after boot
		wiz_job();
		if (state_dirty && usb) { // the chosen view, for the next boot (phase 10)
			state_dirty = 0;
			FILE *f = fopen(STATE_INI, "w");
			if (f) fprintf(f, "; NULD - estado de la interfaz (lo escribe el launcher)\n[ui]\nvista = %s\n",
			               view_key[view]), fclose(f);
		}
		int i = icon_want, port;
		if (i < 0) continue;
		if (on_catalog(i) && uses_vmc(i) && ra_sema >= 0) { // on the server and the achievements worker is up: it
			if (!vmc_state[i]) vmc_net_ask(i);                // reads the card over HTTP; no worker: the path below
			continue;
		}
		if (uses_vmc(i) && !vmc_state[i]) vmc_state[i] = 1, vmc_load(i), vmc_state[i] = 2; // phase 14
		if (gicon_state[i] || (uses_vmc(i) && vmc_state[i] != 2) || !newest_save(i, &port)) continue;
		gicon_state[i] = 1;
		gicon[i] = load_icon(i);
		gicon_state[i] = 2;
	}
}
