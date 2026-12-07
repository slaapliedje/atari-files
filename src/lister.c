/* Listers: the contents of a folder, the drive list, or find results. */
#include "files.h"

/* MiNT's XATTR, as returned by Dxreaddir (times in GEMDOS format). */
typedef struct {
    unsigned short mode;
    long index;
    unsigned short dev, rdev, nlink, uid, gid;
    long size, blksize, nblocks;
    unsigned short mtime, mdate, atime, adate, ctime, cdate;
    unsigned short attr, reserved2;
    long reserved3[2];
} FXATTR;
#define S_IFMT_  0170000
#define S_IFDIR_ 0040000

Lister listers[2];
int src = 0;

const char *ename(Lister *l, Entry *e) { return l->pool + e->name; }

void lister_clear(Lister *l)
{
    l->n = 0;
    l->pool_used = 0;
    l->top = l->cursor = 0;
}

int lister_add(Lister *l, const char *name, long size, unsigned short time, unsigned short date, int attr)
{
    long len = strlen(name) + 1;
    Entry *e;
    if (l->n == l->cap) {
        int cap = l->cap ? l->cap * 2 : 64;
        Entry *grown = realloc(l->e, cap * sizeof(Entry));
        if (!grown) return 0;
        l->e = grown; l->cap = cap;
    }
    if (l->pool_used + len > l->pool_cap) {
        long cap = l->pool_cap ? l->pool_cap * 2 : 2048;
        char *grown;
        while (cap < l->pool_used + len) cap *= 2;
        grown = realloc(l->pool, cap);
        if (!grown) return 0;
        l->pool = grown; l->pool_cap = cap;
    }
    e = &l->e[l->n++];
    memcpy(l->pool + l->pool_used, name, len);
    e->name = l->pool_used;
    l->pool_used += len;
    e->size = size; e->time = time; e->date = date; e->attr = attr;
    e->sel = 0; e->mark = MARK_NONE; e->up = 0;
    return 1;
}

static Lister *sorting;

static const char *extension(const char *name)
{
    const char *dot = strrchr(name, '.');
    return dot && dot != name ? dot + 1 : "";
}

static int compare_entries(const void *a, const void *b)
{
    const Entry *x = a, *y = b;
    int dx = (x->attr & FA_DIR) != 0, dy = (y->attr & FA_DIR) != 0, r = 0;
    const char *nx = path_base(sorting->pool + x->name), *ny = path_base(sorting->pool + y->name);
    long d;
    if (x->up != y->up) return y->up - x->up;   /* ".." stays on top */
    if (sorting->mode != L_DRIVES && sorting->sort != SORT_FOLDER && dx != dy) return dy - dx;
    switch (sorting->sort) {
    case SORT_SIZE: r = x->size < y->size ? 1 : x->size > y->size ? -1 : 0; break;      /* biggest first */
    case SORT_DATE:
        d = (((long)y->date << 16) | y->time) - (((long)x->date << 16) | x->time);          /* newest first */
        r = d > 0 ? 1 : d < 0 ? -1 : 0;
        break;
    case SORT_TYPE: r = istrcmp(extension(nx), extension(ny)); break;
    case SORT_FOLDER: r = istrcmp(sorting->pool + x->name, sorting->pool + y->name); break;
    }
    return r ? r : istrcmp(nx, ny);
}

void lister_sort(Lister *l)
{
    sorting = l;
    if (l->n > 1) qsort(l->e, l->n, sizeof(Entry), compare_entries);
}

static int include_all;

static int wanted(const char *name, int attr)
{
    if (name[0] == '.' && (name[1] == 0 || (name[1] == '.' && name[2] == 0))) return 0;
    if (attr & FA_LABEL) return 0;
    if (!include_all && !cfg.show_hidden && (attr & (FA_HIDDEN | FA_SYSTEM))) return 0;
    return 1;
}

