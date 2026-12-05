/* Copy, move, delete, rename, make folder, info. */
#include "files.h"

static char *buffer;
static long buffer_size;
static int cancelled;
static int conflict_all;   /* 0 ask, 1 replace all, 2 skip all */

static int get_buffer(void)
{
    long avail;
    if (buffer) return 1;
    avail = (long)Malloc(-1L);
    buffer_size = avail / 4;
    if (buffer_size > 131072L) buffer_size = 131072L;
    if (buffer_size < 4096) buffer_size = 4096;
    buffer = malloc(buffer_size);
    return buffer != 0;
}

/* Returns 1 copied, 0 failed (alert shown), -1 cancelled. */
int copy_file(const char *from, const char *to, int keep_date)
{
    long in, out, n, w, done = 0, total;
    _DOSTIME dt;
    if (!get_buffer()) { alertf(1, "[ OK ]", "Not enough memory to copy."); return 0; }
    in = Fopen(from, 0);
    if (in < 0) { alertf(1, "[ Skip ]", "Can't open|%s|%s", from, err_text(in)); return 0; }
    total = Fseek(0, in, 2);
    Fseek(0, in, 0);
    out = Fcreate(to, 0);
    if (out < 0) { Fclose(in); alertf(1, "[ Skip ]", "Can't create|%s|%s", to, err_text(out)); return 0; }
    for (;;) {
        n = Fread(in, buffer_size, buffer);
        if (n <= 0) break;
        w = Fwrite(out, n, buffer);
        if (w != n) {
            Fclose(in); Fclose(out); Fdelete(to);
            alertf(1, "[ OK ]", "Writing|%s|failed: %s", to, err_text(w < 0 ? w : -10));
            return 0;
        }
        done += n;
        if (!progress_update(0, done, total)) {
            Fclose(in); Fclose(out); Fdelete(to);
            cancelled = 1;
            return -1;
        }
    }
    if (n < 0) {
        Fclose(in); Fclose(out); Fdelete(to);
        alertf(1, "[ OK ]", "Reading|%s|failed: %s", from, err_text(n));
        return 0;
    }
    if (keep_date) {
        Fdatime(&dt, in, 0);
        Fdatime(&dt, out, 1);
    }
    Fclose(in);
    Fclose(out);
    return 1;
}

int delete_tree(const char *path)
{
    if (path_is_dir(path)) {
        Lister *l = calloc(1, sizeof(Lister));
        int i, ok = 1;
        char child[MAXPATH], dir[MAXPATH];
        long r;
        if (!l) return 0;
        dir_read(l, path);
        for (i = 0; i < l->n && ok; i++) {
            path_join(child, path, ename(l, &l->e[i]));
            ok = delete_tree(child);
            if (!progress_update(0, i + 1, l->n)) { cancelled = 1; ok = 0; }
        }
        lister_free(l);
        free(l);
        if (!ok) return 0;
        scpy(dir, path, MAXPATH);
        if (dir[strlen(dir) - 1] == '\\') dir[strlen(dir) - 1] = 0;
        r = Ddelete(dir);
        if (r < 0) { alertf(1, "[ OK ]", "Can't remove|%s|%s", dir, err_text(r)); return 0; }
        return 1;
    } else {
        long r = Fdelete(path);
        if (r == -36) { Fattrib(path, 1, 0); r = Fdelete(path); }   /* read-only */
        if (r < 0) { alertf(1, "[ OK ]", "Can't delete|%s|%s", path, err_text(r)); return 0; }
        return 1;
    }
}

