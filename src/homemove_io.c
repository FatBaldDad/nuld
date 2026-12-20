// Moving the home, the I/O (the plan is homemove.c). The icon thread runs it as a setup-panel job (wizard.c):
// it is the libmc owner, and NULD.CNF is on a memory card. Never moves: every file is copied, read back and
// compared (size and CRC-32); one that does not match is removed. A file already there with the same CRC is
// skipped, so running it again resumes. Any error stops it before NULD.CNF changes: the old home keeps working.
// No renames: in PCSX2, bdmfs_fatfs lost directory entries (and leaked their clusters) after a few dozen
// write-then-rename pairs in one folder, so every file is written under its own name.
// The free space cannot be asked first (bdmfs_fatfs has no devctl for it, and growing a file with lseek failed
// half way in PCSX2, leaking clusters): a write that fails undoes what this run made, as if it had not started.
#include "launcher.h"
#include "homemove.h"
#include "homeroot.h"
#include "launch.h"
#include "saves.h"
#include "wizard.h"

volatile long long hm_done, hm_total; // bytes of the copy so far / in all (icon thread; the panel's bar)
volatile int hm_phase;                // 1 checking, 2 copying (the panel's text)
char hm_cur[64];                      // the file being copied (the panel shows it; a torn name lasts one frame)
int hm_old_m = -1;                    // the old copy's medium (nuld/oldhome.txt; loader at boot, icon thread)
char hm_old_rel[128];                 // its launcher.elf, "" if it was not on that medium

#define BUF (256 << 10)
static char *buf;
static char err[100];             // what stopped the copy
static int nfile, nskip, nbak;
static const char *droot;         // the target ("mx4sio0:")
static hm_plan plan;
static int full;                  // a write failed: the target is full (or gone)

// what this run made on the target, undone when it fills up: 'd' a folder, 'f' a file, 'b' a file whose old
// version became .bak. ponytail: one malloc per entry; a home of thousands of covers is a few hundred KB
static struct made { char kind, path[]; } **made;
static int nmade, made_max;
static void made_add(char kind, const char *path)
{
	if (nmade == made_max) {
		void *m = realloc(made, (made_max ? made_max * 2 : 256) * sizeof(*made));
		if (!m) return;
		made = m, made_max = made_max ? made_max * 2 : 256;
	}
	struct made *e = malloc(sizeof(*e) + strlen(path) + 1);
	if (e) e->kind = kind, strcpy(e->path, path), made[nmade++] = e;
}
static int raw_copy(const char *src, const char *dst, long long size, int count);
static long long fsize(const char *path, int *dir);
static void undo(void) // newest first: files, then their folders
{
	while (nmade > 0) {
		struct made *e = made[--nmade];
		char bak[310];
		if (e->kind == 'd') fileXioRmdir(e->path);
		else if (e->kind == 'f') fileXioRemove(e->path);
		else if (snprintf(bak, sizeof(bak), "%s.bak", e->path), raw_copy(bak, e->path, fsize(bak, NULL), 0)) fileXioRemove(bak);
		free(e);
	}
}
static void made_clear(void) { while (nmade > 0) free(made[--nmade]); }

static void sum(const char *fmt, ...)
{
	if (w_nsum >= (int)(sizeof(w_sum) / sizeof(w_sum[0]))) return;
	va_list a;
	va_start(a, fmt);
	vsnprintf(w_sum[w_nsum], sizeof(w_sum[0]), fmt, a);
	va_end(a);
	w_nsum++;
}

static long long fsize(const char *path, int *dir) // -1 if missing
{
	iox_stat_t st;
	if (fileXioGetStat(path, &st) < 0) return -1;
	if (dir) *dir = FIO_S_ISDIR(st.mode);
	return (long long)st.hisize << 32 | st.size;
}

static int mounted(const char *root, int quarters)
{
	char p[16];
	snprintf(p, sizeof(p), "%s/", root);
	for (int t = 0;; t++) {
		int fd = fileXioDopen(p);
		if (fd >= 0) return fileXioDclose(fd), 1;
		if (t >= quarters) return 0;
		usleep(250000);
	}
}

