/* FILES.CFG: the same TOML layout as Files on the Mac, parsed by a small subset parser. */
#include "files.h"

Config cfg;
char cfg_path[MAXPATH];

static const char default_config[] =
"# Files configuration. Saved changes take effect after Tools > Reload Config.\n"
"# Paths with backslashes go in 'single quotes' (TOML treats \\ in \"double\"\n"
"# quotes as an escape).\n"
"\n"
"[general]\n"
"confirm_delete = true\n"
"confirm_copy = false     # ask before copying or moving\n"
"copy_dates = true        # copies keep the original file dates\n"
"show_hidden = false      # hidden and system files\n"
"editor = ''              # e.g. 'C:\\EVEREST\\EVEREST.PRG'; Edit uses Read if empty (Compare's Edit tries .TXT's program first)\n"
"parent_entry = true      # a '..' row at the top of each folder\n"
"picture_viewer = ''      # e.g. 'C:\\ZVIEW\\ZVIEW.APP'; empty: Files looks for zView\n"
"desktop_inf = ''         # your desktop's settings, if Files doesn't find them:\n"
"                         # teradesk.inf, thing.inf, NEODESK?.INF, APPLICAT.DAT, JINNEE.INF or NEWDESK.INF\n"
"\n"
"[bank]\n"
"columns = 8\n"
"\n"
"# Buttons: left click runs `command`, right click runs `right`.\n"
"# Commands are built-ins (below) or a program followed by its arguments:\n"
"#   command = 'C:\\BIN\\LHARC.TTP x {f}'\n"
"# Placeholders: {f} each selected file (runs once per file), {F} all of them,\n"
"#   {o} / {O} names without folders, {s} SOURCE folder, {d} DEST folder,\n"
"#   {Rs:Prompt} asks for a value.\n"
"# run = 'output' shows what a TOS/TTP program printed; 'wait' waits for a key.\n"
"#\n"
"# Built-ins: Copy CopyAs Move MoveAs Delete Rename MakeDir Read Hex Edit Run\n"
"#   Info Find Locate Compare CompareFiles Sync Select Deselect All None Invert Parent Root\n"
"#   Drives Swap SameDir Refresh Go <path> Reload Quit\n"
"#   Sort [name|size|date|type|folder]  SaveList [path]  Attrib  Touch [YYYY-MM-DD HH:MM]\n"
"\n"
"[[button]]\n"
"label = 'Copy'\n"
"command = 'Copy'\n"
"right = 'CopyAs'\n"
"key = 'F5'\n"
"\n"
"[[button]]\n"
"label = 'Move'\n"
"command = 'Move'\n"
"right = 'MoveAs'\n"
"key = 'F6'\n"
"\n"
"[[button]]\n"
"label = 'Delete'\n"
"command = 'Delete'\n"
"key = 'F8'\n"
"\n"
"[[button]]\n"
"label = 'Rename'\n"
"command = 'Rename'\n"
"key = 'F2'\n"
"\n"
"[[button]]\n"
"label = 'MakeDir'\n"
"command = 'MakeDir'\n"
"key = 'F7'\n"
"\n"
"[[button]]\n"
"label = 'Read'\n"
"command = 'Read'\n"
"right = 'Hex'\n"
"key = 'F3'\n"
"\n"
"[[button]]\n"
"label = 'Info'\n"
"command = 'Info'\n"
"key = 'ctrl+I'\n"
"\n"
"[[button]]\n"
"label = 'Find'\n"
"command = 'Find'\n"
"right = 'Locate'\n"
"key = 'ctrl+F'\n"
"\n"
"[[button]]\n"
"label = 'All'\n"
"command = 'All'\n"
"right = 'None'\n"
"key = 'ctrl+A'\n"
"\n"
"[[button]]\n"
"label = 'Select'\n"
"command = 'Select {Rs:Select files matching:*.*}'\n"
"right = 'Deselect {Rs:Deselect files matching:*.*}'\n"
"key = 'ctrl+S'\n"
"\n"
"[[button]]\n"
"label = 'Invert'\n"
"command = 'Invert'\n"
"\n"
"[[button]]\n"
"label = 'Parent'\n"
"command = 'Parent'\n"
"right = 'Root'\n"
"\n"
"[[button]]\n"
"label = 'Swap'\n"
"command = 'Swap'\n"
"right = 'SameDir'\n"
"key = 'ctrl+U'\n"
"\n"
"[[button]]\n"
"label = 'Compare'\n"
"command = 'Compare'\n"
"right = 'Sync'\n"
"key = 'F9'\n"
"\n"
"[[button]]\n"
"label = 'Run'\n"
"command = 'Run'\n"
"right = 'Edit'\n"
"\n"
"[[button]]\n"
"label = 'Drives'\n"
"command = 'Drives'\n"
"right = 'Refresh'\n"
"key = 'F10'\n"
"\n"
"[[hotkey]]\n"
"command = 'Sync'\n"
"key = 'shift+F9'\n"
"\n"
"[[hotkey]]\n"
"command = 'Hex'\n"
"key = 'shift+F3'\n"
"\n"
"[[hotkey]]\n"
"command = 'CopyAs'\n"
"key = 'shift+F5'\n"
"\n"
"[[hotkey]]\n"
"command = 'MoveAs'\n"
"key = 'shift+F6'\n"
"\n"
"# Filetypes: what Return or a double-click does with a file. First match wins.\n"
"# Other files open with the program your desktop (TeraDesk, TOS) assigns to them,\n"
"# pictures with zView, text in the viewer; for anything else Files asks, and can\n"
"# add the program you choose here.\n"
"\n"
"[[filetype]]\n"
"name = 'Programs'\n"
"match = ['*.PRG', '*.APP', '*.TOS', '*.TTP', '*.GTP', '*.ACX']\n"
"open = 'Run'\n"
"\n"
"[[filetype]]\n"
"name = 'Text'\n"
"match = ['*.TXT', '*.DOC', '*.ME', '*.NFO', '*.ASC', 'READ*', '*.C', '*.H', '*.S', '*.INF', '*.CFG']\n"
"open = 'Read'\n"
"\n"
"# Examples for programs you may have:\n"
"# [[filetype]]\n"
"# name = 'LHarc archives'\n"
"# match = '*.LZH'\n"
"# open = 'C:\\BIN\\LHARC.TTP x {f} {d}\\'\n"
"#\n"
"# [[filetype]]\n"
"# name = 'Pictures'\n"
"# match = ['*.PI?', '*.NEO', '*.IMG', '*.GIF']\n"
"# open = 'C:\\ZVIEW\\ZVIEW.APP {f}'\n";

