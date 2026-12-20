// Moving the home, the I/O (the plan is homemove.c). The icon thread runs it as a setup-panel job (wizard.c):
// it is the libmc owner, and NULD.CNF is on a memory card. Never moves: every file is copied, read back and
// compared (size and CRC-32); one that does not match is removed. A file already there with the same CRC is
// skipped, so running it again resumes. Any error stops it before NULD.CNF changes: the old home keeps working.
// No renames: in PCSX2, bdmfs_fatfs lost directory entries (and leaked their clusters) after a few dozen
// write-then-rename pairs in one folder, so every file is written under its own name.
// The free space cannot be asked first (bdmfs_fatfs has no devctl for it, and growing a file with lseek failed
// half way in PCSX2, leaking clusters): a write that fails undoes what this run made, as if it had not started.
// Everything it does goes to launcher.txt through ra_log (the console has no printf): each file's size and time,
// and a mismatch's sizes, CRCs and where it differs, which the summary shows too.
#include "launcher.h"
#include "homemove.h"
#include "homeroot.h"
#include "launch.h"
#include "ra.h"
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
static char mis[2][100];          // a mismatch's numbers, for the summary ("" none)
static int nfile, nskip;
static const char *droot;         // the target ("mx4sio0:")
static hm_plan plan;
static int full;                  // a write failed: the target is full (or gone)

// COP0.Count (clock() runs short on the EE), widened to 64 bits: called at least once per chunk, well within its
// 14.5 s wrap
static unsigned long long cyc(void)
{
	static unsigned last;
	static unsigned long long acc;
	unsigned c;
	__asm__ volatile("mfc0 %0, $9" : "=r"(c));
	acc += c - last, last = c;
	return acc;
}
#define MS(c) ((int)((c) / 294912)) // 294.912 MHz

#define hlog(...) ra_log("home move: " __VA_ARGS__)

