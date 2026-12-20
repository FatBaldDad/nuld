#include "games.h"
#include "settings.h"
#include "config.h"

int fx_read(void *ctx, unsigned lba, void *buf, unsigned n) // 64-bit seek: ISOs are up to 8 GB
{
	int fd = *(int *)ctx;
	return fileXioLseek64(fd, (s64)lba * 2048, FIO_SEEK_SET) >= 0 && fileXioRead(fd, buf, n) == (int)n;
}

static int fx_raw(void *ctx, uint64_t off, void *buf, unsigned n) // a ZSO's own bytes (its last sector may be short)
{
	int fd = *(int *)ctx;
	return fileXioLseek64(fd, off, FIO_SEEK_SET) >= 0 && fileXioRead(fd, buf, n) > 0;
}

iso_read_fn img_reader(int *fd, zso *z, void **ctx) // an open ISO or ZSO, read as the ISO (iso.h)
{
	if (zso_open(z, fx_raw, fd)) return *ctx = z, zso_read;
	return *ctx = fd, fx_read;
}

// VCD (POPStarter): a 1 MB header, then the disc's raw 2352-byte Mode 2 sectors, data 24 bytes in (cue2pops layout;
// sources.md E). ponytail: Mode 2 assumed; Mode 1 PS1 data tracks would need offset 16
static int vcd_read(void *ctx, unsigned lba, void *buf, unsigned n)
{
	int fd = *(int *)ctx;
	for (unsigned k = 0; k * 2048 < n; k++) {
		unsigned part = n - k * 2048 < 2048 ? n - k * 2048 : 2048;
		if (fileXioLseek64(fd, 0x100000 + (s64)(lba + k) * 2352 + 24, FIO_SEEK_SET) < 0 ||
		    fileXioRead(fd, (u8 *)buf + k * 2048, part) != (int)part) return 0;
	}
	return 1;
}

static int has_ext(const char *name, const char *ext) // ".iso" takes a ".zso" too (zso.h: the ISO inside)
{
	int n = strlen(name), e = strlen(ext);
	return n > e && (!strcasecmp(name + n - e, ext) || (!strcmp(ext, ".iso") && !strcasecmp(name + n - e, ".zso")));
}

int udpfs_cat; // [juegos] servidor set: udpfs games come from its catalog (phase 17), else udpfs is mounted (#10)
int on_catalog(int i) { return src[(int)cv[i].src].type == SRC_UDPFS && udpfs_cat; }

static int count_dir(const char *root, const char *dir, const char *ext)
{
	char path[64];
	struct dirent *e;
	int n = 0;
	snprintf(path, sizeof(path), "%s/%s", root, dir);
	DIR *d = opendir(path);
	while (d && (e = readdir(d))) n += ext ? has_ext(e->d_name, ext) : e->d_name[0] != '.';
	if (d) closedir(d);
	return n;
}

unsigned src_want; // config [juegos] origen (phase 14)

static int scan_dir(int s, int k, int n) // ISOs (k 0 DVD, 1 CD) or VCDs (2 POPS, the USB only) of source s from cv[n]
{
	static const char *dirs[3] = {"DVD", "CD", "POPS"};
	struct dirent *e;
	char path[300], raw[16];
	snprintf(path, sizeof(path), "%s/%s", src[s].root, dirs[k]);
	DIR *d = opendir(path);
	while (d && (e = readdir(d)) && n < MAXC) {
		int ps1 = k == 2;
		if (!has_ext(e->d_name, ps1 ? ".vcd" : ".iso")) continue;
		snprintf(cv[n].path, sizeof(cv[n].path), "%s/%s", dirs[k], e->d_name);
		snprintf(path, sizeof(path), "%s/%s", src[s].root, cv[n].path);
		int fd = fileXioOpen(path, FIO_O_RDONLY);
		static zso z;
		void *ctx = &fd;
		iso_read_fn rd = fd < 0 ? NULL : ps1 ? vcd_read : img_reader(&fd, &z, &ctx);
		int ok = rd && iso_serial(rd, ctx, ps1, raw); // SYSTEM.CNF; the OPL name after
		if (fd >= 0) fileXioClose(fd);
		if (!ok) ok = name_serial(e->d_name, raw);
		done_n++;
		if (!ok && !ps1) { printf("%s: no PS2 SYSTEM.CNF nor OPL serial in the name, skipped\n", path); continue; }
		memset(cv[n].serial, 0, sizeof(cv[n].serial));
		if (ok) serial_dash(raw, cv[n].serial); // a PS1 game without one is still listed, without covers
		iso_title(e->d_name, cv[n].title, sizeof(cv[n].title));
		cv[n].kind = ps1 ? K_PS1 : K_PS2, cv[n].cd = k == 1, cv[n].src = s;
		n++;
	}
	if (d) closedir(d);
	return n;
}

