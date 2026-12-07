/* Files: start-up, menu bar, main window and the event loop. */
#include "files.h"
#include <mint/cookie.h>

short vh, cw, ch, scr_w, scr_h, desk_x, desk_y, desk_w, desk_h;
int has_mint, has_magic, multitask;
char app_dir[MAXPATH];
int quit_requested;
OBJECT *menu_tree;

/* ---- menu bar, built at run time ---- */

typedef struct { const char *text; const char *command; } MenuItem;

static const MenuItem menu_spec[] = {
    { "@ Files ", 0 }, { "  About Files...", "@about" }, { "-", 0 },
    { "1", 0 }, { "2", 0 }, { "3", 0 }, { "4", 0 }, { "5", 0 }, { "6", 0 },
    { "@ File ", 0 },
    { "  Open         Return", "@open" }, { "  Read             F3", "Read" },
    { "  Hex        Shift-F3", "Hex" }, { "  Run command...", "@command" }, { "-", 0 },
    { "  Copy             F5", "Copy" }, { "  Copy As...", "CopyAs" },
    { "  Move             F6", "Move" }, { "  Move As...", "MoveAs" },
    { "  Rename           F2", "Rename" }, { "  Delete           F8", "Delete" },
    { "  New Folder       F7", "MakeDir" }, { "-", 0 },
    { "  Find...          ^F", "Find" }, { "  Locate", "Locate" }, { "-", 0 },
    { "  Quit             ^Q", "Quit" },
    { "@ Select ", 0 },
    { "  All              ^A", "All" }, { "  None", "None" }, { "  Invert", "Invert" },
    { "  Pattern...       ^S", "Select {Rs:Select files matching:*.*}" },
    { "  Deselect pattern...", "Deselect {Rs:Deselect files matching:*.*}" },
    { "@ Lister ", 0 },
    { "  Parent      Backspace", "Parent" }, { "  Root", "Root" }, { "  Drives           F10", "Drives" },
    { "  Go to...", "Go" }, { "  Refresh", "Refresh" }, { "-", 0 },
    { "  Swap Listers      ^U", "Swap" }, { "  Same Folder in DEST", "SameDir" }, { "-", 0 },
    { "  Show Hidden Files", "@hidden" }, { "-", 0 },
    { "  Sort by Name", "Sort name" }, { "  Sort by Size", "Sort size" }, { "  Sort by Date", "Sort date" },
    { "  Sort by Type", "Sort type" }, { "  Sort by Folder (found)", "Sort folder" },
    { "@ Tools ", 0 },
    { "  Info             ^I", "Info" }, { "  Compare          F9", "Compare" },
    { "  Compare Files", "CompareFiles" },
    { "  Sync...    Shift-F9", "Sync" }, { "-", 0 },
    { "  Set Attributes...", "Attrib" }, { "  Set Date...", "Touch" }, { "  Save List...", "SaveList" }, { "-", 0 },
    { "  Edit Config", "@editcfg" }, { "  Reload Config", "Reload" },
    { 0, 0 }
};

static short menu_index[140];       /* object -> spec entry */
static short hidden_item;

static OBJECT mtree[140];
static int mn;

static int madd(int parent, int type, long spec, short x, short y, short w, short h)
{
    OBJECT *o = &mtree[mn];
    memset(o, 0, sizeof *o);
    o->ob_next = o->ob_head = o->ob_tail = -1;
    o->ob_type = type;
    o->ob_spec.index = spec;
    o->ob_x = x; o->ob_y = y; o->ob_width = w; o->ob_height = h;
    if (parent >= 0) {
        OBJECT *p = &mtree[parent];
        if (p->ob_head < 0) p->ob_head = mn; else mtree[p->ob_tail].ob_next = mn;
        p->ob_tail = mn;
        o->ob_next = parent;
    }
    return mn++;
}

/* Standard AES menu layout: root > bar > active > titles, root > screen > drop-downs > items.
   The first drop-down holds About, a line and six desk accessory slots. */
