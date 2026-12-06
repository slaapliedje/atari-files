/* Commands: built-ins by name, anything else is a program plus arguments. */
#include "files.h"

extern int quit_requested;
extern OBJECT *menu_tree;
void window_open(void);
void window_close(void);

/* A filetype action works on one file, whatever is selected. */
static const char *only_path;

/* Full paths of the SOURCE selection, or the cursor entry if nothing's selected. */
int selected_paths(char ***out)
{
    Lister *l = SRC;
    int i, n = 0, count = lister_count_sel(l, 0);
    char **paths;
    if (only_path) {
        paths = malloc(sizeof(char *));
        paths[0] = sdup(only_path);
        *out = paths;
        return 1;
    }
    if (!count && l->cursor < l->n && !l->e[l->cursor].up) count = 1;
    paths = malloc((count + 1) * sizeof(char *));
    for (i = 0; i < l->n && n < count; i++) {
        if (l->e[i].sel || (!lister_count_sel(l, 0) && i == l->cursor)) {
            char full[MAXPATH];
            lister_full_path(l, &l->e[i], full);
            paths[n++] = sdup(full);
        }
    }
    *out = paths;
    return n;
}

void free_paths(char **paths, int n)
{
    int i;
    for (i = 0; i < n; i++) free(paths[i]);
    free(paths);
}

static void append_word(char *out, const char *word, int size)
{
    if (strchr(word, ' ')) { scat(out, "\"", size); scat(out, word, size); scat(out, "\"", size); }
    else scat(out, word, size);
}

/* Expands one invocation. `each` is the file for {f}/{o}. Returns 0 if cancelled. */
static int expand(const char *t, const char *each, char **all, int nall, char *out, int size)
{
    out[0] = 0;
    while (*t) {
        if (t[0] == '{' && t[1] && t[2] == '}') {
            char c = t[1];
            int i;
            char dir[MAXPATH];
            if (c == 'f' && each) append_word(out, each, size);
            else if (c == 'o' && each) append_word(out, path_base(each), size);
            else if (c == 'F' || c == 'O')
                for (i = 0; i < nall; i++) {
                    if (i) scat(out, " ", size);
                    append_word(out, c == 'F' ? all[i] : path_base(all[i]), size);
                }
            else if (c == 's' || c == 'd') {
                scpy(dir, c == 's' ? SRC->path : DST->path, MAXPATH);
                if (strlen(dir) > 3) dir[strlen(dir) - 1] = 0;  /* no trailing \ except roots */
                append_word(out, dir, size);
            }
            t += 3;
        } else if (!strncmp(t, "{Rs:", 4)) {
            char label[80], answer[MAXPATH];
            const char *end = strchr(t, '}'), *colon;
            int len;
            if (!end) return 0;
            len = end - (t + 4);
            if (len > 79) len = 79;
            memcpy(label, t + 4, len); label[len] = 0;
            answer[0] = 0;
            colon = strchr(label, ':');
            if (colon) { scpy(answer, colon + 1, MAXPATH); label[colon - label] = 0; }
            if (!prompt(label, "", answer, 60)) return 0;
            scat(out, answer, size);
            t = end + 1;
        } else {
            int len = strlen(out);
            if (len < size - 1) { out[len] = *t; out[len + 1] = 0; }
            t++;
        }
    }
    return 1;
}

static int uses_each(const char *t) { return strstr(t, "{f}") || strstr(t, "{o}"); }

/* ---- built-ins ---- */

static void reload_both(void)
{
    lister_reload(&listers[0]);
    lister_reload(&listers[1]);
    redraw_lister(&listers[0]);
    redraw_lister(&listers[1]);
    redraw_status();
}

