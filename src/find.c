/* Find: name patterns, contents, size and age, across folders or whole drives.
   Results replace the SOURCE lister (full paths), so every command works on them. */
#include "files.h"

typedef struct {
    char name[80], contains[64], where[MAXPATH], minsize[12], maxsize[12], after[12], before[12];
    int attrs, subdirs, folders;
} FindSpec;

int find_form(char *name, char *contains, char *where, char *minsize, char *maxsize, char *after, char *before,
              int *attrs, int *subdirs, int *folders);

static FindSpec spec = { "*", "", "", "", "", "", "", 0, 1, 0 };
static long min_bytes, max_bytes, after_day, before_day;
static int stopped;
static long scanned;
static char *chunk;
static long chunk_size;

static long day_number(unsigned short date)
{
    static const short before[] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    long y = 1980 + (date >> 9), m = (date >> 5) & 15, d = date & 31;
    if (m < 1 || m > 12) m = 1;
    return (y - 1980) * 365 + (y - 1977) / 4 + before[m - 1] + d + (m > 2 && y % 4 == 0);
}

static long parse_num(const char *s)
{
    long v = 0;
    while (*s == ' ') s++;
    if (!*s) return -1;
    while (*s >= '0' && *s <= '9') v = v * 10 + *s++ - '0';
    return v;
}

/* "2026-12-01" or "7" (days ago); -1 if empty or not understood. */
static long parse_day(const char *s, long today)
{
    int y = 0, m = 0, d = 0, n = 0;
    while (*s == ' ') s++;
    if (!*s) return -1;
    while (*s >= '0' && *s <= '9') { y = y * 10 + *s++ - '0'; n++; }
    if (!*s) return today - y;                       /* a number of days */
    if (n != 4 || (*s != '-' && *s != '/' && *s != '.')) return -1;
    s++;
    while (*s >= '0' && *s <= '9') m = m * 10 + *s++ - '0';
    if (*s == '-' || *s == '/' || *s == '.') s++;
    while (*s >= '0' && *s <= '9') d = d * 10 + *s++ - '0';
    if (y < 1980 || m < 1 || m > 12 || d < 1 || d > 31) return -1;
    return day_number((unsigned short)(((y - 1980) << 9) | (m << 5) | d));
}

static int contents_match(const char *path, long size)
{
    long fh, n, keep = 0, nl = strlen(spec.contains);
    int found = 0;
    if (!nl) return 1;
    if (size < nl) return 0;
    if (!chunk) {
        chunk_size = 16384;
        chunk = malloc(chunk_size);
        if (!chunk) return 0;
    }
    fh = Fopen(path, 0);
    if (fh < 0) return 0;
    for (;;) {
        n = Fread(fh, chunk_size - keep, chunk + keep);
        if (n <= 0) break;
        n += keep;
        if (str_has(chunk, n, spec.contains)) { found = 1; break; }
        keep = nl - 1;                     /* a match may straddle two chunks */
        if (keep > n) keep = n;
        memmove(chunk, chunk + n - keep, keep);
    }
    Fclose(fh);
    return found;
}

static int matches(Lister *l, Entry *e)
{
    const char *name = ename(l, e);
    int dir = (e->attr & FA_DIR) != 0;
    if (!glob_any(*spec.name ? spec.name : "*", name)) return 0;
    if (spec.attrs && (e->attr & spec.attrs) != spec.attrs) return 0;
    if (after_day >= 0 && day_number(e->date) < after_day) return 0;
    if (before_day >= 0 && day_number(e->date) > before_day) return 0;
    if (dir) return spec.folders && !*spec.contains && min_bytes < 0 && max_bytes < 0;
    if (min_bytes >= 0 && e->size < min_bytes) return 0;
    if (max_bytes >= 0 && e->size > max_bytes) return 0;
    return 1;
}

static void search(Lister *out, const char *folder, int depth)
{
    Lister *l;
    int i;
    char child[MAXPATH];
    if (stopped || depth > 40) return;
    l = calloc(1, sizeof(Lister));
    if (!l) return;
    if (!progress_update(folder, scanned % 100, 100)) { stopped = 1; free(l); return; }
    dir_read(l, folder);
    for (i = 0; i < l->n && !stopped; i++) {
        Entry *e = &l->e[i];
        path_join(child, folder, ename(l, e));
        scanned++;
        if (matches(l, e) && ((e->attr & FA_DIR) || contents_match(child, e->size)))
            lister_add(out, child, e->size, e->time, e->date, e->attr);
        if (*spec.contains && !(e->attr & FA_DIR) && !progress_update(folder, scanned % 100, 100)) stopped = 1;
    }
    if (spec.subdirs)
        for (i = 0; i < l->n && !stopped; i++)
            if (l->e[i].attr & FA_DIR) {
                path_join(child, folder, ename(l, &l->e[i]));
                path_fix(child);
                search(out, child, depth + 1);
            }
    lister_free(l);
    free(l);
}

