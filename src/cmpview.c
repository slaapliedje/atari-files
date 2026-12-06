/* The compare window: two files side by side, as in Total Commander's
   "Compare by content". Text files line by line (lines lined up, changed
   lines shaded, the changed part of a line marked); other files as hex, with
   each differing byte marked. Marked text is red in colour modes and
   inverted in monochrome. */
#include "files.h"

typedef struct { int a, b; char kind; } Row;   /* line numbers or -1; ' ' same, 'c' changed, 'd' left only, 'a' right only */

enum { B_FIRST, B_PREV, B_NEXT, B_LAST, B_TOLEFT, B_TORIGHT, B_UNDO, B_SAVE, B_EDIT, B_HEX, B_REPORT, B_COUNT };
static const char *labels[B_COUNT] = { "First", "Prev", "Next", "Last", "\004 Copy", "Copy \003", "Undo", "Save",
                                       "Edit", "Hex", "Report" };
static const char gap_after[B_COUNT] = { 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 };   /* a wider gap between groups */

#define MAXUNDO 16
typedef struct { int side, n, dirty; long row; Line *line; } Undo;   /* row: where the copy was */

static struct {
    short handle;
    char path[2][MAXPATH];
    char *data[2];
    long size[2];
    Line *line[2];
    int nline[2];
    Row *rows;
    long nrows;
    int hex, bpr, odig;         /* hex view, bytes per row, offset digits */
    long top, cur;              /* first row shown; the difference last jumped to */
    int left;
    long same, changed, added, deleted, hunks, diffbytes;
    char title[40], info[120];
    int side;                   /* the side Edit works on (Tab, or click in it) */
    int dirty[2], crlf[2], endnl[2];
    long fsize[2];
    unsigned short ftime[2], fdate[2];
    char *pool;                 /* copied lines' text: blocks chained by their first pointer */
    Undo undo[MAXUNDO];
    int nundo;
} C;

static int build_rows(int show);
static void refresh(void);

static int color = -1;

/* ---- geometry ---- */

static void areas(GRECT *bar, GRECT *head, GRECT *body, int *pw)
{
    GRECT w;
    wind_get(C.handle, WF_WORKXYWH, &w.g_x, &w.g_y, &w.g_w, &w.g_h);
    *bar = w; bar->g_h = ch + 6;
    *head = w; head->g_y = bar->g_y + bar->g_h; head->g_h = ch + 2;
    *body = w; body->g_y = head->g_y + head->g_h; body->g_h = w.g_h - bar->g_h - head->g_h;
    if (body->g_h < ch) body->g_h = ch;
    *pw = (w.g_w - cw) / 2;
}

static int body_rows(void) { GRECT a, b, c; int pw; areas(&a, &b, &c, &pw); return c.g_h / ch > 0 ? c.g_h / ch : 1; }
static int pane_cols(void) { GRECT a, b, c; int pw; areas(&a, &b, &c, &pw); return pw / cw > 1 ? pw / cw : 1; }
static long maxl(long a, long b) { return a > b ? a : b; }
static long total_rows(void) { return C.hex ? (maxl(C.size[0], C.size[1]) + C.bpr - 1) / C.bpr : C.nrows; }
static int gutter(void)        /* line number width, text view */
{
    long n = maxl(C.nline[0], C.nline[1]);
    int g = 1;
    while (n >= 10) { n /= 10; g++; }
    return C.hex ? 0 : (g < 3 ? 3 : g) + 1;
}
static int content_width(void) { return C.hex ? C.odig + C.bpr * 4 + 1 : 256; }

/* 16 bytes a row when the panes are wide enough for it, otherwise 8. */
static void hex_layout(void)
{
    long first = C.top * C.bpr;
    long big = maxl(C.size[0], C.size[1]);
    C.odig = big > 0xFFFFFFL ? 8 : big > 0xFFFFFL ? 6 : 5;
    C.bpr = pane_cols() >= C.odig + 16 * 4 + 1 ? 16 : 8;
    if (C.hex) C.top = first / C.bpr;
}

/* ---- row contents ---- */

static int expand(const Line *l, char *out, int max)
{
    int i, n = 0;
    for (i = 0; i < l->len && n < max - 1; i++) {
        unsigned char c = l->s[i];
        if (c == '\t') { do out[n++] = ' '; while (n % 8 && n < max - 1); }
        else out[n++] = c < 32 ? '.' : c;
    }
    out[n] = 0;
    return n;
}

static int row_differs(long r)
{
    long k, off;
    if (!C.hex) return C.rows[r].kind != ' ';
    off = r * C.bpr;
    for (k = off; k < off + C.bpr; k++) {
        int in0 = k < C.size[0], in1 = k < C.size[1];
        if (in0 != in1) return 1;
        if (in0 && C.data[0][k] != C.data[1][k]) return 1;
    }
    return 0;
}

/* Text of one side of row r in s, with hl[i] set where it differs. -1: this
   side has nothing on that row. */