static void go_path(const char *path)
{
    char p[MAXPATH];
    scpy(p, path, MAXPATH);
    if (!*p && !prompt("Go to folder", "", (scpy(p, SRC->path, MAXPATH), p), 60)) return;
    if (!*p) return;
    if (p[1] == ':' && !p[2]) scat(p, "\\", MAXPATH);
    if (!path_is_dir(p)) { alertf(1, "[ OK ]", "No such folder:|%s", p); return; }
    if (lister_load(SRC, p)) SRC->top = SRC->cursor = 0;
    redraw_lister(SRC);
    redraw_status();
}

static void each_file(void (*fn)(const char *, int), int flag)
{
    char **paths;
    int n = selected_paths(&paths), i;
    for (i = 0; i < n; i++) if (!path_is_dir(paths[i])) fn(paths[i], flag);
    free_paths(paths, n);
}

static void read_file(const char *path, int hex) { viewer_open(path, hex); }

static void edit_file(const char *path, int unused)
{
    (void)unused;
    if (cfg.editor && *cfg.editor) run_program(cfg.editor, path, RUN_NORMAL);
    else viewer_open(path, 0);
}

static void run_file(const char *path, int unused)
{
    char args[MAXPATH] = "";
    (void)unused;
    if (glob_any("*.TTP;*.GTP", path) && !prompt("Parameters", path_base(path), args, 60)) return;
    run_program(path, args, RUN_NORMAL);
}

static int builtin(const char *name, const char *arg)
{
    Lister *l = SRC;
    if (!istrcmp(name, "copy")) op_copy(0, 0);
    else if (!istrcmp(name, "copyas")) op_copy(0, *arg ? arg : "?");
    else if (!istrcmp(name, "move")) op_copy(1, 0);
    else if (!istrcmp(name, "moveas")) op_copy(1, *arg ? arg : "?");
    else if (!istrcmp(name, "delete")) op_delete();
    else if (!istrcmp(name, "rename")) op_rename();
    else if (!istrcmp(name, "makedir")) op_makedir(arg);
    else if (!istrcmp(name, "read")) each_file(read_file, 0);
    else if (!istrcmp(name, "hex")) each_file(read_file, 1);
    else if (!istrcmp(name, "edit")) each_file(edit_file, 0);
    else if (!istrcmp(name, "run")) each_file(run_file, 0);
    else if (!istrcmp(name, "info")) op_info();
    else if (!istrcmp(name, "sort")) op_sort(arg);
    else if (!istrcmp(name, "savelist")) op_save_list(arg);
    else if (!istrcmp(name, "attrib")) op_attrib();
    else if (!istrcmp(name, "touch")) op_touch(arg);
    else if (!istrcmp(name, "find")) find_files();
    else if (!istrcmp(name, "locate")) locate();
    else if (!istrcmp(name, "compare")) compare_listers();
    else if (!istrcmp(name, "comparefiles")) compare_files();
    else if (!istrcmp(name, "sync")) sync_folders();
    else if (!istrcmp(name, "select") || !istrcmp(name, "deselect")) {
        lister_select_glob(l, *arg ? arg : "*", !istrcmp(name, "select"));
        redraw_lister(l); redraw_status();
    } else if (!istrcmp(name, "all") || !istrcmp(name, "none") || !istrcmp(name, "invert")) {
        int i;
        for (i = 0; i < l->n; i++) if (!l->e[i].up)
            l->e[i].sel = !istrcmp(name, "all") ? 1 : !istrcmp(name, "none") ? 0 : !l->e[i].sel;
        redraw_lister(l); redraw_status();
    } else if (!istrcmp(name, "parent")) lister_parent(l);
    else if (!istrcmp(name, "root")) {
        char root[4] = "C:\\";
        if (l->mode == L_DRIVES) return 1;
        root[0] = l->path[0];
        if (lister_load(l, root)) l->top = l->cursor = 0;
        redraw_lister(l); redraw_status();
    } else if (!istrcmp(name, "drives")) { lister_drives(l); redraw_lister(l); redraw_status(); }
    else if (!istrcmp(name, "swap")) {
        Lister tmp = listers[0];
        GRECT a = listers[0].path_r, b = listers[0].list_r, c = listers[0].bar_r;
        listers[0] = listers[1]; listers[1] = tmp;
        listers[1].path_r = listers[0].path_r; listers[1].list_r = listers[0].list_r; listers[1].bar_r = listers[0].bar_r;
        listers[0].path_r = a; listers[0].list_r = b; listers[0].bar_r = c;
        redraw_lister(&listers[0]); redraw_lister(&listers[1]); redraw_status();
    } else if (!istrcmp(name, "samedir")) {
        if (l->mode == L_DIR && lister_load(DST, l->path)) DST->top = DST->cursor = 0;
        redraw_lister(DST);
    } else if (!istrcmp(name, "refresh")) reload_both();
    else if (!istrcmp(name, "go")) go_path(arg);
    else if (!istrcmp(name, "reload")) {
        config_load();
        layout();
        redraw_all();
    } else if (!istrcmp(name, "quit")) quit_requested = 1;
    else return 0;
    return 1;
}