/* ---- parser ---- */

static int line_no;
static const char *error;

static void skip_ws(const char **p) { while (**p == ' ' || **p == '\t') (*p)++; }

static char *parse_string(const char **p)
{
    char buf[MAXPATH];
    int n = 0;
    char q = **p;
    (*p)++;
    while (**p && **p != q && **p != '\n') {
        char c = *(*p)++;
        if (q == '"' && c == '\\' && **p) {
            char e = *(*p)++;
            if (e == 'n') c = '\n'; else if (e == 't') c = '\t';
            else if (e == '"' || e == '\\') c = e;
            else { if (n < MAXPATH - 1) buf[n++] = '\\'; c = e; }  /* forgiving: keep it */
        }
        if (n < MAXPATH - 1) buf[n++] = c;
    }
    if (**p != q) { error = "unterminated string"; return 0; }
    (*p)++;
    buf[n] = 0;
    return sdup(buf);
}

typedef struct { int kind; char *s; long n; char **list; int count; } Value;
enum { V_NONE, V_STR, V_NUM, V_BOOL, V_LIST };

static int parse_value(const char **p, Value *v)
{
    memset(v, 0, sizeof *v);
    skip_ws(p);
    if (**p == '"' || **p == '\'') { v->kind = V_STR; v->s = parse_string(p); return v->s != 0; }
    if (!strncmp(*p, "true", 4)) { v->kind = V_BOOL; v->n = 1; *p += 4; return 1; }
    if (!strncmp(*p, "false", 5)) { v->kind = V_BOOL; v->n = 0; *p += 5; return 1; }
    if ((**p >= '0' && **p <= '9') || **p == '-') {
        int neg = **p == '-';
        if (neg) (*p)++;
        v->kind = V_NUM;
        while (**p >= '0' && **p <= '9') v->n = v->n * 10 + *(*p)++ - '0';
        if (neg) v->n = -v->n;
        return 1;
    }
    if (**p == '[') {
        (*p)++;
        v->kind = V_LIST;
        v->list = malloc(32 * sizeof(char *));
        for (;;) {
            skip_ws(p);
            if (**p == ']') { (*p)++; return 1; }
            if (**p != '"' && **p != '\'') { error = "lists hold strings, on one line"; return 0; }
            if (v->count < 32) v->list[v->count++] = parse_string(p);
            if (error) return 0;
            skip_ws(p);
            if (**p == ',') (*p)++;
        }
    }
    error = "expected a value";
    return 0;
}

