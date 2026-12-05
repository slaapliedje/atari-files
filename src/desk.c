/* Working with the desktop: the AV protocol (TeraDesk, Thing, Jinnee, MagxDesk),
   dragging files out of a lister, GEM drag & drop to other programs' windows,
   and opening a file with the program the desktop (or you) assigned to it. */
#include "files.h"

#define AV_PROTOKOLL      0x4700
#define VA_PROTOSTATUS    0x4701
#define VA_START          0x4711
#define AV_OPENWIND       0x4720
#define VA_WINDOPEN       0x4721
#define AV_STARTPROG      0x4722
#define VA_PROGSTART      0x4723
#define AV_DRAG_ON_WINDOW 0x4734
#define VA_DRAG_COMPLETE  0x4735
#define AV_EXIT           0x4736
#define AV_STARTED        0x4738
#define VV_ACC_QUOTING    0x0010

#define DD_OK      0
#define DD_EXTSIZE 32
#define DD_TIMEOUT 4000

short apid = -1;
short av_server = -1;
int test_force_dd;                 /* tests: use GEM drag & drop even for the desktop's windows */

/* Other programs read what we send, so it lives in global memory (MiNT, MagiC). */
#define GSIZE 4096
#define GM_TEXT  0                  /* names, paths: up to GM_ARGS */
#define GM_ARGS  3072               /* a second string */
#define GM_NAME  (GSIZE - 16)       /* "FILES   " */
static char *gmem;
static void dd_receive(short *msg);

static void log_(const char *what, const char *detail)
{
#ifdef FILES_TEST
    char t[MAXPATH + 40];
    scpy(t, what, sizeof t);
    if (detail) { scat(t, " ", sizeof t); scat(t, detail, sizeof t); }
    nf_print(t);
#else
    (void)what; (void)detail;
#endif
}

static void send_msg(short to, short type, short m3, short m4, short m5, short m6, short m7)
{
    short msg[8];
    msg[0] = type; msg[1] = apid; msg[2] = 0;
    msg[3] = m3; msg[4] = m4; msg[5] = m5; msg[6] = m6; msg[7] = m7;
    appl_write(to, 16, msg);
}

static void put_ptr(short *msg, int at, const char *p) { *(const char **)(msg + at) = p; }

/* AES names are 8 characters, upper case, padded with spaces. */
static void aes_name(char *out, const char *in)
{
    int i = 0;
    while (*in == '"' || *in == ' ') in++;
    while (*in && *in != '"' && *in != '.' && i < 8) { char c = *in++; out[i++] = c >= 'a' && c <= 'z' ? c - 32 : c; }
    while (i < 8) out[i++] = ' ';
    out[8] = 0;
}

void av_init(void)
{
    static const char *known[] = { "THING   ", "JINNEE  ", "MAGXDESK", "DESKTOP ", "GEMINI  ", "EASE    ", "AVSERVER", 0 };
    const char *env;
    char name[9];
    int i;
    if (!multitask) return;
    gmem = (char *)Mxalloc(GSIZE, 0x20);          /* MX_GLOBAL */
    if ((long)gmem <= 0) gmem = (char *)Malloc(GSIZE);
    if ((long)gmem <= 0) { gmem = 0; return; }
    memcpy(gmem + GM_NAME, "FILES   ", 9);
    env = getenv("AVSERVER");
    if (env && *env) { aes_name(name, env); av_server = appl_find(name); }
    for (i = 0; av_server < 0 && known[i]; i++) av_server = appl_find(known[i]);
    if (av_server == apid) av_server = -1;
    if (av_server >= 0) {
        short msg[8];
        memset(msg, 0, sizeof msg);
        msg[0] = AV_PROTOKOLL; msg[1] = apid; msg[3] = VV_ACC_QUOTING;
        put_ptr(msg, 6, gmem + GM_NAME);
        appl_write(av_server, 16, msg);
        log_("AV server found", 0);
    }
}

void av_exit(void)
{
    if (av_server >= 0) send_msg(av_server, AV_EXIT, apid, 0, 0, 0, 0);
}

static void reload_listers(void)
{
    lister_reload(&listers[0]);
    lister_reload(&listers[1]);
    redraw_lister(&listers[0]);
    redraw_lister(&listers[1]);
    redraw_status();
}

