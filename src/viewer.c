/* Read and Hex: a text or hex viewer in its own window, like Opus's Read. */
#include "files.h"

#define MAXVIEW 4

typedef struct {
    short handle;
    char path[MAXPATH], title[MAXPATH], info[80];
    char *data;
    long size, total;          /* loaded bytes, file size */
    long *lines;               /* text: start of each line */
    long nlines;
    long top;                  /* first visible line */
    int left;                  /* first visible column */
    int hex;
} View;

static View views[MAXVIEW];

static View *find_view(short handle)
{
    int i;
    for (i = 0; i < MAXVIEW; i++) if (views[i].handle > 0 && views[i].handle == handle) return &views[i];
    return 0;
}

static void index_lines(View *v)
{
    long i, cap = 256;
    free(v->lines);
    v->nlines = 0;
    if (v->hex) { v->lines = 0; v->nlines = (v->size + 15) / 16; return; }
    v->lines = malloc(cap * sizeof(long));
    if (!v->lines) return;
    v->lines[v->nlines++] = 0;
    for (i = 0; i < v->size; i++)
        if (v->data[i] == '\n' && i + 1 < v->size) {
            if (v->nlines == cap) {
                long *g = realloc(v->lines, cap * 2 * sizeof(long));
                if (!g) break;
                v->lines = g; cap *= 2;
            }
            v->lines[v->nlines++] = i + 1;
        }
}

static void work_area(View *v, GRECT *r) { wind_get(v->handle, WF_WORKXYWH, &r->g_x, &r->g_y, &r->g_w, &r->g_h); }
static int rows(View *v) { GRECT r; work_area(v, &r); return r.g_h / ch > 0 ? r.g_h / ch : 1; }
static int columns(View *v) { GRECT r; work_area(v, &r); return r.g_w / cw > 0 ? r.g_w / cw : 1; }

static void set_sliders(View *v)
{
    int n = rows(v);
    long range = v->nlines - n;
    char a[16], b[16];
    if (v->top > range) v->top = range;
    if (v->top < 0) v->top = 0;
    wind_set(v->handle, WF_VSLSIZE, v->nlines > n ? (short)(1000L * n / v->nlines) : 1000, 0, 0, 0);
    wind_set(v->handle, WF_VSLIDE, range > 0 ? (short)(1000L * v->top / range) : 0, 0, 0, 0);
    wind_set(v->handle, WF_HSLSIZE, 1000L * columns(v) / 256 > 1000 ? 1000 : (short)(1000L * columns(v) / 256), 0, 0, 0);
    wind_set(v->handle, WF_HSLIDE, (short)(1000L * v->left / 256), 0, 0, 0);
    fmt_long(a, v->top + 1); fmt_long(b, v->nlines);
    scpy(v->info, v->hex ? " Row " : " Line ", sizeof v->info);
    scat(v->info, a, sizeof v->info); scat(v->info, " of ", sizeof v->info); scat(v->info, b, sizeof v->info);
    if (v->size < v->total) scat(v->info, "  (first part only)", sizeof v->info);
    scat(v->info, v->hex ? "   H: text" : "   H: hex", sizeof v->info);
    wind_set_str(v->handle, WF_INFO, v->info);
}

static void line_text(View *v, long n, char *out, int max)
{
    int col = 0, len = 0;
    static const char digits[] = "0123456789ABCDEF";
    if (v->hex) {
        long off = n * 16, i;
        char *p = out;
        for (i = 7; i >= 0; i--) *p++ = digits[(off >> (i * 4)) & 15];
        *p++ = ' '; *p++ = ' ';
        for (i = 0; i < 16; i++) {
            if (off + i < v->size) { unsigned char c = v->data[off + i]; *p++ = digits[c >> 4]; *p++ = digits[c & 15]; }
            else { *p++ = ' '; *p++ = ' '; }
            *p++ = (i == 7 && off + 8 < v->size) ? '-' : ' ';
        }
        *p++ = ' ';
        for (i = 0; i < 16 && off + i < v->size; i++) {
            unsigned char c = v->data[off + i];
            *p++ = c < 32 ? '.' : c;
        }
        *p = 0;
        len = p - out;
    } else {
        long i = v->lines[n], end = n + 1 < v->nlines ? v->lines[n + 1] : v->size;
        for (; i < end && len < max - 1; i++) {
            unsigned char c = v->data[i];
            if (c == '\n' || c == '\r') continue;
            if (c == '\t') { do { if (col >= v->left && len < max - 1) out[len++] = ' '; col++; } while (col % 8); continue; }
            if (col++ >= v->left) out[len++] = c < 32 ? '.' : c;
        }
        out[len] = 0;
    }
    if (v->hex) {
        int skip = v->left < len ? v->left : len;
        memmove(out, out + skip, len - skip + 1);
    }
}

