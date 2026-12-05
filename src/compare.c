/* Compare (both listers, one level) and Sync (recursive, planned before it runs). */
#include "files.h"

static long stamp(Entry *e) { return ((long)e->date << 16) | e->time; }

/* GEMDOS times have 2-second steps; allow one step either way. */
static int compare_times(Entry *a, Entry *b)
{
    long d = stamp(a) - stamp(b);
    if (d >= -1 && d <= 1) return 0;
    return d > 0 ? 1 : -1;
}

static int files_chosen(char a[MAXPATH], char b[MAXPATH]);

void compare_listers(void)
{
    Lister *s = SRC, *d = DST;
    {   /* files selected to compare: compare those instead */
        char a[MAXPATH], b[MAXPATH];
        if (files_chosen(a, b)) { compare_files(); return; }
    }
    int i, nnew = 0, nnewer = 0, ndiff = 0, only_dest = 0;
    char msg[160], num[12];
    if (s->mode != L_DIR || d->mode != L_DIR) { alertf(1, "[ OK ]", "Compare needs a folder|in both listers."); return; }
    for (i = 0; i < d->n; i++) { d->e[i].mark = d->e[i].up ? MARK_NONE : MARK_NEW; d->e[i].sel = 0; }
    for (i = 0; i < s->n; i++) {
        Entry *a = &s->e[i];
        int j;
        a->sel = 0;
        if (a->up) continue;
        j = lister_find(d, ename(s, a));
        if (j < 0) { a->mark = MARK_NEW; a->sel = 1; nnew++; continue; }
        if ((a->attr & FA_DIR) || (d->e[j].attr & FA_DIR)) { a->mark = d->e[j].mark = MARK_SAME; continue; }
        switch (compare_times(a, &d->e[j])) {
        case 1: a->mark = MARK_NEWER; d->e[j].mark = MARK_OLDER; a->sel = 1; nnewer++; break;
        case -1: a->mark = MARK_OLDER; d->e[j].mark = MARK_NEWER; break;
        default:
            if (a->size != d->e[j].size) { a->mark = d->e[j].mark = MARK_DIFF; a->sel = 1; ndiff++; }
            else a->mark = d->e[j].mark = MARK_SAME;
        }
    }
    for (i = 0; i < d->n; i++) if (d->e[i].mark == MARK_NEW) only_dest++;
    redraw_lister(s);
    redraw_lister(d);
    fmt_long(num, nnew); scpy(msg, num, sizeof msg); scat(msg, " new (+), ", sizeof msg);
    fmt_long(num, nnewer); scat(msg, num, sizeof msg); scat(msg, " newer (>), ", sizeof msg);
    fmt_long(num, ndiff); scat(msg, num, sizeof msg); scat(msg, " different (!) selected; ", sizeof msg);
    fmt_long(num, only_dest); scat(msg, num, sizeof msg); scat(msg, " only in DEST", sizeof msg);
    status_message(msg);
#ifdef FILES_TEST
    nf_print(msg);
#endif
}

/* ---- sync ---- */

enum { P_MKDIR, P_COPY, P_DELETE };
typedef struct { char op; char *from, *to; long size; } Step;
static Step *plan;
static int nplan, cap;
static int mirror;

static void add_step(int op, const char *from, const char *to, long size)
{
    if (nplan == cap) {
        int c = cap ? cap * 2 : 64;
        Step *g = realloc(plan, c * sizeof(Step));
        if (!g) return;
        plan = g; cap = c;
    }
    plan[nplan].op = op;
    plan[nplan].from = from ? sdup(from) : 0;
    plan[nplan].to = sdup(to);
    plan[nplan].size = size;
    nplan++;
}

static int stop;

static void walk(const char *sdir, const char *ddir, int dest_exists)
{
    Lister *s = calloc(1, sizeof(Lister)), *d = calloc(1, sizeof(Lister));
    int i;
    char a[MAXPATH], b[MAXPATH];
    if (!s || !d) { free(s); free(d); return; }
    if (!progress_update(sdir, 0, 0)) stop = 1;
    dir_read(s, sdir);
    if (dest_exists) dir_read(d, ddir);
    for (i = 0; i < s->n && !stop; i++) {
        Entry *e = &s->e[i];
        int j = lister_find(d, ename(s, e));
        path_join(a, sdir, ename(s, e));
        path_join(b, ddir, ename(s, e));
        if (e->attr & FA_DIR) {
            if (j >= 0 && !(d->e[j].attr & FA_DIR)) continue;   /* a file in the way: leave it */
            if (j < 0) add_step(P_MKDIR, 0, b, 0);
            path_fix(a); path_fix(b);
            walk(a, b, j >= 0);
        } else {
            if (j >= 0 && (d->e[j].attr & FA_DIR)) continue;
            if (j < 0 || compare_times(e, &d->e[j]) > 0 ||
                (mirror && (compare_times(e, &d->e[j]) != 0 || e->size != d->e[j].size)))
                add_step(P_COPY, a, b, e->size);
        }
    }
    if (mirror)
        for (i = 0; i < d->n; i++)
            if (lister_find(s, ename(d, &d->e[i])) < 0) {
                path_join(b, ddir, ename(d, &d->e[i]));
                add_step(P_DELETE, 0, b, 0);
            }
    lister_free(s); lister_free(d);
    free(s); free(d);
}