/* VA_START from the desktop: a folder opens in SOURCE, a file shows in its folder. */
static void va_start_received(short *msg)
{
    const char *arg = *(const char **)(msg + 3);
    char path[MAXPATH], name[MAXPATH];
    int i;
    if (arg && *arg) {
        scpy(path, arg[0] == '\'' ? arg + 1 : arg, MAXPATH);
        if (*path && path[strlen(path) - 1] == '\'') path[strlen(path) - 1] = 0;
        log_("VA_START", path);
        if (path_is_dir(path)) { if (lister_load(SRC, path)) SRC->top = SRC->cursor = 0; }
        else if (path_exists(path)) {
            scpy(name, path_base(path), MAXPATH);
            path_dir(path, path);
            if (lister_load(SRC, path) && (i = lister_find(SRC, name)) >= 0) { SRC->cursor = i; lister_scroll_to(SRC, i); }
        }
        redraw_lister(SRC);
        redraw_status();
    }
    {
        short reply[8];
        memset(reply, 0, sizeof reply);
        reply[0] = AV_STARTED; reply[1] = apid;
        reply[3] = msg[3]; reply[4] = msg[4];
        appl_write(msg[1], 16, reply);
    }
}

int av_message(short *msg)
{
    switch ((unsigned short)msg[0]) {
    case VA_PROTOSTATUS: log_("VA_PROTOSTATUS", 0); return 1;
    case VA_PROGSTART:
        log_(msg[3] ? "VA_PROGSTART ok" : "VA_PROGSTART failed", 0);
        return 1;
    case VA_WINDOPEN: log_(msg[3] ? "VA_WINDOPEN ok" : "VA_WINDOPEN failed", 0); return 1;
    case VA_DRAG_COMPLETE:
        log_(msg[3] ? "VA_DRAG_COMPLETE ok" : "VA_DRAG_COMPLETE failed", 0);
        reload_listers();          /* the desktop may have copied, moved or deleted */
        return 1;
    case VA_START: va_start_received(msg); return 1;
    case AP_DRAGDROP:
        if (msg[3] == win && (has_mint || has_magic)) dd_receive(msg);
        return 1;
    case AV_STARTED: return 1;
    }
    return 0;
}

int av_start_program(const char *path, const char *args)
{
    short msg[8];
    if (av_server < 0 || !gmem) return 0;
    scpy(gmem + GM_TEXT, path, GM_ARGS);
    scpy(gmem + GM_ARGS, args ? args : "", GM_NAME - GM_ARGS);
    memset(msg, 0, sizeof msg);
    msg[0] = AV_STARTPROG; msg[1] = apid;
    put_ptr(msg, 3, gmem + GM_TEXT);
    put_ptr(msg, 5, args && *args ? gmem + GM_ARGS : 0);
    msg[7] = 1;
    log_("AV_STARTPROG", path);
    return appl_write(av_server, 16, msg) > 0;
}

int av_open_window(const char *path)
{
    short msg[8];
    if (av_server < 0 || !gmem) return 0;
    scpy(gmem + GM_TEXT, path, GM_ARGS);
    scpy(gmem + GM_ARGS, "*", 8);
    memset(msg, 0, sizeof msg);
    msg[0] = AV_OPENWIND; msg[1] = apid;
    put_ptr(msg, 3, gmem + GM_TEXT);
    put_ptr(msg, 5, gmem + GM_ARGS);
    return appl_write(av_server, 16, msg) > 0;
}

/* A program that's already running gets the file with VA_START instead of a second copy. */
int va_start_running(const char *prog, const char *args)
{
    char name[9];
    short id;
    if (!multitask || !gmem || !args || !*args) return 0;
    aes_name(name, path_base(prog));
    id = appl_find(name);
    if (id < 0 || id == apid) return 0;
    scpy(gmem + GM_ARGS, args, GM_NAME - GM_ARGS);
    {
        short msg[8];
        memset(msg, 0, sizeof msg);
        msg[0] = VA_START; msg[1] = apid;
        put_ptr(msg, 3, gmem + GM_ARGS);
        log_("VA_START to running", name);
        return appl_write(id, 16, msg) > 0;
    }
}

/* ---- dragging files out ---- */

