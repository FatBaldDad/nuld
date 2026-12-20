#include "home.h"
#include "views.h"
#include "config.h"
#include "saves.h"
#include "covers.h"
#include "ra.h"
#include "wizard.h"
#include "selfupd.h"

void text_c(const gfx_font *f, int y, const char *s, unsigned rgb) // centred on the screen
{
	gfx_text(f, (GFX_W - gfx_text_width(f, s)) / 2, y, s, rgb);
}

// ---- home screen (NULD board "Inicio"): black, a faint floor, 1 px frames, acid HUD corners, scanlines ----
void frame1(int x, int y, int w, int h, unsigned rgb) // 1 px outline
{
	gfx_rect(x, y, w, 1, rgb), gfx_rect(x, y + h - 1, w, 1, rgb), gfx_rect(x, y, 1, h, rgb), gfx_rect(x + w - 1, y, 1, h, rgb);
}

static int hint(int x, int key_icon, const char *key_text, const char *label) // right-aligned at x; returns the next x
{
	const int y = 652;
	int lw = gfx_text_width(&gfx_font_ui, label);
	gfx_alpha(0x80);
	gfx_text(&gfx_font_ui, x - lw, y + 3, label, TEXT);
	x -= lw + 10;
	if (key_icon >= 0) { // the button: a ring with its symbol in acid (link.elf's cross_hint)
		float rx[34], ry[34], cx = x - 13, cy = y + 13;
		for (int i = 0; i < 34; i++) rx[i] = cx + 12 * cosf(i * 6.2832f / 32), ry[i] = cy + 12 * sinf(i * 6.2832f / 32);
		gfx_stroke(rx, ry, 34, 1.2f, LABEL);
		gfx_icon(key_icon, (int)cx - 7, (int)cy - 7, ACID);
		x -= 26;
	} else { // SELECT: its name in a 1 px frame
		int kw = gfx_text_width(&gfx_font_mono, key_text) + 16;
		frame1(x - kw, y + 1, kw, 24, LABEL);
		gfx_text(&gfx_font_mono, x - kw + 8, y + 5, key_text, ACID);
		x -= kw;
	}
	return x - 28;
}

static void generic_cover(int i, int x, int y, int w, int h, int a) // no cover file: a hatched panel with the title
{
	gfx_alpha(a);
	gfx_rect(x, y, w, h, theme_id == TH_NULD ? 0x11141A : PANEL);
	gfx_scissor(x, y, x + w - 1, y + h - 1);
	for (int d = -h; d < w; d += 12) gfx_line(x + d, y + h, x + d + h, y, TEXT, a / 8, a / 8);
	gfx_scissor(0, 0, GFX_W - 1, GFX_H - 1);
	gfx_alpha(a);
	gfx_icon(kind_icon(i), x + 12, y + 12, LABEL);
	if (w >= 160) gfx_text(&gfx_font_mono, x + 36, y + 13, *cv[i].serial ? cv[i].serial : kind_label(i), LABEL); // grid: no room
	char line[64], word[64];
	const char *t = cv[i].title;
	int lines = 0, ly = y + h - 16 - 4 * 24;
	while (*t && lines < 4) { // greedy word wrap into the card width
		line[0] = 0;
		while (*t) {
			int n = strcspn(t, " ");
			snprintf(word, sizeof(word), "%s%s%.*s", line, *line ? " " : "", n, t);
			if (*line && gfx_text_width(&gfx_font_ui, word) > w - 24) break;
			strcpy(line, word);
			t += n;
			while (*t == ' ') t++;
		}
		gfx_text(&gfx_font_ui, x + 12, ly + lines++ * 24, line, TEXT);
	}
}

// a header tag at y 86: a 1 px frame (filled: solid, black text), an icon (-1 none, -2 an empty slot), the text
static int tag(int x, const char *t, int icon, unsigned edge, unsigned ink, int filled) // returns the next x
{
	int pad = icon != -1 ? 8 + 18 + 6 : 12, w = pad + gfx_text_width(&gfx_font_mono, t) + 12;
	if (filled) gfx_rect(x, 86, w, 26, edge), ink = INV;
	else frame1(x, 86, w, 26, edge);
	if (icon >= 0) gfx_icon(icon, x + 8, 90, ink);
	gfx_text(&gfx_font_mono, x + pad, 91, t, ink);
	return x + w + 10;
}