/* Folders recursively. Returns 1 ok, 0 failed, -1 cancelled. */
int copy_tree(const char *from, const char *to, int move)
{
    if (path_is_dir(from)) {
        Lister *l = calloc(1, sizeof(Lister));
        int i, r = 1;
        char a[MAXPATH], b[MAXPATH], target[MAXPATH];
        if (!l) return 0;
        scpy(target, to, MAXPATH);
        if (target[strlen(target) - 1] == '\\') target[strlen(target) - 1] = 0;
        if (!path_is_dir(target)) {
            long e = Dcreate(target);
            if (e < 0) { alertf(1, "[ OK ]", "Can't create folder|%s|%s", target, err_text(e)); free(l); return 0; }
        }
        dir_read(l, from);
        for (i = 0; i < l->n && r > 0; i++) {
            path_join(a, from, ename(l, &l->e[i]));
            path_join(b, target, ename(l, &l->e[i]));
            r = copy_tree(a, b, move);
        }
        lister_free(l);
        free(l);
        if (r > 0 && move) r = delete_tree(from) ? 1 : 0;
        return r;
    } else {
        int r = copy_file(from, to, cfg.copy_dates);
        if (r > 0 && move) r = delete_tree(to == from ? to : from) ? 1 : 0;
        return r;
    }
}

static int same_drive(const char *a, const char *b)
{
    return (a[0] | 0x20) == (b[0] | 0x20) && a[1] == ':' && b[1] == ':';
}

/* A name that isn't taken in `dir`: NAME.EXT -> NAME_1.EXT (8.3 safe on TOS). */
static void free_name(const char *dir, const char *name, char *out)
{
    char base[MAXPATH], ext[MAXPATH], try_[MAXPATH], full[MAXPATH];
    const char *dot = strrchr(name, '.');
    int i, keep;
    scpy(base, name, MAXPATH);
    ext[0] = 0;
    if (dot && dot != name) { base[dot - name] = 0; scpy(ext, dot, MAXPATH); }
    for (i = 1; i < 100; i++) {
        char num[4];
        num[0] = '_';
        if (i < 10) { num[1] = '0' + i; num[2] = 0; }
        else { num[1] = '0' + i / 10; num[2] = '0' + i % 10; num[3] = 0; }
        keep = strlen(base);
        if (!has_mint && !has_magic && keep + (int)strlen(num) > 8) keep = 8 - strlen(num);
        scpy(try_, base, keep + 1);
        scat(try_, num, MAXPATH);
        scat(try_, ext, MAXPATH);
        path_join(full, dir, try_);
        if (!path_exists(full)) { scpy(out, try_, MAXPATH); return; }
    }
    scpy(out, name, MAXPATH);
}

/* SOURCE selection -> DEST folder. `as` renames: a name for one item, or "?"
   to ask for each item's new name in turn. */
void op_copy(int move, const char *as)
{
    if (DST->mode != L_DIR) { alertf(1, "[ OK ]", "DEST isn't a folder.|Open a folder in the other lister."); return; }
    op_copy_to(move, as, DST->path);
}

void op_copy_to(int move, const char *as, const char *dest)
{
    char **paths;
    int n = selected_paths(&paths);
    if (n) copy_paths(paths, n, move, as, dest);
    free_paths(paths, n);
}