/* Names as the AV protocol and GEM drag & drop expect them: space separated,
   'quoted' when they contain spaces. */
static int build_names(char *out, long size)
{
    char **paths;
    int n = selected_paths(&paths), i;
    out[0] = 0;
    for (i = 0; i < n; i++) {
        const char *p = paths[i];
        long need = strlen(out) + strlen(p) + 4;
        if (need >= size) { alertf(1, "[ OK ]", "Too many files to drag|at once."); free_paths(paths, n); return 0; }
        if (i) strcat(out, " ");
        if (strchr(p, ' ')) { strcat(out, "'"); strcat(out, p); strcat(out, "'"); }
        else strcat(out, p);
    }
    free_paths(paths, n);
    return n;
}

/* GEM drag & drop (MiNT, MagiC): an AP_DRAGDROP message and a pipe. */
static int dd_send(short owner, short h, short x, short y, short k, const char *names)
{
    char pipe[] = "U:\\PIPE\\DRAGDROP.AA", exts[DD_EXTSIZE], reply;
    long fd = -36, mask, size = strlen(names), old;
    short hdrlen = 9;
    int a, b;
    for (a = 'A'; a <= 'Z' && fd == -36; a++)
        for (b = 'A'; b <= 'Z'; b++) {
            pipe[17] = a; pipe[18] = b;
            fd = Fcreate(pipe, 0x02);     /* 2: EOF when nobody reads */
            if (fd != -36) break;          /* EACCES: taken, try the next */
        }
    if (fd < 0) return 0;
    {
        short msg[8];
        msg[0] = AP_DRAGDROP; msg[1] = apid; msg[2] = 0; msg[3] = h; msg[4] = x; msg[5] = y; msg[6] = k;
        msg[7] = (pipe[17] << 8) | pipe[18];
        if (appl_write(owner, 16, msg) == 0) { Fclose(fd); return 0; }
    }
    mask = 1L << fd;
    if (!Fselect(DD_TIMEOUT, &mask, 0, 0) || !mask || Fread(fd, 1, &reply) != 1 || reply != DD_OK ||
        Fread(fd, DD_EXTSIZE, exts) != DD_EXTSIZE) {
        Fclose(fd);
        log_("DD refused", 0);
        return 0;
    }
    old = Psignal(13 /* SIGPIPE */, 1 /* SIG_IGN */);
    Fwrite(fd, 2, &hdrlen);
    Fwrite(fd, 4, "ARGS");
    Fwrite(fd, 4, &size);
    Fwrite(fd, 1, "");                     /* no name */
    if (Fread(fd, 1, &reply) == 1 && reply == DD_OK) {
        Fwrite(fd, size, names);
        log_("DD sent", names);
    } else log_("DD declined ARGS", 0);
    Fclose(fd);
    Psignal(13, old);
    return 1;
}

Lister *lister_at(short x, short y, int *part);

/* Where files dropped at x,y in our window go: the folder row under the pointer,
   else that lister's folder. `from_outside`: the other lister isn't required. */
static int drop_target(short x, short y, int from_outside, char *dest)
{
    int part, row;
    Lister *t = lister_at(x, y, &part);
    dest[0] = 0;
    if (!t) return 0;
    row = part == 0 ? t->top + (y - t->list_r.g_y) / ch : -1;
    if (row >= 0 && row < t->n && (t->e[row].attr & FA_DIR) && (from_outside || !t->e[row].sel)) {
        if (t->e[row].up) { scpy(dest, t->path, MAXPATH); dest[strlen(dest) - 1] = 0; path_dir(dest, dest); }
        else lister_full_path(t, &t->e[row], dest);
    } else if ((from_outside || t != SRC) && t->mode == L_DIR) scpy(dest, t->path, MAXPATH);
    return dest[0] != 0;
}

/* Names as a desktop sends them: space separated, 'quoted' ('' for a quote). */
static int split_names(char *text_, char **out, int max)
{
    int n = 0;
    char *p = text_;
    while (*p && n < max) {
        char *start, *w;
        while (*p == ' ') p++;
        if (!*p) break;
        if (*p == '\'') {
            start = w = ++p;
            while (*p && !(*p == '\'' && p[1] != '\'')) { if (*p == '\'' ) p++; *w++ = *p++; }
            if (*p) p++;
        } else {
            start = w = p;
            while (*p && *p != ' ') *w++ = *p++;
        }
        if (*p) p++;
        *w = 0;
        if (w > start && w[-1] == '\\' && w - start > 3) w[-1] = 0;   /* folders may end in \ */
        out[n++] = start;
    }
    return n;
}