static void *grow(void *array, int count, int size)
{
    return realloc(array, (count + 1) * size);
}

static int key_scan(int ascii)
{
    _KEYTAB *t = Keytbl((void *)-1, (void *)-1, (void *)-1);
    int i;
    if (ascii >= 'A' && ascii <= 'Z') ascii += 32;
    for (i = 0; i < 128; i++) if ((unsigned char)t->unshift[i] == ascii) return i;
    return 0;
}

/* "F5", "shift+F8", "ctrl+X", "alt+Q", "Help", "Undo" */
int parse_key(const char *text, unsigned short *code, unsigned short *mods)
{
    unsigned short m = 0;
    const char *p = text;
    *code = 0;
    for (;;) {
        if (!istrcmp_prefix(p, "shift+")) { m |= 3; p += 6; }
        else if (!istrcmp_prefix(p, "ctrl+")) { m |= 4; p += 5; }
        else if (!istrcmp_prefix(p, "alt+")) { m |= 8; p += 4; }
        else break;
    }
    if ((p[0] == 'F' || p[0] == 'f') && p[1] >= '1' && p[1] <= '9') {
        int n = atoi(p + 1);
        if (n < 1 || n > 10) return 0;
        *code = (m & 3) ? 0x54 + n - 1 : 0x3B + n - 1;
    } else if (!istrcmp(p, "help")) *code = 0x62;
    else if (!istrcmp(p, "undo")) *code = 0x61;
    else if (!istrcmp(p, "insert")) *code = 0x52;
    else if (!istrcmp(p, "home")) *code = 0x47;
    else if (!istrcmp(p, "delete")) *code = 0x53;
    else if (p[0] && !p[1]) *code = key_scan((unsigned char)p[0]);
    *mods = m;
    return *code != 0;
}

static void apply(int table, void *item, const char *key, Value *v)
{
    if (table == 1) {           /* [general] */
        int b = v->kind == V_BOOL ? (int)v->n : 0;
        if (!strcmp(key, "confirm_delete")) cfg.confirm_delete = b;
        else if (!strcmp(key, "confirm_copy")) cfg.confirm_copy = b;
        else if (!strcmp(key, "copy_dates")) cfg.copy_dates = b;
        else if (!strcmp(key, "show_hidden")) cfg.show_hidden = b;
        else if (!strcmp(key, "editor") && v->kind == V_STR) cfg.editor = v->s;
        else if (!strcmp(key, "parent_entry")) cfg.parent_entry = b;
        else if (!strcmp(key, "picture_viewer") && v->kind == V_STR) cfg.picture_viewer = v->s;
        else if (!strcmp(key, "desktop_inf") && v->kind == V_STR) cfg.desktop_inf = v->s;
    } else if (table == 2) {    /* [bank] */
        if (!strcmp(key, "columns") && v->kind == V_NUM) cfg.columns = v->n;
    } else if (table == 3 || table == 4) {  /* [[button]] [[hotkey]] */
        Command *c = item;
        if (v->kind != V_STR) return;
        if (!strcmp(key, "label")) c->label = v->s;
        else if (!strcmp(key, "command")) c->command = v->s;
        else if (!strcmp(key, "right")) c->right = v->s;
        else if (!strcmp(key, "key")) c->key = v->s;
        else if (!strcmp(key, "run")) c->run = !strcmp(v->s, "output") ? RUN_OUTPUT : !strcmp(v->s, "wait") ? RUN_WAIT : RUN_NORMAL;
    } else if (table == 5) {    /* [[filetype]] */
        Filetype *t = item;
        if (!strcmp(key, "name") && v->kind == V_STR) t->name = v->s;
        else if (!strcmp(key, "open") && v->kind == V_STR) t->open = v->s;
        else if (!strcmp(key, "match")) {
            if (v->kind == V_STR) { t->globs = malloc(sizeof(char *)); t->globs[0] = v->s; t->nglobs = 1; }
            else if (v->kind == V_LIST) { t->globs = v->list; t->nglobs = v->count; }
        }
    }
}