/* Long names and one call per entry where the OS has it; Fsfirst on plain TOS. */
static long read_dir(Lister *l, const char *path)
{
    if (has_mint || has_magic) {
        long dir = Dopendir(path, 0);
        if (dir >= 0 || dir < -1000) {   /* handle */
            char buf[MAXNAME + 8];
            FXATTR xa;
            long xr;
            while (Dxreaddir(sizeof buf, dir, buf, (long)&xa, &xr) == 0) {
                const char *name = buf + 4;     /* skip the inode index */
                int attr = xa.attr;
                if (xr != 0) continue;
                if ((xa.mode & S_IFMT_) == S_IFDIR_) attr |= FA_DIR;
                if (wanted(name, attr)) lister_add(l, name, (attr & FA_DIR) ? 0 : xa.size, xa.mtime, xa.mdate, attr);
            }
            Dclosedir(dir);
            return 0;
        }
        if (dir != -32 /* EINVFN: no Dopendir after all */) return dir;
    }
    {
        _DTA dta, *old = Fgetdta();
        char pattern[MAXPATH];
        long r;
        path_join(pattern, path, "*.*");
        Fsetdta(&dta);
        r = Fsfirst(pattern, FA_DIR | FA_HIDDEN | FA_SYSTEM | FA_RDONLY | 0x20);
        while (r == 0) {
            if (wanted(dta.dta_name, dta.dta_attribute))
                lister_add(l, dta.dta_name, dta.dta_size, dta.dta_time, dta.dta_date, dta.dta_attribute);
            r = Fsnext();
        }
        Fsetdta(old);
        return (r == -33 || r == -49) ? 0 : r;  /* EFILNF / ENMFIL just mean "no more" */
    }
}

int lister_load(Lister *l, const char *path)
{
    char p[MAXPATH], keep[MAXNAME];
    long r;
    int top = l->top, cursor = l->cursor, same;
    scpy(p, path, MAXPATH);
    if (p[0] >= 'a' && p[0] <= 'z') p[0] -= 32;
    path_fix(p);
    same = l->mode == L_DIR && !istrcmp(p, l->path);
    keep[0] = 0;
    if (same && cursor < l->n) scpy(keep, ename(l, &l->e[cursor]), MAXNAME);
    graf_mouse(BUSYBEE, 0);
    lister_clear(l);
    l->mode = L_DIR;
    scpy(l->path, p, MAXPATH);
    r = read_dir(l, p);
    if (cfg.parent_entry && lister_add(l, "..", 0, 0, 0, FA_DIR)) l->e[l->n - 1].up = 1;
    lister_sort(l);
    graf_mouse(ARROW, 0);
    if (same) {           /* a refresh keeps your place */
        int i = *keep ? lister_find(l, keep) : -1;
        l->top = top; l->cursor = i >= 0 ? i : cursor;
        if (l->cursor >= l->n) l->cursor = l->n ? l->n - 1 : 0;
        if (l->top > l->cursor) l->top = l->cursor;
    }
    if (r < 0) {
        alertf(1, "[ OK ]", "Can't read|%s|(error %ld)", p, r);
        return 0;
    }
    return 1;
}

/* Everything in a folder, hidden files included, unsorted: for copying and deleting. */
long dir_read(Lister *l, const char *path)
{
    long r;
    lister_clear(l);
    l->mode = L_DIR;
    scpy(l->path, path, MAXPATH);
    path_fix(l->path);
    include_all = 1;
    r = read_dir(l, l->path);
    include_all = 0;
    return r;
}

void lister_free(Lister *l)
{
    free(l->e); free(l->pool);
    memset(l, 0, sizeof *l);
}

void lister_reload(Lister *l)
{
    if (l->mode == L_DIR) lister_load(l, l->path);
    else if (l->mode == L_DRIVES) lister_drives(l);
}

void lister_drives(Lister *l)
{
    unsigned long map = Drvmap();
    int d;
    char name[4] = "A:";
    lister_clear(l);
    l->mode = L_DRIVES;
    l->path[0] = 0;
    for (d = 0; d < 26; d++) {
        if (!(map & (1UL << d))) continue;
        name[0] = 'A' + d;
        lister_add(l, name, 0, 0, 0, FA_DIR);
    }
}