/* ---- running ---- */

static int is_builtin_name(const char *word)
{
    static const char *names[] = { "copy", "copyas", "move", "moveas", "delete", "rename", "makedir",
        "read", "hex", "edit", "run", "info", "find", "locate", "compare", "comparefiles", "sync", "select", "deselect",
        "all", "none", "invert", "parent", "root", "drives", "swap", "samedir", "refresh", "go", "reload", "quit",
        "sort", "savelist", "attrib", "touch", 0 };
    int i;
    for (i = 0; names[i]; i++) if (!istrcmp(word, names[i])) return 1;
    return 0;
}

void run_command(const char *command, int run)
{
    char word[MAXPATH], line[512];
    const char *p = command, *rest;
    int n = 0;
    while (*p == ' ') p++;
    while (*p && *p != ' ' && n < MAXPATH - 1) word[n++] = *p++;
    word[n] = 0;
    while (*p == ' ') p++;
    rest = p;
    if (!n) return;
#ifdef FILES_TEST
    { char t[300]; scpy(t, "RUN ", sizeof t); scat(t, command, sizeof t); nf_print(t); }
#endif
    if (is_builtin_name(word)) {
        char **paths;
        int count = 0;
        if (strchr(rest, '{')) count = selected_paths(&paths);
        if (!strchr(rest, '{')) builtin(word, rest);
        else if (expand(rest, count ? paths[0] : 0, paths, count, line, sizeof line)) builtin(word, line);
        if (strchr(rest, '{')) free_paths(paths, count);
        return;
    }
    /* A program: the first word, then its arguments. */
    {
        char **paths;
        int count = selected_paths(&paths), i;
        if (uses_each(rest)) {
            for (i = 0; i < count; i++)
                if (expand(rest, paths[i], paths, count, line, sizeof line)) run_program(word, line, run);
                else break;
        } else if (expand(rest, 0, paths, count, line, sizeof line)) run_program(word, line, run);
        free_paths(paths, count);
    }
}

void run_builtin_or_program(const char *full, int run, Lister *l, int row)
{
    Filetype *t = filetype_for(path_base(full));
    (void)l; (void)row;
    only_path = full;
    if (t && t->open && *t->open) run_command(t->open, run);
    else open_file(full);        /* the desktop's program, zView, the viewer, or ask */
    only_path = 0;
}

int key_command(short key, short kstate)
{
    unsigned short scan = (key >> 8) & 0xff, mods = 0;
    int i;
    if (kstate & 3) mods |= 3;
    if (kstate & 4) mods |= 4;
    if (kstate & 8) mods |= 8;
    for (i = 0; i < cfg.nbuttons; i++) {
        Command *c = &cfg.buttons[i];
        if (c->keycode && c->keycode == scan && c->keymods == mods) {
            bank_flash(i);
            if (c->command) run_command(c->command, c->run);
            return 1;
        }
    }
    for (i = 0; i < cfg.nhotkeys; i++) {
        Command *c = &cfg.hotkeys[i];
        if (c->keycode && c->keycode == scan && c->keymods == mods && c->command) {
            run_command(c->command, c->run);
            return 1;
        }
    }
    return 0;
}