static int cells(int side, long r, char *s, char *hl, int max)
{
    static const char hx[] = "0123456789ABCDEF";
    int n = 0, k;
    if (!C.hex) {
        Row *w = &C.rows[r];
        int ln = side ? w->b : w->a;
        if (ln < 0) return -1;
        n = expand(&C.line[side][ln], s, max);
        memset(hl, 0, n);
        if (w->kind == 'c') {           /* mark what's between the common start and end */
            char o[300];
            int on = expand(&C.line[1 - side][side ? w->a : w->b], o, sizeof o), p = 0, q = 0;
            while (p < n && p < on && s[p] == o[p]) p++;
            while (q < n - p && q < on - p && s[n - 1 - q] == o[on - 1 - q]) q++;
            for (k = p; k < n - q; k++) hl[k] = 1;
        }
        return n;
    } else {
        long off = r * C.bpr, len = C.size[side], olen = C.size[1 - side];
        const char *d = C.data[side], *o = C.data[1 - side];
        int base;
        if (off >= len) return -1;
        for (k = C.odig - 1; k >= 0; k--) { s[n] = hx[(off >> (k * 4)) & 15]; hl[n++] = 0; }
        for (k = 0; k < C.bpr; k++) {
            int dif = off + k < len && (off + k >= olen || d[off + k] != o[off + k]);
            s[n] = ' '; hl[n++] = 0;
            if (off + k < len) {
                unsigned char c = d[off + k];
                s[n] = hx[c >> 4]; hl[n++] = dif;
                s[n] = hx[c & 15]; hl[n++] = dif;
            } else { s[n] = ' '; hl[n++] = 0; s[n] = ' '; hl[n++] = 0; }
        }
        s[n] = ' '; hl[n++] = 0;
        base = n;
        for (k = 0; k < C.bpr && off + k < len; k++) {
            unsigned char c = d[off + k];
            s[base + k] = c >= 32 && c < 127 ? c : '.';
            hl[base + k] = off + k >= olen || d[off + k] != o[off + k];
            n++;
        }
        s[n] = 0;
        return n;
    }
}

/* ---- drawing ---- */

static void fill(short x, short y, short w, short h, int col, int interior, int style)
{
    short p[4];
    if (w <= 0 || h <= 0) return;
    p[0] = x; p[1] = y; p[2] = x + w - 1; p[3] = y + h - 1;
    vswr_mode(vh, MD_REPLACE);
    vsf_interior(vh, interior);
    if (interior == FIS_PATTERN || interior == FIS_HATCH) vsf_style(vh, style);
    vsf_color(vh, col);
    vsf_perimeter(vh, 0);
    vr_recfl(vh, p);
}

static void text_at(short x, short y, const char *s, int col)
{
    vswr_mode(vh, MD_TRANS);
    vst_color(vh, col);
    v_gtext(vh, x, y, (char *)s);
}

static short button_x(const GRECT *bar, int i, short *w)
{
    int k;
    short x = bar->g_x + cw / 2;
    for (k = 0; k < i; k++) x += (strlen(labels[k]) + 1) * cw + cw / 2 + (gap_after[k] ? cw : 0);
    *w = (strlen(labels[i]) + 1) * cw;
    return x;
}

static void draw_bar(const GRECT *bar)
{
    int i;
    short p[4];
    fill(bar->g_x, bar->g_y, bar->g_w, bar->g_h, 0, FIS_SOLID, 0);
    vsl_color(vh, 1);
    for (i = 0; i < B_COUNT; i++) {
        const char *t = i == B_HEX && C.hex && C.line[0] ? "Text" : labels[i];
        short w, x = button_x(bar, i, &w), pl[10];
        pl[0] = x; pl[1] = bar->g_y + 2; pl[2] = x + w; pl[3] = pl[1]; pl[4] = pl[2]; pl[5] = bar->g_y + bar->g_h - 3;
        pl[6] = x; pl[7] = pl[5]; pl[8] = x; pl[9] = pl[1];
        v_pline(vh, 5, pl);
        text_at(x + (w - strlen(t) * cw) / 2 + 1, bar->g_y + 3, t, 1);
    }
    p[0] = bar->g_x; p[1] = bar->g_y + bar->g_h - 1; p[2] = bar->g_x + bar->g_w - 1; p[3] = p[1];
    v_pline(vh, 2, p);
}

static void draw_head(const GRECT *head, int pw)
{
    int side;
    for (side = 0; side < 2; side++) {
        short x = head->g_x + side * (pw + cw);
        int cols = pw / cw - 1, n = strlen(C.path[side]);
        char t[MAXPATH];
        int on = side == C.side;
        short pl[10];
        if (C.dirty[side]) cols -= 2;
        fill(x, head->g_y, pw, head->g_h - 1, on ? 1 : 0, FIS_SOLID, 0);
        if (!on) {                      /* the other side: just outlined */
            pl[0] = x; pl[1] = head->g_y; pl[2] = x + pw - 1; pl[3] = pl[1]; pl[4] = pl[2]; pl[5] = head->g_y + head->g_h - 2;
            pl[6] = x; pl[7] = pl[5]; pl[8] = x; pl[9] = pl[1];
            vsl_color(vh, 1); v_pline(vh, 5, pl);
        }
        scpy(t, C.dirty[side] ? "* " : "", sizeof t);
        if (n > cols && cols > 3) { scat(t, "..", sizeof t); scat(t, C.path[side] + n - (cols - 2), sizeof t); }
        else scat(t, C.path[side], sizeof t);
        if ((int)strlen(t) > cols + (C.dirty[side] ? 2 : 0) && cols > 0) t[cols + (C.dirty[side] ? 2 : 0)] = 0;
        text_at(x + cw / 2, head->g_y + 1, t, on ? 0 : 1);
    }
}