int lister_real_count(Lister *l)
{
    return l->n && l->e[0].up ? l->n - 1 : l->n;
}

int lister_count_sel(Lister *l, long *bytes)
{
    int i, n = 0;
    long b = 0;
    for (i = 0; i < l->n; i++) if (l->e[i].sel) { n++; b += l->e[i].size; }
    if (bytes) *bytes = b;
    return n;
}

void lister_select_glob(Lister *l, const char *globs, int select)
{
    int i;
    for (i = 0; i < l->n; i++) {
        const char *name = path_base(ename(l, &l->e[i]));
        if (!l->e[i].up && glob_any(globs, name)) l->e[i].sel = select;
    }
}

/* Find results hold full paths; folder listings hold names. */
void lister_full_path(Lister *l, Entry *e, char *out)
{
    if (l->mode == L_FIND) scpy(out, ename(l, e), MAXPATH);
    else if (l->mode == L_DRIVES) { scpy(out, ename(l, e), MAXPATH); scat(out, "\\", MAXPATH); }
    else path_join(out, l->path, ename(l, e));
}

int lister_find(Lister *l, const char *name)
{
    int i;
    for (i = 0; i < l->n; i++) if (!istrcmp(ename(l, &l->e[i]), name)) return i;
    return -1;
}

int lister_rows(Lister *l)
{
    int rows = l->list_r.g_h / ch;
    return rows > 0 ? rows : 1;
}

void lister_scroll_to(Lister *l, int row)
{
    int rows = lister_rows(l);
    if (row < l->top) l->top = row;
    if (row >= l->top + rows) l->top = row - rows + 1;
    if (l->top > l->n - rows) l->top = l->n - rows;
    if (l->top < 0) l->top = 0;
}

/* Return/double-click: enter folders, run filetypes for files.
   `other` opens folders in the other lister instead. */
void lister_open(Lister *l, int row, int other)
{
    Entry *e;
    char full[MAXPATH];
    if (row < 0 || row >= l->n) return;
    e = &l->e[row];
    if (e->up) {                    /* "..": the parent, here or in the other lister */
        if (!other) { lister_parent(l); return; }
        scpy(full, l->path, MAXPATH);
        if (strlen(full) <= 3) return;
        full[strlen(full) - 1] = 0;
        path_dir(full, full);
        l = &listers[l == &listers[0]];
        if (lister_load(l, full)) l->top = l->cursor = 0;
        redraw_lister(l);
        redraw_status();
        return;
    }
    lister_full_path(l, e, full);
    if (e->attr & FA_DIR) {
        /* find results stay put; a found folder opens in the other lister */
        Lister *to = (other || l->mode == L_FIND) ? &listers[l == &listers[0]] : l;
        path_fix(full);
        if (lister_load(to, full)) { to->top = to->cursor = 0; }
        redraw_lister(to);
        redraw_status();
        return;
    }
    set_source(l == &listers[1]);   /* opening a file acts from its folder */
    run_builtin_or_program(full, RUN_NORMAL, l, row);
}

void lister_parent(Lister *l)
{
    char dir[MAXPATH], from[MAXNAME];
    int len, i;
    if (l->mode == L_FIND) { lister_load(l, l->path); goto done; }
    if (l->mode == L_DRIVES) return;
    len = strlen(l->path);
    if (len <= 3) {                 /* "C:\" -> drive list, keeping C: selected */
        char drive[3] = { l->path[0], ':', 0 };
        lister_drives(l);
        i = lister_find(l, drive);
        if (i >= 0) { l->cursor = i; lister_scroll_to(l, i); }
        goto done;
    }
    scpy(dir, l->path, MAXPATH);
    dir[len - 1] = 0;               /* drop trailing \ */
    scpy(from, path_base(dir), MAXNAME);
    path_dir(dir, dir);
    lister_load(l, dir);
    i = lister_find(l, from);
    l->top = 0;
    l->cursor = i >= 0 ? i : 0;
    lister_scroll_to(l, l->cursor);
done:
    redraw_lister(l);
    redraw_status();
}
