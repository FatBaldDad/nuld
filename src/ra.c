#include "ra.h"
#include "settings.h"
#include "config.h"
#include "games.h"

// ---- achievements (phase 16, step 1): the selected PS2 game's RetroAchievements hash, cached in
// mass0:/nuld/ra/<serial>.txt with the ISO size, then the client on the home server asked about it; the loader
// thread does it after the covers, one game at a time, the latest selection first ----
volatile int ra_want = -1, ra_sema = -1, ra_down, ra_busy, ra_launching; // ra_down: 1 no network, 2 no client (toast once)
volatile char ra_state[MAXC];                      // 0 not asked, 1 working, then RA_SET.. (achievements.h)
short ra_count[MAXC];
// the Logros panel (○): one game's list at a time, loaded by the worker. st: 1 loading, 2 ready, -1 failed
ra_ach ra_list[RA_LIST_MAX];
volatile int ra_list_n, ra_list_for = -1, ra_list_st, ra_list_want = -1;
static int ra_gid[MAXC]; // RetroAchievements' game id, asked once
int ach_row = -1; // the panel's cursor, -1 = closed
// ponytail: HD Loader partitions and the disc drive have no ISO file to hash; a reader over them if wanted
int ra_game_ok(int i) { return ra_on && cv[i].kind == K_PS2 && src[(int)cv[i].src].type != SRC_HDL; }

void ra_log(const char *fmt, ...) // the console has no printf: launcher.txt, for the gate
{
	char line[160];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	printf("%s\n", line);
	FILE *fp = fopen(LOG_TXT, "a");
	if (fp) fprintf(fp, "nuld %s\n", line), fclose(fp);
}

// the serial as SYSTEM.CNF and Neutrino's GameID have it ("SLUS_213.76"): the client pairs the snapshots' serial
// with the hash it got in RAQ1, so both must use the same form (phase 16b)
static const char *ra_id(int i)
{
	static char id[16];
	snprintf(id, sizeof(id), "%.4s_%.3s.%.2s", cv[i].serial, cv[i].serial + 5, cv[i].serial + 8);
	return id;
}

int ra_game(int i)
{
	char path[300], hash[33] = "", title[64];
	unsigned exe = 0;
	long long have = -1;
	int r0;
	if (on_catalog(i)) { // phase 17: the catalog brought the hash; nothing is read over udpfs
		if (strlen(cv[i].hash) != 32) return RA_FAIL;
		snprintf(hash, sizeof(hash), "%s", cv[i].hash);
		goto query;
	}
	snprintf(path, sizeof(path), "%s/%s", src[(int)cv[i].src].root, cv[i].path);
	int fd = fileXioOpen(path, FIO_O_RDONLY);
	if (fd < 0) { ra_log("ra: %s: cannot open %s (%d)", cv[i].serial, path, fd); return RA_FAIL; }
	long long size = fileXioLseek64(fd, 0, FIO_SEEK_END);
	snprintf(path, sizeof(path), "%s/%s.txt", RA_DIR, cv[i].serial);
	FILE *f = fopen(path, "r");
	if (f) {
		if (fscanf(f, "%32s %lld %u", hash, &have, &exe) != 3) have = -1;
		fclose(f);
	}
	if (have != size) { // first time, or another ISO under the same serial
		clock_t c0 = clock();
		static zso z;
		void *ctx;
		iso_read_fn rd = img_reader(&fd, &z, &ctx);
		int ok = ra_hash(rd, ctx, hash, &exe);
		ra_log("ra: %s hashed in %d ms: %s", cv[i].serial, (int)((clock() - c0) * 1000 / CLOCKS_PER_SEC), ok ? hash : "failed");
		if (!ok) { fileXioClose(fd); return RA_FAIL; }
		mkdir(RA_DIR, 0777);
		if ((f = fopen(path, "w"))) fprintf(f, "%s %lld %u\n", hash, size, exe), fclose(f);
	}
	fileXioClose(fd);
query:
	if ((r0 = net_ready()) < 0) { ra_down = 1; ra_log("ra: no network (%d)", r0); return RA_NOSERVER; }
	int n = 0, r = ra_query(set_get(&cfg, "logros", "servidor"), hash, ra_id(i), &n, title, sizeof(title));
	if (r == RA_NOSERVER) ra_down = 2;
	ra_count[i] = n;
	snprintf(cv[i].hash, sizeof(cv[i].hash), "%s", hash);
	ra_log("ra: %s %s: result %d, %d achievements, %s (%s)", cv[i].serial, hash, r, n, r == RA_SET ? title : "-", ra_note);
	return r;
}

void ra_load_list(int i) // worker: game id from RetroAchievements (HTTPS), the list from the client's page
{
	if (ra_gid[i] <= 0) ra_gid[i] = ra_game_id(cv[i].hash);
	int n = ra_gid[i] > 0 ? ra_game_list(ra_gid[i], ra_list, RA_LIST_MAX) : -1;
	ra_list_n = n > 0 ? n : 0;
	ra_log("ra: %s list: game id %d, %d achievements", cv[i].serial, ra_gid[i], n);
	ra_list_st = n > 0 ? 2 : -1;
}