static OBJECT *build_menu(void)
{
    static char seps[16][40], accs[6][24];
    short bar_h = ch + 3, x = 0, title_x[8];
    int root, bar, active, screen, i, t = 0, ns = 0;
    mn = 0;
    root = madd(-1, G_IBOX, 0, 0, 0, scr_w, scr_h);
    bar = madd(root, G_BOX, 0x00001100L, 0, 0, scr_w, bar_h);
    active = madd(bar, G_IBOX, 0, 2 * cw, 0, 0, bar_h + 1);
    for (i = 0; menu_spec[i].text; i++) {
        const char *s = menu_spec[i].text;
        short w;
        if (s[0] != '@') continue;
        w = strlen(s + 1) * cw;
        title_x[t++] = x;
        madd(active, G_TITLE, (long)(s + 1), x, 0, w, bar_h);
        x += w;
    }
    mtree[active].ob_width = x;
    screen = madd(root, G_IBOX, 0, 0, bar_h + 1, scr_w, scr_h - bar_h - 1);
    t = 0;
    for (i = 0; menu_spec[i].text; ) {
        int j, width = 0, count = 0, box;
        short bx;
        for (j = i + 1; menu_spec[j].text && menu_spec[j].text[0] != '@'; j++) {
            int len = strlen(menu_spec[j].text) + 2;
            if (len > width) width = len;
            count++;
        }
        if (t == 0 && width < 20) width = 20;
        if (width > 38) width = 38;
        bx = 2 * cw + title_x[t];
        if (bx + width * cw > scr_w - cw) bx = scr_w - cw - width * cw;
        box = madd(screen, G_BOX, 0x00FF1100L, bx, 0, width * cw, count * ch);
        count = 0;
        for (j = i + 1; menu_spec[j].text && menu_spec[j].text[0] != '@'; j++) {
            const char *s = menu_spec[j].text;
            int o;
            long spec = (long)s;
            if (s[0] == '-') { memset(seps[ns], '-', width); seps[ns][width] = 0; spec = (long)seps[ns++]; }
            else if (s[0] >= '1' && s[0] <= '6' && !s[1]) { scpy(accs[s[0] - '1'], "  Desk Accessory", 24); spec = (long)accs[s[0] - '1']; }
            o = madd(box, G_STRING, spec, 0, count * ch, width * cw, ch);
            if (s[0] == '-') mtree[o].ob_state = OS_DISABLED;
            if (menu_spec[j].command && !strcmp(menu_spec[j].command, "@hidden")) hidden_item = o;
            menu_index[o] = j;
            count++;
        }
        t++;
        i = j;
    }
    mtree[mn - 1].ob_flags |= OF_LASTOB;
    return mtree;
}

/* ---- window ---- */

void window_open(void)
{
    win = wind_create(NAME | CLOSER | FULLER | MOVER | SIZER, desk_x, desk_y, desk_w, desk_h);
    if (win < 0) { form_alert(1, "[3][Files couldn't open a window.][ Quit ]"); exit(1); }
    wind_set_str(win, WF_NAME, " Files ");
    wind_open(win, desk_x, desk_y, desk_w, desk_h);
    layout();
}

void window_close(void)
{
    if (win < 0) return;
    wind_close(win);
    wind_delete(win);
    win = -1;
}

/* ---- input ---- */

Lister *lister_at(short x, short y, int *part)
{
    int i;
    for (i = 0; i < 2; i++) {
        Lister *l = &listers[i];
        GRECT *r;
        r = &l->list_r; if (x >= r->g_x && x < r->g_x + r->g_w && y >= r->g_y && y < r->g_y + r->g_h) { *part = 0; return l; }
        r = &l->bar_r; if (x >= r->g_x && x < r->g_x + r->g_w && y >= r->g_y && y < r->g_y + r->g_h) { *part = 1; return l; }
        r = &l->path_r; if (x >= r->g_x && x < r->g_x + r->g_w && y >= r->g_y && y < r->g_y + r->g_h) { *part = 2; return l; }
    }
    return 0;
}