static void draw_row(int side, long r, short x, short y, int pw)
{
    char s[300], hl[300], seg[300], num[12];
    int n, g = gutter(), cols = pw / cw - g, i, start;
    int differs = row_differs(r);
    n = cells(side, r, s, hl, sizeof s);
    if (differs) {
        if (n < 0) fill(x, y, pw, ch, 1, FIS_HATCH, 3);           /* nothing on this side */
        else fill(x, y, pw, ch, 1, FIS_PATTERN, color ? 4 : 1);   /* a changed row: shaded */
    }
    if (n < 0) return;
    if (g) {
        long v = (side ? C.rows[r].b : C.rows[r].a) + 1;
        int k = 0, j;
        char t[12];
        do { t[k++] = '0' + v % 10; v /= 10; } while (v);
        for (j = 0; j < g - 1 - k; j++) num[j] = ' ';
        while (k) num[j++] = t[--k];
        num[j] = 0;
        if (differs) {                  /* changed rows: the number inverted */
            fill(x, y, (g - 1) * cw, ch, 1, FIS_SOLID, 0);
            text_at(x, y, num, 0);
        } else text_at(x, y, num, 1);
    }
    x += g * cw;
    /* runs of plain and marked text, from column `left` */
    for (i = C.left; i < n && i - C.left < cols; ) {
        int mark = hl[i], k = 0;
        start = i;
        while (i < n && i - C.left < cols && hl[i] == mark) seg[k++] = s[i++];
        seg[k] = 0;
        if (mark && !color) {
            fill(x + (start - C.left) * cw, y, k * cw, ch, 1, FIS_SOLID, 0);
            text_at(x + (start - C.left) * cw, y, seg, 0);
        } else {
            if (differs) fill(x + (start - C.left) * cw, y, k * cw, ch, 0, FIS_SOLID, 0);  /* readable text */
            text_at(x + (start - C.left) * cw, y, seg, mark ? 2 : 1);
        }
    }
}

static int row_differs(long r);
/* The block of differences Copy works on: the one last jumped to, or else the
   first one on screen. */
static int current_block(long *r0, long *r1)
{
    long r, n = total_rows(), last = C.top + body_rows();
    if (C.hex) return 0;
    r = C.cur;
    if (r < 0 || r >= n || !row_differs(r) || (r > 0 && row_differs(r - 1)) || r < C.top || r > last) {
        for (r = C.top; r < n && r <= last; r++) if (row_differs(r)) break;
        if (r >= n || r > last) return 0;
        while (r > 0 && row_differs(r - 1)) r--;
    }
    *r0 = r;
    while (r < n && row_differs(r)) r++;
    *r1 = r;
    return 1;
}

static void draw(const GRECT *clip)
{
    GRECT bar, head, body, t;
    int pw, i, nr = body_rows();
    long r;
    short p[4];
    areas(&bar, &head, &body, &pw);
    p[0] = clip->g_x; p[1] = clip->g_y; p[2] = clip->g_x + clip->g_w - 1; p[3] = clip->g_y + clip->g_h - 1;
    vs_clip(vh, 1, p);
    t = bar; if (intersect(clip, &t)) draw_bar(&bar);
    fill(head.g_x, head.g_y, head.g_w, head.g_h + body.g_h, 0, FIS_SOLID, 0);
    t = head; if (intersect(clip, &t)) draw_head(&head, pw);
    for (i = 0, r = C.top; i <= nr && r < total_rows(); i++, r++) {
        short y = body.g_y + i * ch;
        if (y > clip->g_y + clip->g_h || y + ch < clip->g_y) continue;
        draw_row(0, r, body.g_x, y, pw);
        draw_row(1, r, body.g_x + pw + cw, y, pw);
    }
    p[0] = p[2] = body.g_x + pw + cw / 2; p[1] = head.g_y; p[3] = body.g_y + body.g_h - 1;
    vsl_color(vh, 1);
    v_pline(vh, 2, p);
    {   /* the difference Copy works on: a bar between the panes */
        long r0, r1;
        if (current_block(&r0, &r1))
            for (r = r0; r < r1; r++)
                if (r >= C.top && r <= C.top + nr)
                    fill(body.g_x + pw + 1, body.g_y + (short)(r - C.top) * ch, cw - 2, ch, 1, FIS_SOLID, 0);
    }
    vs_clip(vh, 0, p);
}