static void free_plan(void)
{
    int i;
    for (i = 0; i < nplan; i++) { free(plan[i].from); free(plan[i].to); }
    nplan = 0;
}

static void write_list(const char *path)
{
    long fh = Fcreate(path, 0);
    int i;
    static const char *verbs[] = { "create  ", "copy    ", "DELETE  " };
    if (fh < 0) return;
    for (i = 0; i < nplan; i++) {
        Fwrite(fh, 8, verbs[(int)plan[i].op]);
        Fwrite(fh, strlen(plan[i].to), plan[i].to);
        Fwrite(fh, 2, "\r\n");
    }
    Fclose(fh);
}

void sync_folders(void)
{
    static const char *modes[] = { "Update", "Mirror", "Cancel" };
    static const char *go[] = { "Sync", "Show List", "Cancel" };
    char text_[400], num[16], list[MAXPATH];
    long bytes = 0;
    int i, files = 0, dirs = 0, dels = 0, choice, failed = 0;
    if (SRC->mode != L_DIR || DST->mode != L_DIR) { alertf(1, "[ OK ]", "Sync needs a folder|in both listers."); return; }
    if (!istrcmp(SRC->path, DST->path)) { alertf(1, "[ OK ]", "SOURCE and DEST|are the same folder."); return; }
    scpy(text_, "Sync SOURCE into DEST, including subfolders:|", sizeof text_);
    scat(text_, SRC->path, sizeof text_); scat(text_, "|-> ", sizeof text_); scat(text_, DST->path, sizeof text_);
    scat(text_, "||Update copies new and newer files.|Mirror also deletes what isn't in SOURCE.", sizeof text_);
    choice = choose(text_, modes, 3, 1);
    if (choice != 1 && choice != 2) return;
    mirror = choice == 2;
    free_plan();
    stop = 0;
    progress_begin("Comparing folders...");
    walk(SRC->path, DST->path, 1);
    progress_end();
    if (stop) { free_plan(); return; }
    for (i = 0; i < nplan; i++) {
        if (plan[i].op == P_COPY) { files++; bytes += plan[i].size; }
        else if (plan[i].op == P_MKDIR) dirs++;
        else dels++;
    }
    if (!nplan) { alertf(1, "[ OK ]", "DEST is up to date."); return; }
    for (;;) {
        fmt_long(num, files); scpy(text_, num, sizeof text_); scat(text_, " files to copy (", sizeof text_);
        fmt_long(num, bytes); scat(text_, num, sizeof text_); scat(text_, " bytes)|", sizeof text_);
        fmt_long(num, dirs); scat(text_, num, sizeof text_); scat(text_, " folders to create", sizeof text_);
        if (mirror) { scat(text_, "|", sizeof text_); fmt_long(num, dels); scat(text_, num, sizeof text_); scat(text_, " items to DELETE from DEST", sizeof text_); }
#ifdef FILES_TEST
        nf_print(text_);
#endif
        choice = choose(text_, go, 3, 1);
        if (choice != 2) break;
        path_join(list, app_dir, "FILESYNC.TXT");
        write_list(list);
        viewer_open(list, 0);
        break;   /* look at the list, then run Sync again to go ahead */
    }
    if (choice != 1) { free_plan(); return; }
    progress_begin(mirror ? "Mirroring..." : "Updating...");
    for (i = 0; i < nplan && !failed; i++) {
        Step *p = &plan[i];
        char dir[MAXPATH];
        progress_update(path_base(p->to), i, nplan);
        if (p->op == P_MKDIR) {
            scpy(dir, p->to, MAXPATH);
            if (Dcreate(dir) < 0 && !path_is_dir(dir)) { alertf(1, "[ OK ]", "Can't create|%s", dir); failed = 1; }
        } else if (p->op == P_COPY) {
            Fattrib(p->to, 1, 0);
            if (copy_file(p->from, p->to, 1) < 0) failed = 1;
        } else delete_tree(p->to);
        if (!progress_update(0, i + 1, nplan)) failed = 1;
    }
    progress_end();
    free_plan();
    lister_reload(DST);
    redraw_lister(DST);
    status_message(failed ? "Sync stopped." : "Sync finished.");
#ifdef FILES_TEST
    nf_print(failed ? "SYNC STOPPED" : "SYNC DONE");
#endif
}

