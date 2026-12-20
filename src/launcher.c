// NULD launcher (ORBIT until v1.1): loading screen + home screen in the NULD look (the canvas "NULD — identidad",
#include "settings.h"
// https://claude.ai/artifact/Nme3Y6XiWdQGTsMA2YbnbS; splash.c is link.elf's). Specs: openspec launcher-ui, cover-art.
// A loader thread brings up the IOP/USB, reads the memory cards and the games; a cover thread loads the covers on screen
// (mass0:/covers/<serial>.c16 256x368 + <serial>_s.c16 184x264, tools/covers.py) while the render thread animates;
// gfx_flip sleeps on a vsync semaphore, so the loader runs in between. Frame time = COP0.Count (ps2tek:1117-1121)
// from gfx_begin to the GS FINISH of gfx_end; the first 3 windows of 600 frames go to mass0:/launcher.txt.

#include "launcher.h"
#include "views.h"
#include "config.h"
#include "saves.h"
#include "covers.h"
#include "games.h"
#include "disc.h"
#include "sound.h"
#include "ra.h"
#include "selfupd.h"
#include "wizard.h"
#include "web_srv.h"
#include "home.h"
#include "launch.h"
#include "homeroot.h"
#include "homemove.h"

#define WINDOW 600             // frames per measurement (10 s at 60 Hz)
#define FRAME_US 16667
#define HOLD 150               // splash: frames of black before the timeline (2.5 s)

static inline u32 cycles(void) { u32 c; __asm__ volatile("mfc0 %0, $9" : "=r"(c)); return c; }
static u32 to_us(u32 c) { return (u32)((u64)c * 1000 / 294912); } // 294.912 MHz (ps2tek:345)
static int cmp(const void *a, const void *b) { return *(const u32 *)a > *(const u32 *)b ? 1 : *(const u32 *)a < *(const u32 *)b ? -1 : 0; }

static volatile int vmc_net_want = -1; // a server game's card for the loader thread (phase 20)
static home_arg harg;                  // argv[0] as main read it (phase 19); the loader finds the home from it
static volatile int home_wait;         // loader: started from a memory card and no device has nuld/ yet (D3)

static void home_self(const char *argv0) // loader: this ELF's path and the argv[0] to start it again with (restart_self, NULD.CNF)
{
	if (harg.kind == HOME_MC || !*harg.rel) // the ELF is not on the home (a memory card), or its path is unknown
		snprintf(self_path, sizeof(self_path), "%s", argv0 && strchr(argv0, ':') ? argv0 : "mass0:/launcher.elf");
	else snprintf(self_path, sizeof(self_path), "%s%.116s", homedev, harg.rel);
	if (harg.kind == HOME_MC || !*harg.rel) snprintf(self_arg0, sizeof(self_arg0), "%s", self_path);
	else home_arg0(&harg, homedev, self_arg0, sizeof(self_arg0));
}
static const char *argv0; // main's

static u8 loader_stack[0x20000] __attribute__((aligned(16)));
extern void *_gp;