/* Copies or moves `paths` into `dest` (the caller frees them). */
void copy_paths(char **paths, int n, int move, const char *as, const char *dest)
{
    char target[MAXPATH], name[MAXPATH], dir_[MAXPATH];
    int i, done = 0, ask = as && !strcmp(as, "?");
    const char *verb = move ? "Move" : "Copy";
    scpy(dir_, dest, MAXPATH);
    path_fix(dir_);
    if (as && !ask && n != 1) { alertf(1, "[ OK ]", "%s As with a name|works on one item.", verb); return; }
    if (cfg.confirm_copy && !ask && alertf(1, "[ OK |Cancel]", "%s %d item(s) to|%s?", verb, n, dir_) != 1) return;
    cancelled = 0; conflict_all = 0;
    if (!ask) progress_begin(move ? "Moving..." : "Copying...");
    for (i = 0; i < n && !cancelled; i++) {
        int r, is_dir = path_is_dir(paths[i]);
        scpy(name, as && !ask ? as : path_base(paths[i]), MAXPATH);
        if (name[0] && name[strlen(name) - 1] == '\\') name[strlen(name) - 1] = 0;
        if (ask) {                       /* rename on the way: one prompt per item */
            char label[MAXPATH + 8];
            scpy(label, "to ", sizeof label); scat(label, dir_, sizeof label);
            if (!prompt(move ? "Move as" : "Copy as", label, name, 60)) break;
            if (!*name) continue;
        }
        path_join(target, dir_, name);
        if (!istrcmp(target, paths[i])) {
            if (!ask) { alertf(1, "[ Skip ]", "%s is already there.", path_base(paths[i])); continue; }
        }
        if (is_dir && !istrcmp_prefix(target, paths[i]) && target[strlen(paths[i])] == '\\') {
            alertf(1, "[ Skip ]", "Can't %s a folder into itself.", move ? "move" : "copy");
            continue;
        }
        while (path_exists(target) && !is_dir) {
            int c = conflict_all;
            if (!c) {
                static const char *buttons[] = { "Replace", "Replace All", "Rename", "Skip", "Skip All", "Cancel" };
                char text_[MAXPATH + 40];
                scpy(text_, name, sizeof text_);
                scat(text_, " already exists in|", sizeof text_);
                scat(text_, dir_, sizeof text_);
                switch (choose(text_, buttons, 6, 4)) {
                case 1: c = 1; break;
                case 2: c = conflict_all = 1; break;
                case 3: c = 3; break;
                case 4: c = 2; break;
                case 5: c = conflict_all = 2; break;
                default: cancelled = 1; c = 2; break;
                }
            }
            if (c == 3) {                /* copy it under another name */
                free_name(dir_, name, name);
                if (!prompt("New name", "for the copy", name, 60) || !*name) { c = 2; }
                else { path_join(target, dir_, name); continue; }
            }
            if (c == 2) break;
            Fattrib(target, 1, 0);
            Fdelete(target);
        }
        if (cancelled || (path_exists(target) && !is_dir)) continue;
        if (!istrcmp(target, paths[i])) continue;
        if (!ask) progress_update(path_base(paths[i]), i, n);
        if (move && same_drive(paths[i], target)) {
            char from[MAXPATH], to[MAXPATH];
            long e;
            scpy(from, paths[i], MAXPATH); scpy(to, target, MAXPATH);
            e = Frename(0, from, to);
            r = e == 0 ? 1 : 0;
            if (e < 0) alertf(1, "[ OK ]", "Can't move|%s|%s", from, err_text(e));
        } else r = copy_tree(paths[i], target, move);
        if (r > 0) {
            int j;
            done++;
            for (j = 0; j < SRC->n; j++) {        /* deselect as we go, like Opus */
                char full[MAXPATH];
                lister_full_path(SRC, &SRC->e[j], full);
                if (!istrcmp(full, paths[i])) SRC->e[j].sel = 0;
            }
        }
        if (r < 0) cancelled = 1;
    }
    if (!ask) progress_end();
    for (i = 0; i < 2; i++)
        if (listers[i].mode == L_DIR && (!istrcmp(listers[i].path, dir_) || (move && &listers[i] == SRC)))
            lister_reload(&listers[i]);
    redraw_lister(SRC);
    redraw_lister(DST);
    status_message(0);
}

void op_delete(void)
{
    char **paths;
    int n = selected_paths(&paths), i;
    if (!n) { free_paths(paths, n); return; }
    if (cfg.confirm_delete) {
        int r = n == 1 ? alertf(2, "[Delete|Cancel]", "Delete %s?|This can't be undone.", path_base(paths[0]))
                       : alertf(2, "[Delete|Cancel]", "Delete %d items?|This can't be undone.", n);
        if (r != 1) { free_paths(paths, n); return; }
    }
    cancelled = 0;
    progress_begin("Deleting...");
    for (i = 0; i < n && !cancelled; i++) {
        progress_update(path_base(paths[i]), i, n);
        delete_tree(paths[i]);
    }
    progress_end();
    free_paths(paths, n);
    if (SRC->mode == L_FIND) {               /* drop what's gone from the results */
        int j, k = 0;
        for (j = 0; j < SRC->n; j++) {
            char full[MAXPATH];
            lister_full_path(SRC, &SRC->e[j], full);
            if (path_exists(full)) SRC->e[k++] = SRC->e[j];
        }
        SRC->n = k;
        for (j = 0; j < k; j++) SRC->e[j].sel = 0;
    } else lister_reload(SRC);
    if (DST->mode == L_DIR && !istrcmp(DST->path, SRC->path)) lister_reload(DST);
    redraw_lister(SRC);
    redraw_lister(DST);
    status_message(0);
}

