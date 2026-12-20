// NULD boot stub (phase 12), installed by the launcher at mc?:/BOOT/NULD.ELF. Two uses:
// - the In Game Reset of the NULD Neutrino fork returns here (after an IOP reset only the ROM modules are left,
//   so the way back has to start on a memory card);
// - autoboot: OSDMenu / FMCB can start this file.
// It runs the launcher NULD.CNF names (phase 19: "home = ata0:/launcher.elf", written by the launcher next to this
// file), bringing up that device's driver (homeroot.c, as the launcher does). Without NULD.CNF, or with its device
// gone, it looks for the home as the launcher does from a memory card (a device with nuld/) and runs launcher.elf
// at its root. Nothing found: it says so and keeps trying.
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <kernel.h>
#include <debug.h>
#include "iop.h"
#include "exec.h"
#include "homeroot.h"

static int cnf(char *out, int n) // mc0:/BOOT/NULD.CNF, else mc1:'s: its "home = <path>" line
{
	char line[200];
	for (int p = 0; p < 2; p++) {
		snprintf(line, sizeof(line), "mc%d:/BOOT/NULD.CNF", p);
		FILE *f = fopen(line, "r");
		if (!f) continue;
		char *l = fgets(line, sizeof(line), f);
		fclose(f);
		if (!l || strncmp(l, "home = ", 7)) continue;
		l[strcspn(l, "\r\n")] = 0;
		snprintf(out, n, "%s", l + 7);
		return 1;
	}
	return 0;
}

static void run(const char *file, const char *arg0) // returns only when file is missing
{
	static char a[2][200];
	FILE *f = fopen(file, "rb");
	if (!f) return;
	fclose(f);
	snprintf(a[0], sizeof(a[0]), "%s", file), snprintf(a[1], sizeof(a[1]), "%s", arg0);
	char *argv[2] = {a[0], a[1]};
	run_loader(2, argv);
}

int main(void)
{
	int shown = 0, type;
	char path[200], root[16], file[200], arg0[200];
	home_arg h;
	if (!iop_load()) { init_scr(); scr_printf("\n\n  NULD: no se pudieron cargar los modulos del IOP\n"); SleepThread(); }
	for (;;) {
		if (cnf(path, sizeof(path))) {
			home_parse(path, &h);
			if (h.kind == HOME_MC) run(path, path); // the launcher itself is on a memory card
			else if (*h.rel && home_find(&h, root, sizeof(root), &type))
				snprintf(file, sizeof(file), "%s%s", root, h.rel), run(file, path);
		}
		home_parse("mc0:/launcher.elf", &h); // D3: the first device with nuld/, its launcher.elf
		if (home_find(&h, root, sizeof(root), &type)) {
			home_arg0(&h, root, arg0, sizeof(arg0)); // "pfs0:/launcher.elf": the launcher searches __common again
			snprintf(file, sizeof(file), "%s%s", root, h.rel), run(file, arg0);
		}
		if (!shown) { // ponytail: libdebug text, this screen is rare
			init_scr();
			scr_printf("\n\n  NULD\n\n  No se encuentra launcher.elf: ni donde dice BOOT/NULD.CNF ni junto a una\n"
			           "  carpeta nuld/ (USB, MX4SIO, iLink, disco duro).\n  Se reintenta solo.\n");
			shown = 1;
		}
		sleep(2);
	}
	return 0;
}
