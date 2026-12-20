#pragma once
// the home screen and its panels: render thread only
#include "launcher.h"

#define ACH_ROWS 7
void text_c(const gfx_font *f, int y, const char *s, unsigned rgb);
void frame1(int x, int y, int w, int h, unsigned rgb);
extern int panel_dim;
void panel(int x, int y, int w, int h, int icon, const char *title);
void sel_row(int x, int y, int w, int h);
void update_panel(int row);
void value_tag(int xr, int ry, const char *a, int sel, int on, int arrows);
extern const char *toast_msg;
void home(int sel, float s, float k, int toast, int opt, const char *overlay, float fade);