void op_rename(void)
{
    char **paths;
    int n = selected_paths(&paths), i;
    for (i = 0; i < n; i++) {
        char name[MAXPATH], dir[MAXPATH], to[MAXPATH];
        long e;
        scpy(name, path_base(paths[i]), MAXPATH);
        if (name[strlen(name) - 1] == '\\') name[strlen(name) - 1] = 0;
        if (!prompt("Rename", path_base(paths[i]), name, 60)) break;
        if (!*name || !strcmp(name, path_base(paths[i]))) continue;
        path_dir(dir, paths[i]);
        path_join(to, dir, name);
        e = Frename(0, paths[i], to);
        if (e < 0) alertf(1, "[ OK ]", "Can't rename|%s|%s", path_base(paths[i]), err_text(e));
        else if (SRC->mode == L_FIND) {   /* keep the results list in step */
            int j;
            for (j = 0; j < SRC->n; j++) {
                char full[MAXPATH];
                lister_full_path(SRC, &SRC->e[j], full);
                if (!istrcmp(full, paths[i])) {
                    lister_add(SRC, to, SRC->e[j].size, SRC->e[j].time, SRC->e[j].date, SRC->e[j].attr);
                    SRC->e[j] = SRC->e[--SRC->n];
                    break;
                }
            }
        }
    }
    free_paths(paths, n);
    if (SRC->mode == L_DIR) {
        lister_reload(SRC);
    } else lister_sort(SRC);
    redraw_lister(SRC);
    status_message(0);
}

void op_makedir(const char *given)
{
    char name[MAXPATH], path[MAXPATH];
    long e;
    int i;
    if (SRC->mode != L_DIR) return;
    scpy(name, given ? given : "", MAXPATH);
    if (!*name && !prompt("New folder", SRC->path, name, 60)) return;
    if (!*name) return;
    path_join(path, SRC->path, name);
    e = Dcreate(path);
    if (e < 0) { alertf(1, "[ OK ]", "Can't create|%s|%s", path, err_text(e)); return; }
    lister_reload(SRC);
    i = lister_find(SRC, name);
    if (i >= 0) { SRC->cursor = i; lister_scroll_to(SRC, i); }
    redraw_lister(SRC);
    if (DST->mode == L_DIR && !istrcmp(DST->path, SRC->path)) { lister_reload(DST); redraw_lister(DST); }
    status_message(0);
}

static long info_files, info_dirs, info_bytes;

static void tally(const char *path)
{
    if (path_is_dir(path)) {
        Lister *l = calloc(1, sizeof(Lister));
        int i;
        char child[MAXPATH];
        if (!l) return;
        info_dirs++;
        dir_read(l, path);
        for (i = 0; i < l->n && !cancelled; i++) {
            path_join(child, path, ename(l, &l->e[i]));
            if (l->e[i].attr & FA_DIR) tally(child);
            else { info_files++; info_bytes += l->e[i].size; }
        }
        if (!progress_update(path_base(path), 0, 0)) cancelled = 1;
        lister_free(l);
        free(l);
    } else {
        Lister tmp;
        (void)tmp;
        info_files++;
        {
            _DTA dta, *old = Fgetdta();
            Fsetdta(&dta);
            if (Fsfirst(path, 0x27) == 0) info_bytes += dta.dta_size;
            Fsetdta(old);
        }
    }
}