// root + rel (a file or a folder) and everything under it, folders before their files: fn(rel, dir, size). 0 stops
static int walk(const char *root, char *rel, int n, int (*fn)(const char *rel, int dir, long long size))
{
	char p[300];
	int dir = 0;
	snprintf(p, sizeof(p), "%s%s", root, rel);
	long long s = fsize(p, &dir);
	if (s < 0) return 1; // not there (no APPS/): nothing to copy
	if (!fn(rel, dir, dir ? 0 : s)) return 0;
	if (!dir) return 1;
	int fd = fileXioDopen(p), ok = fd >= 0, l = strlen(rel);
	static iox_dirent_t e; // one walk at a time (the icon thread); the name is copied before recursing
	if (!ok) return snprintf(err, sizeof(err), _("Cannot read %s"), p), 0;
	while (ok && fileXioDread(fd, &e) > 0) {
		if (hm_skip(e.name) || l + 1 + (int)strlen(e.name) >= n) continue;
		snprintf(rel + l, n - l, "/%s", e.name);
		ok = walk(root, rel, n, fn);
		rel[l] = 0;
	}
	fileXioDclose(fd);
	return ok;
}

static int plan_one(const char *rel, int dir, long long size)
{
	char d[300];
	if (dir) return 1;
	snprintf(d, sizeof(d), "%s%s", droot, rel);
	hm_add(&plan, size, fsize(d, NULL));
	return 1;
}

static int crc_of(const char *path, long long *n, unsigned *crc) // reads the whole file
{
	int fd = fileXioOpen(path, FIO_O_RDONLY), r = 0;
	*n = 0, *crc = 0;
	if (fd < 0) return printf("home move: open %s: %d\n", path, fd), 0;
	while ((r = fileXioRead(fd, buf, BUF)) > 0) *crc = hm_crc(*crc, buf, r), *n += r;
	fileXioClose(fd);
	if (r) printf("home move: read %s: %d after %lld\n", path, r, *n);
	return r == 0;
}

static int fail(const char *what, const char *path) { return snprintf(err, sizeof(err), "%s: %s", what, path), 0; }

// dst from src, read back and compared; a dst that is not right is removed. count: into the bar. 1 if equal
static int raw_copy(const char *src, const char *dst, long long size, int count)
{
	long long n = 0, dn;
	unsigned crc = 0, dcrc;
	int in = fileXioOpen(src, FIO_O_RDONLY), out = in >= 0 ? fileXioOpen(dst, FIO_O_WRONLY | FIO_O_CREAT | FIO_O_TRUNC, 0666) : -1, r = 0;
	if (in < 0) return fail(_("Cannot read"), src);
	if (out < 0) return printf("home move: open %s for writing: %d\n", dst, out), fileXioClose(in), fail(_("Cannot write"), dst);
	while ((r = fileXioRead(in, buf, BUF)) > 0) {
		if (fileXioWrite(out, buf, r) != r) { r = -2, full = 1; break; } // a full disk shows here
		crc = hm_crc(crc, buf, r), n += r;
		if (count) hm_done += r;
	}
	fileXioClose(in);
	int c = fileXioClose(out);
	full |= c < 0;
	if (r < 0 || c < 0 || n != size) return fileXioRemove(dst), fail(r == -1 ? _("Cannot read") : _("Write failed (full?)"), r == -1 ? src : dst);
	if (!crc_of(dst, &dn, &dcrc) || dn != n || dcrc != crc) {
		printf("home move: %s differs: %lld bytes crc %08x, read back %lld crc %08x\n", dst, n, crc, dn, dcrc);
		return fileXioRemove(dst), fail(_("Copy differs"), dst);
	}
	return 1;
}

static int copy_file(const char *src, const char *dst, long long size)
{
	long long n, dn;
	unsigned crc, dcrc;
	long long dsize = fsize(dst, NULL);
	snprintf(hm_cur, sizeof(hm_cur), "%s", strrchr(src, '/') ? strrchr(src, '/') + 1 : src);
	if (hm_act(size, dsize) == HM_CHECK) { // there already (a resumed copy, or the same file): compare
		if (!crc_of(src, &n, &crc)) return fail(_("Cannot read"), src);
		if (crc_of(dst, &dn, &dcrc) && dn == n && dcrc == crc) return hm_done += size, nskip++, 1;
	}
	if (dsize >= 0 && hm_keep_bak(dst + strlen(droot))) { // the target's own save: kept as .bak first
		char bak[310];
		snprintf(bak, sizeof(bak), "%s.bak", dst);
		if (fsize(bak, NULL) >= 0) return fail(_("Move its .bak away, then retry"), dst);
		if (!raw_copy(dst, bak, dsize, 0)) return 0;
		made_add('b', dst), nbak++;
	}
	// ponytail: any other file the target had (an older NULD there) is overwritten, and undo does not bring it back
	if (!raw_copy(src, dst, size, 1)) return 0;
	if (dsize < 0) made_add('f', dst);
	nfile++;
	return 1;
}

