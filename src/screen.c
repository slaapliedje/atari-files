/* The main window: two listers with path bars, the button bank, a status line. */
#include "files.h"

short win = -1;
GRECT work;
static GRECT status_r;
static char message[120];

static int intersect(const GRECT *a, GRECT *b)
{
    short x1 = a->g_x > b->g_x ? a->g_x : b->g_x;
    short y1 = a->g_y > b->g_y ? a->g_y : b->g_y;
    short x2 = (a->g_x + a->g_w < b->g_x + b->g_w) ? a->g_x + a->g_w : b->g_x + b->g_w;
    short y2 = (a->g_y + a->g_h < b->g_y + b->g_h) ? a->g_y + a->g_h : b->g_y + b->g_h;
    b->g_x = x1; b->g_y = y1; b->g_w = x2 - x1; b->g_h = y2 - y1;
    return x2 > x1 && y2 > y1;
}

void layout(void)
{
    short half, ph = ch + 4, sh = ch + 4, sbw = cw * 2, i;
    int bank_h;
    GRECT bank;
    wind_get(win, WF_WORKXYWH, &work.g_x, &work.g_y, &work.g_w, &work.g_h);
    bank.g_x = work.g_x; bank.g_w = work.g_w;
    bank_layout(&bank, &bank_h);
    bank.g_y = work.g_y + work.g_h - sh - bank_h;
    bank.g_h = bank_h;
    bank_layout(&bank, &bank_h);
    status_r.g_x = work.g_x; status_r.g_y = work.g_y + work.g_h - sh;
    status_r.g_w = work.g_w; status_r.g_h = sh;
    half = work.g_w / 2;
    for (i = 0; i < 2; i++) {
        Lister *l = &listers[i];
        short x = i ? work.g_x + half + 1 : work.g_x;
        short w = i ? work.g_w - half - 1 : half - 1;
        short h = bank.g_y - work.g_y - ph;
        l->path_r.g_x = x; l->path_r.g_y = work.g_y; l->path_r.g_w = w; l->path_r.g_h = ph;
        l->list_r.g_x = x; l->list_r.g_y = work.g_y + ph; l->list_r.g_w = w - sbw; l->list_r.g_h = h;
        l->bar_r.g_x = x + w - sbw; l->bar_r.g_y = work.g_y + ph; l->bar_r.g_w = sbw; l->bar_r.g_h = h;
        lister_scroll_to(l, l->cursor);
    }
}

/* ---- drawing helpers ---- */

static void fill(short x, short y, short w, short h, int color)
{
    short p[4];
    if (w <= 0 || h <= 0) return;
    p[0] = x; p[1] = y; p[2] = x + w - 1; p[3] = y + h - 1;
    vswr_mode(vh, MD_REPLACE);
    vsf_interior(vh, FIS_SOLID);
    vsf_color(vh, color);
    vr_recfl(vh, p);
}

static void frame(short x, short y, short w, short h)
{
    short p[10];
    p[0] = x; p[1] = y; p[2] = x + w - 1; p[3] = y; p[4] = x + w - 1; p[5] = y + h - 1;
    p[6] = x; p[7] = y + h - 1; p[8] = x; p[9] = y;
    vswr_mode(vh, MD_REPLACE);
    vsl_color(vh, 1);
    v_pline(vh, 5, p);
}

static void text(short x, short y, const char *s, int inverse)
{
    vswr_mode(vh, MD_TRANS);
    vst_color(vh, inverse ? 0 : 1);
    v_gtext(vh, x, y, s);
}

/* Pads or cuts `s` to exactly `width` characters into out. */
static void fit(char *out, const char *s, int width, int keep_end)
{
    int len = strlen(s), i;
    if (width < 1) { out[0] = 0; return; }
    if (len <= width) {
        strcpy(out, s);
        for (i = len; i < width; i++) out[i] = ' ';
    } else if (keep_end && width > 2) {
        out[0] = out[1] = '.';
        memcpy(out + 2, s + len - (width - 2), width - 2);
    } else {
        memcpy(out, s, width);
        if (width > 1) out[width - 1] = '>';
    }
    out[width] = 0;
}

static void right(char *out, const char *s, int width)
{
    int len = strlen(s), i;
    for (i = 0; i < width - len; i++) out[i] = ' ';
    scpy(out + (width > len ? width - len : 0), s, width + 1);
}

/* ---- listers ---- */