// phase 17: the games of the server's catalog (tools/nuld_catalog.py on [juegos] servidor, HTTP 18290), read with
// the launcher's own network: udpfs is not mounted, so covers and achievements keep working for them
const char *net_err(int r) // a NET_ERR_* or an HTTP status, in words (#4: the SELECT overlay)
{
	static char http[16];
	switch (r) {
	case NET_ERR_MODULES: return _("network drivers");
	case NET_ERR_LINK: return _("cable not detected");
	case NET_ERR_DHCP: return _("no DHCP answer");
	case NET_ERR_DNS: return "DNS";
	case NET_ERR_CONNECT: return _("connection failed");
	case NET_ERR_TLS: return "TLS";
	case NET_ERR_PROTO: return _("bad response");
	case NET_ERR_BUSY: return _("the adapter belongs to UDPBD");
	}
	return snprintf(http, sizeof(http), "HTTP %d", r), http;
}
int net_res = 1; // net_ready's result, for the log; 1: not tried (declared above vmc_remote)
int net_ready(void) // loader thread: the network up once, for the covers and the achievements; 0 or NET_ERR_*
{
	int r = net_res;
	// no link yet is not final: the next user (covers, achievements, update) waits for it again (#37)
	if (r == 1 || r == NET_ERR_LINK)
		net_res = r = net_up(set_get(&cfg, "red", "ip"), set_get(&cfg, "red", "mascara"),
		                     set_get(&cfg, "red", "puerta"), set_get(&cfg, "red", "dns"));
	return r;
}
static int catalog_load(int s, int n)
{
	const char *host = set_get(&cfg, "juegos", "servidor"), *why = NULL;
	static char detail[192];
	int body, len, max = 256 << 10, got = 0, r = 0;
	char *buf = malloc(max);
	if (!buf || (r = net_ready()) < 0)
		snprintf(detail, sizeof(detail), _("No network (%s): the server's game catalog was not read"), net_err(r)), why = detail;
	else if ((r = http_get(host, 18290, "/catalog", buf, max - 1, &body, &len)) != 200)
		snprintf(detail, sizeof(detail), _("The catalog at %s:18290 did not answer (%s): nuld_catalog.py running? (none: empty servidor)"),
		         host, net_err(r)), why = detail;
	else {
		char *p = buf + body;
		cat_ent e;
		src_udpfs_ip(NDIR, net_ip()); // the game's ministack: our address now (fixed or the lease)
		buf[body + len] = 0;
		while (n < MAXC && catalog_next(&p, &e)) {
			int app = !strncmp(e.path, "APPS/", 5); // the server's apps: path URL-quoted, size for the download
			if (!app && (!strcmp(e.serial, "-") || strlen(e.serial) != 11)) continue; // as scan_dir: no serial, not listed
			entry *c = &cv[n++];
			memset(c, 0, sizeof(*c));
			snprintf(c->path, sizeof(c->path), "%s", e.path);
			snprintf(c->title, sizeof(c->title), "%s", e.title);
			if (!app) serial_dash(e.serial, c->serial);
			if (strlen(e.hash) == 32) snprintf(c->hash, sizeof(c->hash), "%s", e.hash);
			c->kind = app ? K_APP : K_PS2, c->cd = !strncmp(e.path, "CD/", 3), c->src = s, c->size = e.size;
			done_n++, total_n++, got++; // the server's games are known only now: the splash's total grows with them
		}
	}
	free(buf);
	printf("catalog %s: %d games%s%s\n", host, got, why ? ", " : "", why ? why : "");
	if (why && !src_why) src_why = why;
	if (why) src_err[SRC_UDPFS] = why;
	return n;
}

typedef struct { int s, n; } hdl_ctx;
static void hdl_add(void *p, const char *part, const char *title, const char *startup) // one HD Loader game
{
	hdl_ctx *c = p;
	if (c->n >= MAXC || strlen(startup) != 11) return; // "SLUS_213.76"
	entry *e = &cv[c->n++];
	snprintf(e->path, sizeof(e->path), "%s", part);
	snprintf(e->title, sizeof(e->title), "%s", *title ? title : part);
	serial_dash(startup, e->serial);
	e->kind = K_PS2, e->src = c->s;
	done_n++, total_n++; // as the catalog: not counted beforehand
}

static int by_title(const void *a, const void *b) // then by source
{
	const entry *x = a, *y = b;
	int c = strcasecmp(x->title, y->title);
	return c ? c : x->src - y->src;
}

// phase 19: the home's own games are listed when its kind is a source ([juegos] origen); an APA home is the hdd row
static int home_games(void) { return src_want & 1u << (src[0].type == SRC_HDL ? SRC_HDD : src[0].type); }
// PS1 only with the home on the USB as mass0: (POPStarter finds its VCD from a mass: argv[0]; D6)
static int ps1_home(void) { return src[0].type == SRC_USB && !strcmp(homedev, "mass0:"); }

