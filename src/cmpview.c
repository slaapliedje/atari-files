/* The compare window: two files side by side, as in Total Commander's
   "Compare by content". Text files line by line (lines lined up, changed
   lines shaded, the changed part of a line marked); other files as hex, with
   each differing byte marked. Marked text is red in colour modes and
   inverted in monochrome. */
#include "files.h"

typedef struct { int a, b; char kind; } Row;   /* line numbers or -1; ' ' same, 'c' changed, 'd' left only, 'a' right only */

enum { B_FIRST, B_PREV, B_NEXT, B_LAST, B_HEX, B_REPORT, B_COUNT };
static const char *labels[B_COUNT] = { "First", "Prev", "Next", "Last", "Hex", "Report" };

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
} C;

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

static void draw_bar(const GRECT *bar)
{
    int i;
    short x = bar->g_x + cw / 2, p[4];
    fill(bar->g_x, bar->g_y, bar->g_w, bar->g_h, 0, FIS_SOLID, 0);
    for (i = 0; i < B_COUNT; i++) {
        const char *t = i == B_HEX && C.hex && C.line[0] ? "Text" : labels[i];
        short w = (strlen(labels[i]) + 2) * cw;
        short pl[10];
        pl[0] = x; pl[1] = bar->g_y + 2; pl[2] = x + w; pl[3] = pl[1]; pl[4] = pl[2]; pl[5] = bar->g_y + bar->g_h - 3;
        pl[6] = x; pl[7] = pl[5]; pl[8] = x; pl[9] = pl[1];
        vsl_color(vh, 1);
        v_pline(vh, 5, pl);
        text_at(x + (w - strlen(t) * cw) / 2, bar->g_y + 3, t, 1);
        x += w + cw;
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
        fill(x, head->g_y, pw, head->g_h - 1, 1, FIS_SOLID, 0);
        if (n > cols && cols > 3) { scpy(t, "..", sizeof t); scat(t, C.path[side] + n - (cols - 2), sizeof t); }
        else scpy(t, C.path[side], sizeof t);
        if ((int)strlen(t) > cols && cols > 0) t[cols] = 0;
        text_at(x + cw / 2, head->g_y + 1, t, 0);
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
    scat(C.info, "    N/P next/previous", sizeof C.info);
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

static void action(int b)
{
    switch (b) {
    case B_FIRST: C.cur = -1; jump(1); break;
    case B_PREV: if (!jump(-1)) Bconout(2, 7); break;
    case B_NEXT: if (!jump(1)) Bconout(2, 7); break;
    case B_LAST: C.cur = total_rows(); jump(-1); break;
    case B_HEX:
        if (!C.line[0]) break;
        if (C.hex) {                     /* back to the row holding this offset's line */
            C.hex = 0; C.top = 0;
        } else { C.hex = 1; hex_layout(); C.top = 0; }
        C.cur = -1; C.left = 0;
        refresh();
        break;
    case B_REPORT:
        compare_report(C.path[0], C.path[1], C.data[0], C.size[0], C.data[1], C.size[1]);
        break;
    }
}

static void scroll(long dtop, int dleft) { C.top += dtop; C.left += dleft; refresh(); }

/* ---- the window ---- */

void cmpview_close(void)
{
    int i;
    if (C.handle > 0) { wind_close(C.handle); wind_delete(C.handle); }
    for (i = 0; i < 2; i++) { free(C.data[i]); free(C.line[i]); }
    free(C.rows);
    memset(&C, 0, sizeof C);
}

static int build_rows(void)
{
    Line *a = C.line[0], *b = C.line[1];
    int na = C.nline[0], nb = C.nline[1], i = 0, j = 0, t, k1, k2, m, stop = 0;
    C.rows = malloc(((long)na + nb + 1) * sizeof(Row));
    if (!C.rows) return 0;
    progress_begin("Comparing lines...");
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
        if (!progress_update(0, i, na ? na : 1)) stop = 1;
    }
    progress_end();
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
    for (k = 0; k < nx || k < ny; k++)
        if (k >= nx || k >= ny || x[k] != y[k]) C.diffbytes++;
    if (!binary_buf(x, nx) && !binary_buf(y, ny)) {
        C.line[0] = split_lines(x, nx, &C.nline[0]);
        C.line[1] = C.line[0] ? split_lines(y, ny, &C.nline[1]) : 0;
        if (!C.line[1] || !build_rows()) {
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
    case WM_TOPPED: wind_set(C.handle, WF_TOP, 0, 0, 0, 0); break;
    case WM_CLOSED: cmpview_close(); break;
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
    else if (ascii == 27 || ascii == 'q' || ascii == 'Q' || scan == 0x61) cmpview_close();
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
    if (my < bar.g_y || my >= bar.g_y + bar.g_h) return 1;
    for (i = 0, x = bar.g_x + cw / 2; i < B_COUNT; i++) {
        w = (strlen(labels[i]) + 2) * cw;
        if (mx >= x && mx <= x + w) { hit = i; break; }
        x += w + cw;
    }
    if (hit < 0) return 1;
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
