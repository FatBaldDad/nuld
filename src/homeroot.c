// The home (phase 19, openspec phase-19-any-home): NULD's files live on the device it was started from. argv[0]
// names it (D1); "mass" is searched, since BDM gives mass0: to whichever device came up first (D2); a start from a
// memory card looks for the device with a nuld/ folder (D3); an APA partition is mounted as pfs0: (D4).
// argv[0] forms, from the launchers' sources (docs/sources.md; not yet confirmed on a console, task 1.1):
//   wLaunchELF  "mass0:APPS/x.elf" (drops the / after the colon), "hdd0:<part>:pfs:/APPS/x.elf", "mc0:/APPS/x.elf"
//   OSDMenu     its paths: "mass?:", "usb?:", "ata?:", "mx4sio:", "ilink:", "mmce?:", "mc?:", "hdd?:<part>:pfs:/"
//   NULD stub   NULD.CNF's line (home_arg0), else "mass0:/launcher.elf" as before phase 19
#include <stdio.h>
#include <string.h>
#include "homeroot.h"
#include "sources.h"

static const struct { const char *pre; int kind; } dev[] = {
	{"mmce", HOME_MMCE}, {"mass", HOME_MASS}, {"usb", HOME_USB}, {"ata", HOME_ATA}, {"mx4sio", HOME_MX4SIO},
	{"ilink", HOME_ILINK}, {"mc", HOME_MC}, {"hdd", HOME_PFS}, {"pfs", HOME_MC}, // pfs0: without its partition: search
};

void home_parse(const char *a, home_arg *h)
{
	memset(h, 0, sizeof(*h));
	h->kind = HOME_MASS;
	const char *c = a ? strchr(a, ':') : NULL;
	if (!c) return;
	for (unsigned i = 0; i < sizeof(dev) / sizeof(dev[0]); i++)
		if (!strncmp(a, dev[i].pre, strlen(dev[i].pre))) { h->kind = dev[i].kind; break; }
	if (h->kind == HOME_MASS && strncmp(a, "mass", 4)) return; // unknown device: the USB, no path
	h->unit = h->kind == HOME_MMCE && a[4] == '1';
	if (h->kind == HOME_PFS) { // hdd0:<partition>:pfs:<path>; any other hdd form: search
		const char *p = strstr(c + 1, ":pfs:");
		if (!p || p == c + 1 || p - c - 1 >= (int)sizeof(h->part)) { h->kind = HOME_MC; return; }
		snprintf(h->part, sizeof(h->part), "%.*s", (int)(p - c - 1), c + 1);
		c = p + 4;
	}
	if (c[1]) snprintf(h->rel, sizeof(h->rel), "%s%s", c[1] == '/' ? "" : "/", c + 1);
}

void home_arg0(const home_arg *h, const char *root, char *out, int n)
{
	if (h->kind == HOME_PFS) snprintf(out, n, "hdd0:%s:pfs:%s", h->part, h->rel);
	else snprintf(out, n, "%s%s", !strcmp(root, "mass0:") ? "usb0:" : root, h->rel);
}