static int copy_one(const char *rel, int dir, long long size)
{
	char s[300], d[300];
	snprintf(s, sizeof(s), "%s%s", homedev, rel), snprintf(d, sizeof(d), "%s%s", droot, rel);
	if (dir && fsize(d, NULL) >= 0) return 1;
	if (dir) return fileXioMkdir(d, 0777) >= 0 ? (made_add('d', d), 1) : fail(_("Cannot write"), d);
	return copy_file(s, d, size);
}

static int drv(int m) { return m == HM_USB || (m == HM_MX4SIO ? drv_mx4sio() : m == HM_HDD ? drv_ata() : drv_ilink()); }

int hm_move(int m) // icon thread: the summary in w_sum; 1 when the new home is ready (restart wanted)
{
	char rel[260], line[160], arg0[128], old_path[128], old_arg0[128];
	int cur = hm_of_src(src[0].type);
	w_nsum = 0, err[0] = 0, nfile = nskip = nbak = full = 0, hm_done = hm_total = 0, hm_phase = 1;
	made_clear();
	memset(&plan, 0, sizeof(plan));
	droot = hm_root[m];
	if (m == cur) return sum(_("NULD is already on %s"), hm_label[m]), 0;
	if (!drv(m)) return sum(m == HM_MX4SIO && !mx4sio_up ? _("MX4SIO and MMCE do not go together") : _("Could not load the %s driver"), hm_label[m]), 0;
	if (!mounted(droot, 12)) return sum(_("%s not found (FAT32 or exFAT)"), hm_label[m]), 0;
	if (!buf && !(buf = memalign(64, BUF))) return sum(_("Not enough memory")), 0;
	// what moves: the tree, then launcher.elf (from wherever it runs: a memory card too)
	for (int i = 0; hm_tree[i]; i++) snprintf(rel, sizeof(rel), "/%s", i ? hm_tree[i] : home_dir), walk(homedev, rel, sizeof(rel), plan_one);
	char esrc[128]; // the running ELF; started from the PC (PCSX2's host:) or an unknown path: the home's own
	snprintf(esrc, sizeof(esrc), "%s", self_path);
	long long elf = fsize(esrc, NULL);
	if (elf <= 0) snprintf(esrc, sizeof(esrc), "%s%s", homedev, HM_ELF), elf = fsize(esrc, NULL);
	if (elf <= 0) return sum(_("Cannot read %s"), self_path), 0;
	snprintf(line, sizeof(line), "%s%s", droot, HM_ELF);
	hm_add(&plan, elf, fsize(line, NULL));
	hm_total = plan.total;
	sum(_("To copy: %d files, %d MB"), plan.files, (int)(plan.total >> 20));
	int need = (int)((hm_room(&plan) + (1 << 20) - 1) >> 20);
	if (need) sum(_("Free space needed on %s: %d MB"), hm_label[m], need);
	hm_phase = 2;
	int ok = 1;
	for (int i = 0; ok && hm_tree[i]; i++) snprintf(rel, sizeof(rel), "/%s", i ? hm_tree[i] : home_dir), ok = walk(homedev, rel, sizeof(rel), copy_one);
	ok = ok && copy_file(esrc, line, elf);
	printf("home move to %s: %s, %d copied, %d there, %d .bak %s\n", droot, ok ? "ok" : "FAILED", nfile, nskip, nbak, err);
	if (!ok && full) { // nothing left behind: the target as it was
		undo();
		return sum(_("Not enough room on %s: %d MB needed"), hm_label[m], need), sum(_("Nothing was left on %s"), hm_label[m]),
		       sum(_("Stopped. NULD stays on %s as it was"), cur >= 0 ? hm_label[cur] : homedev), 0;
	}
	made_clear(); // any other error keeps the checked files: running it again resumes
	if (!ok) return sum("%s", err), sum(_("Stopped. NULD stays on %s as it was"), cur >= 0 ? hm_label[cur] : homedev), 0;
	sum(_("Copied and checked: %d files (%d were there)"), nfile, nskip);
	if (nbak) sum(_("%d saves that differed kept as .bak on %s"), nbak, hm_label[m]);
	// the memory-card stub runs the new home (NULD.CNF); restart_self too. Back to the old one if no card takes it
	snprintf(old_path, sizeof(old_path), "%s", self_path), snprintf(old_arg0, sizeof(old_arg0), "%s", self_arg0);
	hm_arg0(m, arg0, sizeof(arg0));
	snprintf(self_path, sizeof(self_path), "%s", arg0), snprintf(self_arg0, sizeof(self_arg0), "%s", arg0);
	int cards = mcn[0] >= 0 || mcn[1] >= 0, cnf = cards ? stub_home() : 0;
	if (cards && !cnf) {
		snprintf(self_path, sizeof(self_path), "%s", old_path), snprintf(self_arg0, sizeof(self_arg0), "%s", old_arg0);
		return sum(_("ERROR writing BOOT/NULD.CNF: NULD stays on %s"), cur >= 0 ? hm_label[cur] : homedev), 0;
	}
	if (cnf) for (int p = 0; p < 2; p++) if (cnf & 1 << p) sum("mc%d:/BOOT/NULD.CNF: %s", p, arg0);
	if (!cards) sum(_("No memory card: start %s yourself"), arg0);
	// the new home remembers the old copy, to offer deleting it once NULD runs from there
	const char *orel = !strncmp(old_path, homedev, strlen(homedev)) ? old_path + strlen(homedev) : "";
	snprintf(rel, sizeof(rel), "%s/%s/" HM_OLD, droot, home_dir);
	FILE *f = cur >= 0 && hm_old_line(cur, orel, line, sizeof(line)) ? fopen(rel, "wb") : NULL;
	if (f) fputs(line, f), fclose(f);
	sum(_("The copy on %s is kept"), cur >= 0 ? hm_label[cur] : homedev);
	return 1;
}