// phase 16b, at launch (render thread, worker stopped, network still up): the game's watch list to
// mass0:/nuld/ra/<serial>.wl and Neutrino's extra config mass0:/neutrino/config/ra.toml, which loads smap,
// ministack (no DHCP: the IP the launcher has now) and the agent into the game; arg gets "-ra=<list>". 0: none
// phase 19: the titles of the achievements still to earn, for the in-game unlock notice: appended to the watch list
// as RA_TITLES entries of {id, title}, then {count, "RATL"}; Neutrino's loader copies them next to the snapshot buffer
#define RA_TITLES 128
#define RA_TITLE 28 // with its NUL; ee_core's font has 0x20-0x5f only: upper case, accents dropped, the rest '?'
static int ra_titles(int i, unsigned char *out)
{
	if (ra_list_for != i || ra_list_st != 2) ra_list_for = i, ra_load_list(i); // not opened on ○: ask now
	int k = 0;
	for (int a = 0; a < ra_list_n && k < RA_TITLES; a++) {
		if (ra_list[a].earned || ra_list[a].id <= 0) continue;
		unsigned char *e = out + k++ * (4 + RA_TITLE);
		memcpy(e, &ra_list[a].id, 4);
		char *t = (char *)e + 4;
		int m = 0;
		for (const unsigned char *s = (const unsigned char *)ra_list[a].title; *s && m < RA_TITLE - 1; s++) {
			unsigned c = *s;
			if (c == 0xC3 && s[1]) { // Latin-1 letters in UTF-8: the base letter
				unsigned d = *++s | 0x20;
				c = d >= 0xA0 && d <= 0xA5 ? 'A' : d >= 0xA8 && d <= 0xAB ? 'E' : d >= 0xAC && d <= 0xAF ? 'I'
				  : d >= 0xB2 && d <= 0xB6 ? 'O' : d >= 0xB9 && d <= 0xBC ? 'U' : d == 0xB1 ? 'N' : '?';
			} else if (c >= 0x80) {
				while ((s[1] & 0xC0) == 0x80) s++; // the rest of the sequence
				c = '?';
			}
			if (c >= 'a' && c <= 'z') c -= 32;
			t[m++] = c > 0x5F ? '?' : c;
		}
		memset(t + m, 0, RA_TITLE - m);
	}
	unsigned tail[2] = {k, 0x4C544152}; // "RATL"
	memcpy(out + k * (4 + RA_TITLE), tail, 8);
	return k * (4 + RA_TITLE) + 8;
}

int ra_prepare(int i, char *arg, int n)
{
	static unsigned char wl[RA_WATCH_MAX * 4 + 2048 + RA_TITLES * (4 + RA_TITLE) + 8];
	char path[64], wlp[64];
	int len = ra_watchlist(set_get(&cfg, "logros", "servidor"), cv[i].hash, ra_id(i), wl, sizeof(wl) - RA_TITLES * (4 + RA_TITLE) - 8);
	int wn = len > 0 ? ra_wl_check(wl, len) : 0;
	if (wn > 0) len += ra_titles(i, wl + len);
	snprintf(wlp, sizeof(wlp), "%s/%s.wl", RA_DIR, cv[i].serial);
	FILE *f = len > 0 ? fopen(wlp, "wb") : NULL;
	int ok = f && fwrite(wl, 1, len, f) == (size_t)len;
	if (f) ok &= fclose(f) == 0;
	snprintf(path, sizeof(path), "%s/config/ra.toml", NDIR);
	if (ok && (f = fopen(path, "w"))) {
		ok = fputs("# written by NULD at each launch (phase 16b): RetroAchievements agent in the game\n"
		           "name = \"NULD RetroAchievements\"\n", f) >= 0;
		int st = src[(int)cv[i].src].type;
		if (st == SRC_HDD) // bsd-ata manages DEV9 (dev9_use = "ata"); hide it from the game so SMAP stays ours
			ok &= fputs("default_dev9 = \"hide\"\n", f) >= 0;
		if (st != SRC_UDPFS && st != SRC_UDPBD) { // udpfs / udpbd configs already load DEV9, smap and ministack
			if (st != SRC_HDD)
				ok &= fputs("depends = [\"dev9-hide\"]\n", f) >= 0;
			ok &= fprintf(f, "[[module]]\nfile = \"smap.irx\"\nenv = [\"EE\"]\n"
			                 "[[module]]\nfile = \"ministack.irx\"\nargs = [\"ip=%s\"]\nenv = [\"EE\"]\n", ra_me) > 0;
		}
		// load_order 30: after smap / ministack (20, the default). -cfg modules come first in Neutrino's list, so for a
		// nuld game the agent loaded before bsd-udpfs' ministack and never ran (console, 2026-10-03)
		ok &= fprintf(f, "[[module]]\nfile = \"raagent.irx\"\nargs = [\"srv=%s\", \"me=%s\"]\nenv = [\"EE\"]\nload_order = 30\n",
		              ra_srv_ip, ra_me) > 0;
		ok &= fclose(f) == 0;
	}
	ra_log("ra: %s watch list %d bytes (%d entries, %d titles), agent ip %s, client %s: %s", cv[i].serial, len, wn,
	       wn > 0 ? *(int *)(wl + len - 8) : 0, ra_me, ra_srv_ip, ok ? "on" : "off");
	if (ok) snprintf(arg, n, "-ra=%s", wlp); // the list, not ra.toml (7f6d40f passed the toml: no telemetry in v1.1-v1.2.2)
	return ok;
}