/* GEM drag & drop into our window (from the desktop or another program). */
static void dd_receive(short *msg)
{
    char pipe[] = "U:\\PIPE\\DRAGDROP.AA", reply[DD_EXTSIZE + 1], type[4], skip[64], *data = 0;
    long fd, size, old;
    short hdrlen;
    int tries;
    pipe[17] = (msg[7] >> 8) & 0xff; pipe[18] = msg[7] & 0xff;
    fd = Fopen(pipe, 2);
    if (fd < 0) return;
    old = Psignal(13, 1);
    memset(reply, 0, sizeof reply);
    reply[0] = DD_OK; memcpy(reply + 1, "ARGS", 4);
    Fwrite(fd, sizeof reply, reply);
    for (tries = 0; tries < 8; tries++) {
        int left;
        char c;
        if (Fread(fd, 2, &hdrlen) != 2 || hdrlen < 8) break;
        if (Fread(fd, 4, type) != 4 || Fread(fd, 4, &size) != 4) break;
        for (left = hdrlen - 8; left > 0; left -= 64) Fread(fd, left > 64 ? 64 : left, skip);
        if (!memcmp(type, "ARGS", 4) && size > 0 && size < 16384 && (data = malloc(size + 1)) != 0) {
            c = DD_OK; Fwrite(fd, 1, &c);
            if (Fread(fd, size, data) != size) { free(data); data = 0; }
            else data[size] = 0;
            break;
        }
        c = 2;                              /* DD_EXT: offer something else */
        Fwrite(fd, 1, &c);
    }
    Fclose(fd);
    Psignal(13, old);
    if (data) {
        char *names[64], dest[MAXPATH];
        int n = split_names(data, names, 64);
        log_("DD received", data);
        if (n && drop_target(msg[4], msg[5], 1, dest)) {
            log_("DROP into", dest);
            copy_paths(names, n, (msg[6] & 4) != 0, 0, dest);
        } else if (n) status_message("Drop files on a folder lister.");
        free(data);
    }
}

void drop_files(short x, short y, short k)
{
    short h = wind_find(x, y), owner = -1, d;
    char local[1024], *names;
    if (win >= 0 && h == win) {            /* onto a lister: copy there (Control moves) */
        char dest[MAXPATH];
        if (!drop_target(x, y, 0, dest)) { status_message("Drop files on a folder or on the other lister."); return; }
        log_("DROP into", dest);
        op_copy_to((k & 4) != 0, 0, dest);
        return;
    }
    names = gmem ? gmem + GM_TEXT : local;
    if (!build_names(names, gmem ? GM_ARGS : sizeof local)) return;
    if (multitask && h > 0) wind_get(h, WF_OWNER, &owner, &d, &d, &d);
    if (h > 0 && owner == apid) return;    /* one of our viewer windows */
    if (av_server >= 0 && gmem && !test_force_dd && (h <= 0 || owner == av_server)) {
        short msg[8];
        memset(msg, 0, sizeof msg);
        msg[0] = AV_DRAG_ON_WINDOW; msg[1] = apid; msg[3] = x; msg[4] = y; msg[5] = k;
        put_ptr(msg, 6, names);
        log_("AV_DRAG_ON_WINDOW", names);
        appl_write(av_server, 16, msg);
        return;
    }
    if ((has_mint || has_magic) && h > 0 && owner >= 0 && dd_send(owner, h, x, y, k, names)) return;
    if (!multitask) alertf(1, "[ OK ]", "The TOS desktop can't take|files from programs.|Drop them on a lister.");
    else if (av_server < 0 && h <= 0) alertf(1, "[ OK ]", "No desktop that takes files|is running (TeraDesk, Thing,|Jinnee or MagxDesk do).");
    else alertf(1, "[ OK ]", "That window doesn't take|dropped files.");
}

/* The mouse button is down and the pointer left the lister sideways: drag the
   selection as a box and drop it where the button comes up. */