/* Opus style: click toggles, dragging carries the same state over more rows. */
static void click_rows(Lister *l, short my, int clicks, int button)
{
    int row = l->top + (my - l->list_r.g_y) / ch, state, last;
    short mx, y, b, k;
    if (row >= l->n) return;
    l->cursor = row;
    if (clicks == 2 && button == 1) { lister_open(l, row, 0); return; }
    if (button == 2) {
        if (l->e[row].attr & FA_DIR) lister_open(l, row, 1);
        return;
    }
    if (l->e[row].up) { redraw_lister(l); return; }   /* "..": double-click it */
    state = !l->e[row].sel;
    l->e[row].sel = state;
    redraw_lister(l);
    last = row;
    for (;;) {
        graf_mkstate(&mx, &y, &b, &k);
        if (!(b & 1)) break;
        if (mx < l->list_r.g_x - cw || mx >= l->list_r.g_x + l->list_r.g_w + cw) {
            /* out of the side: drag the selection to another lister, the desktop or a window */
            if (!l->e[last].up && !l->e[last].sel) { l->e[last].sel = 1; redraw_lister(l); }
            redraw_status();
            drag_files(l);
            return;
        }
        if (y < l->list_r.g_y && l->top > 0) { l->top--; row = l->top; }
        else if (y >= l->list_r.g_y + l->list_r.g_h && l->top + lister_rows(l) < l->n) { l->top++; row = l->top + lister_rows(l) - 1; }
        else row = l->top + (y - l->list_r.g_y) / ch;
        if (row < 0) row = 0;
        if (row >= l->n) row = l->n - 1;
        if (row != last) {
            int a = row < last ? row : last, z = row < last ? last : row, i;
            for (i = a; i <= z; i++) if (!l->e[i].up) l->e[i].sel = state;
            l->cursor = row;
            last = row;
            redraw_lister(l);
        }
    }
    redraw_status();
}

static void drag_bar(Lister *l, short my)
{
    int rows = lister_rows(l), range = l->n - rows;
    short th, ty, mx, y, b, k;
    GRECT *r = &l->bar_r;
    if (range <= 0) return;
    th = (long)r->g_h * rows / l->n; if (th < ch) th = ch;
    ty = r->g_y + (long)(r->g_h - th) * l->top / range;
    if (my < ty) { l->top -= rows; if (l->top < 0) l->top = 0; }
    else if (my >= ty + th) { l->top += rows; if (l->top > range) l->top = range; }
    else {
        short grab = my - ty;
        for (;;) {
            int top;
            graf_mkstate(&mx, &y, &b, &k);
            if (!(b & 1)) break;
            top = (long)(y - grab - r->g_y) * range / (r->g_h - th > 0 ? r->g_h - th : 1);
            if (top < 0) top = 0;
            if (top > range) top = range;
            if (top != l->top) { l->top = top; redraw_lister(l); }
        }
    }
    if (l->cursor < l->top) l->cursor = l->top;
    if (l->cursor >= l->top + rows) l->cursor = l->top + rows - 1;
    redraw_lister(l);
}

static void handle_click(short mx, short my, int button, int clicks)
{
    int part, b;
    Lister *l;
    if (cmpview_click(mx, my)) return;
    if (win < 0 || wind_find(mx, my) != win) return;
    l = lister_at(mx, my, &part);
    if (l) {
        /* Opus style: only the SOURCE/DEST bar swaps sides; either list can be
           browsed and selected without changing which one commands act on. */
        if (part == 2 && button == 1) set_source(l == &listers[1]);
        if (part == 0) click_rows(l, my, clicks, button);
        else if (part == 1) drag_bar(l, my);
        else if (part == 2 && button == 2) lister_parent(l);
        else if (part == 2 && clicks == 2) run_command("Go", RUN_NORMAL);
        return;
    }
    b = bank_hit(mx, my);
    if (b >= 0) {
        Command *c = &cfg.buttons[b];
        const char *text_ = button == 2 && c->right ? c->right : c->command;
        if (bank_track(b) && text_) run_command(text_, c->run);   /* on release, over the button */
    }
}

#ifdef FILES_TEST
void test_click(short x, short y, int button, int clicks) { handle_click(x, y, button, clicks); }
#endif

static void move_cursor(Lister *l, int to)
{
    if (!l->n) return;
    if (to < 0) to = 0;
    if (to >= l->n) to = l->n - 1;
    l->cursor = to;
    lister_scroll_to(l, to);
    redraw_lister(l);
}