void hm_boot(int type) // loader thread, after load_config (src[0] not set yet: type is the home's SRC_*)
{
	char p[48], line[160] = "";
	snprintf(p, sizeof(p), "%s/%s/" HM_OLD, homedev, home_dir);
	FILE *f = fopen(p, "rb");
	if (!f) return;
	char *l = fgets(line, sizeof(line), f);
	fclose(f);
	if (!l || !hm_old_parse(line, &hm_old_m, hm_old_rel, sizeof(hm_old_rel)) || hm_old_m == hm_of_src(type))
		hm_old_m = -1, remove(p); // unreadable, or this very medium (moved back): nothing to offer
}

static int rm_tree(const char *path) // files, then the folder; 1 if all went
{
	int dir = 0, ok = 1;
	if (fsize(path, &dir) < 0) return 1;
	if (!dir) return fileXioRemove(path) >= 0;
	int fd = fileXioDopen(path);
	if (fd < 0) return 0;
	char names[16][256]; // ponytail: a folder is read 16 names at a time, then opened again (removing while reading
	for (;;) {           // skips entries); covers/ with 2000 files takes 125 rounds. Local: 4 KB a level of the stack
		int n = 0;
		iox_dirent_t e;
		while (n < 16 && fileXioDread(fd, &e) > 0)
			if (strcmp(e.name, ".") && strcmp(e.name, "..")) snprintf(names[n++], 256, "%s", e.name);
		fileXioDclose(fd);
		if (!n) break;
		int gone = 0;
		for (int i = 0; i < n; i++) {
			char p[300];
			snprintf(p, sizeof(p), "%s/%s", path, names[i]);
			int r = rm_tree(p);
			ok &= r, gone += r;
		}
		if (!gone || (fd = fileXioDopen(path)) < 0) break;
	}
	return ok && fileXioRmdir(path) >= 0;
}

static void forget(void)
{
	char p[48];
	snprintf(p, sizeof(p), "%s/%s/" HM_OLD, homedev, home_dir);
	remove(p), hm_old_m = -1;
}

void hm_old_job(int del) // icon thread: keep the old copy (just forget it) or delete it; the summary in w_sum
{
	int m = hm_old_m, ok = 1;
	char p[300];
	w_nsum = 0;
	if (m < 0) return;
	if (!del) return forget(), sum(_("The copy on %s is kept"), hm_label[m]);
	if (!drv(m) || !mounted(hm_root[m], 12)) return sum(_("%s not found (FAT32 or exFAT)"), hm_label[m]);
	for (int i = 0; hm_tree[i]; i++) {
		snprintf(p, sizeof(p), "%s/%s", hm_root[m], i ? hm_tree[i] : "nuld");
		if (!hm_delete_ok(hm_tree[i]) || !strcasecmp(p, COVERS)) continue; // [portadas] carpeta may keep them there
		snprintf(hm_cur, sizeof(hm_cur), "%s", p);
		ok &= rm_tree(p);
	}
	if (*hm_old_rel) snprintf(p, sizeof(p), "%s%s", hm_root[m], hm_old_rel), ok &= rm_tree(p);
	printf("home move: old copy on %s %s\n", hm_root[m], ok ? "deleted" : "partly deleted");
	if (!ok) return sum(_("Some files on %s could not be deleted"), hm_label[m]);
	forget();
	sum(_("NULD's copy on %s deleted"), hm_label[m]);
	sum(_("VMC/ stays: the saves of the games on %s"), hm_label[m]);
}