void drag_files(Lister *l)
{
    short mx, my, b, k, fx, fy, w, h;
    int n = lister_count_sel(l, 0);
    if (!n) return;
    graf_mkstate(&mx, &my, &b, &k);
    if (!(b & 1)) return;
    w = 14 * cw; h = (n > 3 ? 3 : n) * ch + 4;
    status_message(n == 1 ? "Dragging 1 item (Control moves)" : "Dragging the selection (Control moves)");
    graf_mouse(FLAT_HAND, 0);
    graf_dragbox(w, h, mx - w / 2, my - h / 2, 0, 0, scr_w, scr_h, &fx, &fy);
    graf_mkstate(&mx, &my, &b, &k);
    graf_mouse(ARROW, 0);
    status_message(0);
    drop_files(mx, my, k);
}

/* ---- which program opens a file ---- */

/* Exists, without asking GEMDOS about drives that aren't there (TOS would put up
   "insert a disk" or "drive not found" alerts). Floppies are left alone. */
static int exists_quietly(const char *path)
{
    int d;
    if (!path[0] || path[1] != ':') return path_exists(path);
    d = (path[0] | 0x20) - 'a';
    if (d == 'u' - 'a') return (has_mint || has_magic) && path_exists(path);
    if (d < 2 || d > 25 || !(Drvmap() & (1UL << d))) return 0;
    return path_exists(path);
}

static char *read_text(const char *path, long *len)
{
    long fh = Fopen(path, 0), n;
    char *buf;
    if (fh < 0) return 0;
    *len = Fseek(0, fh, 2);
    Fseek(0, fh, 0);
    if (*len < 0 || *len > 200000L || !(buf = malloc(*len + 1))) { Fclose(fh); return 0; }
    n = Fread(fh, *len, buf);
    Fclose(fh);
    if (n < 0) n = 0;
    buf[n] = 0;
    *len = n;
    return buf;
}

static void trim(char *s)
{
    int n = strlen(s), i = 0;
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r')) s[--n] = 0;
    while (s[i] == ' ' || s[i] == '\t') i++;
    if (i) memmove(s, s + i, n - i + 1);
}

/* TeraDesk writes spaces in values as '@' and '@' as "@@". */
static void td_decode(char *s)
{
    char *o = s;
    while (*s) {
        if (*s == '@') { *o++ = s[1] == '@' ? '@' : ' '; s += s[1] == '@' ? 2 : 1; }
        else *o++ = *s++;
    }
    *o = 0;
}

/* teradesk.inf: applications= { app= { path=... doctypes { dtype { mask=*.TGA } } } } */
static int teradesk_lookup(const char *inf, const char *name, char *app)
{
    long len;
    char *buf = read_text(inf, &len), *p, line[MAXPATH], cur[MAXPATH];
    int depth = 0, app_depth = -1, pending_app = 0, found = 0;
    if (!buf) return 0;
    cur[0] = 0;
    for (p = buf; *p && !found; ) {
        int n = 0;
        while (*p && *p != '\n' && n < MAXPATH - 1) line[n++] = *p++;
        while (*p && *p != '\n') p++;
        if (*p) p++;
        line[n] = 0;
        trim(line);
        if (!strcmp(line, "{")) { depth++; if (pending_app) app_depth = depth; pending_app = 0; continue; }
        if (!strcmp(line, "}")) { if (depth == app_depth) { app_depth = -1; cur[0] = 0; } depth--; continue; }
        pending_app = !strcmp(line, "app=") || !strcmp(line, "app");   /* group headers end in '=' */
        if (app_depth < 0) continue;
        if (!strncmp(line, "path=", 5)) { scpy(cur, line + 5, MAXPATH); td_decode(cur); }
        else if (!strncmp(line, "mask=", 5) && *cur) {
            td_decode(line + 5);
            if (glob_any(line + 5, name)) { scpy(app, cur, MAXPATH); found = 1; }
        }
    }
    free(buf);
    return found;
}

