// The web config's server (web_srv.h): the page (src/data/web_page.h, from assets/web/index.html) and a small JSON
// API under a token that changes every time the tab opens. LAN only, no PIN: any other path is a 404, which also
// keeps a browser on the same network (CSRF, DNS rebinding) out. Nothing in a request is ever run.
//   GET  /<tok>/                         the page
//   GET  /<tok>/api/state                settings (the panel's copy), themes, games and their options
//   POST /<tok>/api/set?sec=&key=&val=   a config.ini key; saved to the USB within a second
//   POST /<tok>/api/game?i=&k=&v=        a game's option (game_set); juegos.ini saved within a second
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <kernel.h>
#include <ps2ip.h>
#include "web_srv.h"
#include "web.h"
#include "net.h"
#include "settings.h"
#include "wizard.h"
#include "config.h"
#include "saves.h"
#include "web_page.h"

extern void *_gp;
#define BARRIER() __asm__ volatile("" ::: "memory") // the handoff's order: fill, then flag (and back)
#define OUT_MAX (224 << 10) // the state: ~10 KB of settings, ~140 B a game (MAXC 1024)

volatile int web_hits;
static char tok[8], url[48];
static volatile int run, alive;   // render thread: the server is wanted; the thread: not exited yet
static volatile int pending;      // server -> render: a request in rq_*; render -> server: 0 = out is the answer
static char rq_rest[64], rq_q[512];
static jbuf out;
static int out_st, cfg_dirty, games_dirty, dirty_f; // render thread
static unsigned char stack[0x4000] __attribute__((aligned(16)));

const char *web_url(void) { return run ? url : ""; }

static int send_all(int s, const char *b, int n) // polled: a phone that stops reading (locked) is dropped after 5 s
{
	for (int k, ms = 0; n > 0 && run && ms < 5000;)
		if ((k = send(s, b, n, 0x08)) > 0) b += k, n -= k, ms = 0;
		else usleep(10000), ms += 10;
	return n == 0;
}

static void answer(int s, int st, const char *type, const char *extra, const char *body, int n)
{
	char h[256];
	int hn = snprintf(h, sizeof(h), "HTTP/1.0 %d %s\r\nContent-Type: %s\r\nContent-Length: %d\r\nCache-Control: no-store\r\n"
	                  "%sConnection: close\r\n\r\n", st, st == 200 ? "OK" : st == 404 ? "Not Found" : "Error", type, n, extra);
	if (send_all(s, h, hn)) send_all(s, body, n);
}

static void serve(int s) // server thread
{
	static char buf[2048];
	char m[8], path[600], rest[64];
	const char *q;
	int n = 0, h = 0;
	for (int ms = 0; ms < 1000 && n < (int)sizeof(buf) - 1 && !(h = web_req(buf, n, m, sizeof(m), path, sizeof(path)));) {
		int r = recv(s, buf + n, sizeof(buf) - 1 - n, 0x08); // lwIP's MSG_DONTWAIT, as http_req
		if (r == 0) return;
		if (r > 0) n += r, buf[n] = 0;
		else usleep(10000), ms += 10;
	}
	if (h <= 0 || !web_route(path, tok, rest, sizeof(rest), &q)) { answer(s, 404, "text/plain", "", "404", 3); return; }
	web_hits++;
	if (!strcmp(rest, "/")) { answer(s, 200, "text/html; charset=utf-8", "Content-Encoding: gzip\r\n", (const char *)web_page, sizeof(web_page)); return; }
	snprintf(rq_rest, sizeof(rq_rest), "%s", rest), snprintf(rq_q, sizeof(rq_q), "%s", q);
	BARRIER();
	pending = 1;
	for (int ms = 0; pending && run && ms < 3000; ms += 5) usleep(5000);
	BARRIER();
	if (pending) answer(s, 503, "text/plain", "", "busy", 4); // the tab closed (web_poll drops it unanswered)
	else answer(s, out_st, "application/json", "", out.b, out.n);
	while (pending && run) usleep(5000); // rq_* stays as it is until the render thread is done with it
}

static void server(void *arg) // its own thread, while run
{
	(void)arg;
	struct sockaddr_in a = {0};
	a.sin_family = AF_INET, a.sin_port = htons(80), a.sin_addr.s_addr = htonl(INADDR_ANY);
	int ls = -1, one = 1;
	for (int k = 0; run; k++) { // the last session's connections may hold port 80 a while (TIME_WAIT): try again
		if (ls < 0 && (ls = socket(AF_INET, SOCK_STREAM, 0)) >= 0) setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
		if (ls >= 0 && bind(ls, (struct sockaddr *)&a, sizeof(a)) == 0 && listen(ls, 2) == 0) break;
		if (k == 0) printf("web: port 80 busy (socket %d), retrying\n", ls);
		usleep(500000);
	}
	if (ls >= 0)
		while (run) {
			fd_set fs;
			FD_ZERO(&fs);
			FD_SET(ls, &fs);
			struct timeval tv = {0, 200000}; // run is looked at five times a second
			if (select(ls + 1, &fs, NULL, NULL, &tv) <= 0) continue;
			int c = accept(ls, NULL, NULL);
			if (c < 0) continue;
			serve(c);
			// the browser closes first (it has the whole body by Content-Length): the side that closes first keeps the
			// connection 2 minutes in TIME_WAIT, and lwIP's few TCP slots are the console's, for achievements and Neutrino
			static char sink[64];
			for (int ms = 0, r; ms < 2000 && run && (r = recv(c, sink, sizeof(sink), 0x08)) != 0; ms += 10)
				if (r < 0) usleep(10000);
			close(c);
		}
	if (ls >= 0) close(ls);
	BARRIER();
	alive = 0;
	ExitDeleteThread();
}

