// The plan of a home move (homemove.h). Pure: make test runs the self-test below.
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "homemove.h"
#include "sources.h"

const char *const hm_root[HM_N] = {"usb0:", "mx4sio0:", "ata0:", "ilink0:"};
const char *const hm_label[HM_N] = {"USB", "MX4SIO", "HDD (exFAT)", "iLink"};
// POPS/ stays: POPStarter reads its VCDs from mass: only (sources.md). The settings folder first (homemove_io.c
// takes home_dir's name for it), launcher.elf last, so a half copy never has a launcher to start
const char *const hm_tree[] = {"nuld", "neutrino", "covers", "VMC", "APPS", "conf_apps.cfg", NULL};

int hm_of_src(int t)
{
	return t == SRC_USB ? HM_USB : t == SRC_MX4SIO ? HM_MX4SIO : t == SRC_HDD ? HM_HDD : t == SRC_ILINK ? HM_ILINK : -1;
}

int hm_skip(const char *name)
{
	return !strcmp(name, ".") || !strcmp(name, "..") || !strcasecmp(name, HM_OLD);
}

int hm_keep_bak(const char *rel) { return !strncasecmp(rel, "/VMC/", 5); }
int hm_delete_ok(const char *top) { return strcasecmp(top, "VMC"); }

int hm_act(long long size, long long dsize) { return dsize == size ? HM_CHECK : HM_COPY; }

#define CLUSTER (128 << 10) // exFAT's on a large disk; FAT32 uses 32 KB: the estimate errs on the safe side
void hm_add(hm_plan *p, long long size, long long dsize)
{
	p->total += size, p->files++;
	if (hm_act(size, dsize) == HM_COPY) p->need += (size + CLUSTER - 1) / CLUSTER * CLUSTER;
	// ponytail: a same-size file is counted as already there (a resumed copy); if its CRC differs it is written and
	// a full disk stops the copy at that file, as any write error does
}
long long hm_room(const hm_plan *p) { return p->need ? p->need + (1 << 20) : 0; } // + the folders' own clusters

int hm_arg0(int m, char *out, int n) { return m >= 0 && m < HM_N && snprintf(out, n, "%s%s", hm_root[m], HM_ELF) < n; }

int hm_old_line(int m, const char *rel, char *out, int n)
{
	return m >= 0 && m < HM_N && snprintf(out, n, "%s%s\n", hm_root[m], rel) < n;
}

int hm_old_parse(const char *s, int *m, char *rel, int n)
{
	for (int k = 0; k < HM_N; k++) {
		int l = strlen(hm_root[k]);
		if (strncmp(s, hm_root[k], l)) continue;
		snprintf(rel, n, "%.*s", (int)strcspn(s + l, "\r\n"), s + l);
		return *m = k, 1;
	}
	return 0;
}

unsigned hm_crc(unsigned crc, const void *buf, int n)
{
	static unsigned t[256];
	if (!t[1])
		for (unsigned i = 0; i < 256; i++) {
			unsigned c = i;
			for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1;
			t[i] = c;
		}
	const unsigned char *p = buf;
	crc = ~crc;
	while (n--) crc = t[(crc ^ *p++) & 0xFF] ^ crc >> 8;
	return ~crc;
}

#ifdef SELFTEST
#include <assert.h>
int main(void)
{
	assert(hm_crc(0, "123456789", 9) == 0xCBF43926u); // the CRC-32 check value
	assert(hm_crc(hm_crc(0, "1234", 4), "56789", 5) == 0xCBF43926u); // in chunks, as the copy reads
	assert(hm_of_src(SRC_USB) == HM_USB && hm_of_src(SRC_HDD) == HM_HDD && hm_of_src(SRC_MX4SIO) == HM_MX4SIO);
	assert(hm_of_src(SRC_ILINK) == HM_ILINK && hm_of_src(SRC_MMCE) == -1 && hm_of_src(SRC_HDL) == -1);
	assert(hm_skip("..") && hm_skip("OLDHOME.TXT") && !hm_skip("x.bin"));
	assert(hm_keep_bak("/VMC/SLUS_213.76.bin") && hm_keep_bak("/vmc/NULD.bin") && !hm_keep_bak("/nuld/config.ini"));
	assert(!hm_delete_ok("VMC") && hm_delete_ok("covers") && hm_delete_ok("nuld"));
	for (int i = 0; hm_tree[i]; i++) assert(strcasecmp(hm_tree[i], "POPS")); // POPStarter: the USB only
	hm_plan p = {0};
	hm_add(&p, 100, -1);           // missing: one cluster
	hm_add(&p, CLUSTER + 1, 5);    // other size: two
	hm_add(&p, 8 << 20, 8 << 20);  // same size (a VMC already there): checked, nothing to reserve
	hm_add(&p, 0, -1);             // empty file: no cluster
	assert(p.files == 4 && p.total == 100 + CLUSTER + 1 + (8 << 20) && p.need == 3LL * CLUSTER);
	assert(hm_room(&p) == 3LL * CLUSTER + (1 << 20));
	hm_plan e = {0};
	hm_add(&e, 5, 5), assert(hm_room(&e) == 0); // all there: no room asked
	assert(hm_act(5, -1) == HM_COPY && hm_act(5, 4) == HM_COPY && hm_act(5, 5) == HM_CHECK);
	char o[64], rel[64];
	int m;
	assert(hm_arg0(HM_MX4SIO, o, sizeof(o)) && !strcmp(o, "mx4sio0:/launcher.elf"));
	assert(hm_arg0(HM_USB, o, sizeof(o)) && !strcmp(o, "usb0:/launcher.elf") && !hm_arg0(-1, o, sizeof(o)));
	assert(!hm_arg0(HM_HDD, o, 10)); // cut: refused
	assert(hm_old_line(HM_USB, "/APPS/NULD/launcher.elf", o, sizeof(o)) && !strcmp(o, "usb0:/APPS/NULD/launcher.elf\n"));
	assert(hm_old_parse(o, &m, rel, sizeof(rel)) && m == HM_USB && !strcmp(rel, "/APPS/NULD/launcher.elf"));
	assert(hm_old_parse("ata0:\r\n", &m, rel, sizeof(rel)) && m == HM_HDD && !*rel); // launcher was not on it
	assert(!hm_old_parse("mmce0:/launcher.elf", &m, rel, sizeof(rel)) && !hm_old_parse("", &m, rel, sizeof(rel)));
	puts("homemove selftest ok");
	return 0;
}
#endif