static int find_teradesk_inf(char *out)
{
    const char *home = getenv("HOME");
    static const char *places[] = { "U:\\opt\\GEM\\teradesk\\teradesk.inf", "C:\\TERADESK\\TERADESK.INF", 0 };
    int i;
    if (cfg.desktop_inf && *cfg.desktop_inf) {
        scpy(out, cfg.desktop_inf, MAXPATH);
        return exists_quietly(out);
    }
    if (home && *home) {
        char *q;
        scpy(out, (*home == '/' || *home == '\\') ? "U:" : "", MAXPATH);
        scat(out, home, MAXPATH);
        for (q = out; *q; q++) if (*q == '/') *q = '\\';
        path_fix(out);
        scat(out, "teradesk.inf", MAXPATH);
        if (exists_quietly(out)) return 1;
    }
    for (i = 0; places[i]; i++) if (exists_quietly(places[i])) { scpy(out, places[i], MAXPATH); return 1; }
    path_join(out, app_dir, "TERADESK.INF");
    return exists_quietly(out);
}

/* TOS / EmuTOS desktop: "#G 03 FF 000 C:\ZVIEW\ZVIEW.APP@ *.TGA@ @" (installed applications). */
static int tos_line(const char *line, const char *name, char *app)
{
    const char *at1, *s, *at2;
    char data[64], pat[70];
    int n;
    if (line[0] != '#' || !strchr("GFPY", line[1]) || !line[1]) return 0;
    at1 = strchr(line, '@');
    if (!at1) return 0;
    for (s = line + 2; s + 1 < at1 && !(s[0] == ':' && s[1] == '\\'); s++) ;
    if (s + 1 >= at1 || s == line + 2) return 0;      /* "*.PRG@": a program type, not an installed program */
    s--;
    n = at1 - s; if (n >= MAXPATH) return 0;
    memcpy(app, s, n); app[n] = 0; trim(app);
    s = at1 + 1;
    at2 = strchr(s, '@');
    if (!at2 || at2 - s >= (long)sizeof data) return 0;
    memcpy(data, s, at2 - s); data[at2 - s] = 0; trim(data);
    if (!*data) return 0;
    if (!strchr(data, '*') && !strchr(data, '?') && !strchr(data, '.')) { scpy(pat, "*.", sizeof pat); scat(pat, data, sizeof pat); }
    else scpy(pat, data, sizeof pat);
    return glob_any(pat, name);
}

static int tos_lookup(const char *text_, const char *name, char *app)
{
    const char *p = text_;
    char line[MAXPATH];
    while (*p) {
        int n = 0;
        while (*p && *p != '\n' && *p != '\r' && n < MAXPATH - 1) line[n++] = *p++;
        while (*p == '\n' || *p == '\r') p++;
        line[n] = 0;
        if (tos_line(line, name, app)) return 1;
    }
    return 0;
}

static long boot_drive(void) { return *(volatile short *)0x446L; }

static int tos_desktop_app(const char *name, char *app)
{
    static const char *files[] = { "NEWDESK.INF", "DESKTOP.INF", "EMUDESK.INF", 0 };
    char *buf = malloc(8192), path[MAXPATH];
    int i, found = 0;
    if (buf) {                             /* the desktop's own copy, as it is now */
        memset(buf, 0, 8192);
        if (shel_get(buf, 8190) > 0) {
            buf[8190] = 0;
            found = tos_lookup(buf, name, app);
        }
        free(buf);
    }
    if (found) return 1;
    path[0] = 'A' + (char)Supexec(boot_drive); path[1] = ':'; path[2] = '\\'; path[3] = 0;
    if (path[0] < 'C') path[0] = 'C';      /* not the floppy: the desktop's copy covers that */
    for (i = 0; files[i] && !found; i++) {
        long len;
        char *text_;
        path[3] = 0;
        scat(path, files[i], MAXPATH);
        if (exists_quietly(path) && (text_ = read_text(path, &len)) != 0) { found = tos_lookup(text_, name, app); free(text_); }
    }
    return found;
}

int desktop_app_for(const char *path, char *app, int *via_av)
{
    char inf[MAXPATH];
    const char *name = path_base(path);
    *via_av = 0;
    if (find_teradesk_inf(inf) && teradesk_lookup(inf, name, app)) {
        *via_av = av_server >= 0;          /* TeraDesk runs it the way you set it up there */
        log_("TERADESK APP", app);
        return 1;
    }
    if (tos_desktop_app(name, app)) { log_("DESKTOP APP", app); return 1; }
    return 0;
}