int panel_dim = 0x60; // how much a panel dims the home behind it (less while a theme is being chosen)
void panel(int x, int y, int w, int h, int icon, const char *title) // △ / START / ○: over the dimmed home
{
	gfx_alpha(panel_dim);
	gfx_rect(0, 0, GFX_W, GFX_H, BG);
	gfx_alpha(0x80);
	gfx_rect(x, y, w, h, PANEL);
	frame1(x, y, w, h, EDGE);
	if (theme_id == TH_NULD) splash_hud(x - 6, y - 6, w + 12, h + 12, 22, ACID);
	gfx_icon(icon, x + 24, y + 24, ACID);
	gfx_text(&gfx_font_ui, x + 52, y + 21, title, TEXT);
	gfx_rect(x + 24, y + 58, w - 48, 1, EDGE);
}

void sel_row(int x, int y, int w, int h) { gfx_rect(x, y, w, h, ROW), gfx_rect(x, y, 3, h, ACID); } // the cursor

// text cut at spaces to lines of at most w pixels; draw 0 only counts them. Lines drawn from y, 30 px apart
static int note_wrap(const char *t, int x, int y, int w, int draw)
{
	char line[128];
	int n = 0;
	while (*t) {
		int k = 0, cut = 0;
		for (;;) {
			int e = k + strcspn(t + k, " "), m = e < (int)sizeof(line) - 1 ? e : (int)sizeof(line) - 1;
			memcpy(line, t, m), line[m] = 0;
			if (cut && gfx_text_width(&gfx_font_ui, line) > w) break;
			cut = e;
			if (!t[e]) break;
			k = e + 1;
		}
		memcpy(line, t, cut), line[cut] = 0;
		if (draw) gfx_text(&gfx_font_ui, x, y + n * 30, line, TEXT2);
		n++, t += cut;
		while (*t == ' ') t++;
	}
	return n;
}

void update_panel(int row) // the update notice (roadmap v1.4): version, date, size, what's new, three choices
{
	static const char *const ch[3] = {N_("Install now"), N_("Later"), N_("Don't remind me of this version")};
	int l = upd.nnote[lang] ? lang : LANG_EN, x = 270, w = 740, lines = 0;
	for (int k = 0; k < upd.nnote[l]; k++) lines += note_wrap(upd.note[l][k], 0, 0, w - 56, 0);
	if (!lines) lines = 1;
	int h = 70 + 40 + lines * 30 + upd.nnote[l] * 8 + 24 + 3 * 46 + 30, y = (GFX_H - h) / 2 - 20;
	char a[128], t[48];
	snprintf(t, sizeof(t), "NULD %s", upd.version);
	panel(x, y, w, h, UI_GEAR_18, t);
	int mb = upd_mb10(), ry = y + 70;
	snprintf(t, sizeof(t), _("up to %d.%d MB"), mb / 10, mb % 10);
	snprintf(a, sizeof(a), "%s%s%s", upd.date, *upd.date ? "  ·  " : "", t);
	gfx_text(&gfx_font_mono, x + 28, ry, a, LABEL);
	ry += 40;
	if (!upd.nnote[l]) gfx_text(&gfx_font_ui, x + 28, ry, _("No notes for this version"), DIM), ry += 30;
	for (int k = 0; k < upd.nnote[l]; k++) ry += 30 * note_wrap(upd.note[l][k], x + 28, ry, w - 56, 1) + 8; // a gap between notes
	ry += 24;
	for (int r = 0; r < 3; r++, ry += 46) {
		if (r == row) sel_row(x + 12, ry, w - 24, 40);
		gfx_text(&gfx_font_ui, x + 28, ry + 8, _(ch[r]), r == row ? TEXT : r ? TEXT2 : ACID);
	}
}