static void loader(void *arg) // lower priority than the render thread: runs while gfx_flip sleeps
{
	(void)arg;
	int ok = iop_load();
	sound = ok ? sound_init() : -1;
	int htype = SRC_USB; // usb: the home is mounted (phase 19: whatever device it is)
	while (ok && !(usb = home_find(&harg, homedev, sizeof(homedev), &htype)) && harg.kind == HOME_MC)
		home_wait = 1, sleep(2); // D3: no NULD without a home; the splash says what is missing until one appears
	home_wait = 0;
	if (usb) home_paths(), home_self(argv0), load_config(), hm_boot(htype);
	printf("home: %s (argv[0] %s, kind %d) %s\n", homedev, argv0 ? argv0 : "-", harg.kind, usb ? "up" : "not found");
	stage = 1; // the splash sound waits for this: the volume is known
	scan_cards();
	ee_sema_t sema = { .init_count = 0, .max_count = 1 };
	icon_sema = CreateSema(&sema);
	ee_thread_t it = { .func = icon_thread, .stack = icon_stack, .stack_size = sizeof(icon_stack), .gp_reg = &_gp,
	                   .initial_priority = 0x40 };
	int itid = icon_sema >= 0 ? CreateThread(&it) : -1;
	if (itid >= 0) StartThread(itid, NULL);
	if (itid >= 0 && stub_install) SignalSema(icon_sema); // install the IGR boot stub in the background
	if (usb && ra_on) ra_sema = CreateSema(&sema);        // selections wait here until the covers are done
	stage = 2;
	clock_t c0 = clock();
	if (usb) {
		FILE *f = fopen(NEUTRINO, "rb");
		neutrino = f != NULL;
		if (f) { // the NULD fork's usage text names -igrexit; the official build would reject the option
			fseek(f, 0, SEEK_END);
			long n = ftell(f);
			char *b = n > 0 && n < (4 << 20) ? malloc(n) : NULL;
			fseek(f, 0, SEEK_SET);
			if (b && fread(b, 1, n, f) == (size_t)n)
				for (long i = 0; i + 8 <= n; i++) {
					neutrino_igr |= !memcmp(b + i, "-igrexit", 8);
					neutrino_menu |= !memcmp(b + i, "-igrmenu", 8); // phase 13 fork
					neutrino_ra |= !memcmp(b + i, "-ra=<file>", 10); // phase 16b fork (its usage text)
					neutrino_lang |= !memcmp(b + i, "-igrlang=", 9); // phase 18 fork
				}
			free(b);
			fclose(f);
		}
		nsrc = 1, src[0].type = htype, src[0].unit = homedev[strlen(homedev) - 2] == '1', strcpy(src[0].root, homedev); // the home
		udpfs_cat = *set_get(&cfg, "juegos", "servidor") != 0;
		unsigned hbits = htype == SRC_HDD || htype == SRC_HDL ? 1u << SRC_HDD | 1u << SRC_HDL : 1u << htype; // one disk
		const char *why = src_init(src_want & ~hbits, set_get(&cfg, "red", "ip"), NDIR, !udpfs_cat);
		if (why && !src_why) src_why = why;
		covers_dir();
		load_games();
	}
	load_ms = (int)((clock() - c0) * 1000 / CLOCKS_PER_SEC);
	printf("%d games loaded in %d ms, neutrino %d (nuld igr %d)\n", ncv, load_ms, neutrino, neutrino_igr);
	FILE *lf = usb ? fopen(LOG_TXT, "a") : NULL; // the toast is gone after a few seconds
	if (lf) fprintf(lf, "nuld games: %d in %d ms, sources %d%s%s (me %s, net %d %s)\n", ncv, load_ms, nsrc,
	                src_why ? ": " : "", src_why ? src_why : "", net_ip(), net_res, net_why), fclose(lf);
	stage = 3;
	cover_lock = CreateSema(&(ee_sema_t){ .init_count = 1, .max_count = 1 });
	cover_sema = CreateSema(&sema);
	// above the loader (0x40): equal priorities never time-slice on the EE, and the loader's HTTPS (covers, achievements)
	// and game hashing kept the covers on screen waiting; it mostly waits on the USB, so it costs the others little
	ee_thread_t ct = { .func = cover_thread, .stack = cover_stack, .stack_size = sizeof(cover_stack), .gp_reg = &_gp,
	                   .initial_priority = 0x30 };
	int ctid = cover_lock >= 0 && cover_sema >= 0 ? CreateThread(&ct) : -1;
	if (ctid >= 0) StartThread(ctid, NULL);
	else cover_sema = -1; // no thread: generic covers
	ee_thread_t dt = { .func = disc_thread, .stack = disc_stack, .stack_size = sizeof(disc_stack), .gp_reg = &_gp,
	                   .initial_priority = 0x40 };
	if ((disc_tid = CreateThread(&dt)) >= 0) StartThread(disc_tid, NULL);
	if (usb) art_import(), download_covers(); // the home screen is already up: covers pop in as they arrive
	int upd_left = usb; // the update check's HTTPS takes seconds: an achievements query waiting goes first
	if (upd_left && ra_sema < 0) upd_left = 0, update_check();
	if (ra_sema >= 0) ra_log("ra: worker up, covers state %d", dl_state);
	while (ra_sema >= 0) { // achievements: woken by the render thread on a selection (phase 16)
		if (!upd_left) WaitSema(ra_sema);
		else if (PollSema(ra_sema) < 0) { upd_left = 0, update_check(); continue; } // nothing asked: check now
		int v = vmc_net_want, port; // a server game's card and save icon (phase 20)
		if (v >= 0 && !ra_launching) {
			vmc_net_want = -1, ra_busy = 1, vmc_load(v), vmc_state[v] = 2;
			if (newest_save(v, &port)) gicon_state[v] = 1, gicon[v] = load_icon(v), gicon_state[v] = 2;
			ra_busy = 0;
		}
		int l = ra_list_want; // the Logros panel first: the user is looking at it
		if (l >= 0 && !ra_abort && !ra_launching) ra_list_want = -1, ra_busy = 1, ra_load_list(l), ra_busy = 0;
		int i = ra_want;
		if (i >= 0 && !ra_state[i] && !ra_abort && !ra_launching) ra_busy = 1, ra_state[i] = 1, ra_state[i] = ra_game(i), ra_busy = 0;
	}
	ExitThread();
}