#ifdef SELFTEST
#include <assert.h>
static void t(const char *a, int kind, const char *part, const char *rel)
{
	home_arg h;
	home_parse(a, &h);
	if (h.kind != kind || strcmp(h.part, part) || strcmp(h.rel, rel))
		fprintf(stderr, "%s: kind %d part '%s' rel '%s'\n", a ? a : "(null)", h.kind, h.part, h.rel);
	assert(h.kind == kind && !strcmp(h.part, part) && !strcmp(h.rel, rel));
}
int main(void)
{
	t(NULL, HOME_MASS, "", "");
	t("host:launcher.elf", HOME_MASS, "", "");
	t("cdrom0:\\SLUS_000.00;1", HOME_MASS, "", "");
	t("mass0:/launcher.elf", HOME_MASS, "", "/launcher.elf");
	t("mass0:APPS/NULD/launcher.elf", HOME_MASS, "", "/APPS/NULD/launcher.elf"); // wLaunchELF
	t("mass:/APPS/NULD/launcher.elf", HOME_MASS, "", "/APPS/NULD/launcher.elf");
	t("usb0:/launcher.elf", HOME_USB, "", "/launcher.elf");
	t("ata0:/launcher.elf", HOME_ATA, "", "/launcher.elf");
	t("ata:/APPS/launcher.elf", HOME_ATA, "", "/APPS/launcher.elf");
	t("mx4sio:/launcher.elf", HOME_MX4SIO, "", "/launcher.elf");
	t("ilink0:/launcher.elf", HOME_ILINK, "", "/launcher.elf");
	t("mmce1:/launcher.elf", HOME_MMCE, "", "/launcher.elf");
	t("mmce?:/APPS/launcher.elf", HOME_MMCE, "", "/APPS/launcher.elf");
	t("mc0:/APPS/NULD.ELF", HOME_MC, "", "/APPS/NULD.ELF");
	t("mc?:/BOOT/NULD.ELF", HOME_MC, "", "/BOOT/NULD.ELF");
	t("hdd0:__common:pfs:/APPS/NULD/launcher.elf", HOME_PFS, "__common", "/APPS/NULD/launcher.elf");
	t("hdd0:+NULD:pfs:launcher.elf", HOME_PFS, "+NULD", "/launcher.elf");
	t("hdd0:/__common/launcher.elf", HOME_MC, "", "");      // no :pfs: -> search
	t("pfs0:/launcher.elf", HOME_MC, "", "/launcher.elf"); // partition unknown -> search
	home_arg h;
	char o[160];
	home_parse("hdd0:__common:pfs:/x.elf", &h), home_arg0(&h, "pfs0:", o, sizeof(o));
	assert(!strcmp(o, "hdd0:__common:pfs:/x.elf"));
	home_parse("mass0:x.elf", &h), home_arg0(&h, "mass0:", o, sizeof(o));
	assert(!strcmp(o, "usb0:/x.elf"));
	home_parse("mass0:/x.elf", &h), home_arg0(&h, "mx4sio0:", o, sizeof(o));
	assert(!strcmp(o, "mx4sio0:/x.elf"));
	home_parse(o, &h), assert(h.kind == HOME_MX4SIO); // NULD.CNF reads back as the same home
	puts("homeroot selftest ok");
	return 0;
}
#else
#include <stdlib.h>
#include <dirent.h>
#include <unistd.h>
#include <kernel.h>
#include <loadfile.h>
#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <io_common.h>

#define IRX(m) extern unsigned char m##_irx[]; extern unsigned int size_##m##_irx
IRX(ps2dev9); IRX(ata_bd); IRX(ps2hdd_bdm); IRX(ps2fs); IRX(mx4sio_bd_mini); IRX(iLinkman); IRX(IEEE1394_bd_mini); IRX(mmceman);

static int load(void *irx, unsigned size, const char *args, int argl, int *st) // once: st 0 not tried, 1 up, -1 failed
{
	int r = 0;
	if (!*st) *st = SifExecModuleBuffer(irx, size, argl, args, &r) >= 0 && r != 1 ? 1 : -1; // 1 = NO_RESIDENT_END
	return *st > 0;
}
static int dev9_st, ata_st, hdd_st, pfs_st, mx_st, il_st, il2_st, mmce_st;
int mx4sio_up;
int drv_dev9(void) { return load(ps2dev9_irx, size_ps2dev9_irx, NULL, 0, &dev9_st); }
int drv_ata(void) { return drv_dev9() && load(ata_bd_irx, size_ata_bd_irx, NULL, 0, &ata_st); }
int drv_hdd(void)
{
	static const char a[] = "-o\0" "4\0" "-n\0" "20"; // 4 descriptors, 20 buffers (Neutrino bsdfs-hdl.toml)
	return drv_ata() && load(ps2hdd_bdm_irx, size_ps2hdd_bdm_irx, a, sizeof(a), &hdd_st);
}
static int drv_pfs(void)
{
	static const char a[] = "-m\0" "1\0" "-o\0" "8\0" "-n\0" "20"; // one mount (the home), small: IOP RAM is the game's
	return drv_hdd() && load(ps2fs_irx, size_ps2fs_irx, a, sizeof(a), &pfs_st);
}
int drv_mx4sio(void) { return mx4sio_up = mmce_st <= 0 && load(mx4sio_bd_mini_irx, size_mx4sio_bd_mini_irx, NULL, 0, &mx_st); }
int drv_ilink(void)
{
	return load(iLinkman_irx, size_iLinkman_irx, NULL, 0, &il_st) && load(IEEE1394_bd_mini_irx, size_IEEE1394_bd_mini_irx, NULL, 0, &il2_st);
}
int drv_mmce(void) { return !mx4sio_up && load(mmceman_irx, size_mmceman_irx, NULL, 0, &mmce_st); }