void handle_key(short key, short kstate)
{
    Lister *l = SRC;
    int scan = (key >> 8) & 0xff, ascii = key & 0xff, shift = kstate & 3, rows = lister_rows(l);
    if (cmpview_key(key, kstate) || viewer_key(key, kstate)) return;
    if (key_command(key, kstate)) return;
    if (ascii == 17 && (kstate & 4)) { quit_requested = 1; return; }     /* ^Q */
    switch (scan) {
    case 0x48: move_cursor(l, l->cursor - (shift ? rows : 1)); return;   /* up */
    case 0x50: move_cursor(l, l->cursor + (shift ? rows : 1)); return;   /* down */
    case 0x47: move_cursor(l, shift ? l->n - 1 : 0); return;             /* Clr/Home */
    case 0x0f: set_source(1 - src); return;                             /* Tab */
    case 0x1c: case 0x72: lister_open(l, l->cursor, shift != 0); return;/* Return, Enter */
    case 0x0e: lister_parent(l); return;                                /* Backspace */
    case 0x52:                                                          /* Insert */
    case 0x39:                                                          /* Space */
        if (l->cursor < l->n) { if (!l->e[l->cursor].up) l->e[l->cursor].sel ^= 1; move_cursor(l, l->cursor + 1); redraw_status(); }
        return;
    case 0x01:                                                          /* Esc: clear marks */
        { int i; for (i = 0; i < l->n; i++) { l->e[i].sel = 0; l->e[i].mark = 0; } redraw_lister(l); redraw_status(); }
        return;
    }
    if (ascii > ' ' && !(kstate & 12)) {                               /* type-select */
        int i, n = l->n;
        for (i = 1; i <= n; i++) {
            int row = (l->cursor + i) % n;
            const char *name = path_base(ename(l, &l->e[row]));
            if ((name[0] | 0x20) == (ascii | 0x20)) { move_cursor(l, row); return; }
        }
    }
}

static void menu_command(int obj)
{
    int j = menu_index[obj];
    const char *c = menu_spec[j].command;
    if (!c) return;
    if (!strcmp(c, "@about"))
        alertf(1, "[ OK ]", "Files " VERSION "|A Directory Opus style|file manager for TOS,|MagiC and FreeMiNT.");
    else if (!strcmp(c, "@open")) lister_open(SRC, SRC->cursor, 0);
    else if (!strcmp(c, "@command")) {
        static char line[MAXPATH];
        if (prompt("Run command", "Program and arguments ({f} {F} {s} {d} work):", line, 60)) run_command(line, RUN_NORMAL);
    } else if (!strcmp(c, "@hidden")) {
        cfg.show_hidden = !cfg.show_hidden;
        menu_icheck(menu_tree, hidden_item, cfg.show_hidden);
        run_command("Refresh", RUN_NORMAL);
    } else if (!strcmp(c, "@editcfg")) {
        if (cfg.editor && *cfg.editor) run_program(cfg.editor, cfg_path, RUN_NORMAL);
        else {
            viewer_open(cfg_path, 0);
            alertf(1, "[ OK ]", "Set editor = '...' in FILES.CFG|to edit it here. Then use|Tools > Reload Config.");
        }
    } else run_command(c, RUN_NORMAL);
}

