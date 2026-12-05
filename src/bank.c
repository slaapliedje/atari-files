/* The Opus button bank: a grid of configured buttons under the listers. */
#include "files.h"

static GRECT area;
static int rows, columns;
static short bw, bh;

void bank_layout(GRECT *a, int *height)
{
    columns = cfg.columns > 0 ? cfg.columns : 8;
    if (columns > cfg.nbuttons && cfg.nbuttons > 0) columns = cfg.nbuttons;
    rows = cfg.nbuttons ? (cfg.nbuttons + columns - 1) / columns : 0;
    bh = ch + 6;
    *height = rows ? rows * bh + 3 : 0;
    area = *a;
    area.g_h = *height;
    bw = columns ? (area.g_w - 2) / columns : 0;
}

static void button_rect(int i, GRECT *r)
{
    r->g_x = area.g_x + 1 + (i % columns) * bw + 1;
    r->g_y = area.g_y + 2 + (i / columns) * bh;
    r->g_w = bw - 2;
    r->g_h = bh - 2;
}

static void draw_button(int i, int pressed)
{
    GRECT r;
    short p[10];
    const char *label = cfg.buttons[i].label;
    int len = strlen(label), max;
    char cut[40];
    button_rect(i, &r);
    p[0] = r.g_x; p[1] = r.g_y; p[2] = r.g_x + r.g_w - 1; p[3] = r.g_y + r.g_h - 1;
    vswr_mode(vh, MD_REPLACE);
    vsf_interior(vh, FIS_SOLID);
    vsf_color(vh, pressed ? 1 : 0);
    vr_recfl(vh, p);
    p[0] = r.g_x; p[1] = r.g_y; p[2] = r.g_x + r.g_w - 1; p[3] = r.g_y;
    p[4] = r.g_x + r.g_w - 1; p[5] = r.g_y + r.g_h - 1; p[6] = r.g_x; p[7] = r.g_y + r.g_h - 1;
    p[8] = r.g_x; p[9] = r.g_y;
    vsl_color(vh, 1);
    v_pline(vh, 5, p);
    max = (r.g_w - 4) / cw;
    if (max > 39) max = 39;
    scpy(cut, label, max + 1);
    len = strlen(cut);
    vswr_mode(vh, MD_TRANS);
    vst_color(vh, pressed ? 0 : 1);
    v_gtext(vh, r.g_x + (r.g_w - len * cw) / 2, r.g_y + 2, cut);
}

void bank_draw(GRECT *clip)
{
    int i;
    short p[4];
    if (!rows) return;
    if (clip->g_y > area.g_y + area.g_h || clip->g_y + clip->g_h < area.g_y) return;
    p[0] = area.g_x; p[1] = area.g_y; p[2] = area.g_x + area.g_w - 1; p[3] = area.g_y + area.g_h - 1;
    vswr_mode(vh, MD_REPLACE);
    vsf_interior(vh, FIS_SOLID);
    vsf_color(vh, 0);
    vr_recfl(vh, p);
    for (i = 0; i < cfg.nbuttons; i++) draw_button(i, 0);
}

int bank_hit(short x, short y)
{
    int i;
    GRECT r;
    for (i = 0; i < cfg.nbuttons; i++) {
        button_rect(i, &r);
        if (x >= r.g_x && x < r.g_x + r.g_w && y >= r.g_y && y < r.g_y + r.g_h) return i;
    }
    return -1;
}

/* Draws button i up or pressed, through the window's rectangle list. */
static void bank_show(int i, int pressed)
{
    GRECT r, c;
    short p[4];
    button_rect(i, &r);
    if (!pressed) { redraw_rect(win, &r); return; }
    wind_update(BEG_UPDATE);
    v_hide_c(vh);
    wind_get(win, WF_FIRSTXYWH, &c.g_x, &c.g_y, &c.g_w, &c.g_h);
    while (c.g_w && c.g_h) {
        p[0] = c.g_x; p[1] = c.g_y; p[2] = c.g_x + c.g_w - 1; p[3] = c.g_y + c.g_h - 1;
        vs_clip(vh, 1, p);
        draw_button(i, 1);
        wind_get(win, WF_NEXTXYWH, &c.g_x, &c.g_y, &c.g_w, &c.g_h);
    }
    vs_clip(vh, 0, p);
    v_show_c(vh, 1);
    wind_update(END_UPDATE);
}

/* Shows the button pressed while its command runs (for its F-key). */
void bank_flash(int i)
{
    if (i < 0 || i >= cfg.nbuttons) return;
    bank_show(i, 1);
    evnt_timer(80);
    bank_show(i, 0);
}

/* A mouse button went down on button i: like a GEM button, it looks pressed
   while the pointer is over it and only counts if released there. */
int bank_track(int i)
{
    short mx, my, mb, ks;
    int inside = 1, now;
    if (i < 0 || i >= cfg.nbuttons) return 0;
    bank_show(i, 1);
    wind_update(BEG_MCTRL);
    for (;;) {
        graf_mkstate(&mx, &my, &mb, &ks);
        now = bank_hit(mx, my) == i;
        if (now != inside) { inside = now; bank_show(i, inside); }
        if (!(mb & 3)) break;
        evnt_timer(20);
    }
    wind_update(END_MCTRL);
    if (inside) { evnt_timer(40); bank_show(i, 0); }
    return inside;
}