static int open_i; // render thread: the game whose options the page shows (?open=)
static void hex(jbuf *j, const char *k, unsigned c) { jb_fmt(j, "\"%s\":\"#%06X\",", k, c & 0xFFFFFF); }

static void state(jbuf *j) // render thread
{
	static const char *const lk[] = {"es", "en", "pt"};
	jb_fmt(j, "{\"lang\":\"%s\",\"ver\":\"%s\",\"theme\":{", lk[lang], NULD_VERSION);
	hex(j, "bg", thm.bg), hex(j, "panel", thm.panel), hex(j, "row", thm.row), hex(j, "edge", thm.edge), hex(j, "dim", thm.dim);
	hex(j, "text", thm.text), hex(j, "text2", thm.text2), hex(j, "label", thm.label), hex(j, "accent", thm.accent);
	hex(j, "steel", thm.steel), jb_fmt(j, "\"inv\":\"#%06X\"},\"themes\":[", thm.inv & 0xFFFFFF);
	for (int t = 0; t < themes_n; t++) jb_raw(j, t ? ",[" : "["), jb_str(j, themes[t].key), jb_raw(j, ","), jb_str(j, themes[t].name), jb_raw(j, "]");
	jb_raw(j, "],\"s\":[");
	for (int i = 0; i < settings_n; i++) {
		const setting *s = &settings[i];
		int pw = !strcmp(s->key, "clave");
		const char *h = s->help;
		for (int k = i; !h && k > 0;) h = settings[--k].help; // the key's help, or the one before that covers it
		jb_raw(j, i ? ",{\"sec\":" : "{\"sec\":"), jb_str(j, s->sec), jb_raw(j, ",\"key\":"), jb_str(j, s->key);
		jb_raw(j, ",\"label\":"), jb_str(j, _(s->label)), jb_raw(j, ",\"help\":"), jb_str(j, h ? _(h) : "");
		jb_raw(j, ",\"vals\":"), jb_str(j, s->vals ? s->vals : ""), jb_fmt(j, ",\"tab\":%d,\"v\":", s->section);
		jb_str(j, pw ? "" : set_get(&w_cfg, s->sec, s->key)); // the password never leaves the console
		jb_fmt(j, ",\"pw\":%d}", pw ? *set_get(&w_cfg, s->sec, s->key) != 0 : -1);
	}
	jb_raw(j, "],\"vid\":[");
	for (int v = 0; v < 4; v++) jb_raw(j, v ? "," : ""), jb_str(j, vid_label(v));
	jb_raw(j, "],\"mc\":[");
	for (int v = 0; v < MC_N; v++) jb_raw(j, v ? "," : ""), jb_str(j, mc_label(v));
	jb_raw(j, "],\"gc\":[");
	for (int v = 0; v < 5; v++) jb_raw(j, v ? "," : ""), jb_str(j, gc_names(v));
	jb_raw(j, "],\"cp\":[");
	for (int v = 0; v < 4; v++) jb_raw(j, v ? "," : ""), jb_str(j, _(compat_labels[v]));
	jb_raw(j, "],\"oh\":["); // the △ rows' help, in their order (OPT_*)
	for (int v = 0; v < OPT_ROWS; v++) jb_raw(j, v ? "," : ""), jb_str(j, _(opt_help[v]));
	jb_raw(j, "],\"na\":"), jb_str(j, _(compat_na)); // the compat row with native video
	static const char *favs[64]; // the sections with favorito = si: one pass over juegos.ini, not one per game
	int nf = 0;
	for (int k = 0; k < games.n && nf < 64; k++)
		if (!strcasecmp(games.kv[k].key, "favorito") && !strcasecmp(games.kv[k].val, "si")) favs[nf++] = games.kv[k].sec;
	jb_raw(j, ",\"g\":[");
	for (int i = 1, first = 1; i < ncv; i++) {
		const entry *e = &cv[i];
		jb_raw(j, first ? "{\"i\":" : ",{\"i\":"), first = 0;
		jb_fmt(j, "%d,\"t\":", i), jb_str(j, e->title), jb_raw(j, ",\"s\":"), jb_str(j, e->serial);
		int f = 0;
		for (int k = 0; k < nf && !f && e->kind != K_DISC; k++) f = !strncasecmp(favs[k], game_key(i), INI_SEC - 1);
		jb_fmt(j, ",\"k\":%d,\"f\":%d", e->kind, f);
		if (e->kind == K_PS2 && i == open_i) { // the options of the game open on the page alone: lookups are not free
			char gc[6] = "";
			for (int k = 0, n = 0; k < 5; k++)
				if (game_gc(i, k)) gc[n++] = gc_modes[k], gc[n] = 0;
			jb_fmt(j, ",\"v\":%d,\"ev\":%d,\"m\":%d,\"em\":%d,\"c\":%d,\"gc\":\"%s\",\"hdl\":%d", game_vid(i), game_video(i),
			       game_mcv(i), game_mc(i), game_compat(i), gc, src[(int)e->src].type == SRC_HDL);
		}
		jb_raw(j, "}");
	}
	jb_raw(j, "]}");
}