void value_tag(int xr, int ry, const char *a, int sel, int on, int arrows) // a panel row's value, right-aligned
{
	int pw = gfx_text_width(&gfx_font_ui, a) + 64, px = xr - pw;
	if (sel && on) gfx_rect(px, ry + 5, pw, 30, ACID);
	else gfx_rect(px, ry + 5, pw, 30, on ? STEEL : PANEL), frame1(px, ry + 5, pw, 30, on ? EDGE : ROW);
	unsigned ink = sel && on ? INV : on ? TEXT : LABEL;
	if (arrows) {
		gfx_text(&gfx_font_ui, px + 12, ry + 8, "<", ink);
		gfx_text(&gfx_font_ui, px + pw - 12 - gfx_text_width(&gfx_font_ui, ">"), ry + 8, ">", ink);
	}
	gfx_text(&gfx_font_ui, px + 32, ry + 8, a, ink);
}

static void fit(const gfx_font *f, const char *s, int max_w, char *out, int n);


static void draw_cover(int i)
{
	const box *b = &shown_box[i];
	int x = (int)lroundf(b->x), y = (int)lroundf(b->y), w = (int)lroundf(b->w), h = (int)lroundf(b->h);
	if (b->a < 0.01f || w < 8 || x + w + 60 < 0 || x - 60 > GFX_W || y > GFX_H || y + h < 0) return;
	if (b->f > 0.01f) T->sel(x, y, w, h, b->f * b->a, 0); // what the theme puts behind the cover in focus
	gfx_alpha((int)(0x80 * b->a));
	cover_seen[i] = frame_n;
	void *im[3] = {cv[i].half, cv[i].small, cv[i].big};
	int sq = sq_e(&cv[i]);
	const short iw[3] = {COVER_HW, SW, LW}, ih[3] = {COVER_TALL(sq, COVER_HW, COVER_HH), COVER_TALL(sq, SW, SH), COVER_TALL(sq, LW, LH)};
	// the smallest image not below the size: pixel-exact at rest, bilinear moving (no mipmaps: never minify past 2x)
	int k = w > SW ? 2 : w > COVER_HW ? 1 : 0;
	if (i && cover_sema >= 0 && !im[k] && !((cover_done[i] | cover_req[i]) & 1 << k))
		cover_req[i] |= 1 << k, SignalSema(cover_sema); // coalesced: max_count 1
	for (int j = 2; !im[k] && j >= 0; j--) k = j; // not read (yet): the biggest one there is
	if (!im[k]) generic_cover(i, x, y, w, h, (int)(0x80 * b->a));
	else {
		if (b->f > 0.9f) themes_cover(im[k], iw[k], ih[k]); // the cover in focus, for the themes that take from it
		if (T->flags & TF_MONO) { // out of focus in the theme's colour: its pixels times that colour
			unsigned c = ACID;
			float f = b->f;
			gfx_tint((unsigned)((c >> 16 & 255) + (255 - (c >> 16 & 255)) * f) << 16 | (unsigned)((c >> 8 & 255) + (255 - (c >> 8 & 255)) * f) << 8 |
			         (unsigned)((c & 255) + (255 - (c & 255)) * f));
		}
		gfx_image(im[k], iw[k], ih[k], x, y, w, h);
		gfx_tint(0xFFFFFF);
	}
	frame1(x, y, w, h, theme_id != TH_NULD ? EDGE : b->f > 0.5f ? 0x3A4150 : 0x232833);
	if (b->f > 0.01f) T->sel(x, y, w, h, b->f * b->a, 1), gfx_alpha(0x80); // and in front of it
}