int vmc_net_ask(int i) // the worker loop below runs only with achievements on
{
	if (ra_sema < 0) return 0;
	vmc_state[i] = 1, vmc_net_want = i, SignalSema(ra_sema);
	return 1;
}

// ---- splash: the NULD loading screen (splash.c) with the loader's progress under the status line, at 60 Hz ----
static float shown; // displayed progress, eased towards the real one

static void splash(int t, float fade)
{
	char st[64];
	float goal = stage < 2 ? 0.05f * stage : stage == 3 ? 1 : 0.1f + 0.9f * (total_n ? (float)done_n / total_n : 0);
	shown += (goal - shown) * 0.08f;
	if (stage == 0) snprintf(st, sizeof(st), home_wait ? _("No nuld/ folder on USB, MX4SIO, iLink or HDD: retrying") : _("Starting USB"));
	else if (stage == 1) snprintf(st, sizeof(st), _("Reading memory cards"));
	else snprintf(st, sizeof(st), _("Loading games  %02d / %02d"), done_n, total_n);
	gfx_begin();
	if (T->splash) { // the theme's own splash; the status and the progress come in when it says
		gfx_alpha((int)(0x80 * T->splash(t / 60.f)));
		gfx_tracking(3), text_c(&gfx_font_mono, T->status_y, st, LABEL), gfx_tracking(0);
		gfx_rect(490, T->status_y + 38, 300, 2, EDGE);
		gfx_rect(490, T->status_y + 38, (int)(300 * shown), 2, ACID);
		gfx_alpha(0x80);
	} else {
		splash_msg(st);
		splash_draw(t / 60.f);
		gfx_alpha(0x80);
		gfx_rect(490, 524, 300, 2, EDGE);
		gfx_rect(490, 524, (int)(300 * shown), 2, ACID);
	}
	if (fade > 0) { gfx_alpha((int)(0x80 * fade)); gfx_rect(0, 0, GFX_W, GFX_H, 0); }
	gfx_end();
	gfx_flip();
}