static void handle(void) // render thread: rq_* -> out, out_st
{
	char sec[INI_SEC], key[INI_KEY], v[INI_VAL + 1], k[8];
	out.n = 0, out.full = 0, out.b[0] = 0, out_st = 200;
	if (!strcmp(rq_rest, "/api/state")) open_i = web_param(rq_q, "open", v, sizeof(v)) ? atoi(v) : 0, state(&out);
	else if (!strcmp(rq_rest, "/api/set") && web_param(rq_q, "sec", sec, sizeof(sec)) && web_param(rq_q, "key", key, sizeof(key)) &&
	         web_param(rq_q, "val", v, sizeof(v))) {
		const setting *s = set_find(sec, key);
		if (s && wiz_web_set(s, v)) {
			cfg_dirty = 1, dirty_f = 0;
			// read at boot (as wiz_save's w_restart): the page says to restart NULD
			int boot = !strcmp(sec, "red") || (!strcmp(sec, "juegos") && strcmp(key, "logo"));
			jb_fmt(&out, "{\"ok\":1,\"boot\":%d}", boot);
		} else out_st = 400, jb_raw(&out, "{\"ok\":0}");
	} else if (!strcmp(rq_rest, "/api/game") && web_param(rq_q, "i", v, sizeof(v)) && web_param(rq_q, "k", k, sizeof(k))) {
		char val[8] = "";
		web_param(rq_q, "v", val, sizeof(val));
		if (game_set(atoi(v), k, val)) games_dirty = 1, dirty_f = 0, jb_raw(&out, "{\"ok\":1}");
		else out_st = 400, jb_raw(&out, "{\"ok\":0}");
	} else out_st = 404, jb_raw(&out, "{\"ok\":0}");
	if (out.full) out_st = 500, out.n = 0, jb_raw(&out, "{\"ok\":0}");
}

void web_stop(void) // render thread, before a launch: no server thread or socket left when the network goes down
{
	run = 0;
	for (int t = 0; t < 300 && alive; t++) usleep(10000); // it looks at run every 200 ms; a send gives up within 5 s
}

void web_poll(int want) // render thread
{
	if (pending && !want) { BARRIER(); pending = 0; } // the tab closed: what came in is not applied
	if (pending) {
		handle();
		BARRIER();
		pending = 0;
	}
	if ((cfg_dirty || games_dirty) && ++dirty_f >= 60) { // at most about one write a second: spare the USB
		if (games_dirty) games_dirty = 0, games_save();
		if (cfg_dirty) cfg_dirty = 0, cfg_write_req = 1, SignalSema(icon_sema); // the one writer of config.ini
	}
	want = want && *net_ip() && !net_busy;
	if (!want && run) run = 0; // the thread sees it within 200 ms and exits; out stays for its next session
	if (!want || run || alive) return;
	if (!out.b && !(out.b = malloc(out.max = OUT_MAX))) return;
	static const char az[] = "abcdefghjkmnpqrstuvwxyz23456789"; // no 0/o, 1/l/i: read off a TV
	unsigned c;
	__asm__ volatile("mfc0 %0, $9" : "=r"(c)); // COP0.Count: when the tab opened, to the cycle
	for (int i = 0; i < 4; i++) tok[i] = az[(c >> (i * 5)) % (sizeof(az) - 1)], c = c * 0x01000193 + i;
	tok[4] = 0;
	snprintf(url, sizeof(url), "http://%s/%s", net_ip(), tok);
	ee_thread_t t = { .func = server, .stack = stack, .stack_size = sizeof(stack), .gp_reg = &_gp, .initial_priority = 0x40 };
	static int tid = -1;
	ee_thread_status_t ts;
	if (tid >= 0 && ReferThreadStatus(tid, &ts) >= 0) return; // the last one set alive = 0 but is not gone: its stack
	tid = CreateThread(&t);
	if (tid < 0) return;
	alive = run = 1, web_hits = 0;
	StartThread(tid, NULL);
}