/* Size of the selection (folders added up), and space on the drive. */
void op_info(void)
{
    char **paths, a[20], b[20], c[20], d[20], text_[300];
    int n = selected_paths(&paths), i;
    _DISKINFO di;
    long free_bytes = -1;
    const char *drive = n ? paths[0] : SRC->path;
    static const char *ok[] = { "OK" };
    info_files = info_dirs = info_bytes = 0;
    cancelled = 0;
    progress_begin("Adding up...");
    for (i = 0; i < n && !cancelled; i++) tally(paths[i]);
    progress_end();
    if (drive[0] && drive[1] == ':' && Dfree(&di, (drive[0] & 0x1f)) == 0)
        free_bytes = di.b_free * di.b_secsiz * di.b_clsiz;
    fmt_long(a, info_files); fmt_long(b, info_dirs); fmt_long(c, info_bytes);
    scpy(text_, n == 1 ? path_base(paths[0]) : "Selection", sizeof text_);
    if (n > 1) { char k[12]; fmt_long(k, n); scat(text_, " (", sizeof text_); scat(text_, k, sizeof text_); scat(text_, " items)", sizeof text_); }
    scat(text_, "|", sizeof text_);
    scat(text_, c, sizeof text_); scat(text_, " bytes in ", sizeof text_);
    scat(text_, a, sizeof text_); scat(text_, " files, ", sizeof text_);
    scat(text_, b, sizeof text_); scat(text_, " folders", sizeof text_);
    if (free_bytes >= 0) {
        char dl[3] = { drive[0], ':', 0 };
        fmt_long(d, free_bytes);
        scat(text_, "|", sizeof text_); scat(text_, d, sizeof text_);
        scat(text_, " bytes free on ", sizeof text_); scat(text_, dl, sizeof text_);
    }
    if (cancelled) scat(text_, "|(stopped early)", sizeof text_);
    choose(text_, ok, 1, 1);
    free_paths(paths, n);
}

/* ---- tools for any lister, find results especially ---- */

int attr_form(const char *what, int *attrs);

void op_sort(const char *how)
{
    static const char *names[] = { "name", "size", "date", "type", "folder" };
    int i;
    Lister *l = SRC;
    if (*how) { for (i = 0; i < 5; i++) if (!istrcmp(how, names[i])) l->sort = i; }
    else l->sort = (l->sort + 1) % (l->mode == L_FIND ? 5 : 4);
    lister_sort(l);
    l->top = l->cursor = 0;
    redraw_lister(l);
    {
        char msg[40];
        scpy(msg, "Sorted by ", sizeof msg);
        scat(msg, names[l->sort], sizeof msg);
        status_message(msg);
    }
}

/* Writes the SOURCE list (full paths, sizes, dates) to a text file and shows it. */
void op_save_list(const char *given)
{
    char path[MAXPATH], line[MAXPATH + 40], num[16];
    Lister *l = SRC;
    long fh;
    int i, sel = lister_count_sel(l, 0);
    if (*given) scpy(path, given, MAXPATH);
    else {
        path_join(path, app_dir, l->mode == L_FIND ? "FOUND.TXT" : "LIST.TXT");
        if (!prompt("Save list as", sel ? "(the selected entries)" : "(every entry)", path, 60)) return;
    }
    fh = Fcreate(path, 0);
    if (fh < 0) { alertf(1, "[ OK ]", "Can't create|%s|%s", path, err_text(fh)); return; }
    if (l->mode == L_FIND) scpy(line, "Found: ", sizeof line), scat(line, l->title, sizeof line);
    else scpy(line, l->path, sizeof line);
    scat(line, "\r\n\r\n", sizeof line);
    Fwrite(fh, strlen(line), line);
    for (i = 0; i < l->n; i++) {
        Entry *e = &l->e[i];
        char full[MAXPATH];
        int pad;
        if ((sel && !e->sel) || e->up) continue;
        lister_full_path(l, e, full);
        line[0] = 0;
        if (e->attr & FA_DIR) scpy(num, "<DIR>", sizeof num); else fmt_long(num, e->size);
        for (pad = strlen(num); pad < 12; pad++) scat(line, " ", sizeof line);
        scat(line, num, sizeof line);
        scat(line, "  ", sizeof line);
        scat(line, fmt_date(num, e->date), sizeof line);
        scat(line, "  ", sizeof line);
        scat(line, full, sizeof line);
        scat(line, "\r\n", sizeof line);
        Fwrite(fh, strlen(line), line);
    }
    Fclose(fh);
    viewer_open(path, 0);
}