int main(int argc, char *argv[])
{
	argv0 = argc > 0 ? argv[0] : NULL;
	home_parse(argv0, &harg); // the loader finds the home (phase 19); its paths are mass0:'s until then
	home_paths();
	snprintf(self_path, sizeof(self_path), "%s", argc > 0 && strchr(argv[0], ':') ? argv[0] : "mass0:/launcher.elf"); // until the home is found
	snprintf(self_arg0, sizeof(self_arg0), "%s", self_path);
	if (!gfx_init()) printf("gfx_init: VRAM pool too small\n");
	splash_ver = NULD_VERSION + 1; // "1.2"
	thm = themes[TH_TORRES].pal;
	ChangeThreadPriority(GetThreadId(), 0x20); // render thread above the loader
	ee_thread_t th = { .func = loader, .stack = loader_stack, .stack_size = sizeof(loader_stack), .gp_reg = &_gp,
	                   .initial_priority = 0x40 };
	int tid = CreateThread(&th);
	StartThread(tid, NULL);

	// HOLD frames of black first: after the mode change the HDMI adapter and the TV take seconds to show a picture,
	// and on the console the user saw only the final logo (the timeline had already run). ponytail: fixed guess,
	// make it a setting if other TVs need more or less.
	clock_t c0 = clock();
	u64 frame_us = 0;
	int t = 0, end = -1, start = -1; // splash until loaded and past the timeline's last key, then 20 frames to black
	for (;; t++) {
		if (start < 0 && t >= HOLD && (stage >= 1 || t >= HOLD + 360)) { // audio + config ready (or 6 s more): go together
			start = t;
			theme_set(theme_id); // config.ini is read by now (or never will be: Torres, 720p); up to a second, still black
			gfx_crt(crt);
			play(T->flags & TF_PIANO ? S_TORRES : S_SPLASH, 100);
		}
		int tt = start < 0 ? -1 : t - start;
		if (end < 0 && stage == 3 && tt >= T->splash_frames && shown > 0.98f) end = tt; // Torres: its camera lands at 5 s
		if (end >= 0 && tt - end > 20) break;
		u32 f0 = cycles();
		if (tt >= 0) splash(tt, end < 0 ? 0 : span(tt, end, end + 20));
		else { gfx_begin(); gfx_alpha(0x80); gfx_rect(0, 0, GFX_W, GFX_H, 0); gfx_end(); gfx_flip(); }
		frame_us += to_us(cycles() - f0); // per frame, so the 14.6 s COP0 wrap does not matter
	}
	int splash_ms = (int)((clock() - c0) * 1000 / CLOCKS_PER_SEC);
	printf("splash: %d frames, %u us/frame by COP0\n", t, t ? (unsigned)(frame_us / t) : 0);
	FILE *fp = usb ? fopen(LOG_TXT, "a") : NULL; // frames vs wall time: did the animation run at 60 Hz?
	if (fp) {
		fprintf(fp, "nuld splash: %d frames (%d black) in %d ms by clock(), %u ms by COP0 = %u us/frame (16667 expected)\n",
		        t, HOLD, splash_ms, (unsigned)(frame_us / 1000), t ? (unsigned)(frame_us / t) : 0);
		fclose(fp);
	}

	static u32 build[WINDOW];
	u32 med = 0, max = 0, missed = 0, win_missed = 0, windows = 0, last_vsync = 0;
	int sel = 0, n = 0, idle = 0, overlay = 0, toast = 0, opt = -1, opt_mc = 0, switching = 0, booted = 0;
	static char why_sel[160];
	if (src_why) toast = 300, toast_msg = why_sel, // a source that did not come up (phase 14); SELECT lists them all (#4)
		snprintf(why_sel, sizeof(why_sel), _("%s  (SELECT: status)"), src_why);
	float s = 0;
	unsigned prev = 0;
	int hold = 0; // frames the same direction has been held
	const char *saved = usb ? "" : _("  NO USB");
	char text[1536];

	for (int f = 0;; f++) {
		unsigned b = pad_buttons(), pressed = b & ~prev, dir = b & (PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN), rep = 0;
		// a held direction repeats (#26): after 20 frames every 4th, after 80 every 2nd. rep: this frame's repeat,
		// which moves but plays no edge sound
		hold = dir && dir == (prev & (PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN)) ? hold + 1 : 0;
		if (hold > 20 && hold % (hold > 80 ? 2 : 4) == 0) rep = dir, pressed |= dir;
		prev = b;
		frame_n++;
		if (pressed & (PAD_L2 | PAD_R2) && (b & (PAD_L2 | PAD_R2)) == (PAD_L2 | PAD_R2) && w_job != 2) { // not mid-save (it would undo it) // blind: 720p <-> 480i
			gfx_crt(crt ^= 1);
			ini_set(&cfg, "video", "pantalla", crt ? "480i" : "720p");
			if (wiz >= 0) ini_set(&w_cfg, "video", "pantalla", crt ? "480i" : "720p"); // or the panel's save undoes it
			cfg_write_req = 1, SignalSema(icon_sema); // the icon thread writes it: one writer of config.ini
		}
		cover_evict();
		if (disc_new) { // the disc thread staged a change: apply it between frames (the GS is done with the old covers)
			void *ob = cv[0].big, *os = cv[0].small, *oh = cv[0].half;
			cv[0] = disc_stage;
			free(ob), free(os), free(oh);
			if (gicon_state[0] == 2) gicon_state[0] = 0, gicon[0] = NULL; // ponytail: the old icon leaks (rare, small)
			disc_new = 0;
		}
		web_poll(wiz_web()); // the web config (v1.5-1): its requests, saves, and the server on / off with the PHONE tab
		refilter();
		if (!nord && filter != F_ALL) filter = F_ALL, refilter(); // the last favourite went: back to all
		if (nord && pos[sel] < 0) sel = order[0]; // e.g. the disc changed kind under a PS1 filter
		if (stub_new) stub_new = 0, toast = 240, toast_msg = _("Boot stub installed on the memory card: BOOT/NULD.ELF");
		static char upd_msg[96];
		if (upd_avail == 1) upd_avail = 2, toast = 360, toast_msg = upd_msg, // #15
			snprintf(upd_msg, sizeof(upd_msg), _("NULD %s available: START to see what's new"), upd.version);
		static int ra_told; // phase 16: once per boot
		if (ra_down && !ra_told) ra_told = 1, toast = 240, toast_msg = ra_down == 1 ? _("Achievements: no network") : _("Achievements: no server");
		if (w_first && usb && booted) wiz_open(), w_first = 0, play(S_PANEL, 70); // first boot (#15)
		static int old_told; // a moved home: the old copy is offered for deleting, once per boot until decided
		if (!old_told && hm_old_m >= 0 && usb && booted && wiz < 0 && upd_row < 0) old_told = 1, wiz_open_old(), play(S_PANEL, 70);
		if (upd_row >= 0) { // the update notice (roadmap v1.4): Install now / Later / Don't remind me
			if (pressed & PAD_DOWN) { if (upd_row < 2) upd_row++, play(S_MOVE, 70); else play(S_EDGE, 80); }
			if (pressed & PAD_UP) { if (upd_row > 0) upd_row--, play(S_MOVE, 70); else play(S_EDGE, 80); }
			if (pressed & PAD_CROSS && upd_row == 0) // the setup panel's install: its progress and its summary
				upd_row = -1, upd_seen = 1, upd_go = 1, wiz_open(), play(S_CONFIRM, 80);
			else if (pressed & PAD_CROSS && upd_row == 2) {
				ini_set(&cfg, "actualizaciones", "omitir", upd.version);
				cfg_write_req = 1, SignalSema(icon_sema); // the icon thread writes it: one writer of config.ini
				toast = 180, toast_msg = _("Not reminded of this version");
				upd_row = -1, upd_seen = 1, play(S_PANEL, 70);
			} else if (pressed & (PAD_CROSS | PAD_CIRCLE | PAD_START)) upd_row = -1, upd_seen = 1, play(S_PANEL, 70);
		} else if (wiz >= 0) { // setup wizard owns the pad until ○ / Save (#15)
			if (upd_go && w_done >= 1 && w_job == 0) upd_go = 0, w_job = 3, SignalSema(icon_sema); // after the cards are read
			if (w_done == 2) { // saved: NULD starts again only if the sources or the network changed
				int c = !strcasecmp(set_get(&cfg, "video", "pantalla"), "480i"); // the menu screen applies at once
				if (c != crt) gfx_crt(crt = c);
				if (w_quiet) wiz = -1, toast = 180, toast_msg = _("Setup saved");
				else if (pressed & PAD_CROSS) { if (w_restart) restart_self(); else wiz = -1, play(S_PANEL, 70); }
			}
			else if (w_job != 2) wiz_input(pressed, rep);
		} else if (opt >= 0) { // options panel owns the pad until △/○
			if (pressed & PAD_DOWN) { if (opt < opt_rows(sel) - 1) opt++, play(S_MOVE, 70); else if (!rep) play(S_EDGE, 80); }
			if (pressed & PAD_UP) { if (opt > 0) opt--, play(S_MOVE, 70); else if (!rep) play(S_EDGE, 80); }
			if (pressed & (PAD_RIGHT | PAD_CROSS)) opt_change(sel, opt, 1), play(S_MOVE, 70);
			if (pressed & PAD_LEFT) opt_change(sel, opt, -1), play(S_MOVE, 70);
			if (pressed & (PAD_TRIANGLE | PAD_CIRCLE)) {
				play(S_PANEL, 70);
				opt = -1;
				if (cv[sel].kind == K_PS2 && game_mc(sel) != opt_mc) { // another memory card: list it again (phase 14)
					if (vmc_state[sel] == 2) free(vdir[sel]), vdir[sel] = NULL, vmc_state[sel] = 0; // 1: in flight, ponytail
					if (gicon_state[sel] == 2) gicon_state[sel] = 0, gicon[sel] = NULL; // ponytail: the old icon leaks
				}
				if (usb && !games_save())
					toast = 180, toast_msg = _("Could not save the options to the USB");
			}
		} else if (ach_row >= 0) { // Logros panel owns the pad until ○/△ (phase 16)
			int n = ra_list_for == sel && ra_list_st == 2 ? ra_list_n : 0, d = 0;
			if (pressed & PAD_DOWN) d = 1;
			if (pressed & PAD_UP) d = -1;
			if (pressed & PAD_RIGHT) d = ACH_ROWS;
			if (pressed & PAD_LEFT) d = -ACH_ROWS;
			if (d) {
				int r = ach_row + d < 0 ? 0 : ach_row + d > n - 1 ? (n ? n - 1 : 0) : ach_row + d;
				if (r != ach_row) ach_row = r, play(S_MOVE, 70); else if (!rep) play(S_EDGE, 80);
			}
			if (pressed & (PAD_CIRCLE | PAD_TRIANGLE)) ach_row = -1, play(S_PANEL, 70);
		} else {
			if (pressed & PAD_CIRCLE && ncv && ra_game_ok(sel) && ra_state[sel] == RA_SET) { // ○ Logros
				ach_row = 0;
				if (ra_list_for != sel || ra_list_st < 0) // ask the worker; the panel says "Cargando" meanwhile
					ra_list_for = sel, ra_list_st = 1, ra_list_want = sel, SignalSema(ra_sema);
				play(S_PANEL, 70);
			}
			// steps per view: carousel ←→ 1; grid ←→ 1, ↑↓ a row; list ↑↓ 1, ←→ 8 (clamped; the edge sound at the ends)
			int step = 0;
			if (pressed & PAD_RIGHT) step = view == V_LIST ? 8 : 1;
			if (pressed & PAD_LEFT) step = view == V_LIST ? -8 : -1;
			if (pressed & PAD_DOWN && view != V_CAROUSEL) step = view == V_GRID ? GCOLS : 1;
			if (pressed & PAD_UP && view != V_CAROUSEL) step = view == V_GRID ? -GCOLS : -1;
			if (step && nord) { // through the filter's order
				int p = pos[sel] + step < 0 ? 0 : pos[sel] + step > nord - 1 ? nord - 1 : pos[sel] + step;
				if (order[p] != sel) sel = order[p], play(S_MOVE, 70); else if (!rep) play(S_EDGE, 80);
			}
			int lstep = (pressed & PAD_R2 && !(b & PAD_L2) ? 1 : 0) - (pressed & PAD_L2 && !(b & PAD_R2) ? 1 : 0);
			if (lstep && nord) { // L2 / R2 alone: previous / next letter (#26); both together: the CRT switch above
				static const char *ttl[MAXC];
				for (int p = 0; p < nord; p++) ttl[p] = cv[order[p]].title;
				int p = title_jump(ttl, nord, pos[sel], lstep);
				if (order[p] != sel) sel = order[p], play(S_MOVE, 70); else play(S_EDGE, 80);
			}
			int fstep = (pressed & PAD_R1 ? 1 : 0) - (pressed & PAD_L1 ? 1 : 0);
			if (fstep) { // next / previous filter that shows something; the selection stays if it still shows
				int fl = filter;
				do fl = (fl + fstep + F_N) % F_N; while (fl != F_ALL && !filter_has(fl));
				filter = fl;
				refilter();
				if (pos[sel] < 0) { // the nearest shown entry in list order
					int best = order[0];
					for (int p = 0; p < nord; p++) if (abs(order[p] - sel) < abs(best - sel)) best = order[p];
					sel = best;
				}
				for (int i = 0; i < ncv; i++) wave[i] = pos[i] < 0 ? 0 : (abs(pos[i] - pos[sel]) < 10 ? abs(pos[i] - pos[sel]) : 10) * 2;
				switching = 50, vlabel = 70, label_filter = 1;
				play(S_PANEL, 70);
			}
			if (pressed & PAD_SQUARE && ncv) { // next view: every cover flies to its new place, in a wave from sel
				view = (view + 1) % V_N;
				for (int i = 0; i < ncv; i++) wave[i] = pos[i] < 0 ? 0 : (abs(pos[i] - pos[sel]) < 10 ? abs(pos[i] - pos[sel]) : 10) * 2;
				switching = 50, vlabel = 70, label_filter = 0, state_dirty = 1;
				if (icon_sema >= 0) SignalSema(icon_sema);
				play(S_PANEL, 70);
			}
			if (pressed & PAD_SELECT) overlay ^= 1, play(S_PANEL, 70);
			if (pressed & PAD_START && usb) { // the update notice first, while there is one (roadmap v1.4); else setup (#15)
				if (upd_notice()) upd_row = 0; else wiz_open();
				play(S_PANEL, 70);
			}
			if (pressed & PAD_TRIANGLE && ncv && cv[sel].kind != K_DISC) opt = 0, opt_mc = game_mc(sel), play(S_PANEL, 70);
			if (pressed & PAD_CROSS && ncv) {
				const char *why = launch_problem(sel);
				play(why ? S_EDGE : S_CONFIRM, 85);
				if (!why) launch(sel); // does not return when the program loads
				toast = 150, toast_msg = why ? why : launch_err ? launch_err : _("Could not start");
			}
		}
		if (toast > 0) toast--;
		idle = b ? 0 : idle + 1;
		if (overlay && idle > 300 && nord) sel = order[f / 90 % nord]; // overlay + 5 s idle: hands-free gate run
		int ps = pos[sel] < 0 ? 0 : pos[sel]; // the selection's place in the filter
		s += (ps - s) * 0.2f;
		if (fabsf(ps - s) < 0.002f) s = ps; // snap: rest positions are whole pixels
		float k = 1 - 3 * fabsf(ps - s);
		if (ps / GCOLS < gtop) gtop = ps / GCOLS;            // grid: the selection's row stays one of the two shown
		if (ps / GCOLS > gtop + 1) gtop = ps / GCOLS - 1;
		ltop = ps - 4 > nord - LVIS ? nord - LVIS : ps - 4;  // list: the selection 4 rows down when it can be
		if (ltop < 0) ltop = 0;
		if (!booted) { // first home frame: covers in place but transparent, fading in as a wave from the selection
			booted = 1;
			for (int i = 0; i < ncv; i++) shown_box[i] = target(i, sel), shown_box[i].a = 0,
			                              wave[i] = (abs(i - sel) < 12 ? abs(i - sel) : 12) * 2;
			lscroll = ltop, pill_y = LY0 + (ps - ltop) * LROW;
		}
		animate(sel, switching > 0 ? 0.16f : 0.2f);
		if (switching > 0) switching--;
		if (vlabel > 0) vlabel--;
		ease_to(&lscroll, ltop, 0.2f, 0.002f);
		ease_to(&pill_y, LY0 + (ps - lscroll) * LROW, 0.35f, 0.3f);
		ease_to(&lpres, view == V_LIST, 0.12f, 0.004f);

		int tk = overlay ? status_text(text, sizeof(text)) : 0;
		snprintf(text + tk, sizeof(text) - tk, _("WINDOW %u (%d FRAMES): MEDIAN %u us  MAX %u us  MISSED VSYNC %u%s\n"
		         "GOAL: MAX <= 8333 us AND 0 MISSED.  LOAD: %d COVERS IN %d ms\n"
		         "HANDS OFF FOR 5 s, THE SELECTION MOVES BY ITSELF"),
		         windows, WINDOW, med, max, win_missed, saved, ncv, load_ms);
		u32 t0 = cycles();
		home(sel, s, k, toast, opt, overlay ? text : NULL, 1 - span(f, 0, 20));
		build[n] = to_us(cycles() - t0);

		gfx_flip();
		u32 now = cycles();
		if (n > 0 && to_us(now - last_vsync) > FRAME_US * 3 / 2) missed++; // n == 0: gap includes the file write
		last_vsync = now;

		if (++n == WINDOW) {
			qsort(build, WINDOW, sizeof(u32), cmp);
			med = build[WINDOW / 2], max = build[WINDOW - 1];
			windows++;
			printf("window %u: median %u us max %u us missed %u\n", windows, med, max, missed);
#ifdef TORRES_BENCH // one part left out per window: what each costs on the console
			static const char var[6] = {0, 1, 2, 4, 8, 16};
			FILE *bf = usb && windows <= 12 ? fopen(LOG_TXT, "a") : NULL;
			if (bf) fprintf(bf, "torres bench %d: median %u us  max %u us  missed %u\n", torres_bench, med, max, missed), fclose(bf);
			torres_bench = var[windows % 6];
#endif
			FILE *fp = usb && windows <= 3 ? fopen(LOG_TXT, "a") : NULL;
			if (fp) {
				fprintf(fp, "nuld window %u (%d frames, %d covers, overlay %d): median %u us  max %u us  missed vsync %u  "
				        "load %d ms\n", windows, WINDOW, ncv, overlay, med, max, missed, load_ms);
				saved = fclose(fp) == 0 ? _("  (SAVED TO USB)") : _("  (SAVE ERROR)");
			}
			win_missed = missed, n = 0, missed = 0;
		}
	}
	return 0;
}