static void draw_path(Lister *l)
{
    char line[MAXPATH], label[MAXPATH], count[16];
    GRECT *r = &l->path_r;
    int active = l == SRC, cols = (r->g_w - 8) / cw, tag;
    const char *name = active ? "SOURCE" : "DEST";
    fill(r->g_x, r->g_y, r->g_w, r->g_h, 0);
    frame(r->g_x, r->g_y, r->g_w, r->g_h);
    tag = strlen(name);
    if (active) fill(r->g_x + 2, r->g_y + 2, (tag + 1) * cw, ch, 1);
    text(r->g_x + 2 + cw / 2, r->g_y + 2, name, active);
    if (l->mode == L_DRIVES) scpy(label, "Drives", sizeof label);
    else if (l->mode == L_FIND) {
        fmt_long(count, l->n);
        scpy(label, "Found ", sizeof label); scat(label, count, sizeof label);
        scat(label, ": ", sizeof label); scat(label, l->title, sizeof label);
    } else scpy(label, l->path, sizeof label);
    fit(line, label, cols - tag - 2, 1);
    text(r->g_x + 4 + (tag + 1) * cw, r->g_y + 2, line, 0);
}

static const char marks[] = " +><!=";

static void draw_row(Lister *l, int row, short y)
{
    GRECT *r = &l->list_r;
    Entry *e = &l->e[row];
    char line[MAXPATH], field[MAXPATH], num[16];
    int cols = (r->g_w - 4) / cw, namew, show_size = 1, show_date = 1;
    namew = cols - 1 - 8 - 11;
    if (namew < 12) { show_date = 0; namew = cols - 1 - 8; }
    if (namew < 8) { show_size = 0; namew = cols - 1; }
    if (l->mode != L_DIR) show_date = l->mode == L_FIND && show_date;
    line[0] = marks[e->mark];
    line[1] = 0;
    if (l->mode == L_FIND) {   /* NAME.EXT  size  C:\FOLDER (cut from the left) */
        char dir[MAXPATH];
        int dirw;
        namew = 12;
        if (cols - 1 - namew - 8 - 1 < 8) namew = cols - 1 - 8 - 9;
        dirw = cols - 1 - namew - 8 - 1;
        fit(field, path_base(ename(l, e)), namew, 0);
        strcat(line, field);
        if (e->attr & FA_DIR) scpy(num, "<DIR>", sizeof num); else fmt_size(num, e->size);
        right(field, num, 8);
        strcat(line, field);
        strcat(line, " ");
        path_dir(dir, ename(l, e));
        fit(field, dir, dirw, 1);
        strcat(line, field);
        if (e->sel) fill(r->g_x, y, r->g_w, ch, 1);
        text(r->g_x + 2, y, line, e->sel);
        goto cursor;
    }
    fit(field, ename(l, e), namew, 0);
    strcat(line, field);
    if (show_size) {
        if (l->mode == L_DRIVES) scpy(num, "", sizeof num);
        else if (e->up) scpy(num, "<UP>", sizeof num);
        else if (e->attr & FA_DIR) scpy(num, "<DIR>", sizeof num);
        else fmt_size(num, e->size);
        right(field, num, 8);
        strcat(line, field);
    }
    if (show_date && l->mode != L_DRIVES && !e->up) {
        strcat(line, " ");
        strcat(line, fmt_date(num, e->date));
    }
    if (e->sel) fill(r->g_x, y, r->g_w, ch, 1);
    text(r->g_x + 2, y, line, e->sel);
cursor:
    if (row == l->cursor && l == SRC) {
        vsl_type(vh, 3);           /* dotted cursor box */
        frame(r->g_x, y, r->g_w, ch);
        vsl_type(vh, 1);
    }
}

static void draw_bar(Lister *l)
{
    GRECT *r = &l->bar_r;
    int rows = lister_rows(l);
    short p[4], th, ty;
    fill(r->g_x, r->g_y, r->g_w, r->g_h, 0);
    vswr_mode(vh, MD_REPLACE);
    vsf_interior(vh, FIS_PATTERN);
    vsf_style(vh, 4);
    vsf_color(vh, 1);
    p[0] = r->g_x; p[1] = r->g_y; p[2] = r->g_x + r->g_w - 1; p[3] = r->g_y + r->g_h - 1;
    vr_recfl(vh, p);
    frame(r->g_x, r->g_y, r->g_w, r->g_h);
    if (l->n > rows) {
        th = (long)r->g_h * rows / l->n;
        if (th < ch) th = ch;
        ty = r->g_y + (long)(r->g_h - th) * l->top / (l->n - rows);
    } else { th = r->g_h; ty = r->g_y; }
    fill(r->g_x + 1, ty, r->g_w - 2, th, 0);
    frame(r->g_x, ty, r->g_w, th);
}