void load_games(void) // PS2 ISOs of every source, PS1 VCDs and apps of the USB: serial, title, covers
{
	static ini cfg_app; // APPS/<dir>/title.cfg: "title=" and "boot=" (OPL)
	struct dirent *e;
	char path[300];
	int n = 1; // cv[0]: the disc drive, filled in by the disc thread
	cv[0].kind = K_DISC, cv[0].disc = D_NONE;
	snprintf(cv[0].title, sizeof(cv[0].title), _("No disc"));
	total_n = (ps1_home() ? count_dir(homedev, "POPS", ".vcd") : 0) + count_dir(homedev, "APPS", NULL);
	for (int s = 0; s < nsrc; s++)
		if (src[s].type != SRC_HDL && !(src[s].type == SRC_UDPFS && udpfs_cat) && (s || home_games()))
			total_n += count_dir(src[s].root, "DVD", ".iso") + count_dir(src[s].root, "CD", ".iso");
	for (int s = 0; s < nsrc; s++) {
		if (src[s].type == SRC_HDL && (s || home_games())) { // an APA home (pfs0:): its HD Loader games
			hdl_ctx c = {s, n};
			src_hdl_scan(hdl_add, &c);
			n = c.n;
		} else if (src[s].type == SRC_UDPFS && udpfs_cat)
			n = catalog_load(s, n);
		else if (src[s].type != SRC_HDL && (s || home_games())) // src[0] is the home: its PS2 games only if it is a source
			n = scan_dir(s, 1, scan_dir(s, 0, n));
	}
	if (ps1_home()) { // PS1: POPStarter reads mass:
		int n0 = n;
		n = scan_dir(0, 2, n);
		static char apps[16384]; // the titles POPS installers write in OPL's conf_apps.cfg (#26)
		snprintf(path, sizeof(path), "%s/conf_apps.cfg", homedev);
		FILE *f = n > n0 ? fopen(path, "r") : NULL;
		if (f) {
			apps[fread(apps, 1, sizeof(apps) - 1, f)] = 0, fclose(f);
			for (int i = n0; i < n; i++) pops_title(apps, strrchr(cv[i].path, '/') + 1, cv[i].title, sizeof(cv[i].title));
		}
	}
	snprintf(path, sizeof(path), "%s/APPS", homedev);
	DIR *d = opendir(path);
	while (d && (e = readdir(d)) && n < MAXC) {
		if (e->d_name[0] == '.') continue;
		done_n++;
		if (has_ext(e->d_name, ".elf")) { // a loose ELF: titled by its name
			snprintf(cv[n].path, sizeof(cv[n].path), "APPS/%s", e->d_name);
			iso_title(e->d_name, cv[n].title, sizeof(cv[n].title));
		} else { // a folder with title.cfg
			snprintf(path, sizeof(path), "%s/APPS/%s/title.cfg", homedev, e->d_name);
			if (!ini_load(&cfg_app, path) || !*ini_get(&cfg_app, "", "boot", "")) continue;
			snprintf(cv[n].path, sizeof(cv[n].path), "APPS/%s/%s", e->d_name, ini_get(&cfg_app, "", "boot", ""));
			snprintf(cv[n].title, sizeof(cv[n].title), "%s", ini_get(&cfg_app, "", "title", e->d_name));
		}
		cv[n].kind = K_APP, cv[n].src = 0;
		n++;
	}
	if (d) closedir(d);
	qsort(cv + 1, n - 1, sizeof(entry), by_title); // readdir order is the FAT order; the disc stays first
	ncv = n;
}

// SELECT overlay (#4): every wanted source, up with its entries or why not, then the network
int status_text(char *b, int max)
{
	int k = 0;
	for (int t = 0; t < SRC_N && k < max; t++) {
		if (t == SRC_HDL || !(src_want & 1u << t)) continue; // hdl is the HDD row (src_mask sets both)
		int up = 0, games = 0;
		for (int j = 0; j < nsrc; j++)
			if (src[j].type == t || (t == SRC_HDD && src[j].type == SRC_HDL)) {
				up = 1;
				for (int i = 0; i < ncv; i++) games += cv[i].src == j && cv[i].kind != K_DISC;
			}
		if (src_err[t]) k += snprintf(b + k, max - k, "%-7s %s\n", src_label[t], src_err[t]);
		else if (up) k += snprintf(b + k, max - k, _("%-7s OK, %d games\n"), src_label[t], games);
		else k += snprintf(b + k, max - k, _("%-7s not found\n"), src_label[t]);
	}
	if (k < max && usb && !ps1_home()) k += snprintf(b + k, max - k, _("PS1     need NULD on the USB\n")); // phase 19
	const char *ip = set_get(&cfg, "red", "ip");
	if (k >= max) return max - 1;
	if (net_busy) k += snprintf(b + k, max - k, _("NETWORK Neutrino's (UDPBD / UDPFS), IP %s\n"), ip);
	else if (net_res == 1) k += snprintf(b + k, max - k, _("NETWORK not used\n"));
	else if (net_res < 0) k += snprintf(b + k, max - k, _("NETWORK %s\n"), net_err(net_res));
	else k += snprintf(b + k, max - k, _("NETWORK %s (%s)\n"), net_ip(), strcasecmp(ip, "dhcp") ? _("fixed") : "DHCP");
	return k < max ? k : max - 1;
}