/* ---- comparing two files ---- */

/* The one file a lister offers: its only selected file, else the cursor's. */
static int lister_file(Lister *l, char *out, int selected_only)
{
    int i, n = 0, found = -1;
    for (i = 0; i < l->n; i++) if (l->e[i].sel) { n++; found = i; }
    if (n > 1) return 0;
    if (!n) {
        if (selected_only || l->cursor >= l->n) return 0;
        found = l->cursor;
    }
    if (l->e[found].attr & FA_DIR) return 0;
    lister_full_path(l, &l->e[found], out);
    return 1;
}

static int selected_files(Lister *l, char out[2][MAXPATH])
{
    int i, n = 0;
    for (i = 0; i < l->n; i++) {
        if (!l->e[i].sel) continue;
        if ((l->e[i].attr & FA_DIR) || n == 2) return 0;
        lister_full_path(l, &l->e[i], out[n++]);
    }
    return n;
}

/* Compare picks files over folders when you've selected files to compare. */
static int files_chosen(char a[MAXPATH], char b[MAXPATH])
{
    char two[2][MAXPATH];
    if (selected_files(SRC, two) == 2) { scpy(a, two[0], MAXPATH); scpy(b, two[1], MAXPATH); return 1; }
    if (lister_file(SRC, a, 1) && lister_file(DST, b, 1)) return 1;
    return 0;
}

static char *load_file(const char *path, long *len)
{
    long fh = Fopen(path, 0), n;
    char *buf;
    if (fh < 0) return 0;
    *len = Fseek(0, fh, 2);
    Fseek(0, fh, 0);
    buf = malloc(*len + 1);
    if (!buf) { Fclose(fh); return 0; }
    n = Fread(fh, *len, buf);
    Fclose(fh);
    if (n != *len) { free(buf); return 0; }
    buf[*len] = 0;
    return buf;
}


Line *split_lines(char *buf, long len, int *count)
{
    int n = 0, cap = 256;
    long i = 0;
    Line *l = malloc(cap * sizeof(Line));
    while (l && i < len) {
        long start = i;
        unsigned long h = 5381;
        while (i < len && buf[i] != '\n') i++;
        if (n == cap) { Line *g = realloc(l, (cap *= 2) * sizeof(Line)); if (!g) { free(l); return 0; } l = g; }
        l[n].s = buf + start;
        l[n].len = i - start;
        if (l[n].len && buf[i - 1] == '\r') l[n].len--;   /* CRLF or LF: the same line */
        { int k; for (k = 0; k < l[n].len; k++) h = h * 33 + (unsigned char)l[n].s[k]; }
        l[n].hash = h;
        n++;
        i++;
    }
    *count = n;
    return l;
}

int same_line(const Line *a, const Line *b) { return a->hash == b->hash && a->len == b->len && !memcmp(a->s, b->s, a->len); }