/* ---- launching programs ---- */

static void set_dir(const char *path)
{
    char p[MAXPATH];
    if (!path[0] || path[1] != ':') return;
    Dsetdrv((path[0] & 0x1f) - 1);
    scpy(p, path + 2, MAXPATH);
    if (strlen(p) > 1 && p[strlen(p) - 1] == '\\') p[strlen(p) - 1] = 0;
    Dsetpath(p[0] ? p : "\\");
}

int run_program(const char *prog, const char *args, int run)
{
    char tail[128];
    int gem = glob_any("*.PRG;*.APP;*.GTP;*.ACX", prog), len = strlen(args);
    long r;
    if (len > 124) {
        alertf(1, "[ OK ]", "Too many arguments for|%s|(TOS allows 124 characters)", path_base(prog));
        return 0;
    }
    tail[0] = len;
    strcpy(tail + 1, args);
    /* GEM programs start in their own folder, as from the desktop (they load their
       .RSC from there); command-line tools in SOURCE's, for relative names. */
    if (!gem && SRC->mode == L_DIR) set_dir(SRC->path);
    else if (strchr(prog, '\\')) { char dir[MAXPATH]; path_dir(dir, prog); set_dir(dir); }
#ifdef FILES_TEST
    { char t[300]; scpy(t, "EXEC ", sizeof t); scat(t, prog, sizeof t); scat(t, " ", sizeof t); scat(t, args, sizeof t); nf_print(t); }
    if (run != RUN_OUTPUT && !test_real_exec) return 1;
#endif
    if (multitask && run == RUN_NORMAL) {
        r = shel_write(1, gem, has_magic ? SHW_PARALLEL : 1, prog, tail);
        if (r == 0) alertf(1, "[ OK ]", "Couldn't start|%s", prog);
        return r != 0;
    }
    if (run == RUN_OUTPUT) {
        char out[MAXPATH];
        long fh, saved1, saved2;
        path_join(out, app_dir, "FILESOUT.TXT");
        fh = Fcreate(out, 0);
        if (fh < 0) { alertf(1, "[ OK ]", "Can't create|%s", out); return 0; }
        saved1 = Fdup(1); saved2 = Fdup(2);
        Fforce(1, fh); Fforce(2, fh);
        graf_mouse(BUSYBEE, 0);
        r = Pexec(0, prog, tail, 0);
        Fforce(1, saved1); Fforce(2, saved2);
        Fclose(saved1); Fclose(saved2); Fclose(fh);
        graf_mouse(ARROW, 0);
        if (r < 0) { alertf(1, "[ OK ]", "Couldn't run|%s|(error %ld)", prog, r); return 0; }
        viewer_open(out, 0);
        reload_both();
        return 1;
    }
    /* Single-tasking TOS: hand the screen over, then take it back. */
    viewer_close_all();
    cmpview_hide();
    window_close();
    menu_bar(menu_tree, 0);
    if (!gem) {
        graf_mouse(M_OFF, 0);
        Cconws("\033E\033e");
    }
    r = Pexec(0, prog, tail, 0);
    if (!gem) {
        if (run == RUN_WAIT || r != 0) { Cconws("\r\n-- press a key --"); Cnecin(); }
        Cconws("\033f");
        graf_mouse(M_ON, 0);
    }
    graf_mouse(ARROW, 0);
    menu_bar(menu_tree, 1);
    form_dial(FMD_FINISH, 0, 0, 0, 0, desk_x, desk_y, desk_w, desk_h);
    window_open();
    cmpview_show();
    reload_both();
    if (r < 0) alertf(1, "[ OK ]", "Couldn't run|%s|(error %ld)", prog, r);
    return r >= 0;
}