/* "*" means every hard drive (C: onwards). */
static void default_where(char *where)
{
    if (SRC->mode == L_DIR) scpy(where, SRC->path, MAXPATH);
    else if (SRC->mode == L_FIND) scpy(where, SRC->path, MAXPATH);
    else scpy(where, "*", MAXPATH);
}

void find_files(void)
{
    Lister *l = SRC;
    char where[MAXPATH], one[MAXPATH], title[MAXPATH];
    const char *p;
    long today;
    char count[16];
    if (!*spec.where || l->mode == L_DIR) default_where(spec.where);
    if (!find_form(spec.name, spec.contains, spec.where, spec.minsize, spec.maxsize, spec.after, spec.before,
                   &spec.attrs, &spec.subdirs, &spec.folders)) return;
    min_bytes = parse_num(spec.minsize);
    max_bytes = parse_num(spec.maxsize);
    if (min_bytes > 0) min_bytes *= 1024;
    if (max_bytes >= 0) max_bytes = max_bytes * 1024 + 1023;
    today = day_number(Tgetdate());
    after_day = parse_day(spec.after, today);
    before_day = parse_day(spec.before, today);
    scpy(where, spec.where, MAXPATH);
    if (!strcmp(where, "*")) {
        unsigned long map = Drvmap();
        int d;
        where[0] = 0;
        for (d = 2; d < 26; d++) if (map & (1UL << d)) {
            char drive[5] = "C:\\;";
            drive[0] = 'A' + d;
            scat(where, drive, MAXPATH);
        }
    }
    lister_clear(l);
    l->mode = L_FIND;
    scpy(l->path, SRC->path[0] ? SRC->path : "C:\\", MAXPATH);
    p = where;
    {   /* remember where we started, for Parent */
        int len = 0;
        while (p[len] && p[len] != ';') len++;
        if (len && len < MAXPATH) { memcpy(l->path, p, len); l->path[len] = 0; path_fix(l->path); }
    }
    stopped = 0;
    scanned = 0;
    progress_begin("Searching... (Esc stops)");
    while (*p && !stopped) {
        int len = 0;
        while (*p == ';' || *p == ' ') p++;
        while (*p && *p != ';' && len < MAXPATH - 2) one[len++] = *p++;
        while (len && one[len - 1] == ' ') len--;
        one[len] = 0;
        if (!len) continue;
        if (one[0] >= 'a' && one[0] <= 'z') one[0] -= 32;
        if (one[1] == ':' && !one[2]) scat(one, "\\", MAXPATH);
        path_fix(one);
        search(l, one, 0);
    }
    progress_end();
    lister_sort(l);
    scpy(title, spec.name, sizeof title);
    if (*spec.contains) { scat(title, " containing \"", sizeof title); scat(title, spec.contains, sizeof title); scat(title, "\"", sizeof title); }
    scat(title, " in ", sizeof title);
    scat(title, spec.where, sizeof title);
    if (stopped) scat(title, " (stopped)", sizeof title);
    scpy(l->title, title, MAXPATH);
    l->top = l->cursor = 0;
    redraw_lister(l);
    fmt_long(count, l->n);
    scpy(title, count, sizeof title);
    scat(title, l->n == 1 ? " match" : " matches", sizeof title);
    if (stopped) scat(title, " so far (stopped)", sizeof title);
    scat(title, ". Locate (right-click Find) shows one in DEST.", sizeof title);
    status_message(title);
#ifdef FILES_TEST
    { char t[60]; scpy(t, "FOUND ", sizeof t); scat(t, count, sizeof t); nf_print(t); }
#endif
}

/* Opens the folder holding the cursor item in DEST, with the item under the cursor. */
void locate(void)
{
    Lister *l = SRC;
    char full[MAXPATH], dir[MAXPATH], name[MAXNAME];
    int i;
    if (l->cursor >= l->n) return;
    lister_full_path(l, &l->e[l->cursor], full);
    if (full[strlen(full) - 1] == '\\') full[strlen(full) - 1] = 0;
    path_dir(dir, full);
    scpy(name, path_base(full), MAXNAME);
    if (!lister_load(DST, dir)) return;
    i = lister_find(DST, name);
    DST->top = 0;
    DST->cursor = i >= 0 ? i : 0;
    if (i >= 0) DST->e[i].sel = 1;
    lister_scroll_to(DST, DST->cursor);
    redraw_lister(DST);
}
