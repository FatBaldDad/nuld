#include "selfupd.h"
#include "settings.h"
#include "config.h"
#include "games.h"
#include "wizard.h"

// ---- self-update (#15): the latest release's signed update.txt (update.c) names NULD's own files; a newer version
// shows a toast and the wizard's first row, which downloads, checks and swaps them (the old ones stay as .old) ----
#define UPD_URL "https://github.com/danielnuld/nuld/releases/latest/download/"
upd_manifest upd;
volatile int upd_avail; // 1 a newer signed release (toast pending), 2 told
int upd_row = -1, upd_seen, upd_go; // the notice panel's row (-1 closed); closed once; Install now asked
static char upd_base[160];

void update_check(void) // loader thread; the network is up for the covers anyway
{
	if (strcasecmp(set_get(&cfg, "actualizaciones", "buscar"), "si") || net_busy || net_ready() < 0) return;
	snprintf(upd_base, sizeof(upd_base), "%s", ini_get(&cfg, "actualizaciones", "url", UPD_URL)); // url: tests only
	int max = 16 << 10, body, len, sbody, slen, st, ss = 0, sig = 0;
	char *t = malloc(max), *g = malloc(max), url[200];
	snprintf(url, sizeof(url), "%supdate.txt", upd_base);
	st = t && g ? net_fetch(url, t, max - 1, &body, &len) : NET_ERR_PROTO;
	if (st == 200) {
		t[body + len] = 0;
		snprintf(url, sizeof(url), "%supdate.sig", upd_base);
		ss = net_fetch(url, g, max, &sbody, &slen);
		sig = ss == 200 && upd_verify(t + body, len, (unsigned char *)g + sbody, slen);
		if (sig && upd_parse(t + body, &upd) && upd_newer(upd.version, NULD_VERSION)) // omitir: no toast, no panel
			upd_avail = strcasecmp(set_get(&cfg, "actualizaciones", "omitir"), upd.version) ? 1 : 2;
	}
	FILE *lf = fopen(LOG_TXT, "a");
	if (lf) fprintf(lf, "nuld update: %s %d, sig %d %s, latest %s, this %s%s (%s)\n", upd_base, st, ss, sig ? "ok" : "BAD",
	                sig ? upd.version : "?", NULD_VERSION, upd_avail ? ": NEWER" : "", net_why), fclose(lf);
	free(t), free(g);
}

int upd_notice(void) // START opens the notice: a newer version, not put off for good, not closed yet
{
	return upd_avail && !upd_seen && strcasecmp(set_get(&cfg, "actualizaciones", "omitir"), upd.version);
}

int upd_mb10(void) // what installing downloads at most, in tenths of a MB
{
	long long b = 0;
	for (int k = 0; k < upd.n; k++) b += upd.f[k].size;
	return (int)((b * 10 + (1 << 19)) >> 20);
}

volatile int upd_k = -1, upd_phase, upd_done; // the file being worked on, 1 downloading / 2 writing, bytes written

void update_install(void) // icon thread: every file that differs, downloaded and checked first, then swapped
{
	int max = (4 << 20) + (64 << 10), body, len, ok = 1, todo[UPD_MAXF] = {0};
	char *buf = malloc(max), path[96], np[100], op[100], hex[65], url[220];
	w_nsum = 0;
	for (int k = 0; k < upd.n && ok; k++) {
		upd_file *f = &upd.f[k];
		snprintf(path, sizeof(path), "%s/%s", homedev, f->dest);
		snprintf(w_sum[k], 100, _("%s: downloading..."), f->dest);
		w_nsum = k + 1; // the panel shows the line while it works
		FILE *fp = buf ? fopen(path, "rb") : NULL;
		int n = fp ? (int)fread(buf, 1, max, fp) : -1;
		if (fp) fclose(fp);
		if (n == f->size && (upd_sha256(buf, n, hex), !strcmp(hex, f->sha))) { snprintf(w_sum[k], 100, _("%s: up to date"), f->dest); continue; }
		snprintf(url, sizeof(url), "%s%s", upd_base, f->asset);
		upd_k = k, upd_phase = 1, net_got = 0;
		int st = buf ? net_fetch(url, buf, max, &body, &len) : NET_ERR_PROTO;
		ok = st == 200 && len == f->size && (upd_sha256(buf + body, len, hex), !strcmp(hex, f->sha));
		snprintf(np, sizeof(np), "%s.new", path);
		if (ok) snprintf(w_sum[k], 100, _("%s: writing..."), f->dest);
		upd_phase = 2, upd_done = 0;
		if (ok && (fp = fopen(np, "wb"))) { // in 64 KB pieces, for the bar
			for (int w; ok && upd_done < len; upd_done += w)
				w = len - upd_done < (64 << 10) ? len - upd_done : 64 << 10, ok = fwrite(buf + body + upd_done, 1, w, fp) == (size_t)w;
			ok &= fclose(fp) == 0;
		}
		else ok = 0;
		todo[k] = ok;
		snprintf(w_sum[k], 100, "%s: %s", f->dest, ok ? _("downloaded and checked") :
		         st != 200 ? _("download ERROR") : _("ERROR: does not match"));
	}
	for (int k = 0; k < upd.n; k++) { // all or nothing: the swap only once every file is in
		if (!todo[k]) continue;
		snprintf(path, sizeof(path), "%s/%s", homedev, upd.f[k].dest);
		snprintf(np, sizeof(np), "%s.new", path), snprintf(op, sizeof(op), "%s.old", path);
		if (!ok) { remove(np); continue; }
		remove(op);
		rename(path, op);
		if (rename(np, path)) ok = 0, snprintf(w_sum[k], 100, _("%s: install ERROR (%s.old kept)"), upd.f[k].dest, upd.f[k].dest);
	}
	upd_phase = 0;
	free(buf);
	snprintf(w_sum[w_nsum++], 100, ok ? _("NULD %s installed") : _("Not updated"), upd.version);
	if (ok) upd_avail = 0;
}