static void list_rows(int sel, float lscroll, float pill_y, float pres) // the list's text side; pres: 0..1 presence
{
	char t[96];
	if (pres < 0.01f) return;
	if (T->pane) { // a pane behind the rows, where the background would cross the text
		gfx_alpha((int)(T->pane * ease(pres))), gfx_rect(LX - 18, LY0 - 16, LWID + 36, LVIS * LROW + 26, PANEL);
		gfx_alpha((int)(0x80 * ease(pres))), frame1(LX - 18, LY0 - 16, LWID + 36, LVIS * LROW + 26, EDGE);
	}
	float pa = pres * edge_fade(pill_y, LROW - 6, LY0 - 4, LY0 + LVIS * LROW + 4, 26);
	gfx_alpha((int)(0x80 * pa)); // the cursor's row, gliding to the selection
	sel_row(LX, (int)pill_y, LWID, LROW - 6);
	int first = (int)lscroll - 1, last = (int)lscroll + LVIS + 1;
	for (int p = first < 0 ? 0 : first; p < nord && p <= last; p++) {
		int i = order[p];
		float y = LY0 + (p - lscroll) * LROW, row = clampf(pres * 1.6f - (p - (int)lscroll) * 0.06f); // entrance wave
		float a = ease(row) * edge_fade(y, LROW - 6, LY0 - 4, LY0 + LVIS * LROW + 4, 26);
		if (a < 0.01f) continue;
		int x = LX + (int)(-40 * (1 - ease(row))), cy = (int)y + (LROW - 6) / 2;
		gfx_alpha((int)(0x80 * a));
		gfx_icon(kind_icon(i), x + 20, cy - 9, i == sel ? ACID : LABEL);
		fit(&gfx_font_ui, cv[i].title, LWID - 190, t, sizeof(t));
		gfx_text(&gfx_font_ui, x + 52, cy - 11, t, i == sel ? TEXT : TEXT2);
		gfx_text(&gfx_font_mono, x + LWID - 20 - gfx_text_width(&gfx_font_mono, cv[i].serial), cy - 9, cv[i].serial,
		         i == sel ? TEXT2 : LABEL);
	}
}

static void fit(const gfx_font *f, const char *s, int max_w, char *out, int n) // "..." when too wide
{
	snprintf(out, n, "%s", s);
	for (int len = strlen(out); gfx_text_width(f, out) > max_w && len > 4; len--)
		strcpy(out + len - 4, "...");
}

static void options_panel(int i, int row) // △ menu: the game's Neutrino options
{
	enum { RH = 42, HL = 3 }; // row pitch, help lines kept free at the foot (a fixed height: no jump between rows)
	static char lines[HL][128];
	static int n, last_row = -1, last_lang = -1;
	char a[96];
	int rows = opt_rows(i), x = 240, w = 800;
	if (row != last_row || lang != last_lang) n = wrap(_(opt_help[row]), w - 56, lines, HL), last_row = row, last_lang = lang;
	int hl = rows > 1 ? HL : n, h = 70 + (rows > 1 ? 9 * RH + 34 : RH) + 8 + 24 + hl * 20;
	int y = (GFX_H - h) / 2 - 10; // clear of the hints (y 652)
	fit(&gfx_font_ui, cv[i].title, w - 220, a, sizeof(a));
	panel(x, y, w, h, UI_GEAR_18, a);
	gfx_text(&gfx_font_mono, x + w - 24 - gfx_text_width(&gfx_font_mono, cv[i].serial), y + 24, cv[i].serial, TEXT2);
	int ry = y + 70;
	for (int r = 0; r < rows; r++) {
		if (r == OPT_GC) { // section label
			gfx_tracking(3);
			gfx_text(&gfx_font_mono, x + 28, ry + 8, _("COMPATIBILITY MODES (NEUTRINO -GC)"), LABEL);
			gfx_tracking(0);
			ry += 34;
		}
		if (r == row) sel_row(x + 12, ry, w - 24, 40);
		const char *label = r == OPT_FAV ? _("Favorite") : r == OPT_VIDEO ? _("Video") : r == OPT_COMPAT ? _("Video compatibility") :
		                    r == OPT_MC ? "Memory card" : gc_names(r - OPT_GC);
		int na = r == OPT_COMPAT && !compat_applies(i); // native video: the row does not apply
		gfx_text(&gfx_font_ui, x + 28, ry + 8, label, na ? LABEL : r == row ? TEXT : TEXT2);
		opt_value(i, r, a, sizeof(a));
		value_tag(x + w - 24, ry, a, r == row, !na && (r < OPT_GC || game_gc(i, r - OPT_GC)), !na && r < OPT_GC);
		ry += RH;
	}
	int hy = y + h - 20 - hl * 20; // the selected row's help, as the setup panel's
	gfx_rect(x + 24, hy - 12, w - 48, 1, ROW);
	for (int k = 0; k < n; k++) gfx_text(&gfx_font_mono, x + 28, hy + k * 20, lines[k], LABEL);
}

