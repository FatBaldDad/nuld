#pragma once
// Moving the home (phase 19, task 5): the setup panel's "NULD on" row copies NULD's files to another medium, points
// the memory-card stub there (NULD.CNF) and restarts NULD from it. This is the plan: which media, what is copied
// and where, how much room it needs, the CRC that checks each file. Pure (host self-test); the I/O is homemove_io.c
enum { HM_USB, HM_MX4SIO, HM_HDD, HM_ILINK, HM_N };
extern const char *const hm_root[HM_N];  // "usb0:", "mx4sio0:", "ata0:", "ilink0:": never mass0:, any BDM device
extern const char *const hm_label[HM_N]; // the row's value
int hm_of_src(int src_type);             // the home's SRC_* (sources.h) -> HM_*; -1: MMCE, APA partition
extern const char *const hm_tree[];      // what is copied besides launcher.elf, and all an old-copy delete removes; NULL-ended
#define HM_ELF "/launcher.elf"           // where launcher.elf goes on the new home (the memory-card search runs it there)
#define HM_OLD "oldhome.txt"             // in the new home's nuld/: where the old copy is, until kept or deleted
int hm_skip(const char *name);           // a name the copy leaves out (., .., the old-copy marker)

enum { HM_COPY, HM_CHECK };
int hm_act(long long size, long long dsize); // dsize -1 (missing) or another size: copy; same size: compare CRCs
typedef struct { long long total, need; int files; } hm_plan;
void hm_add(hm_plan *p, long long size, long long dsize); // one file into the totals
long long hm_room(const hm_plan *p);       // free bytes the target needs: what will be written, in clusters, + margin

int hm_arg0(int m, char *out, int n);                 // the new home's argv[0] and NULD.CNF value: "mx4sio0:/launcher.elf"
int hm_old_line(int m, const char *rel, char *out, int n); // oldhome.txt: "usb0:/APPS/NULD/launcher.elf" (rel "" = none)
int hm_old_parse(const char *s, int *m, char *rel, int n); // back: 1 if it names a medium
unsigned hm_crc(unsigned crc, const void *buf, int n);     // CRC-32 (zlib's), start with 0
long long hm_elf_size(const unsigned char *h, int n);      // the size a stripped ELF has by its header (section headers
                                                           // last); -1 not an EE ELF. Checks launcher.elf's source

// homemove_io.c (the console side). Each file's size, time and, on a mismatch, CRCs go to launcher.txt (ra_log)
extern volatile long long hm_done, hm_total; // the copy's bytes so far / in all (icon thread; the panel's bar)
extern volatile int hm_phase;                // 1 checking, 2 copying
extern char hm_cur[64];                      // the file being copied
extern int hm_old_m;                         // the old copy's medium, -1 none (nuld/oldhome.txt)
int hm_move(int m);       // icon thread: copy the home to medium m, NULD.CNF, summary in w_sum; 1: restart from there
void hm_boot(int type);   // loader thread, after load_config: reads oldhome.txt; type: the home's SRC_*
void hm_old_job(int del); // icon thread: keep the old copy (forget it) or delete it