void handle_message(short *msg)
{
    GRECT r;
    if (msg[0] == MN_SELECTED) {
        menu_command(msg[4]);
        menu_tnormal(menu_tree, msg[3], 1);
        return;
    }
    if (msg[0] == AP_TERM) { quit_requested = 1; return; }
    if (av_message(msg)) return;
    if (msg[3] != win) { if (!cmpview_event(msg)) viewer_event(msg); return; }
    switch (msg[0]) {
    case WM_REDRAW: r.g_x = msg[4]; r.g_y = msg[5]; r.g_w = msg[6]; r.g_h = msg[7]; redraw_rect(win, &r); break;
    case WM_TOPPED: wind_set(win, WF_TOP, 0, 0, 0, 0); break;
    case WM_CLOSED: quit_requested = 1; break;
    case WM_FULLED: {
        short x, y, w, h;
        wind_get(win, WF_CURRXYWH, &x, &y, &w, &h);
        if (x == desk_x && y == desk_y && w == desk_w && h == desk_h) wind_get(win, WF_PREVXYWH, &x, &y, &w, &h);
        else { x = desk_x; y = desk_y; w = desk_w; h = desk_h; }
        wind_set(win, WF_CURRXYWH, x, y, w, h);
        layout(); redraw_all();
        break;
    }
    case WM_SIZED: case WM_MOVED:
        wind_set(win, WF_CURRXYWH, msg[4], msg[5], msg[6] < 34 * cw ? 34 * cw : msg[6], msg[7] < 12 * ch ? 12 * ch : msg[7]);
        layout(); redraw_all();
        break;
    }
}

static void detect_system(void)
{
    long v;
    has_mint = Getcookie(0x4D694E54L /* MiNT */, &v) == C_FOUND;
    has_magic = Getcookie(0x4D616758L /* MagX */, &v) == C_FOUND;
    multitask = has_magic || (has_mint && _AESnumapps != 1);
    if (has_mint) Pdomain(1);         /* long names */
}

int main(void)
{
    short work_in[11], work_out[57], i, d, msg[8], mx, my, mb, ks, key, clicks, ev;
    char start[MAXPATH];
    apid = appl_init();
    if (apid < 0) return 1;
    detect_system();
    vh = graf_handle(&cw, &ch, &d, &d);
    for (i = 0; i < 10; i++) work_in[i] = 1;
    work_in[10] = 2;
    v_opnvwk(work_in, &vh, work_out);
    scr_w = work_out[0] + 1; scr_h = work_out[1] + 1;
    vst_alignment(vh, 0, 5, &d, &d);
    wind_get(0, WF_WORKXYWH, &desk_x, &desk_y, &desk_w, &desk_h);
    if (scr_w < 640) {
        form_alert(1, "[3][Files needs medium or high|resolution (640 pixels wide).][ Quit ]");
        v_clsvwk(vh); appl_exit(); return 1;
    }
    start[0] = 'A' + Dgetdrv(); start[1] = ':';
    Dgetpath(start + 2, 0);
    path_fix(start);
    scpy(app_dir, start, MAXPATH);
    {   /* FILES.CFG lives with the program: where the AES says we were started from
           (a multitasking AES may have changed the current folder by now) */
        char cmd[MAXPATH], tail[130];
        cmd[0] = 0;
        if (shel_read(cmd, tail) && cmd[0] && cmd[1] == ':' && strchr(cmd, '\\') && path_exists(cmd)) {
            path_dir(app_dir, cmd);
            if (app_dir[0] >= 'a' && app_dir[0] <= 'z') app_dir[0] -= 32;
        }
    }
    if (multitask && apid >= 0) menu_register(apid, "  Files ");
    config_load();
    menu_tree = build_menu();
    menu_bar(menu_tree, 1);
    graf_mouse(ARROW, 0);
    lister_load(&listers[0], start);
    lister_drives(&listers[1]);
    window_open();
    av_init();
#ifdef FILES_TEST
    test_start();
#endif
    while (!quit_requested) {
        int timer = 0;
#ifdef FILES_TEST
        timer = 1;
#endif
        ev = evnt_multi(MU_MESAG | MU_BUTTON | MU_KEYBD | (timer ? MU_TIMER : 0), 258, 3, 0,
                        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, msg, 60, &mx, &my, &mb, &ks, &key, &clicks);
        if (ev & MU_MESAG) handle_message(msg);
        if (ev & MU_BUTTON) handle_click(mx, my, (mb & 2) ? 2 : 1, clicks);
        if (ev & MU_KEYBD) handle_key(key, ks);
#ifdef FILES_TEST
        if ((ev & MU_TIMER) && !test_step()) quit_requested = 1;
#endif
    }
    av_exit();
    viewer_close_all();
    cmpview_close();
    window_close();
    menu_bar(menu_tree, 0);
    v_clsvwk(vh);
    appl_exit();
    return 0;
}
