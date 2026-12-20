#pragma once
// The home (phase 19): the device NULD runs from, found from argv[0] before config.ini is read. Shared by the
// launcher and the boot stub; also the drivers of the block devices, loaded once whoever asks first.
enum { HOME_MASS, HOME_USB, HOME_ATA, HOME_PFS, HOME_MX4SIO, HOME_ILINK, HOME_MMCE, HOME_MC };
typedef struct {
	int kind, unit;   // unit: the MMCE slot
	char part[40];    // HOME_PFS: the APA partition ("__common")
	char rel[128];    // the path after the device, "/APPS/NULD/launcher.elf"; "" when unknown
} home_arg;

// argv[0] -> the kind of home and where on it NULD is (D1). A NULL / unknown argv[0] ("host:", "cdrom0:") is
// HOME_MASS with no path: the USB as before phase 19. Pure (host self-test)
void home_parse(const char *argv0, home_arg *h);
// home_arg0: the resolved path as another launcher would pass it again ("usb0:/launcher.elf",
// "hdd0:__common:pfs:/launcher.elf"), for NULD.CNF and restart_self; never "mass" (D5)
void home_arg0(const home_arg *h, const char *root, char *out, int n);

// Brings up the home's driver and finds it (D2, D3, D4). root: "mass0:", "ata0:", "pfs0:", ...; type: SRC_* of
// sources.h (SRC_HDL for an APA partition). 0 when it did not come up (HOME_MC: no device holds nuld/)
int home_find(const home_arg *h, char *root, int n, int *type);

// block-device drivers, each loaded at most once (the home, then src_init): 1 when it is running
int drv_dev9(void);
int drv_ata(void);
int drv_hdd(void);   // ps2hdd-bdm: APA disks (HD Loader games, PFS)
int drv_mx4sio(void);
int drv_ilink(void);
int drv_mmce(void);  // 0 when MX4SIO is running: both drive the SIO2 of slot 2 (nhddl README)
extern int mx4sio_up; // mx4sio_bd loaded (then no MMCE)
