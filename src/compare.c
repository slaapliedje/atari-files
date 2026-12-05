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

void compare_listers(void)
{
    Lister *s = SRC, *d = DST;
    int i, nnew = 0, nnewer = 0, ndiff = 0, only_dest = 0;
    char msg[160], num[12];
    if (s->mode != L_DIR || d->mode != L_DIR) { alertf(1, "[ OK ]", "Compare needs a folder|in both listers."); return; }
    for (i = 0; i < d->n; i++) { d->e[i].mark = MARK_NEW; d->e[i].sel = 0; }
    for (i = 0; i < s->n; i++) {
        Entry *a = &s->e[i];
        int j = lister_find(d, ename(s, a));
        a->sel = 0;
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