/* ---- pictures: zView, unless you set picture_viewer ---- */

static const char pictures[] = "*.TGA;*.GIF;*.JPG;*.JPEG;*.PNG;*.BMP;*.TIF;*.TIFF;*.PI1;*.PI2;*.PI3;*.PC1;*.PC2;*.PC3;"
                               "*.NEO;*.IMG;*.IFF;*.LBM;*.PCX;*.TNY;*.TN1;*.TN2;*.TN3;*.SPU;*.SPC;*.WEBP;*.ICO;*.XIMG";

static int find_zview(char *out)
{
    static const char *places[] = {
        "C:\\ZVIEW\\ZVIEW.APP", "C:\\APPS\\ZVIEW\\ZVIEW.APP", "C:\\GEMAPPS\\ZVIEW\\ZVIEW.APP",
        "C:\\PROGRAMS\\ZVIEW\\ZVIEW.APP", "C:\\GRAPHICS\\ZVIEW\\ZVIEW.APP", "C:\\TOOLS\\ZVIEW\\ZVIEW.APP",
        "U:\\opt\\GEM\\zview\\zview.app", "U:\\opt\\GEM\\ZVIEW\\ZVIEW.APP", 0 };
    static char cached[MAXPATH];
    unsigned long map = Drvmap();
    int i, d;
    if (cfg.picture_viewer && *cfg.picture_viewer) { scpy(out, cfg.picture_viewer, MAXPATH); return exists_quietly(out); }
    if (*cached && exists_quietly(cached)) { scpy(out, cached, MAXPATH); return 1; }
    for (i = 0; places[i]; i++) if (exists_quietly(places[i])) { scpy(cached, places[i], MAXPATH); goto found; }
    for (d = 2; d < 16; d++) {             /* X:\ZVIEW\ZVIEW.APP on any hard disk partition */
        char p[24] = "C:\\ZVIEW\\ZVIEW.APP";
        if (!(map & (1UL << d))) continue;
        p[0] = 'A' + d;
        if (exists_quietly(p)) { scpy(cached, p, MAXPATH); goto found; }
    }
    {                                      /* next to Files' own folder */
        char dir[MAXPATH];
        scpy(dir, app_dir, MAXPATH);
        if (strlen(dir) > 3) { dir[strlen(dir) - 1] = 0; path_dir(dir, dir); }
        path_join(cached, dir, "ZVIEW\\ZVIEW.APP");
        if (exists_quietly(cached)) goto found;
    }
    cached[0] = 0;
    return 0;
found:
    scpy(out, cached, MAXPATH);
    return 1;
}

static void quote_arg(char *out, const char *path)
{
    if (strchr(path, ' ')) { scpy(out, "'", MAXPATH); scat(out, path, MAXPATH); scat(out, "'", MAXPATH); }
    else scpy(out, path, MAXPATH);
}

int looks_like_text(const char *path)
{
    unsigned char buf[2048];
    long fh = Fopen(path, 0), n, i, odd = 0;
    if (fh < 0) return 1;                  /* let the viewer say what's wrong */
    n = Fread(fh, sizeof buf, buf);
    Fclose(fh);
    for (i = 0; i < n; i++) {
        unsigned char c = buf[i];
        if (c == 0) return 0;
        if (c < 32 && c != 9 && c != 10 && c != 13 && c != 12 && c != 26 && c != 27) odd++;
    }
    return odd * 20 <= n;                  /* a few stray control codes are fine */
}

/* "*.TGA", or the whole name for files without an extension. */
static void type_pattern(const char *name, char *out)
{
    const char *dot = strrchr(name, '.');
    if (dot && dot != name && dot[1]) { scpy(out, "*", 32); scat(out, dot, 32); }
    else scpy(out, name, 32);
    for (; *out; out++) if (*out >= 'a' && *out <= 'z') *out -= 32;   /* as FILES.CFG writes them */
}