static long out_fh;
static void ltoa_(long v, char *out)
{
    char t[12]; int n = 0, i = 0;
    do { t[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n) out[i++] = t[--n];
    out[i] = 0;
}
static void put(const char *s) { Fwrite(out_fh, strlen(s), s); }
static void put_range(int from, int count)
{
    char num[12];
    ltoa_(from + 1, num); put(num);
    if (count > 1) { put(","); ltoa_(from + count, num); put(num); }
}
static void put_lines(const char *mark, Line *l, int from, int count)
{
    int i;
    for (i = 0; i < count; i++) { put(mark); Fwrite(out_fh, l[from + i].len, l[from + i].s); put("\r\n"); }
}

/* Lines as a diff in the usual "12,13c12" form. Resyncs on the nearest point where
   two lines in a row agree again, looking up to LOOK lines ahead in each file. */
#define LOOK 300

/* From a[i] / b[j], which differ: how many lines of each to skip (*k1, *k2)
   until they agree again (or to the ends). */
void resync(Line *a, int na, int i, Line *b, int nb, int j, int *k1p, int *k2p)
{
    int d, k1 = -1, k2 = -1;
    for (d = 1; d <= 2 * LOOK && k1 < 0; d++) {
        int x;
        for (x = 0; x <= d; x++) {
            int y = d - x;
            if (x > LOOK || y > LOOK) continue;
            if (i + x > na || j + y > nb) continue;
            if (i + x == na && j + y == nb) { k1 = x; k2 = y; break; }
            if (i + x < na && j + y < nb && same_line(&a[i + x], &b[j + y]) &&
                (i + x + 1 >= na || j + y + 1 >= nb || same_line(&a[i + x + 1], &b[j + y + 1]))) { k1 = x; k2 = y; break; }
        }
    }
    if (k1 < 0) { k1 = na - i; k2 = nb - j; }   /* nothing lines up again */
    *k1p = k1; *k2p = k2;
}

static int diff_lines(Line *a, int na, Line *b, int nb)
{
    int i = 0, j = 0, hunks = 0;
    while (i < na || j < nb) {
        int k1, k2;
        if (i < na && j < nb && same_line(&a[i], &b[j])) { i++; j++; continue; }
        resync(a, na, i, b, nb, j, &k1, &k2);
        hunks++;
        if (k1 && k2) { put_range(i, k1); put("c"); put_range(j, k2); }
        else if (k1) { put_range(i, k1); put("d"); put_range(j - 1 < 0 ? 0 : j - 1, 1); }
        else { put_range(i - 1 < 0 ? 0 : i - 1, 1); put("a"); put_range(j, k2); }
        put("\r\n");
        put_lines("< ", a, i, k1);
        if (k1 && k2) put("---\r\n");
        put_lines("> ", b, j, k2);
        i += k1; j += k2;
        if (!progress_update(0, i, na ? na : 1)) break;
    }
    return hunks;
}

int binary_buf(const char *buf, long len)
{
    long i, odd = 0, n = len < 4096 ? len : 4096;
    for (i = 0; i < n; i++) {
        unsigned char c = buf[i];
        if (c == 0) return 1;
        if (c < 32 && c != 9 && c != 10 && c != 13 && c != 12 && c != 26 && c != 27) odd++;
    }
    return odd * 10 > n;
}

/* One 16-byte row as three lines: the first file, the second, and ^^ under the differences. */
static void hex_side(long off, const char *x, long nx, const char *y, long ny, int first)
{
    static const char hex[] = "0123456789ABCDEF";
    char line[90];
    int i, p = 0;
    for (i = 0; i < 9; i++) line[p++] = ' ';
    if (first) { p = 0; for (i = 7; i >= 0; i--) line[p++] = hex[(off >> (i * 4)) & 15]; line[p++] = ' '; }
    line[p++] = first ? '<' : '>'; line[p++] = ' ';
    for (i = 0; i < 16; i++) {
        if (off + i < nx) { line[p++] = hex[(x[off + i] >> 4) & 15]; line[p++] = hex[x[off + i] & 15]; }
        else { line[p++] = ' '; line[p++] = ' '; }
        line[p++] = ' ';
    }
    line[p++] = ' ';
    for (i = 0; i < 16 && off + i < nx; i++) { unsigned char c = x[off + i]; line[p++] = c >= 32 && c < 127 ? c : '.'; }
    line[p] = 0;
    put(line); put("\r\n");
    if (!first) {
        p = 0;
        for (i = 0; i < 11; i++) line[p++] = ' ';
        for (i = 0; i < 16; i++) {
            int d = (off + i < nx) != (off + i < ny) || (off + i < nx && x[off + i] != y[off + i]);
            line[p++] = d ? '^' : ' '; line[p++] = d ? '^' : ' '; line[p++] = ' ';
        }
        while (p && line[p - 1] == ' ') p--;
        line[p] = 0;
        put(line); put("\r\n");
    }
}

static void hex_row(long off, const char *a, long na, const char *b, long nb)
{
    hex_side(off, a, na, b, nb, 1);
    hex_side(off, b, nb, a, na, 0);
}

void compare_files(void)
{
    char a[MAXPATH], b[MAXPATH], num[16], summary[200];
    char *x, *y;
    long nx, ny, i, first = -1, diffs = 0;
    if (!files_chosen(a, b)) {
        /* the SOURCE file against DEST's file of the same name, or DEST's cursor file */
        int j;
        if (!lister_file(SRC, a, 0)) { alertf(1, "[ OK ]", "Select two files in SOURCE,|or one in each lister."); return; }
        j = DST->mode == L_DIR ? lister_find(DST, path_base(a)) : -1;
        if (j >= 0 && !(DST->e[j].attr & FA_DIR)) lister_full_path(DST, &DST->e[j], b);
        else if (!lister_file(DST, b, 0)) { alertf(1, "[ OK ]", "Select two files in SOURCE,|or one in each lister."); return; }
    }
    if (!istrcmp(a, b)) { alertf(1, "[ OK ]", "That's the same file twice."); return; }
    graf_mouse(BUSYBEE, 0);
    x = load_file(a, &nx);
    y = x ? load_file(b, &ny) : 0;
    graf_mouse(ARROW, 0);
    if (!x || !y) { free(x); alertf(1, "[ OK ]", "Can't read|%s|(or not enough memory)", x ? b : a); return; }
    for (i = 0; i < nx && i < ny; i++) if (x[i] != y[i]) { if (first < 0) first = i; diffs++; }
    if (first < 0 && nx != ny) first = nx < ny ? nx : ny;
    if (first < 0) {
        fmt_long(num, nx);
        scpy(summary, "IDENTICAL ", sizeof summary); scat(summary, num, sizeof summary);
#ifdef FILES_TEST
        nf_print(summary);
#endif
        alertf(1, "[ OK ]", "The files are identical.|%s|%s|(%s bytes)", path_base(a), path_base(b), num);
        free(x); free(y);
        return;
    }
    cmpview_open(a, b, x, nx, y, ny);   /* the window keeps both buffers */
}

/* The differences as a text report (FILESCMP.TXT next to FILES.PRG), opened in
   the viewer: the compare window's Report button. */
void compare_report(const char *a, const char *b, char *x, long nx, char *y, long ny)
{
    char report[MAXPATH], num[16], num2[16], summary[200];
    long i, first = -1, diffs = 0;
    for (i = 0; i < nx && i < ny; i++) if (x[i] != y[i]) { if (first < 0) first = i; diffs++; }
    if (first < 0) first = nx < ny ? nx : ny;
    path_join(report, app_dir, "FILESCMP.TXT");
    out_fh = Fcreate(report, 0);
    if (out_fh < 0) { alertf(1, "[ OK ]", "Can't create|%s", report); return; }
    put("Comparing\r\n< "); put(a); put("\r\n> "); put(b); put("\r\n\r\n");
    if (!binary_buf(x, nx) && !binary_buf(y, ny)) {
        int la, lb, hunks;
        Line *pa = split_lines(x, nx, &la), *pb = pa ? split_lines(y, ny, &lb) : 0;
        if (!pa || !pb) { free(pa); put("Not enough memory to compare lines.\r\n"); hunks = -1; }
        else {
            progress_begin("Comparing lines...");
            hunks = diff_lines(pa, la, pb, lb);
            progress_end();
            free(pa); free(pb);
        }
        fmt_long(num, hunks);
        scpy(summary, "TEXT ", sizeof summary); scat(summary, num, sizeof summary); scat(summary, " differences", sizeof summary);
        if (hunks == 0) put("Only line endings differ (CR LF / LF).\r\n");
    } else {
        int rows = 0;
        long row;
        fmt_long(num, nx); fmt_long(num2, ny);
        put("Sizes: "); put(num); put(" / "); put(num2); put(" bytes\r\n");
        fmt_long(num, diffs); put(num); put(" bytes differ");
        fmt_long(num, first); put(", the first at offset "); put(num);
        { static const char hx[] = "0123456789ABCDEF"; char h[12]; int k, q = 0; h[q++] = ' '; h[q++] = '(';
          h[q++] = '$'; for (k = 7; k >= 0; k--) h[q++] = hx[(first >> (k * 4)) & 15]; h[q++] = ')'; h[q] = 0; put(h); }
        put("\r\n\r\n");
        put("Offset   < first file, > second file, ^^ where they differ\r\n");
        for (row = first & ~15L; row < (nx > ny ? nx : ny) && rows < 400; row += 16) {
            long k, show = 0;
            for (k = row; k < row + 16; k++) if ((k < nx) != (k < ny) || (k < nx && x[k] != y[k])) show = 1;
            if (!show) continue;
            hex_row(row, x, nx, y, ny);
            rows++;
        }
        if (rows == 400) put("... (more differences not shown)\r\n");
        fmt_long(num, diffs);
        scpy(summary, "BINARY ", sizeof summary); scat(summary, num, sizeof summary);
        fmt_long(num, first); scat(summary, " first ", sizeof summary); scat(summary, num, sizeof summary);
    }
    Fclose(out_fh);
#ifdef FILES_TEST
    nf_print(summary);
#endif
    viewer_open(report, 0);
}