// ○ Logros panel (phase 16): the game's achievements from the client's page, earned first (design: options panel)
#define ACH_ROW_H 56
static void ach_panel(int i, int row)
{
	static short ord[RA_LIST_MAX];
	char a[160], b[160];
	int x = 240, y = 96, w = 800, h = 70 + ACH_ROWS * ACH_ROW_H + 20, n = 0, got = 0, pts = 0, all = 0;
	int ready = ra_list_for == i && ra_list_st == 2;
	if (ready) { // earned first, each part in the set's own order
		n = ra_list_n;
		for (int pass = 1, k = 0; pass >= 0; pass--)
			for (int j = 0; j < n; j++)
				if (ra_list[j].earned == pass) ord[k++] = j;
		for (int j = 0; j < n; j++) got += ra_list[j].earned, all += ra_list[j].points, pts += ra_list[j].earned * ra_list[j].points;
		snprintf(b, sizeof(b), "%d / %d  ·  %d / %d PTS", got, n, pts, all);
	} else *b = 0;
	fit(&gfx_font_ui, cv[i].title, w - 120 - gfx_text_width(&gfx_font_mono, b), a, sizeof(a));
	panel(x, y, w, h, UI_TROPHY_18, a);
	gfx_text(&gfx_font_mono, x + w - 24 - gfx_text_width(&gfx_font_mono, b), y + 24, b, ACID);
	if (!ready) {
		const char *m = ra_list_for == i && ra_list_st < 0 ? _("Could not read the list: the client's page on nuld must be open to the network") : _("Loading achievements...");
		gfx_text(&gfx_font_ui, x + (w - gfx_text_width(&gfx_font_ui, m)) / 2, y + h / 2 - 10, m, TEXT2);
		return;
	}
	int top = row - ACH_ROWS / 2; // the cursor in the middle when it can be
	if (top > n - ACH_ROWS) top = n - ACH_ROWS;
	if (top < 0) top = 0;
	for (int r = 0; r < ACH_ROWS && top + r < n; r++) {
		const ra_ach *e = &ra_list[ord[top + r]];
		int ry = y + 70 + r * ACH_ROW_H, sel = top + r == row;
		if (sel) sel_row(x + 12, ry, w - 24, ACH_ROW_H - 6);
		snprintf(b, sizeof(b), "%d PTS", e->points);
		int bw = gfx_text_width(&gfx_font_mono, b);
		gfx_icon(UI_TROPHY_18, x + 28, ry + 15, e->earned ? ACID : DIM);
		fit(&gfx_font_ui, e->title, w - 120 - bw, a, sizeof(a));
		gfx_text(&gfx_font_ui, x + 60, ry + 4, a, e->earned || sel ? TEXT : TEXT2);
		fit(&gfx_font_mono, e->desc, w - 120 - bw, a, sizeof(a));
		gfx_text(&gfx_font_mono, x + 60, ry + 28, a, LABEL);
		gfx_text(&gfx_font_mono, x + w - 28 - bw, ry + 15, b, e->earned ? ACID : LABEL);
	}
	if (n > ACH_ROWS) { // where the window is: a thin bar on the right edge
		int th = (h - 90) * ACH_ROWS / n, ty = y + 70 + (h - 90 - th) * top / (n - ACH_ROWS);
		gfx_alpha(0x40);
		gfx_rect(x + w - 10, ty, 4, th, TEXT2);
		gfx_alpha(0x80);
	}
}

const char *toast_msg;