// what this run made on the target, undone when it fills up: 'd' a folder, 'f' a file
// ponytail: one malloc per entry; a home of a few hundred files is a few KB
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
static void undo(void) // newest first: files, then their folders
{
	while (nmade > 0) {
		struct made *e = made[--nmade];
		if (e->kind == 'd') fileXioRmdir(e->path);
		else fileXioRemove(e->path);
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
	if (s < 0) return 1; // not there: nothing to copy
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
	if (fd < 0) return hlog("open %s: %d", path, fd), 0;
	while ((r = fileXioRead(fd, buf, BUF)) > 0) *crc = hm_crc(*crc, buf, r), *n += r, cyc();
	fileXioClose(fd);
	if (r) hlog("read %s: %d after %lld bytes", path, r, *n);
	return r == 0;
}

// src and dst read side by side (dst opened again): 1 if equal. *bad: 512-byte sectors that differ, *first: the
// first byte that does (-1 none), *dcrc: dst's CRC this time
static int same(const char *src, const char *dst, int *bad, long long *first, unsigned *dcrc)
{
	int a = fileXioOpen(src, FIO_O_RDONLY), b = fileXioOpen(dst, FIO_O_RDONLY), ra = -1, rb = -1;
	long long off = 0;
	char *x = buf, *y = buf + BUF / 2;
	*bad = 0, *first = -1, *dcrc = 0;
	if (a >= 0 && b >= 0)
		while ((ra = fileXioRead(a, x, BUF / 2)) > 0 && (rb = fileXioRead(b, y, ra)) == ra) {
			*dcrc = hm_crc(*dcrc, y, rb), cyc();
			for (int s = 0; s < ra; s += 512) {
				int k = 0, l = ra - s < 512 ? ra - s : 512;
				while (k < l && x[s + k] == y[s + k]) k++;
				if (k < l && (*bad)++ == 0) *first = off + s + k;
			}
			off += ra;
		}
	if (ra == 0) rb = fileXioRead(b, y, 1); // src ended: so must dst
	if (a >= 0) fileXioClose(a);
	if (b >= 0) fileXioClose(b);
	if (ra || rb) {
		hlog("re-read %s against %s: read %d / %d at %lld", dst, src, ra, rb, off);
		if (*first < 0) *first = off;
		return 0;
	}
	return !*bad;
}

static int fail(const char *what, const char *path) { return snprintf(err, sizeof(err), "%s: %s", what, path), 0; }

// dst from src, read back and compared; a dst that is not right is removed. A mismatch is read again after
// reopening: equal now, the first read-back was wrong and the file stays; still different, the write was bad and it
// is written once more. count: into the bar. 1 if equal
static int raw_copy(const char *src, const char *dst, long long size, int count)
{
	for (int t = 1;; t++) {
		long long n = 0, dn, first;
		unsigned crc = 0, dcrc, rcrc;
		int bad, r = 0;
		unsigned long long t0 = cyc();
		int in = fileXioOpen(src, FIO_O_RDONLY), out = in >= 0 ? fileXioOpen(dst, FIO_O_WRONLY | FIO_O_CREAT | FIO_O_TRUNC, 0666) : -1;
		if (in < 0) return hlog("open %s: %d", src, in), fail(_("Cannot read"), src);
		if (out < 0) return hlog("open %s for writing: %d", dst, out), fileXioClose(in), fail(_("Cannot write"), dst);
		while ((r = fileXioRead(in, buf, BUF)) > 0) {
			int w = fileXioWrite(out, buf, r);
			if (w != r) { hlog("write %s: %d of %d at %lld", dst, w, r, n), r = -2, full = 1; break; } // a full disk shows here
			crc = hm_crc(crc, buf, r), n += r, cyc();
			if (count) hm_done += r;
		}
		fileXioClose(in);
		int c = fileXioClose(out);
		full |= c < 0;
		if (r < 0 || c < 0 || n != size) {
			hlog("%s: read %d, close %d, %lld of %lld bytes", dst, r, c, n, size);
			return fileXioRemove(dst), fail(r == -1 ? _("Cannot read") : _("Write failed (full?)"), r == -1 ? src : dst);
		}
		unsigned long long t1 = cyc();
		int ok = crc_of(dst, &dn, &dcrc) && dn == n && dcrc == crc;
		hlog("%s: %lld bytes, written in %d ms, read back in %d ms%s", dst, n, MS(t1 - t0), MS(cyc() - t1), ok ? "" : ": DIFFERS");
		if (ok) return 1;
		hlog("%s attempt %d: written %lld bytes crc %08x (from %s), read back %lld bytes crc %08x", dst, t, n, crc, src, dn, dcrc);
		snprintf(mis[0], sizeof(mis[0]), _("Written %lld B, CRC %08X; read back %lld B, CRC %08X"), n, crc, dn, dcrc);
		int eq = same(src, dst, &bad, &first, &rcrc);
		hlog("%s attempt %d, reopened: crc %08x, %d sectors differ, first at byte %lld: %s", dst, t, rcrc, bad, first,
		     eq ? "equal, the first read-back was wrong" : rcrc == dcrc ? "same as the first read-back, a bad write" : "a different read again");
		if (eq) return 1;
		snprintf(mis[1], sizeof(mis[1]), _("Read again: CRC %08X, %d sectors differ, the first at byte %lld"), rcrc, bad, first);
		fileXioRemove(dst);
		if (t == 2) return fail(_("Copy differs"), dst);
		if (count) hm_done -= n;
		hlog("%s: writing it again", dst);
	}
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
		hlog("%s: there with %lld bytes crc %08x, the source's %08x: written again", dst, dn, dcrc, crc);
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
	if (dir) return fileXioMkdir(d, 0777) >= 0 ? (made_add('d', d), 1) : (hlog("mkdir %s failed", d), fail(_("Cannot write"), d));
	return copy_file(s, d, size);
}

static long long elf_ok(const char *path) // its size if it is a whole EE ELF (the size its header gives), else -1
{
	unsigned char h[52];
	int fd = fileXioOpen(path, FIO_O_RDONLY), r = fd >= 0 ? fileXioRead(fd, h, sizeof(h)) : fd;
	if (fd >= 0) fileXioClose(fd);
	long long want = hm_elf_size(h, r), size = fsize(path, NULL);
	if (want > 0 && size == want) return size;
	hlog("%s: not a whole launcher.elf (read %d, %lld bytes, its header says %lld)", path, r, size, want);
	return -1;
}

static int drv(int m) { return m == HM_USB || (m == HM_MX4SIO ? drv_mx4sio() : m == HM_HDD ? drv_ata() : drv_ilink()); }

int hm_move(int m) // icon thread: the summary in w_sum; 1 when the new home is ready (restart wanted)
{
	char rel[260], line[160], arg0[128], old_path[128], old_arg0[128];
	int cur = hm_of_src(src[0].type);
	w_nsum = 0, err[0] = mis[0][0] = mis[1][0] = 0, nfile = nskip = full = 0, hm_done = hm_total = 0, hm_phase = 1;
	made_clear();
	memset(&plan, 0, sizeof(plan));
	droot = hm_root[m];
	hlog("%s (%s) to %s, running %s", homedev, cur >= 0 ? hm_label[cur] : "?", droot, self_path);
	if (m == cur) return sum(_("NULD is already on %s"), hm_label[m]), 0;
	if (!drv(m)) return sum(m == HM_MX4SIO && !mx4sio_up ? _("MX4SIO and MMCE do not go together") : _("Could not load the %s driver"), hm_label[m]), 0;
	if (!mounted(droot, 12)) return sum(_("%s not found (FAT32 or exFAT)"), hm_label[m]), 0;
	if (!buf && !(buf = memalign(64, BUF))) return sum(_("Not enough memory")), 0;
	// what moves: the tree, then launcher.elf: the running one if it is whole (a memory card too), else the home's
	for (int i = 0; hm_tree[i]; i++) snprintf(rel, sizeof(rel), "/%s", i ? hm_tree[i] : home_dir), walk(homedev, rel, sizeof(rel), plan_one);
	char esrc[128];
	snprintf(esrc, sizeof(esrc), "%s", self_path);
	long long elf = elf_ok(esrc);
	if (elf <= 0) snprintf(esrc, sizeof(esrc), "%s%s", homedev, HM_ELF), elf = elf_ok(esrc);
	if (elf <= 0) return sum(_("Cannot read %s"), self_path), 0;
	hlog("launcher.elf from %s, %lld bytes", esrc, elf);
	snprintf(line, sizeof(line), "%s%s", droot, HM_ELF);
	hm_add(&plan, elf, fsize(line, NULL));
	hm_total = plan.total;
	sum(_("To copy: %d files, %d MB"), plan.files, (int)(plan.total >> 20));
	int need = (int)((hm_room(&plan) + (1 << 20) - 1) >> 20);
	if (need) sum(_("Free space needed on %s: %d MB"), hm_label[m], need);
	hlog("%d files, %lld bytes, %d MB needed", plan.files, plan.total, need);
	// not NULD's (an earlier version copied them): left as they are, said so
	static const char *const other[] = {"covers", "VMC", "APPS", "conf_apps.cfg"};
	char left[48] = "";
	for (unsigned k = 0; k < sizeof(other) / sizeof(other[0]); k++)
		if (snprintf(rel, sizeof(rel), "%s/%s", droot, other[k]), fsize(rel, NULL) >= 0) strcat(left, " "), strcat(left, other[k]);
	if (*left) hlog("there already, not touched:%s", left), sum(_("Not NULD's, left as they are on %s:%s"), hm_label[m], left);
	hm_phase = 2;
	unsigned long long t0 = cyc();
	int ok = 1;
	for (int i = 0; ok && hm_tree[i]; i++) snprintf(rel, sizeof(rel), "/%s", i ? hm_tree[i] : home_dir), ok = walk(homedev, rel, sizeof(rel), copy_one);
	ok = ok && copy_file(esrc, line, elf);
	hlog("to %s: %s in %d s, %d copied, %d there %s", droot, ok ? "ok" : "FAILED", MS(cyc() - t0) / 1000, nfile, nskip, err);
	if (!ok && full) { // nothing left behind: the target as it was
		undo();
		return sum(_("Not enough room on %s: %d MB needed"), hm_label[m], need), sum(_("Nothing was left on %s"), hm_label[m]),
		       sum(_("Stopped. NULD stays on %s as it was"), cur >= 0 ? hm_label[cur] : homedev), 0;
	}
	made_clear(); // any other error keeps the checked files: running it again resumes
	if (!ok) {
		for (int k = 0; k < 2; k++) if (*mis[k]) sum("%s", mis[k]);
		return sum("%s", err), sum(_("Stopped. NULD stays on %s as it was"), cur >= 0 ? hm_label[cur] : homedev), 0;
	}
	sum(_("Copied and checked: %d files (%d were there)"), nfile, nskip);
	// the memory-card stub runs the new home (NULD.CNF); restart_self too. Back to the old one if no card takes it
	snprintf(old_path, sizeof(old_path), "%s", self_path), snprintf(old_arg0, sizeof(old_arg0), "%s", self_arg0);
	hm_arg0(m, arg0, sizeof(arg0));
	snprintf(self_path, sizeof(self_path), "%s", arg0), snprintf(self_arg0, sizeof(self_arg0), "%s", arg0);
	int cards = mcn[0] >= 0 || mcn[1] >= 0, cnf = cards ? stub_home() : 0;
	hlog("NULD.CNF -> %s: cards %d, written %d", arg0, cards, cnf);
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
	for (;;) {           // skips entries). Local: 4 KB a level of the stack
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
	for (int i = 0; hm_tree[i]; i++) { // what a move copies and nothing else (hm_tree: never VMC, POPS, covers, APPS)
		snprintf(p, sizeof(p), "%s/%s", hm_root[m], i ? hm_tree[i] : "nuld");
		snprintf(hm_cur, sizeof(hm_cur), "%s", p);
		int r = rm_tree(p);
		hlog("delete %s: %s", p, r ? "ok" : "FAILED");
		ok &= r;
	}
	if (*hm_old_rel) snprintf(p, sizeof(p), "%s%s", hm_root[m], hm_old_rel), ok &= rm_tree(p), hlog("delete %s: %d", p, ok);
	if (!ok) return sum(_("Some files on %s could not be deleted"), hm_label[m]);
	forget();
	sum(_("NULD's copy on %s deleted"), hm_label[m]);
	sum(_("Covers, APPS, POPS and VMC/ stay on %s"), hm_label[m]);
}