static void draw_lister(Lister *l, GRECT *clip)
{
    GRECT a = l->path_r, b;
    int row, rows = lister_rows(l);
    if (intersect(clip, &a)) draw_path(l);
    b = l->list_r;
    if (intersect(clip, &b)) {
        fill(l->list_r.g_x, l->list_r.g_y, l->list_r.g_w, l->list_r.g_h, 0);
        for (row = l->top; row < l->n && row < l->top + rows; row++)
            draw_row(l, row, l->list_r.g_y + (row - l->top) * ch);
        if (l->n == 0) text(l->list_r.g_x + 2 + cw, l->list_r.g_y, l->mode == L_FIND ? "(nothing found)" : "(empty)", 0);
    }
    b = l->bar_r;
    if (intersect(clip, &b)) draw_bar(l);
}

static void draw_status(void)
{
    char line[200], num[16], cols;
    long bytes;
    int n = lister_count_sel(SRC, &bytes);
    fill(status_r.g_x, status_r.g_y, status_r.g_w, status_r.g_h, 0);
    frame(status_r.g_x, status_r.g_y, status_r.g_w, status_r.g_h);
    if (*message) scpy(line, message, sizeof line);
    else {
        fmt_long(num, n); scpy(line, num, sizeof line);
        scat(line, " of ", sizeof line);
        fmt_long(num, lister_real_count(SRC)); scat(line, num, sizeof line);
        scat(line, " selected", sizeof line);
        if (n) { scat(line, ", ", sizeof line); fmt_long(num, bytes); scat(line, num, sizeof line); scat(line, " bytes", sizeof line); }
    }
    cols = (status_r.g_w - 8) / cw;
    if ((int)strlen(line) > cols) line[(int)cols] = 0;
    text(status_r.g_x + 4, status_r.g_y + 2, line, 0);
}

static void draw(GRECT *clip)
{
    GRECT r = *clip;
    short p[4];
    p[0] = clip->g_x; p[1] = clip->g_y; p[2] = clip->g_x + clip->g_w - 1; p[3] = clip->g_y + clip->g_h - 1;
    vs_clip(vh, 1, p);
    /* gap between the listers */
    r.g_x = work.g_x + work.g_w / 2 - 1; r.g_y = work.g_y; r.g_w = 2; r.g_h = listers[0].list_r.g_h + listers[0].path_r.g_h;
    if (intersect(clip, &r)) fill(r.g_x, r.g_y, r.g_w, r.g_h, 1);
    draw_lister(&listers[0], clip);
    draw_lister(&listers[1], clip);
    bank_draw(clip);
    r = status_r;
    if (intersect(clip, &r)) draw_status();
    vs_clip(vh, 0, p);
}

/* Draws `area` of the main window through the AES rectangle list. */
void redraw_rect(short handle, GRECT *area)
{
    GRECT r, a = *area, screen = { 0, 0, 0, 0 };
    screen.g_w = scr_w; screen.g_h = scr_h;
    if (handle != win || !intersect(&screen, &a)) return;
    wind_update(BEG_UPDATE);
    v_hide_c(vh);
    wind_get(handle, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    while (r.g_w && r.g_h) {
        if (intersect(&a, &r)) draw(&r);
        wind_get(handle, WF_NEXTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    }
    v_show_c(vh, 1);
    wind_update(END_UPDATE);
}

void redraw_all(void) { redraw_rect(win, &work); }

void redraw_lister(Lister *l)
{
    GRECT r = l->path_r;
    r.g_h = l->path_r.g_h + l->list_r.g_h;
    lister_scroll_to(l, l->cursor < l->n ? l->cursor : 0);
    redraw_rect(win, &r);
    if (l == SRC) redraw_status();
}

void redraw_status(void) { redraw_rect(win, &status_r); }

void status_message(const char *text_)
{
    scpy(message, text_ ? text_ : "", sizeof message);
    redraw_status();
}

void set_source(int index)
{
    if (index == src) return;
    src = index;
    redraw_lister(&listers[0]);
    redraw_lister(&listers[1]);
    status_message(0);
}