void home(int sel, float s, float k, int toast, int opt, const char *overlay, float fade) // opt: panel row, -1 closed
{
	char a[96], b[96];
	gfx_begin();
	if (T->flags & TF_ACCENT) thm.accent = themes_accent(); // the cover's colour, eased
	T->bg(s);
	gfx_alpha(0x80);

	list_rows(sel, lscroll, pill_y, lpres);
	for (int i = 0; i < ncv; i++)
		if (i != sel) draw_cover(i);
	if (ncv) draw_cover(sel); // last: its frame stays on top while it grows

	// header: the mark, the title, its tags; the saves card on the right — always the selected game, fading in
	gfx_alpha(0x80);
	splash_mark(92, 73, 24, TEXT, ACID);
	if (ncv && k > 0) {
		int cx = GFX_W - 64;
		if (is_ps2(sel) && *cv[sel].serial) { // saves card: PS2 games only (PS1 saves live in POPS VMCs, apps have none)
		int vm = uses_vmc(sel), sc = 0; // a virtual card is listed by the icon thread first (phase 14)
		if (vm && vmc_state[sel] != 2) snprintf(a, sizeof(a), _("Virtual memory card")), snprintf(b, sizeof(b), _("READING..."));
		else sc = save_info(sel, a, b, sizeof(a));
		int cw = 18 + 64 + 14 + (gfx_text_width(&gfx_font_ui, a) > gfx_text_width(&gfx_font_mono, b) ?
		                         gfx_text_width(&gfx_font_ui, a) : gfx_text_width(&gfx_font_mono, b)) + 18;
		cx = GFX_W - 64 - cw;
		int sx = cx + 18, sy = 48; // card: padding 12 / 18, 64x64 icon slot (design)
		gfx_alpha((int)(T->card * k));
		gfx_rect(cx, 36, cw, 88, PANEL);
		gfx_alpha((int)(0x80 * k));
		frame1(cx, 36, cw, 88, EDGE);
		if (icon_sema >= 0 && ((vm && !vmc_state[sel]) || (sc && !gicon_state[sel]))) // coalesced: max_count 1
			icon_want = sel, SignalSema(icon_sema);
		icon *ic = sc && gicon_state[sel] == 2 ? gicon[sel] : NULL;
		static gfx_vtx *mesh;
		static int mesh_n, frame;
		frame++;
		if (ic && mesh_n < ic->nv) mesh = realloc(mesh, sizeof(gfx_vtx) * ic->nv), mesh_n = mesh ? ic->nv : 0;
		// one animation frame per video frame x its speed (estimate, sources.md); 1/8 turn a second (design: D)
		int drawn = ic && mesh && gfx_mesh(ic->tex, mesh, icon_draw_list(ic, frame * (ic->speed > 0 ? ic->speed : 1),
		                                                                 frame * 6.28318f / 480, 4, 0, 56, mesh), sx, sy);
		if (!drawn) gfx_icon(UI_MEMCARD_48, sx + 8, sy + 4, sc ? ACID : DIM); // loading, failed, or no save
		gfx_text(&gfx_font_ui, cx + 96, 58, a, TEXT);
		gfx_text(&gfx_font_mono, cx + 96, 82, b, TEXT2);
		}

		fit(&gfx_font_title, cv[sel].title, cx - 40 - 140, a, sizeof(a));
		gfx_alpha(0x80);
		if (T->flags & TF_GHOST) gfx_text(&gfx_font_title, 143, 35, a, 0xFF3CD2);
		if (T->flags & TF_CHROME) gfx_text_chrome(&gfx_font_title, 140, 34, a);
		else gfx_text(&gfx_font_title, 140, 34, a, TEXT);
		gfx_alpha((int)(0x80 * k));
		int x = 140;
		if (*cv[sel].serial) x = tag(x, cv[sel].serial, -1, EDGE, TEXT2, 0);
		x = tag(x, kind_label(sel), kind_icon(sel), TEXT, BG, 1);
		static const int src_icon[SRC_N] = {UI_USB_18, UI_HDD_18, UI_HDD_18, UI_MX4SIO_18, UI_ILINK_18, UI_MMCE_18,
		                                    UI_NET_18, UI_NET_18};
		int st = src[(int)cv[sel].src].type;
		const char *src_txt = cv[sel].kind == K_DISC ? _("DRIVE") : st == SRC_HDL ? "HDL" : src_label[st];
		x = tag(x, src_txt, cv[sel].kind == K_DISC ? UI_DVD_18 : src_icon[st], ACID, ACID, 0); // the source: acid
		if (cv[sel].kind == K_PS2) x = tag(x, vid_label(game_video(sel)), UI_CHIP_18, EDGE, TEXT, 0); // what Neutrino forces
		if (game_fav(sel)) x = tag(x, "FAV", -1, ACID, ACID, 1);
		if (ra_game_ok(sel)) { // achievements tag (phase 16): "LOGROS" with a spinner while asking, none without a set
			if (!ra_state[sel] && ra_sema >= 0) ra_want = sel, SignalSema(ra_sema); // coalesced: max_count 1
			int st = ra_state[sel];
			if (st <= 1 || st == RA_SET) {
				char t[24];
				if (st == RA_SET) snprintf(t, sizeof(t), _("ACHIEVEMENTS %d"), ra_count[sel]);
				else snprintf(t, sizeof(t), _("ACHIEVEMENTS"));
				int x0 = x;
				x = tag(x, t, st == RA_SET ? UI_TROPHY_18 : -2, ACID, st == RA_SET ? ACID : TEXT2, 0);
				if (st != RA_SET) { // asking: a spinner of 8 dots, the bright one going round (one turn per 0.8 s)
					static int spin;
					spin++;
					for (int d = 0; d < 8; d++) {
						float a = d * 0.785398f;
						int fade = (spin / 6 - d) & 7; // 0 = the head, the tail fading behind it
						gfx_alpha((int)(0x80 * k * (1 - fade / 9.f)));
						gfx_rect(x0 + 17 + (int)lroundf(6 * cosf(a)) - 1, 99 + (int)lroundf(6 * sinf(a)) - 1, 3, 3, ACID);
					}
					gfx_alpha((int)(0x80 * k));
				}
			}
		}
	}
	gfx_alpha(0x80);
	gfx_rect(64, 138, GFX_W - 128, 1, EDGE);

	gfx_alpha(0x80);
	if (ncv) { // footer: position in the filter, then the filters (L1 / R1) on the left; hints on the right
		snprintf(a, sizeof(a), "%02d / %02d", pos[sel] + 1, nord);
		gfx_text(&gfx_font_mono, 64, 658, a, LABEL);
		int tx = 64 + gfx_text_width(&gfx_font_mono, a) + 16;
		for (int fl = -1; fl <= F_N; fl++) {
			if (fl < 0 || fl == F_N) { // L1 / R1 key caps at both ends
				const char *key = fl < 0 ? "L1" : "R1";
				int kw = gfx_text_width(&gfx_font_mono, key) + 12;
				frame1(tx, 655, kw, 22, LABEL);
				gfx_text(&gfx_font_mono, tx + 6, 658, key, TEXT2);
				tx += kw + 6;
				continue;
			}
			int pw = gfx_text_width(&gfx_font_mono, filter_name(fl)) + 18, on = fl == filter;
			if (on) gfx_rect(tx, 655, pw, 22, ACID);
			gfx_text(&gfx_font_mono, tx + 9, 658, filter_name(fl), on ? INV : TEXT2);
			tx += pw + 6;
		}
	}
	if (upd_row >= 0) {
		update_panel(upd_row);
		hint(hint(GFX_W - 64, UI_CIRCLE_14, NULL, _("Close")), UI_CROSS_14, NULL, _("Choose"));
	} else if (wiz >= 0) {
		wiz_panel();
		if (w_done != 2 && w_job < 2) hint(hint(hint(GFX_W - 64, -1, "START", _("Save")), UI_CIRCLE_14, NULL, _("Close")), UI_CROSS_14, NULL, _("Change"));
	} else if (opt >= 0) {
		options_panel(sel, opt);
		hint(hint(GFX_W - 64, UI_TRIANGLE_14, NULL, _("Save")), UI_CROSS_14, NULL, _("Change"));
	} else if (ach_row >= 0) {
		ach_panel(sel, ach_row);
		hint(GFX_W - 64, UI_CIRCLE_14, NULL, _("Close"));
	} else if (ncv) { // "Datos" (not "Datos técnicos"): the filters need the room on the left
		int logros = ra_game_ok(sel) && ra_state[sel] == RA_SET; // phase 16: its hint takes the room of "Datos" (still on SELECT)
		int x = hint(logros ? GFX_W - 64 : hint(GFX_W - 64, -1, "SELECT", _("Data")), UI_SQUARE_14, NULL, _("View"));
		if (cv[sel].kind != K_DISC) x = hint(x, UI_TRIANGLE_14, NULL, _("Options")); // favourite; PS2: Neutrino's too
		if (logros) x = hint(x, UI_CIRCLE_14, NULL, _("Achievements"));
		hint(x, UI_CROSS_14, NULL, _("Play"));
	} else hint(GFX_W - 64, -1, "SELECT", _("Data"));
	if (vlabel > 0) { // the view's or filter's name, an acid-framed tag centred over the footer, ~1 s after a change
		float va = vlabel > 50 ? ease((70 - vlabel) / 20.f) : vlabel / 50.f;
		if (label_filter) snprintf(a, sizeof(a), _("SHOW  %s"), filter_name(filter));
		else snprintf(a, sizeof(a), _("VIEW  %s"), view_name(view));
		gfx_tracking(3);
		int w = 18 + 18 + 10 + gfx_text_width(&gfx_font_mono, a) + 20, x = (GFX_W - w) / 2, y = 590 + (int)(8 * (1 - va));
		gfx_alpha((int)(0x80 * va));
		gfx_rect(x, y, w, 36, PANEL);
		frame1(x, y, w, 36, ACID);
		gfx_icon(label_filter ? UI_GRID_18 : view_icon[view], x + 18, y + 9, ACID);
		gfx_text(&gfx_font_mono, x + 46, y + 10, a, TEXT);
		gfx_tracking(0);
	}
	static int dl_fade = 240; // frames the line stays after a successful run (4 s), the last 30 fading
	if (dl_state == 3 && dl_fade > 0) dl_fade--;
	if (dl_state && (dl_state != 3 || dl_fade > 0)) { // cover download status, left side of the toast row
		char st[80];
		switch (dl_state) {
		case 1: snprintf(st, sizeof(st), _("COVERS: CONNECTING TO THE NETWORK")); break;
		case 2: snprintf(st, sizeof(st), _("COVERS: DOWNLOADING  %d / %d"), dl_done, dl_total); break;
		case 3: snprintf(st, sizeof(st), _("COVERS: %d NEW OF %d"), dl_got, dl_total); break;
		case NET_ERR_LINK: snprintf(st, sizeof(st), _("COVERS: NO NETWORK LINK (CABLE?)")); break;
		case NET_ERR_DHCP: snprintf(st, sizeof(st), _("COVERS: NO IP ADDRESS (DHCP)")); break;
		case NET_ERR_DNS: snprintf(st, sizeof(st), _("COVERS: NO DNS (INTERNET?)")); break;
		case NET_ERR_CONNECT: snprintf(st, sizeof(st), _("COVERS: GITHUB UNREACHABLE")); break;
		case NET_ERR_TLS: snprintf(st, sizeof(st), _("COVERS: TLS ERROR")); break;
		case NET_ERR_BUSY: snprintf(st, sizeof(st), _("COVERS: THE GAMES USE THE NETWORK (UDP)")); break;
		default: snprintf(st, sizeof(st), _("COVERS: NETWORK ERROR (%d)"), dl_state);
		}
		gfx_alpha(dl_state == 3 && dl_fade < 30 ? dl_fade * 0x80 / 30 : 0x80);
		gfx_tracking(2);
		if (T->flags & TF_FLAT) gfx_rect(52, 608, gfx_text_width(&gfx_font_mono, st) + 24, 26, PANEL);
		gfx_text(&gfx_font_mono, 64, 614, st, dl_state < 0 ? 0xFF9FB0 : LABEL);
		gfx_tracking(0);
	}
	if (toast > 0 && toast_msg) {
		const char *m = toast_msg;
		int tw = gfx_text_width(&gfx_font_ui, m);
		gfx_alpha(toast > 30 ? 0x80 : toast * 0x80 / 30);
		if (T->flags & TF_FLAT) gfx_rect(GFX_W - 64 - tw - 12, 606, tw + 24, 30, PANEL); // a bright ground: its own pane
		gfx_text(&gfx_font_ui, GFX_W - 64 - tw, 612, m, ACID);
	}
	if (overlay) {
		int lines = 1;
		for (const char *c = overlay; *c; c++) lines += *c == '\n';
		gfx_alpha(0x60);
		gfx_rect(48, 150, 1184, lines * gfx_font_mono.line_h + 26, BG);
		gfx_alpha(0x80);
		gfx_text(&gfx_font_mono, 64, 162, overlay, TEXT);
	}
	if (T->over) T->over();
	if (fade > 0) { gfx_alpha((int)(0x80 * fade)); gfx_rect(0, 0, GFX_W, GFX_H, 0); }
	gfx_end();
}