static void redraw(const GRECT *area)
{
    GRECT r, a = *area;
    wind_update(BEG_UPDATE);
    v_hide_c(vh);
    wind_get(C.handle, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    while (r.g_w && r.g_h) {
        if (intersect(&a, &r)) draw(&r);
        wind_get(C.handle, WF_NEXTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    }
    v_show_c(vh, 1);
    wind_update(END_UPDATE);
}

static void set_info(void)
{
    char a[16], b[16];
    C.info[0] = 0;
    if (C.hex) {
        fmt_long(a, C.diffbytes);
        scpy(C.info, " ", sizeof C.info); scat(C.info, a, sizeof C.info); scat(C.info, " bytes differ", sizeof C.info);
        fmt_long(a, C.size[0]); fmt_long(b, C.size[1]);
        scat(C.info, "   Sizes ", sizeof C.info); scat(C.info, a, sizeof C.info);
        scat(C.info, " / ", sizeof C.info); scat(C.info, b, sizeof C.info);
    } else if (!C.hunks) {
        scpy(C.info, " Only line endings differ (CR LF / LF)", sizeof C.info);
    } else {
        fmt_long(a, C.same); scpy(C.info, " Same ", sizeof C.info); scat(C.info, a, sizeof C.info);
        fmt_long(a, C.changed); scat(C.info, "  Changed ", sizeof C.info); scat(C.info, a, sizeof C.info);
        fmt_long(a, C.added); scat(C.info, "  Added ", sizeof C.info); scat(C.info, a, sizeof C.info);
        fmt_long(a, C.deleted); scat(C.info, "  Deleted ", sizeof C.info); scat(C.info, a, sizeof C.info);
    }
    scat(C.info, "   N/P next  </> copy  U undo  S save  E edit", sizeof C.info);
    wind_set_str(C.handle, WF_INFO, C.info);
}

static void refresh(void)
{
    GRECT w;
    long n = body_rows(), range;
    int cols = pane_cols() - gutter(), width = content_width();
    if (C.hex) hex_layout();
    width = content_width();
    range = total_rows() - n;
    if (C.top > range) C.top = range;
    if (C.top < 0) C.top = 0;
    if (C.left > width - cols) C.left = width - cols;
    if (C.left < 0) C.left = 0;
    wind_set(C.handle, WF_VSLSIZE, total_rows() > n ? (short)(1000L * n / total_rows()) : 1000, 0, 0, 0);
    wind_set(C.handle, WF_VSLIDE, range > 0 ? (short)(1000L * C.top / range) : 0, 0, 0, 0);
    wind_set(C.handle, WF_HSLSIZE, cols >= width ? 1000 : (short)(1000L * cols / width), 0, 0, 0);
    wind_set(C.handle, WF_HSLIDE, width - cols > 0 ? (short)(1000L * C.left / (width - cols)) : 0, 0, 0, 0);
    set_info();
    wind_get(C.handle, WF_WORKXYWH, &w.g_x, &w.g_y, &w.g_w, &w.g_h);
    redraw(&w);
}

/* ---- moving around ---- */

static int block_start(long r) { return row_differs(r) && (r == 0 || !row_differs(r - 1)); }

static int jump(int dir)          /* to the next (1) or previous (-1) block of differences */
{
    long r, n = total_rows();
    for (r = C.cur + dir; r >= 0 && r < n; r += dir)
        if (block_start(r)) {
            C.cur = r;
            C.top = r - 3;
            refresh();
            return 1;
        }
    return 0;
}

/* ---- editing: copying differences across, undo, save ---- */

static char *pool_alloc(long n)
{
    char *b = malloc(n + sizeof(char *));
    if (!b) return 0;
    *(char **)b = C.pool;
    C.pool = b;
    return b + sizeof(char *);
}

static void file_stamp(int side)
{
    _DTA dta, *old = Fgetdta();
    Fsetdta(&dta);
    if (Fsfirst(C.path[side], 0x07) == 0) { C.fsize[side] = dta.dta_size; C.ftime[side] = dta.dta_time; C.fdate[side] = dta.dta_date; }
    else C.fsize[side] = -1;
    Fsetdta(old);
}

static int stamp_changed(int side)
{
    long size = C.fsize[side];
    unsigned short t = C.ftime[side], d = C.fdate[side];
    int changed;
    file_stamp(side);
    changed = size != C.fsize[side] || t != C.ftime[side] || d != C.fdate[side];
    if (!changed) return 0;
    C.fsize[side] = size; C.ftime[side] = t; C.fdate[side] = d;   /* until it's reloaded */
    return 1;
}

/* Keeps the file's own line ends (CR LF or LF) and whether it ends with one. */
static void line_style(int side)
{
    long k, n = C.size[side];
    const char *d = C.data[side];
    C.crlf[side] = 1;
    for (k = 0; k < n; k++) if (d[k] == '\n') { C.crlf[side] = k > 0 && d[k - 1] == '\r'; break; }
    C.endnl[side] = n == 0 || d[n - 1] == '\n';
}

static void count_bytes(void)
{
    long k;
    C.diffbytes = 0;
    for (k = 0; k < C.size[0] || k < C.size[1]; k++)
        if (k >= C.size[0] || k >= C.size[1] || C.data[0][k] != C.data[1][k]) C.diffbytes++;
}

static void clear_undo(void)
{
    int i;
    for (i = 0; i < C.nundo; i++) free(C.undo[i].line);
    C.nundo = 0;
}

static void push_undo(int side, long row)   /* the side's current lines move to the undo list */
{
    Undo *u;
    if (C.nundo == MAXUNDO) { free(C.undo[0].line); memmove(C.undo, C.undo + 1, (MAXUNDO - 1) * sizeof(Undo)); C.nundo--; }
    u = &C.undo[C.nundo++];
    u->side = side; u->n = C.nline[side]; u->dirty = C.dirty[side]; u->line = C.line[side]; u->row = row;
}

/* Rows again after a change; Copy then works on the next difference from `near`. */
static void rebuild(long near)
{
    long r, n;
    build_rows(0);
    n = total_rows();
    C.cur = -1;
    for (r = near < 0 ? 0 : near; r < n; r++)
        if (row_differs(r) && (r == 0 || !row_differs(r - 1))) { C.cur = r; break; }
    if (C.cur >= 0 && (C.cur < C.top || C.cur >= C.top + body_rows())) C.top = C.cur - 3;
#ifdef FILES_TEST
    {
        char t[120], n1[12];
        scpy(t, "CMPVIEW rows=", sizeof t); fmt_long(n1, C.nrows); scat(t, n1, sizeof t);
        scat(t, " changed=", sizeof t); fmt_long(n1, C.changed); scat(t, n1, sizeof t);
        scat(t, " added=", sizeof t); fmt_long(n1, C.added); scat(t, n1, sizeof t);
        scat(t, " deleted=", sizeof t); fmt_long(n1, C.deleted); scat(t, n1, sizeof t);
        scat(t, C.dirty[0] ? " dirty-left" : "", sizeof t); scat(t, C.dirty[1] ? " dirty-right" : "", sizeof t);
        nf_print(t);
    }
#endif
    refresh();
}

/* The current difference, from one side to the other (to: 1 = into the right file). */
static void copy_block(int to)
{
    long r0, r1, r, bytes = 0;
    int from = 1 - to, start, count = 0, take0 = -1, ntake = 0, k, n, ins = -1;
    Line *src, *dst, *nl;
    char *text_;
    if (C.hex || !C.line[0]) { alertf(1, "[ OK ]", "Copying works on text files,|in the text view."); return; }
    if (!current_block(&r0, &r1)) { Bconout(2, 7); return; }
    for (r = 0; r < r0; r++) { int v = to ? C.rows[r].b : C.rows[r].a; if (v >= 0) ins = v; }
    start = ins + 1;
    for (r = r0; r < r1; r++) {
        int d = to ? C.rows[r].b : C.rows[r].a, si = to ? C.rows[r].a : C.rows[r].b;
        if (d >= 0) count++;
        if (si >= 0) { if (take0 < 0) take0 = si; ntake++; }
    }
    src = C.line[from]; dst = C.line[to];
    for (k = 0; k < ntake; k++) bytes += src[take0 + k].len;
    n = C.nline[to] - count + ntake;
    nl = malloc((long)(n > 0 ? n : 1) * sizeof(Line));
    text_ = nl ? pool_alloc(bytes + 1) : 0;
    if (!nl || !text_) { free(nl); alertf(1, "[ OK ]", "Not enough memory."); return; }
    memcpy(nl, dst, (long)start * sizeof(Line));
    for (k = 0; k < ntake; k++) {        /* the lines' text gets a copy of its own */
        nl[start + k] = src[take0 + k];
        memcpy(text_, src[take0 + k].s, src[take0 + k].len);
        nl[start + k].s = text_;
        text_ += src[take0 + k].len;
    }
    memcpy(nl + start + ntake, dst + start + count, (long)(C.nline[to] - start - count) * sizeof(Line));
    push_undo(to, r0);
    C.line[to] = nl; C.nline[to] = n; C.dirty[to] = 1;
    rebuild(r0);
}

static void undo(void)
{
    Undo *u;
    if (!C.nundo) { Bconout(2, 7); return; }
    u = &C.undo[--C.nundo];
    free(C.line[u->side]);
    C.line[u->side] = u->line; C.nline[u->side] = u->n; C.dirty[u->side] = u->dirty;
    rebuild(u->row);                  /* back on the difference it undid */
}

/* Reads one side from disk again (after saving it, or an editor changed it). */
static int reload_side(int side)
{
    long n;
    char *d = load_file(C.path[side], &n);
    if (!d) { alertf(1, "[ OK ]", "Can't read|%s", C.path[side]); return 0; }
    clear_undo();                     /* the old lines point into the old text */
    free(C.data[side]);
    C.data[side] = d; C.size[side] = n;
    if (C.line[0]) {
        free(C.line[side]);
        C.line[side] = split_lines(d, n, &C.nline[side]);
        if (!C.line[side]) { C.nline[side] = 0; alertf(1, "[ OK ]", "Not enough memory."); }
    }
    C.dirty[side] = 0;
    line_style(side);
    file_stamp(side);
    count_bytes();
    return 1;
}

/* Writes one side's lines; the old file becomes NAME.BAK. */
static int write_side(int side)
{
    char bak[MAXPATH], *dot;
    const char *eol = C.crlf[side] ? "\r\n" : "\n", *path = C.path[side];
    long fh, k, el = strlen(eol);
    int ok = 1, backed = 0;
    scpy(bak, path, MAXPATH);
    dot = strrchr((char *)path_base(bak), '.');
    if (dot) *dot = 0;
    scat(bak, ".BAK", MAXPATH);
    if (istrcmp(bak, path)) {
        Fdelete(bak);
        if (Frename(0, path, bak) < 0) { alertf(1, "[ OK ]", "Can't make the backup|%s", bak); return 0; }
        backed = 1;
    }
    fh = Fcreate(path, 0);
    if (fh < 0) {
        alertf(1, "[ OK ]", "Can't write|%s|%s", path, err_text(fh));
        if (backed) Frename(0, bak, path);
        return 0;
    }
    for (k = 0; k < C.nline[side]; k++) {
        Line *l = &C.line[side][k];
        if (l->len && Fwrite(fh, l->len, l->s) != l->len) ok = 0;
        if ((k + 1 < C.nline[side] || C.endnl[side]) && Fwrite(fh, el, eol) != el) ok = 0;
    }
    Fclose(fh);
    if (!ok) alertf(1, "[ OK ]", "Couldn't write all of|%s|(disk full?) The old file|is %s", path, path_base(bak));
#ifdef FILES_TEST
    { char t[MAXPATH + 8]; scpy(t, "SAVED ", sizeof t); scat(t, path, sizeof t); nf_print(t); }
#endif
    return ok;
}

static int save_all(void)
{
    int side, ok = 1, any = 0;
    for (side = 0; side < 2; side++)
        if (C.dirty[side]) {
            any = 1;
            if (!write_side(side)) { ok = 0; continue; }
            reload_side(side);
        }
    if (!any) return 1;
    reload_listers();
    rebuild(C.cur >= 0 ? C.cur : C.top);
    return ok;
}

/* Unsaved copies: save, discard, or (if `can_cancel`) stay. 0 = stay. */
static int ask_save(int can_cancel)
{
    static const char *b3[] = { "Save", "Discard", "Cancel" };
    int side, c;
    char t[MAXPATH + 40];
    for (side = 0; side < 2; side++) {
        if (!C.dirty[side]) continue;
        scpy(t, "Save the changes to|", sizeof t); scat(t, path_base(C.path[side]), sizeof t); scat(t, "?", sizeof t);
        c = choose(t, b3, can_cancel ? 3 : 2, 1);
        if (c == 3) return 0;
        if (c == 1) { if (!write_side(side) && can_cancel) return 0; }
        C.dirty[side] = 0;
    }
    return 1;
}

/* An editor (or anything else) changed a file: read it again. */
static void check_changes(void)
{
    static const char *b2[] = { "Reload", "Keep Mine" };
    int side, any = 0;
    char t[MAXPATH + 60];
    if (!C.handle) return;
    for (side = 0; side < 2; side++) {
        if (!stamp_changed(side)) continue;
        if (C.dirty[side]) {
            scpy(t, path_base(C.path[side]), sizeof t);
            scat(t, " was changed on disk.|Reload it? (Your copies into|it are lost.)", sizeof t);
            if (choose(t, b2, 2, 1) != 1) { file_stamp(side); continue; }
        }
        if (reload_side(side)) any = 1;
    }
    if (any) rebuild(C.cur >= 0 ? C.cur : C.top);
}

static void edit(void)
{
    static const char *b2[] = { "Save", "Cancel" };
    char t[MAXPATH + 60];
    int side = C.side;
    if (C.dirty[side]) {
        scpy(t, "Save your changes to|", sizeof t); scat(t, path_base(C.path[side]), sizeof t);
        scat(t, "|before editing it?", sizeof t);
        if (choose(t, b2, 2, 1) != 1 || !save_all()) return;
    }
    if (edit_with_editor(C.path[side])) check_changes();   /* single-tasking: it has finished */
}

static void action(int b)
{
    switch (b) {
    case B_FIRST: C.cur = -1; jump(1); break;
    case B_PREV: if (!jump(-1)) Bconout(2, 7); break;
    case B_NEXT: if (!jump(1)) Bconout(2, 7); break;
    case B_LAST: C.cur = total_rows(); jump(-1); break;
    case B_TOLEFT: copy_block(0); break;
    case B_TORIGHT: copy_block(1); break;
    case B_UNDO: undo(); break;
    case B_SAVE: save_all(); break;
    case B_EDIT: edit(); break;
    case B_HEX:
        if (!C.line[0]) break;
        if (!C.hex && (C.dirty[0] || C.dirty[1])) { alertf(1, "[ OK ]", "Save your changes first|to see them in hex."); break; }
        C.hex = !C.hex;
        if (C.hex) hex_layout();
        C.top = 0; C.cur = -1; C.left = 0;
        refresh();
        break;
    case B_REPORT:
        if (C.dirty[0] || C.dirty[1]) { alertf(1, "[ OK ]", "Save your changes first|for a report of them."); break; }
        compare_report(C.path[0], C.path[1], C.data[0], C.size[0], C.data[1], C.size[1]);
        break;
    }
}

static void scroll(long dtop, int dleft) { C.top += dtop; C.left += dleft; refresh(); }

/* ---- the window ---- */

void cmpview_close(void)
{
    int i;
    if (C.handle > 0) {
        ask_save(0);
        wind_close(C.handle); wind_delete(C.handle);
    }
    clear_undo();
    for (i = 0; i < 2; i++) { free(C.data[i]); free(C.line[i]); }
    free(C.rows);
    while (C.pool) { char *next = *(char **)C.pool; free(C.pool); C.pool = next; }
    memset(&C, 0, sizeof C);
}

/* Single-tasking TOS starting a program: the window steps aside (freeing its
   AES window) and comes back on top afterwards, with everything kept. */
static GRECT hidden;
void cmpview_hide(void)
{
    if (C.handle <= 0) return;
    wind_get(C.handle, WF_CURRXYWH, &hidden.g_x, &hidden.g_y, &hidden.g_w, &hidden.g_h);
    wind_close(C.handle);
    wind_delete(C.handle);
    C.handle = -1;
}

void cmpview_show(void)
{
    if (C.handle != -1) return;
    C.handle = wind_create(NAME | CLOSER | FULLER | MOVER | SIZER | INFO | UPARROW | DNARROW | VSLIDE |
                           LFARROW | RTARROW | HSLIDE, desk_x, desk_y, desk_w, desk_h);
    if (C.handle < 0) { C.handle = 0; cmpview_close(); return; }
    wind_set_str(C.handle, WF_NAME, C.title);
    set_info();
    wind_open(C.handle, hidden.g_x, hidden.g_y, hidden.g_w, hidden.g_h);
    refresh();
}

static void close_window(void)
{
    if (!ask_save(1)) return;
    cmpview_close();
}

static int build_rows(int show)
{
    Line *a = C.line[0], *b = C.line[1];
    int na = C.nline[0], nb = C.nline[1], i = 0, j = 0, t, k1, k2, m, stop = 0;
    free(C.rows);
    C.nrows = C.same = C.changed = C.added = C.deleted = C.hunks = 0;
    C.rows = malloc(((long)na + nb + 1) * sizeof(Row));
    if (!C.rows) return 0;
    if (show) progress_begin("Comparing lines...");
    while (i < na || j < nb) {
        Row *w;
        if (i < na && j < nb && same_line(&a[i], &b[j])) {
            w = &C.rows[C.nrows++]; w->a = i++; w->b = j++; w->kind = ' ';
            C.same++;
            continue;
        }
        if (stop) { k1 = na - i; k2 = nb - j; }
        else resync(a, na, i, b, nb, j, &k1, &k2);
        C.hunks++;
        m = k1 < k2 ? k1 : k2;
        for (t = 0; t < m; t++) { w = &C.rows[C.nrows++]; w->a = i + t; w->b = j + t; w->kind = 'c'; }
        for (t = m; t < k1; t++) { w = &C.rows[C.nrows++]; w->a = i + t; w->b = -1; w->kind = 'd'; }
        for (t = m; t < k2; t++) { w = &C.rows[C.nrows++]; w->a = -1; w->b = j + t; w->kind = 'a'; }
        C.changed += m; C.deleted += k1 - m; C.added += k2 - m;
        i += k1; j += k2;
        if (show && !progress_update(0, i, na ? na : 1)) stop = 1;
    }
    if (show) progress_end();
    return 1;
}

void cmpview_open(const char *a, const char *b, char *x, long nx, char *y, long ny)
{
    long k;
    short wx, wy, ww, wh;
    if (color < 0) { short out[57]; vq_extnd(vh, 1, out); color = out[4] >= 2; }
    cmpview_close();
    scpy(C.path[0], a, MAXPATH); scpy(C.path[1], b, MAXPATH);
    C.data[0] = x; C.size[0] = nx; C.data[1] = y; C.size[1] = ny;
    C.cur = -1;
    C.bpr = 16;
    count_bytes();
    for (k = 0; k < 2; k++) { line_style(k); file_stamp(k); }
    if (!binary_buf(x, nx) && !binary_buf(y, ny)) {
        C.line[0] = split_lines(x, nx, &C.nline[0]);
        C.line[1] = C.line[0] ? split_lines(y, ny, &C.nline[1]) : 0;
        if (!C.line[1] || !build_rows(1)) {
            free(C.line[0]); free(C.line[1]); C.line[0] = C.line[1] = 0;
            C.nline[0] = C.nline[1] = 0;
        }
    }
    C.hex = !C.line[0];
    C.handle = wind_create(NAME | CLOSER | FULLER | MOVER | SIZER | INFO | UPARROW | DNARROW | VSLIDE |
                           LFARROW | RTARROW | HSLIDE, desk_x, desk_y, desk_w, desk_h);
    if (C.handle < 0) { C.handle = 0; cmpview_close(); alertf(1, "[ OK ]", "No more windows."); return; }
    scpy(C.title, " Compare files ", sizeof C.title);
    wind_set_str(C.handle, WF_NAME, C.title);
    wx = desk_x; wy = desk_y; ww = desk_w; wh = desk_h;
    set_info();
    wind_open(C.handle, wx, wy, ww, wh);
    hex_layout();
#ifdef FILES_TEST
    {
        char t[160], n1[12];
        if (C.hex) {
            scpy(t, "CMPVIEW HEX bytes=", sizeof t); fmt_long(n1, C.diffbytes); scat(t, n1, sizeof t);
            scat(t, " bpr=", sizeof t); fmt_long(n1, C.bpr); scat(t, n1, sizeof t);
        } else {
            scpy(t, "CMPVIEW TEXT rows=", sizeof t); fmt_long(n1, C.nrows); scat(t, n1, sizeof t);
            scat(t, " same=", sizeof t); fmt_long(n1, C.same); scat(t, n1, sizeof t);
            scat(t, " changed=", sizeof t); fmt_long(n1, C.changed); scat(t, n1, sizeof t);
            scat(t, " added=", sizeof t); fmt_long(n1, C.added); scat(t, n1, sizeof t);
            scat(t, " deleted=", sizeof t); fmt_long(n1, C.deleted); scat(t, n1, sizeof t);
        }
        nf_print(t);
    }
#endif
    if (total_rows() > body_rows()) jump(1);   /* start at the first difference */
    else refresh();
}

int cmpview_event(short *msg)
{
    GRECT r;
    int n;
    if (!C.handle || msg[3] != C.handle) return 0;
    n = body_rows();
    switch (msg[0]) {
    case WM_REDRAW: r.g_x = msg[4]; r.g_y = msg[5]; r.g_w = msg[6]; r.g_h = msg[7]; redraw(&r); break;
    case WM_TOPPED: wind_set(C.handle, WF_TOP, 0, 0, 0, 0); check_changes(); break;
    case 31: /* WM_ONTOP */ check_changes(); break;
    case WM_CLOSED: close_window(); break;
    case WM_MOVED: case WM_SIZED:
        wind_set(C.handle, WF_CURRXYWH, msg[4], msg[5], msg[6] < 40 * cw ? 40 * cw : msg[6], msg[7] < 8 * ch ? 8 * ch : msg[7]);
        refresh();
        break;
    case WM_FULLED: {
        short x, y, w, h, fx, fy, fw, fh;
        wind_get(C.handle, WF_CURRXYWH, &x, &y, &w, &h);
        wind_get(C.handle, WF_FULLXYWH, &fx, &fy, &fw, &fh);
        if (x == fx && y == fy && w == fw && h == fh) wind_get(C.handle, WF_PREVXYWH, &fx, &fy, &fw, &fh);
        wind_set(C.handle, WF_CURRXYWH, fx, fy, fw, fh);
        refresh();
        break;
    }
    case WM_ARROWED:
        switch (msg[4]) {
        case WA_UPPAGE: scroll(-n, 0); break;
        case WA_DNPAGE: scroll(n, 0); break;
        case WA_UPLINE: scroll(-1, 0); break;
        case WA_DNLINE: scroll(1, 0); break;
        case WA_LFPAGE: scroll(0, -pane_cols()); break;
        case WA_RTPAGE: scroll(0, pane_cols()); break;
        case WA_LFLINE: scroll(0, -1); break;
        case WA_RTLINE: scroll(0, 1); break;
        }
        break;
    case WM_VSLID: C.top = (long)msg[4] * maxl(total_rows() - n, 0) / 1000; refresh(); break;
    case WM_HSLID: C.left = (long)msg[4] * maxl(content_width() - (pane_cols() - gutter()), 0) / 1000; refresh(); break;
    default: return 0;
    }
    return 1;
}

int cmpview_key(short key, short kstate)
{
    short top, d;
    int n, scan = (key >> 8) & 0xff, ascii = key & 0xff, shift = kstate & 3;
    if (!C.handle) return 0;
    wind_get(0, WF_TOP, &top, &d, &d, &d);
    if (top != C.handle) return 0;
    n = body_rows();
    if (scan == 0x48) scroll(shift ? -n : -1, 0);
    else if (scan == 0x50 || ascii == ' ') scroll((shift || ascii == ' ') ? n : 1, 0);
    else if (scan == 0x4b) scroll(0, shift ? -pane_cols() : -8);
    else if (scan == 0x4d) scroll(0, shift ? pane_cols() : 8);
    else if (scan == 0x47) { C.top = shift ? total_rows() : 0; C.left = 0; refresh(); }
    else if (ascii == 'n' || ascii == 'N') action(B_NEXT);
    else if (ascii == 'p' || ascii == 'P') action(B_PREV);
    else if (ascii == 'h' || ascii == 'H') action(B_HEX);
    else if (ascii == 'r' || ascii == 'R') action(B_REPORT);
    else if (ascii == '>' || ascii == '.') action(B_TORIGHT);
    else if (ascii == '<' || ascii == ',') action(B_TOLEFT);
    else if (ascii == 'u' || ascii == 'U' || ascii == 26 || scan == 0x61) action(B_UNDO);
    else if (ascii == 's' || ascii == 'S' || ascii == 19) action(B_SAVE);
    else if (ascii == 'e' || ascii == 'E') action(B_EDIT);
    else if (scan == 0x0f) { GRECT w; C.side ^= 1; wind_get(C.handle, WF_WORKXYWH, &w.g_x, &w.g_y, &w.g_w, &w.g_h); redraw(&w); }
    else if (ascii == 27 || ascii == 'q' || ascii == 'Q') close_window();
    else return 0;
    return 1;
}

static void invert(short *p)
{
    wind_update(BEG_UPDATE);
    v_hide_c(vh);
    vswr_mode(vh, MD_XOR); vsf_interior(vh, FIS_SOLID); vsf_color(vh, 1);
    vr_recfl(vh, p);
    v_show_c(vh, 1);
    wind_update(END_UPDATE);
}

/* A click on the button row: like the button bank, it acts on release. */
int cmpview_click(short mx, short my)
{
    GRECT bar, head, body;
    int pw, i, hit = -1, inside = 1, now;
    short x, mb, ks, w;
    if (!C.handle || wind_find(mx, my) != C.handle) return 0;
    areas(&bar, &head, &body, &pw);
    if (my >= head.g_y) {               /* a click in a side makes it the one Edit works on */
        int side = mx >= body.g_x + pw + cw / 2;
        if (side != C.side) { C.side = side; redraw(&head); }
        return 1;
    }
    if (my < bar.g_y || my >= bar.g_y + bar.g_h) return 1;
    for (i = 0; i < B_COUNT; i++) {
        x = button_x(&bar, i, &w);
        if (mx >= x && mx <= x + w) { hit = i; break; }
    }
    if (hit < 0) return 1;
    check_changes();
    {
        short p[4];
        p[0] = x + 1; p[1] = bar.g_y + 3; p[2] = x + w - 1; p[3] = bar.g_y + bar.g_h - 4;
        wind_update(BEG_MCTRL);
        invert(p);                                  /* pressed */
        for (;;) {
            graf_mkstate(&mx, &my, &mb, &ks);
            now = mx > x && mx < x + w && my >= bar.g_y && my < bar.g_y + bar.g_h;
            if (now != inside) { invert(p); inside = now; }
            if (!(mb & 3)) break;
            evnt_timer(20);
        }
        if (inside) invert(p);
        wind_update(END_MCTRL);
        (void)body; (void)head;
    }
    if (inside) action(hit);
    return 1;
}