static void draw_view(View *v, GRECT *clip)
{
    GRECT r;
    short p[4];
    long n;
    int i, count = rows(v), cols = columns(v);
    char line[300];
    work_area(v, &r);
    p[0] = clip->g_x; p[1] = clip->g_y; p[2] = clip->g_x + clip->g_w - 1; p[3] = clip->g_y + clip->g_h - 1;
    vs_clip(vh, 1, p);
    vswr_mode(vh, MD_REPLACE);
    vsf_interior(vh, FIS_SOLID);
    vsf_color(vh, 0);
    vr_recfl(vh, p);
    vswr_mode(vh, MD_TRANS);
    vst_color(vh, 1);
    for (i = 0, n = v->top; i <= count && n < v->nlines; i++, n++) {
        short y = r.g_y + i * ch;
        if (y > clip->g_y + clip->g_h || y + ch < clip->g_y) continue;
        line_text(v, n, line, cols + 1 < (int)sizeof line ? cols + 1 : (int)sizeof line);
        if ((int)strlen(line) > cols) line[cols] = 0;
        v_gtext(vh, r.g_x + 1, y, line);
    }
    vs_clip(vh, 0, p);
}

static void redraw_view(View *v, GRECT *area)
{
    GRECT r, a = *area;
    wind_update(BEG_UPDATE);
    v_hide_c(vh);
    wind_get(v->handle, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    while (r.g_w && r.g_h) {
        GRECT c = r;
        short x2 = (a.g_x + a.g_w < c.g_x + c.g_w) ? a.g_x + a.g_w : c.g_x + c.g_w;
        short y2 = (a.g_y + a.g_h < c.g_y + c.g_h) ? a.g_y + a.g_h : c.g_y + c.g_h;
        if (a.g_x > c.g_x) c.g_x = a.g_x;
        if (a.g_y > c.g_y) c.g_y = a.g_y;
        c.g_w = x2 - c.g_x; c.g_h = y2 - c.g_y;
        if (c.g_w > 0 && c.g_h > 0) draw_view(v, &c);
        wind_get(v->handle, WF_NEXTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    }
    v_show_c(vh, 1);
    wind_update(END_UPDATE);
}

static void refresh(View *v)
{
    GRECT r;
    set_sliders(v);
    work_area(v, &r);
    redraw_view(v, &r);
}

static void close_view(View *v)
{
    wind_close(v->handle);
    wind_delete(v->handle);
    free(v->data); free(v->lines);
    memset(v, 0, sizeof *v);
}

void viewer_open(const char *path, int hex)
{
    View *v = 0;
    int i;
    long fh, avail;
    short x, y, w, h;
    for (i = 0; i < MAXVIEW; i++) if (!views[i].handle) { v = &views[i]; break; }
    if (!v) { alertf(1, "[ OK ]", "Close a viewer window first|(up to %d at once).", MAXVIEW); return; }
    fh = Fopen(path, 0);
    if (fh < 0) { alertf(1, "[ OK ]", "Can't open|%s|%s", path, err_text(fh)); return; }
    v->total = Fseek(0, fh, 2);
    Fseek(0, fh, 0);
    avail = (long)Malloc(-1L) / 2 - 32768L;   /* leave room for everything else */
    v->size = v->total < avail ? v->total : (avail > 0 ? avail : 0);
    v->data = malloc(v->size + 1);
    if (!v->data) { Fclose(fh); alertf(1, "[ OK ]", "Not enough memory to read|%s", path); memset(v, 0, sizeof *v); return; }
    v->size = Fread(fh, v->size, v->data);
    Fclose(fh);
    if (v->size < 0) v->size = 0;
    v->hex = hex;
    scpy(v->path, path, MAXPATH);
    index_lines(v);
#ifdef FILES_TEST
    {
        char t[MAXPATH + 40], num[12];
        scpy(t, hex ? "VIEW HEX " : "VIEW ", sizeof t); scat(t, path, sizeof t);
        fmt_long(num, v->nlines); scat(t, " lines=", sizeof t); scat(t, num, sizeof t);
        nf_print(t);
    }
#endif
    v->handle = wind_create(NAME | CLOSER | FULLER | MOVER | SIZER | INFO | UPARROW | DNARROW | VSLIDE |
                            LFARROW | RTARROW | HSLIDE, desk_x, desk_y, desk_w, desk_h);
    if (v->handle < 0) { free(v->data); free(v->lines); memset(v, 0, sizeof *v); alertf(1, "[ OK ]", "No more windows."); return; }
    scpy(v->title, " ", sizeof v->title);
    scat(v->title, path, sizeof v->title);
    scat(v->title, " ", sizeof v->title);
    wind_set_str(v->handle, WF_NAME, v->title);
    x = desk_x + 16 + i * 16; y = desk_y + 16 + i * 16;
    w = 84 * cw;                     /* a full hex row */
    if (w > desk_w - (x - desk_x)) w = desk_w - (x - desk_x);
    h = desk_h * 3 / 4;
    set_sliders(v);
    wind_open(v->handle, x, y, w, h);
    set_sliders(v);
}

void viewer_close_all(void)
{
    int i;
    for (i = 0; i < MAXVIEW; i++) if (views[i].handle) close_view(&views[i]);
}

static void scroll(View *v, long dtop, int dleft)
{
    v->top += dtop;
    v->left += dleft;
    if (v->left < 0) v->left = 0;
    if (v->left > 255) v->left = 255;
    refresh(v);
}

int viewer_event(short *msg)
{
    View *v = find_view(msg[3]);
    GRECT r;
    int n;
    if (!v) return 0;
    n = rows(v);
    switch (msg[0]) {
    case WM_REDRAW: r.g_x = msg[4]; r.g_y = msg[5]; r.g_w = msg[6]; r.g_h = msg[7]; redraw_view(v, &r); break;
    case WM_TOPPED: wind_set(v->handle, WF_TOP, 0, 0, 0, 0); break;
    case WM_CLOSED: close_view(v); break;
    case WM_MOVED: case WM_SIZED:
        wind_set(v->handle, WF_CURRXYWH, msg[4], msg[5], msg[6] < 160 ? 160 : msg[6], msg[7] < 80 ? 80 : msg[7]);
        refresh(v);
        break;
    case WM_FULLED: {
        short x, y, w, h, fx, fy, fw, fh;
        wind_get(v->handle, WF_CURRXYWH, &x, &y, &w, &h);
        wind_get(v->handle, WF_FULLXYWH, &fx, &fy, &fw, &fh);
        if (x == fx && y == fy && w == fw && h == fh) wind_get(v->handle, WF_PREVXYWH, &fx, &fy, &fw, &fh);
        wind_set(v->handle, WF_CURRXYWH, fx, fy, fw, fh);
        refresh(v);
        break;
    }
    case WM_ARROWED:
        switch (msg[4]) {
        case WA_UPPAGE: scroll(v, -n, 0); break;
        case WA_DNPAGE: scroll(v, n, 0); break;
        case WA_UPLINE: scroll(v, -1, 0); break;
        case WA_DNLINE: scroll(v, 1, 0); break;
        case WA_LFPAGE: scroll(v, 0, -columns(v)); break;
        case WA_RTPAGE: scroll(v, 0, columns(v)); break;
        case WA_LFLINE: scroll(v, 0, -1); break;
        case WA_RTLINE: scroll(v, 0, 1); break;
        }
        break;
    case WM_VSLID: v->top = (long)msg[4] * (v->nlines - n > 0 ? v->nlines - n : 0) / 1000; refresh(v); break;
    case WM_HSLID: v->left = (long)msg[4] * 256 / 1000; refresh(v); break;
    default: return 0;
    }
    return 1;
}

/* Keys go to the top window if it's a viewer. */
int viewer_key(short key, short kstate)
{
    short top, d;
    View *v;
    int n, scan = (key >> 8) & 0xff, ascii = key & 0xff, shift = kstate & 3;
    wind_get(0, WF_TOP, &top, &d, &d, &d);
    v = find_view(top);
    if (!v) return 0;
    n = rows(v);
    if (scan == 0x48) scroll(v, shift ? -n : -1, 0);          /* up */
    else if (scan == 0x50 || ascii == ' ') scroll(v, (shift || ascii == ' ') ? n : 1, 0); /* down */
    else if (scan == 0x4b) scroll(v, 0, shift ? -columns(v) : -8);
    else if (scan == 0x4d) scroll(v, 0, shift ? columns(v) : 8);
    else if (scan == 0x47) { v->top = shift ? v->nlines : 0; v->left = 0; refresh(v); }  /* Clr/Home */
    else if (ascii == 'h' || ascii == 'H') {
        long first = v->hex ? v->top * 16 : (v->lines ? v->lines[v->top] : 0);
        long i;
        v->hex = !v->hex;
        index_lines(v);
        v->left = 0;
        if (v->hex) v->top = first / 16;   /* keep roughly the same place */
        else for (i = 0, v->top = 0; i < v->nlines && v->lines[i] <= first; i++) v->top = i;
        refresh(v);
    } else if (ascii == 27 || ascii == 'q' || ascii == 'Q' || scan == 0x61) close_view(v);
    else return 0;
    return 1;
}