void op_attrib(void)
{
    char **paths;
    int n = selected_paths(&paths), i, attrs, set_dir;
    long a;
    if (!n) { free_paths(paths, n); return; }
    a = Fattrib(paths[0], 0, 0);
    attrs = a < 0 ? 0 : (int)a & (FA_RDONLY | FA_HIDDEN | FA_SYSTEM | 0x20);
    if (!attr_form(n == 1 ? path_base(paths[0]) : "the selected entries", &attrs)) { free_paths(paths, n); return; }
    for (i = 0; i < n; i++) {
        set_dir = path_is_dir(paths[i]);
        a = Fattrib(paths[i], 1, attrs | (set_dir ? FA_DIR : 0));
        if (a < 0) { alertf(1, "[ OK ]", "Can't change|%s|%s", path_base(paths[i]), err_text(a)); break; }
    }
    free_paths(paths, n);
    lister_reload(SRC);
    redraw_lister(SRC);
}

/* Datestamp: the selected files get "now" or a typed date and time. */
void op_touch(const char *given)
{
    char **paths, text_[24];
    int n = selected_paths(&paths), i, y, m, d, hh = 12, mm = 0;
    unsigned short date = Tgetdate(), time_ = Tgettime();
    _DOSTIME dt;
    if (!n) { free_paths(paths, n); return; }
    {
        char num[12];
        fmt_date(text_, date);
        scat(text_, " ", sizeof text_);
        num[0] = '0' + (time_ >> 11) / 10; num[1] = '0' + (time_ >> 11) % 10; num[2] = ':';
        num[3] = '0' + ((time_ >> 5) & 63) / 10; num[4] = '0' + ((time_ >> 5) & 63) % 10; num[5] = 0;
        scat(text_, num, sizeof text_);
    }
    if (*given) scpy(text_, given, sizeof text_);
    else if (!prompt("Set date", "YYYY-MM-DD HH:MM", text_, 16)) { free_paths(paths, n); return; }
    y = atoi(text_); m = atoi(text_ + 5); d = atoi(text_ + 8);
    if (strlen(text_) >= 16) { hh = atoi(text_ + 11); mm = atoi(text_ + 14); }
    if (y < 1980 || y > 2107 || m < 1 || m > 12 || d < 1 || d > 31 || hh > 23 || mm > 59) {
        alertf(1, "[ OK ]", "Not a date:|%s", text_);
        free_paths(paths, n);
        return;
    }
    dt.date = ((y - 1980) << 9) | (m << 5) | d;
    dt.time = (hh << 11) | (mm << 5);
    for (i = 0; i < n; i++) {
        long fh;
        if (path_is_dir(paths[i])) continue;
        fh = Fopen(paths[i], 2);
        if (fh < 0) { alertf(1, "[ OK ]", "Can't open|%s|%s", path_base(paths[i]), err_text(fh)); continue; }
        Fdatime(&dt, fh, 1);
        Fclose(fh);
    }
    free_paths(paths, n);
    if (SRC->mode == L_FIND) {   /* results keep their own copy of the date */
        for (i = 0; i < SRC->n; i++) if (SRC->e[i].sel || i == SRC->cursor) { SRC->e[i].date = dt.date; SRC->e[i].time = dt.time; }
    } else lister_reload(SRC);
    redraw_lister(SRC);
}