static int has(const char *root, const char *rel) // root + rel exists (a file, or a folder); rel "": root is mounted
{
	char p[160];
	snprintf(p, sizeof(p), "%s%s", root, *rel ? rel : "/");
	DIR *d = opendir(p);
	if (d) return closedir(d), 1;
	FILE *f = *rel ? fopen(p, "rb") : NULL;
	return f ? fclose(f), 1 : 0;
}

static int wait(const char *root, const char *rel, int quarters) // up to quarters x 250 ms
{
	for (int t = 0;; t++) {
		if (has(root, rel)) return 1;
		if (t >= quarters) return 0;
		usleep(250000);
	}
}

static int pfs_mount(const char *part) // the partition as pfs0:, read-write (the home is written to)
{
	char blk[48];
	snprintf(blk, sizeof(blk), "hdd0:%s", part);
	if (!drv_pfs() || !wait("hdd0:", "", 8)) return 0; // ps2hdd lists the partitions at hdd0:
	fileXioUmount("pfs0:");
	return fileXioMount("pfs0:", blk, FIO_MT_RDWR) >= 0;
}

// D2 / D3: every device in the order USB, MX4SIO, iLink, HDD exFAT (then the APA partition when pfs), first match.
// ponytail: all are polled together for 7 s, so a slow USB loses to a faster device holding the same path; the
// stub's NULD.CNF names the home exactly. MMCE is not searched: MX4SIO's driver is up by then (one SIO2 port)
static int search(const char *rel, int pfs, char *root, int n, int *type)
{
	static const struct { const char *root; int type; } c[] = {
		{"usb0:", SRC_USB}, {"mx4sio0:", SRC_MX4SIO}, {"ilink0:", SRC_ILINK}, {"ata0:", SRC_HDD}};
	drv_mx4sio(), drv_ilink(), drv_ata();
	if (pfs) drv_hdd();
	int pfs_up = 0;
	for (int t = 0; t < 28; t++) {
		for (unsigned i = 0; i < sizeof(c) / sizeof(c[0]); i++)
			if (has(c[i].root, rel)) return snprintf(root, n, "%s", c[i].root), *type = c[i].type, 1;
		// ponytail: the APA home is looked for on __common only; NULD.CNF names any other partition
		if (pfs && !pfs_up && has("hdd0:", "")) pfs_up = pfs_mount("__common") ? 1 : -1;
		if (pfs_up > 0 && has("pfs0:", rel)) return snprintf(root, n, "pfs0:"), *type = SRC_HDL, 1;
		usleep(250000);
	}
	return 0;
}

int home_find(const home_arg *h, char *root, int n, int *type)
{
	static const struct { int kind, type, quarters; const char *root; int (*drv)(void); } one[] = {
		{HOME_USB, SRC_USB, 40, "mass0:", NULL}, {HOME_ATA, SRC_HDD, 12, "ata0:", drv_ata},
		{HOME_MX4SIO, SRC_MX4SIO, 12, "mx4sio0:", drv_mx4sio}, {HOME_ILINK, SRC_ILINK, 16, "ilink0:", drv_ilink},
		{HOME_MMCE, SRC_MMCE, 20, "mmce0:", drv_mmce}};
	for (unsigned i = 0; i < sizeof(one) / sizeof(one[0]); i++)
		if (h->kind == one[i].kind) {
			snprintf(root, n, "%s", one[i].root);
			if (h->kind == HOME_MMCE) root[4] = '0' + h->unit; // "mmce?:" = mmce0:
			*type = one[i].type;
			return (!one[i].drv || one[i].drv()) && wait(root, "", one[i].quarters);
		}
	if (h->kind == HOME_PFS) return snprintf(root, n, "pfs0:"), *type = SRC_HDL, pfs_mount(h->part);
	// HOME_MASS (the path NULD was started from) and HOME_MC (a nuld/ folder): the USB first, as before phase 19,
	// for 3 s while it is the only driver (so mass0: is the USB); then the others. No path to look for (an unknown
	// argv[0]): the USB alone for 10 s, as before
	const char *rel = h->kind == HOME_MC ? "/nuld" : h->rel;
	if (wait("mass0:", rel, *rel ? 12 : 40)) return snprintf(root, n, "mass0:"), *type = SRC_USB, 1;
	return *rel && search(rel, h->kind == HOME_MC, root, n, type);
}
#endif