static void remember_program(const char *pattern, const char *prog)
{
    long fh = Fopen(cfg_path, 1);
    char text_[MAXPATH * 2 + 120];
    if (fh < 0) { alertf(1, "[ OK ]", "Can't add it to|%s", cfg_path); return; }
    Fseek(0, fh, 2);
    scpy(text_, "\r\n[[filetype]]\r\nname = '", sizeof text_);
    scat(text_, pattern[0] == '*' ? pattern + 2 : pattern, sizeof text_);
    scat(text_, " files'\r\nmatch = '", sizeof text_); scat(text_, pattern, sizeof text_);
    scat(text_, "'\r\nopen = '", sizeof text_); scat(text_, prog, sizeof text_);
    scat(text_, " {f}'\r\n", sizeof text_);
    Fwrite(fh, strlen(text_), text_);
    Fclose(fh);
    config_load();
    layout();
    redraw_all();
    log_("REMEMBERED", pattern);
}

static int pick_program(const char *pattern, char *prog)
{
    char path[MAXPATH], file[MAXPATH], title[48];
    short button = 0;
#ifdef FILES_TEST
    (void)path; (void)file; (void)button;
    scpy(title, "PICK program for ", sizeof title); scat(title, pattern, sizeof title);
    nf_print(title);
    return test_answer(prog, MAXPATH - 1) && *prog;
#else
    if (find_zview(path) && glob_any(pictures, pattern + 1)) { path_dir(path, path); }
    else scpy(path, app_dir, MAXPATH);
    scat(path, "*.*", MAXPATH);
    file[0] = 0;
    scpy(title, "Program for ", sizeof title); scat(title, pattern, sizeof title);
    if (!fsel_exinput(path, file, &button, title) || !button || !*file) return 0;
    {
        char *slash = strrchr(path, '\\');
        if (slash) slash[1] = 0;
        path_join(prog, path, file);
    }
    return path_exists(prog);
#endif
}

static void launch_with(const char *prog, const char *file)
{
    char arg[MAXPATH];
    quote_arg(arg, file);
    if (va_start_running(prog, arg)) return;
    run_program(prog, arg, RUN_NORMAL);
}

/* Nothing in FILES.CFG claims the file: the desktop's program for it, zView for
   pictures, the text viewer for text, and otherwise ask. */
void open_file(const char *path)
{
    char app[MAXPATH], pattern[32], prog[MAXPATH], text_[MAXPATH];
    const char *buttons[5];
    int via_av, n = 0, choice, b_text, b_hex, b_desk = -1, b_pick;
    if (desktop_app_for(path, app, &via_av)) {
        if (via_av && av_start_program(path, 0)) return;
        launch_with(app, path);
        return;
    }
    if (glob_any(pictures, path_base(path))) {
        if (multitask && appl_find("ZVIEW   ") >= 0) { launch_with("ZVIEW.APP", path); return; }
        if (find_zview(app)) { log_("ZVIEW", app); launch_with(app, path); return; }
    }
    if (looks_like_text(path)) { viewer_open(path, 0); return; }
    type_pattern(path_base(path), pattern);
    b_pick = ++n; buttons[n - 1] = "Choose Program...";
    b_text = ++n; buttons[n - 1] = "Text";
    b_hex = ++n; buttons[n - 1] = "Hex";
    if (av_server >= 0) { b_desk = ++n; buttons[n - 1] = "Desktop"; }
    buttons[n++] = "Cancel";
    scpy(text_, "No program is set up for ", sizeof text_);
    scat(text_, pattern, sizeof text_);
    scat(text_, pattern[0] == '*' ? " files.|" : ".|", sizeof text_);
    scat(text_, path_base(path), sizeof text_);
    if (glob_any(pictures, path_base(path))) scat(text_, "||zView isn't installed where Files|looks; set picture_viewer in FILES.CFG.", sizeof text_);
    choice = choose(text_, buttons, n, b_pick);
    if (choice == b_text) viewer_open(path, 0);
    else if (choice == b_hex) viewer_open(path, 1);
    else if (choice == b_desk) av_start_program(path, 0);
    else if (choice == b_pick && pick_program(pattern, prog)) {
        static const char *again[] = { "Always", "Just Once", "Cancel" };
        scpy(text_, "Open ", sizeof text_); scat(text_, pattern, sizeof text_);
        scat(text_, " files with|", sizeof text_); scat(text_, path_base(prog), sizeof text_);
        scat(text_, " from now on?", sizeof text_);
        choice = choose(text_, again, 3, 1);
        if (choice == 3) return;
        if (choice == 1) remember_program(pattern, prog);
        launch_with(prog, path);
    }
}