static int parse(const char *text_)
{
    const char *p = text_;
    int table = 0;
    void *item = 0;
    line_no = 1;
    error = 0;
    memset(&cfg, 0, sizeof cfg);
    cfg.confirm_delete = 1; cfg.copy_dates = 1; cfg.columns = 8; cfg.editor = ""; cfg.parent_entry = 1;
    while (*p) {
        skip_ws(&p);
        if (*p == '#' || *p == '\r' || *p == '\n' || !*p) {
        } else if (p[0] == '[' && p[1] == '[') {
            const char *name = p + 2;
            if (!strncmp(name, "button]]", 8)) {
                cfg.buttons = grow(cfg.buttons, cfg.nbuttons, sizeof(Command));
                item = &cfg.buttons[cfg.nbuttons++]; table = 3;
            } else if (!strncmp(name, "hotkey]]", 8)) {
                cfg.hotkeys = grow(cfg.hotkeys, cfg.nhotkeys, sizeof(Command));
                item = &cfg.hotkeys[cfg.nhotkeys++]; table = 4;
            } else if (!strncmp(name, "filetype]]", 10)) {
                cfg.types = grow(cfg.types, cfg.ntypes, sizeof(Filetype));
                item = &cfg.types[cfg.ntypes++]; table = 5;
            } else { error = "unknown [[table]]"; return 0; }
            memset(item, 0, table == 5 ? sizeof(Filetype) : sizeof(Command));
        } else if (*p == '[') {
            if (!strncmp(p, "[general]", 9)) table = 1;
            else if (!strncmp(p, "[bank]", 6)) table = 2;
            else { error = "unknown [table]"; return 0; }
        } else {
            char key[32];
            int n = 0;
            Value v;
            while ((*p >= 'a' && *p <= 'z') || *p == '_' || (*p >= '0' && *p <= '9')) { if (n < 31) key[n++] = *p; p++; }
            key[n] = 0;
            skip_ws(&p);
            if (!n || *p != '=') { error = "expected key = value"; return 0; }
            p++;
            if (!parse_value(&p, &v)) return 0;
            apply(table, item, key, &v);
            skip_ws(&p);
            if (*p && *p != '#' && *p != '\r' && *p != '\n') { error = "unexpected text after value"; return 0; }
        }
        while (*p && *p != '\n') p++;
        if (*p == '\n') { p++; line_no++; }
    }
    {
        int i;
        for (i = 0; i < cfg.nbuttons; i++) {
            Command *c = &cfg.buttons[i];
            if (!c->label) c->label = c->command ? c->command : "?";
            if (c->key) parse_key(c->key, &c->keycode, &c->keymods);
        }
        for (i = 0; i < cfg.nhotkeys; i++)
            if (cfg.hotkeys[i].key) parse_key(cfg.hotkeys[i].key, &cfg.hotkeys[i].keycode, &cfg.hotkeys[i].keymods);
    }
    return 1;
}

static char *read_file(const char *path, long *size)
{
    long fh = Fopen(path, 0), len;
    char *buf;
    if (fh < 0) return 0;
    len = Fseek(0, fh, 2);
    Fseek(0, fh, 0);
    buf = malloc(len + 1);
    if (buf) { len = Fread(fh, len, buf); buf[len < 0 ? 0 : len] = 0; }
    Fclose(fh);
    if (size) *size = len;
    return buf;
}

int config_load(void)
{
    char *text_;
    int ok;
    path_join(cfg_path, app_dir, "FILES.CFG");
    text_ = read_file(cfg_path, 0);
    if (!text_) {
        long fh = Fcreate(cfg_path, 0);
        if (fh >= 0) { Fwrite(fh, sizeof default_config - 1, default_config); Fclose(fh); }
        return parse(default_config);
    }
    ok = parse(text_);
    free(text_);
    if (!ok) {
        alertf(1, "[ OK ]", "FILES.CFG line %d:|%s||Using the default settings.", line_no, error);
        parse(default_config);
        return 0;
    }
    return 1;
}

Filetype *filetype_for(const char *name)
{
    int i, j;
    for (i = 0; i < cfg.ntypes; i++)
        for (j = 0; j < cfg.types[i].nglobs; j++)
            if (glob_match(cfg.types[i].globs[j], name)) return &cfg.types[i];
    return 0;
}
