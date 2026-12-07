/* Dialogs built at run time (no resource file): prompts, choices, alerts, progress. */
#include "files.h"
#include <stdarg.h>

#define MAXOBJ 48
static OBJECT dlg_tree[MAXOBJ], prog_tree[12];
static OBJECT *tree = dlg_tree;
static int p_dirty;
static TEDINFO teds[8];
static int nobj, nted;

static int add(int parent, int type, int flags, long spec, short x, short y, short w, short h)
{
    OBJECT *o = &tree[nobj];
    memset(o, 0, sizeof *o);
    o->ob_next = o->ob_head = o->ob_tail = -1;
    o->ob_type = type; o->ob_flags = flags;
    o->ob_spec.index = spec;
    o->ob_x = x; o->ob_y = y; o->ob_width = w; o->ob_height = h;
    if (parent >= 0) {
        OBJECT *p = &tree[parent];
        if (p->ob_head < 0) p->ob_head = nobj;
        else tree[p->ob_tail].ob_next = nobj;
        p->ob_tail = nobj;
        o->ob_next = parent;
    }
    return nobj++;
}

static void begin(OBJECT *target, short w, short h)
{
    tree = target;
    nobj = nted = 0;
    add(-1, G_BOX, 0, 0x00021100L, 0, 0, w, h);
    tree[0].ob_state = OS_OUTLINED;
}

static int field(int parent, char *buf, int len, short x, short y)
{
    static char tmpl[8][72], valid[8][72];
    TEDINFO *t = &teds[nted];
    int i;
    for (i = 0; i < len; i++) { tmpl[nted][i] = '_'; valid[nted][i] = 'X'; }
    tmpl[nted][len] = valid[nted][len] = 0;
    memset(t, 0, sizeof *t);
    t->te_ptext = buf; t->te_ptmplt = tmpl[nted]; t->te_pvalid = valid[nted];
    t->te_font = 3; t->te_color = 0x1180; t->te_txtlen = len + 1; t->te_tmplen = len + 1;
    nted++;
    return add(parent, G_FTEXT, OF_EDITABLE, (long)t, x, y, len * cw, ch);
}

static int run_tree(int edit)
{
    short x, y, w, h, r;
    tree[nobj - 1].ob_flags |= OF_LASTOB;
    form_center(tree, &x, &y, &w, &h);
    wind_update(BEG_UPDATE);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, w, h);
    objc_draw(tree, 0, 8, x, y, w, h);
    r = form_do(tree, edit) & 0x7fff;
    p_dirty = 1;
    tree[r].ob_state &= ~OS_SELECTED;
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, w, h);
    wind_update(END_UPDATE);
    return r;
}

/* ---- tiny printf: %s %d %ld ---- */

static void vfmt(char *out, int size, const char *fmt, va_list ap)
{
    char num[16];
    int n = 0;
    out[0] = 0;
    while (*fmt && n < size - 1) {
        const char *s = 0;
        if (*fmt != '%') { out[n++] = *fmt++; continue; }
        fmt++;
        if (*fmt == 's') { s = va_arg(ap, const char *); fmt++; }
        else if (*fmt == 'd') { long v = va_arg(ap, int); fmt_long(num, v); s = num; fmt++; }
        else if (*fmt == 'l' && fmt[1] == 'd') { long v = va_arg(ap, long); fmt_long(num, v); s = num; fmt += 2; }
        else if (*fmt == '%') { out[n++] = '%'; fmt++; continue; }
        if (s) while (*s && n < size - 1) out[n++] = *s++;
    }
    out[n] = 0;
}

/* Alert lines are limited to ~30 characters on old TOS; long paths keep their end. */
int alertf(int def, const char *buttons, const char *fmt, ...)
{
    char msg[300], box[400], line[40];
    const char *p;
    int lines = 0, r;
    va_list ap;
    va_start(ap, fmt);
    vfmt(msg, sizeof msg, fmt, ap);
    va_end(ap);
#ifdef FILES_TEST
    {
        char t[340];
        scpy(t, "ALERT ", sizeof t); scat(t, msg, sizeof t);
        nf_print(t);
        r = test_choice();
        return r ? r : def;
    }
#endif
    scpy(box, "[1][", sizeof box);
    p = msg;
    while (*p && lines < 5) {
        const char *end = p;
        int len;
        while (*end && *end != '|') end++;
        len = end - p;
        if (len > 30) { line[0] = line[1] = '.'; memcpy(line + 2, end - 28, 28); line[30] = 0; }
        else { memcpy(line, p, len); line[len] = 0; }
        if (lines) scat(box, "|", sizeof box);
        scat(box, line, sizeof box);
        lines++;
        p = *end ? end + 1 : end;
    }
    scat(box, "]", sizeof box);
    scat(box, buttons, sizeof box);
    r = form_alert(def, box);
    p_dirty = 1;
    return r;
}

/* A one-line text prompt. Returns 1 for OK. */
int prompt(const char *title, const char *label, char *buf, int maxlen)
{
    int len = maxlen > 60 ? 60 : maxlen, w, ok, ed;
    int tl = strlen(title), ll = strlen(label);
#ifdef FILES_TEST
    {
        char t[200];
        scpy(t, "PROMPT ", sizeof t); scat(t, title, sizeof t);
        nf_print(t);
        return test_answer(buf, len);
    }
#endif
    w = len; if (tl > w) w = tl; if (ll > w) w = ll;
    w = (w + 4) * cw;
    begin(dlg_tree, w, ch * 7);
    add(0, G_STRING, 0, (long)title, 2 * cw, ch / 2, tl * cw, ch);
    if (ll) add(0, G_STRING, 0, (long)label, 2 * cw, ch * 2, ll * cw, ch);
    if ((int)strlen(buf) > len) buf[len] = 0;
    ed = field(0, buf, len, 2 * cw, ch * 3 + ch / 2);
    ok = add(0, G_BUTTON, OF_SELECTABLE | OF_DEFAULT | OF_EXIT, (long)"OK", w - 20 * cw, ch * 5 + ch / 4, 8 * cw, ch + 2);
    add(0, G_BUTTON, OF_SELECTABLE | OF_EXIT, (long)"Cancel", w - 10 * cw, ch * 5 + ch / 4, 8 * cw, ch + 2);
    return run_tree(ed) == ok;
}

/* Several lines of text ('|' separated) and up to 6 buttons. Returns 1..n. */
int choose(const char *text_, const char **buttons, int n, int def)
{
    static char lines[8][64];
    int count = 0, i, w = 0, bw = 0, x, first;
    const char *p = text_;
#ifdef FILES_TEST
    {
        char t[300];
        scpy(t, "CHOOSE ", sizeof t); scat(t, text_, sizeof t);
        nf_print(t);
        i = test_choice();
        return i ? i : def;
    }
#endif
    while (*p && count < 8) {
        int len = 0;
        while (*p && *p != '|') { if (len < 62) lines[count][len++] = *p; p++; }
        lines[count][len] = 0;
        if (len > w) w = len;
        count++;
        if (*p) p++;
    }
    for (i = 0; i < n; i++) { int l = strlen(buttons[i]) + 2; if (l < 8) l = 8; bw += l + 1; }
    if (bw > w) w = bw;
    w = (w + 4) * cw;
    begin(dlg_tree, w, ch * (count + 4));
    for (i = 0; i < count; i++) add(0, G_STRING, 0, (long)lines[i], 2 * cw, ch / 2 + i * ch, strlen(lines[i]) * cw, ch);
    x = 2 * cw;
    first = nobj;
    for (i = 0; i < n; i++) {
        int l = strlen(buttons[i]) + 2;
        if (l < 8) l = 8;
        add(0, G_BUTTON, OF_SELECTABLE | OF_EXIT | (i + 1 == def ? OF_DEFAULT : 0), (long)buttons[i],
            x, ch * (count + 1) + ch / 2, l * cw, ch + 2);
        x += (l + 1) * cw;
    }
    return run_tree(0) - first + 1;
}

/* ---- progress: a small window of its own, so other programs can move their
   windows over it (and over Files) during a long copy and everything is
   redrawn properly. Esc or Cancel stops. Falls back to a plain box when the
   AES has no window left. ---- */

static short px, py, pw, ph, pwin = -1;
static int p_line, p_bar, p_fill, p_cancel, p_active;
static char p_text[64];
static long p_last = -1;

/* Draws object `obj` of the progress box, clipped to `area` and the window's
   visible rectangles. */
static void pdraw(int obj, int depth, const GRECT *area)
{
    GRECT r, a = *area;
    wind_update(BEG_UPDATE);
    if (pwin < 0) {
        objc_draw(prog_tree, obj, depth, a.g_x, a.g_y, a.g_w, a.g_h);
        wind_update(END_UPDATE);
        return;
    }
    v_hide_c(vh);
    wind_get(pwin, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    while (r.g_w && r.g_h) {
        if (intersect(&a, &r)) objc_draw(prog_tree, obj, depth, r.g_x, r.g_y, r.g_w, r.g_h);
        r = (GRECT){ 0, 0, 0, 0 };
        wind_get(pwin, WF_NEXTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    }
    v_show_c(vh, 1);
    wind_update(END_UPDATE);
}

static void pdraw_all(int obj, int depth)
{
    GRECT all;
    all.g_x = px; all.g_y = py; all.g_w = pw; all.g_h = ph;
    pdraw(obj, depth, &all);
}

/* Messages that arrive while Files is busy: redraw and move windows, ignore the
   rest (menus, closing, AV requests) until the operation is over. */
/* Puts back every menu title still highlighted: ones chosen while busy, in case
   their MN_SELECTED never arrived (or a menu command started this operation). */
static void menu_titles_normal(void)
{
    int o;
    if (!menu_tree) return;
    for (o = menu_tree[2].ob_head; o != 2 && o >= 0; o = menu_tree[o].ob_next)
        if (menu_tree[o].ob_state & OS_SELECTED) menu_tnormal(menu_tree, o, 1);
}

static void progress_message(short *msg)
{
    GRECT r;
    short wx, wy, ww, wh;
    if (msg[0] == AP_TERM) { quit_requested = 1; return; }
    if (pwin >= 0 && msg[3] == pwin) {
        switch (msg[0]) {
        case WM_REDRAW:
            r.g_x = msg[4]; r.g_y = msg[5]; r.g_w = msg[6]; r.g_h = msg[7];
            pdraw(0, 8, &r);
            break;
        case WM_TOPPED:
            wind_set(pwin, WF_TOP, 0, 0, 0, 0);
            break;
        case WM_MOVED:
            wind_set(pwin, WF_CURRXYWH, msg[4], msg[5], msg[6], msg[7]);
            wind_get(pwin, WF_WORKXYWH, &wx, &wy, &ww, &wh);
            px = prog_tree[0].ob_x = wx; py = prog_tree[0].ob_y = wy;
            break;
        }
        return;
    }
    switch (msg[0]) {
    case WM_REDRAW: case WM_MOVED: case WM_SIZED: case WM_FULLED:
        handle_message(msg);   /* the main window or a viewer */
        break;
    case WM_TOPPED:            /* keep the progress window in front */
        if (pwin >= 0) wind_set(pwin, WF_TOP, 0, 0, 0, 0);
        break;
    case MN_SELECTED:          /* XaAES/MagiC still drop menus: put the title back, skip the item */
        menu_tnormal(menu_tree, msg[3], 1);
        break;
    }
}

void progress_begin(const char *title)
{
    short w = 50 * cw, wx, wy, ww, wh;
#ifdef FILES_TEST
    nf_print(title);
    p_active = 1;
    if (!test_real_ui) return;
#endif
    begin(prog_tree, w, ch * 7);
    add(0, G_STRING, 0, (long)title, 2 * cw, ch / 2, strlen(title) * cw, ch);
    p_text[0] = 0;
    p_line = add(0, G_STRING, 0, (long)p_text, 2 * cw, ch * 2, 46 * cw, ch);
    p_bar = add(0, G_BOX, 0, 0x00011100L, 2 * cw, ch * 3 + ch / 2, 46 * cw, ch);
    p_fill = add(p_bar, G_BOX, 0, 0x00011171L, 0, 0, 0, ch);
    p_cancel = add(0, G_BUTTON, OF_SELECTABLE | OF_EXIT, (long)"Cancel", w - 11 * cw, ch * 5 + ch / 4, 9 * cw, ch + 2);
    tree[nobj - 1].ob_flags |= OF_LASTOB;
    tree[0].ob_state = 0;              /* the window border replaces the outline */
    form_center(tree, &px, &py, &pw, &ph);
    pw = tree[0].ob_width; ph = tree[0].ob_height;
    px = tree[0].ob_x; py = tree[0].ob_y;
    wind_calc(WC_BORDER, NAME | MOVER, px, py, pw, ph, &wx, &wy, &ww, &wh);
    if (wy < desk_y) { py += desk_y - wy; wy = desk_y; }
    pwin = wind_create(NAME | MOVER, wx, wy, ww, wh);
    if (pwin >= 0) {
        wind_set_str(pwin, WF_NAME, " Files ");
        prog_tree[0].ob_x = px; prog_tree[0].ob_y = py;
        wind_open(pwin, wx, wy, ww, wh);   /* the AES sends the first WM_REDRAW */
    } else {
        tree[0].ob_state = OS_OUTLINED;
        form_center(tree, &px, &py, &pw, &ph);
        form_dial(FMD_START, 0, 0, 0, 0, px, py, pw, ph);
        pdraw_all(0, 8);
    }
    p_active = 1;
    p_last = -1;
    p_dirty = 0;
    tree = dlg_tree;
}

int progress_update(const char *line, long done, long total)
{
    short mx, my, b, k, key, clicks, msg[8], ev;
    long fillw;
    int n;
    if (!p_active) return 1;
#ifdef FILES_TEST
    if (!test_real_ui) return 1;
#endif
    if (line && strcmp(line, p_text)) {
        scpy(p_text, line, 47);
        pdraw(0, 8, &(GRECT){ px + prog_tree[p_line].ob_x, py + prog_tree[p_line].ob_y,   /* box behind it too */
                              prog_tree[p_line].ob_width, prog_tree[p_line].ob_height });
    }
    if (p_dirty && pwin < 0) { pdraw_all(0, 8); p_last = -1; }   /* a dialog was on top */
    p_dirty = 0;
    fillw = total > 0 ? (long)prog_tree[p_bar].ob_width * (done > total ? total : done) / total : 0;
    if (fillw != p_last) {
        prog_tree[p_fill].ob_width = fillw;
        pdraw_all(p_bar, 2);
        p_last = fillw;
    }
    for (n = 0; n < 32; n++) {        /* take everything that is waiting */
        ev = evnt_multi(MU_MESAG | MU_KEYBD | MU_BUTTON | MU_TIMER, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                        msg, 0, &mx, &my, &b, &k, &key, &clicks);
        if (ev & MU_MESAG) progress_message(msg);
        if ((ev & MU_KEYBD) && (key & 0xff) == 27) return 0;
        if ((ev & MU_BUTTON) && objc_find(prog_tree, 0, 8, mx, my) == p_cancel) return 0;
        if (quit_requested) return 0;
        if (!(ev & (MU_MESAG | MU_KEYBD | MU_BUTTON))) break;
    }
    return 1;
}

void progress_end(void)
{
    if (!p_active) return;
    p_active = 0;
#ifdef FILES_TEST
    if (!test_real_ui) return;
#endif
    if (pwin >= 0) {
        wind_close(pwin);
        wind_delete(pwin);
        pwin = -1;
    } else form_dial(FMD_FINISH, 0, 0, 0, 0, px, py, pw, ph);
    menu_titles_normal();
}

/* ---- the Find dialog ---- */

static void label_at(const char *s, short col, short row)
{
    add(0, G_STRING, 0, (long)s, col * cw, row * ch, strlen(s) * cw, ch);
}

/* Roots ("C:\") in a where-list are drives; the rest are folders kept as typed. */
static int is_root(const char *item, int len)
{
    return (len == 2 || (len == 3 && item[2] == '\\')) && item[1] == ':';
}

static void where_from_drives(char *where, const int *drive_on, int maxlen)
{
    char out[MAXPATH], keep[MAXPATH];
    const char *p = where;
    int d;
    out[0] = 0;
    if (strcmp(where, "*"))
        while (*p) {
            int len = 0;
            while (*p == ';' || *p == ' ') p++;
            while (p[len] && p[len] != ';') len++;
            if (len && !is_root(p, len)) {
                if (len >= MAXPATH) len = MAXPATH - 1;
                memcpy(keep, p, len); keep[len] = 0;
                if (*out) scat(out, ";", MAXPATH);
                scat(out, keep, MAXPATH);
            }
            p += len;
        }
    for (d = 0; d < 26; d++)
        if (drive_on[d]) {
            char root[4] = "C:\\";
            root[0] = 'A' + d;
            if (*out) scat(out, ";", MAXPATH);
            scat(out, root, MAXPATH);
        }
    scpy(where, out, maxlen + 1);
}

static void drives_from_where(const char *where, int *drive_on)
{
    const char *p = where;
    unsigned long map = Drvmap();
    int d;
    for (d = 0; d < 26; d++) drive_on[d] = 0;
    if (!strcmp(where, "*")) { for (d = 2; d < 26; d++) drive_on[d] = (map >> d) & 1; return; }
    while (*p) {
        int len = 0;
        while (*p == ';' || *p == ' ') p++;
        while (p[len] && p[len] != ';') len++;
        if (len && is_root(p, len)) { int c = (p[0] | 0x20) - 'a'; if (c >= 0 && c < 26) drive_on[c] = 1; }
        p += len;
    }
}

/* Name, contents, where (with drive buttons), size, dates, attributes. */
int find_form(char *name, char *contains, char *where, char *minsize, char *maxsize, char *after, char *before,
              int *attrs, int *subdirs, int *folders)
{
    int f_name, f_where, f_sub, f_fold, f_attr[4], ok, cancel, b_all, b_c, b_none, r, i, d;
    int drive_btn[26], drive_on[26];
    static char letters[26][2];
    static const char *attr_names[] = { "Read-only", "Hidden", "System", "Archive" };
    static const int attr_bits[] = { FA_RDONLY, FA_HIDDEN, FA_SYSTEM, 0x20 };
    unsigned long map = Drvmap();
    short w = 64 * cw, x, y, fw, fh, row;
#ifdef FILES_TEST
    char a[8];
    if (!test_real_ui) {
    nf_print("PROMPT Find");
    if (!test_answer(name, 44)) return 0;
    test_answer(contains, 44); test_answer(where, 44);
    test_answer(minsize, 6); test_answer(maxsize, 6);
    test_answer(after, 10); test_answer(before, 10);
    a[0] = 0; test_answer(a, 6);
    *attrs = (strchr(a, 'R') ? FA_RDONLY : 0) | (strchr(a, 'H') ? FA_HIDDEN : 0) |
             (strchr(a, 'S') ? FA_SYSTEM : 0) | (strchr(a, 'A') ? 0x20 : 0);
    r = test_choice(); if (r) *subdirs = r == 1;
    r = test_choice(); if (r) *folders = r == 1;
    return 1;
    }
#endif
    begin(dlg_tree, w, ch * 16);
    label_at("Find files", 2, 0);
    tree[nobj - 1].ob_y = ch / 2;
    label_at("Name:", 2, 2);        f_name = field(0, name, 44, 15 * cw, 2 * ch);
    label_at("Containing:", 2, 3);  field(0, contains, 44, 15 * cw, 3 * ch);
    label_at("In:", 2, 4);          f_where = field(0, where, 44, 15 * cw, 4 * ch);
    label_at("Drives:", 2, 5);
    drives_from_where(where, drive_on);
    x = 15; row = 5;
    for (d = 0; d < 26; d++) {
        drive_btn[d] = -1;
        if (!((map >> d) & 1)) continue;
        if (x > 15 + 12 * 3) { x = 15; row++; }
        letters[d][0] = 'A' + d; letters[d][1] = 0;
        drive_btn[d] = add(0, G_BUTTON, OF_TOUCHEXIT, (long)letters[d], x * cw, row * ch, 2 * cw + 2, ch);
        if (drive_on[d]) tree[drive_btn[d]].ob_state |= OS_SELECTED;
        x += 3;
    }
    b_all = add(0, G_BUTTON, OF_TOUCHEXIT, (long)"All", 54 * cw, 5 * ch, 4 * cw, ch);
    b_c = add(0, G_BUTTON, OF_TOUCHEXIT, (long)">=C", 59 * cw, 5 * ch, 4 * cw, ch);
    b_none = add(0, G_BUTTON, OF_TOUCHEXIT, (long)"None", 54 * cw, 6 * ch + 2, 9 * cw, ch);
    row += 2;
    label_at("Larger than", 2, row);   field(0, minsize, 6, 15 * cw, row * ch);
    label_at("KB  Smaller than", 22, row); field(0, maxsize, 6, 39 * cw, row * ch);
    label_at("KB", 46, row);
    row++;
    label_at("Changed after", 2, row); field(0, after, 10, 16 * cw, row * ch);
    label_at("before", 28, row);       field(0, before, 10, 35 * cw, row * ch);
    row++;
    label_at("(YYYY-MM-DD, or a number of days ago)", 2, row);
    row++;
    label_at("Must be:", 2, row);
    for (i = 0; i < 4; i++) {
        f_attr[i] = add(0, G_BUTTON, OF_SELECTABLE, (long)attr_names[i], (12 + i * 12) * cw, row * ch, 11 * cw, ch + 1);
        if (*attrs & attr_bits[i]) tree[f_attr[i]].ob_state |= OS_SELECTED;
    }
    row += 2;
    f_sub = add(0, G_BUTTON, OF_SELECTABLE, (long)"Subfolders", 2 * cw, row * ch, 14 * cw, ch + 2);
    f_fold = add(0, G_BUTTON, OF_SELECTABLE, (long)"Folders too", 18 * cw, row * ch, 14 * cw, ch + 2);
    if (*subdirs) tree[f_sub].ob_state |= OS_SELECTED;
    if (*folders) tree[f_fold].ob_state |= OS_SELECTED;
    ok = add(0, G_BUTTON, OF_SELECTABLE | OF_DEFAULT | OF_EXIT, (long)"Find", w - 22 * cw, row * ch, 9 * cw, ch + 2);
    cancel = add(0, G_BUTTON, OF_SELECTABLE | OF_EXIT, (long)"Cancel", w - 11 * cw, row * ch, 9 * cw, ch + 2);
    tree[0].ob_height = (row + 2) * ch;
    tree[nobj - 1].ob_flags |= OF_LASTOB;
    form_center(tree, &x, &y, &fw, &fh);
    wind_update(BEG_UPDATE);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, fw, fh);
    objc_draw(tree, 0, 8, x, y, fw, fh);
#ifdef FILES_TEST
    nf_print("SHOT findform");
    evnt_timer(1500);
#endif
    for (;;) {
        int changed = 0;
        r = form_do(tree, f_name) & 0x7fff;
        if (r == ok || r == cancel) break;
        for (d = 0; d < 26; d++) if (drive_btn[d] == r) { drive_on[d] = !drive_on[d]; changed = 1; }
        if (r == b_all || r == b_c || r == b_none)
            for (d = 0; d < 26; d++) { drive_on[d] = ((map >> d) & 1) && (r == b_all || (r == b_c && d >= 2)); changed = 1; }
        if (!changed) continue;
        where_from_drives(where, drive_on, 44);
        for (d = 0; d < 26; d++)
            if (drive_btn[d] >= 0) {
                if (drive_on[d]) tree[drive_btn[d]].ob_state |= OS_SELECTED;
                else tree[drive_btn[d]].ob_state &= ~OS_SELECTED;
            }
        objc_draw(tree, 0, 8, x, y, fw, fh);
        evnt_timer(120);   /* don't toggle again while the button's still held */
    }
    tree[r].ob_state &= ~OS_SELECTED;
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, fw, fh);
    wind_update(END_UPDATE);
    p_dirty = 1;
    *subdirs = (tree[f_sub].ob_state & OS_SELECTED) != 0;
    *folders = (tree[f_fold].ob_state & OS_SELECTED) != 0;
    *attrs = 0;
    for (i = 0; i < 4; i++) if (tree[f_attr[i]].ob_state & OS_SELECTED) *attrs |= attr_bits[i];
    (void)f_where;
    return r == ok;
}

/* Attribute toggles for Set Attributes. Returns 1 for OK. */
int attr_form(const char *what, int *attrs)
{
    static const char *names[] = { "Read-only", "Hidden", "System", "Archive" };
    static const int bits[] = { FA_RDONLY, FA_HIDDEN, FA_SYSTEM, 0x20 };
    int f[4], ok, i, r;
    short w = 54 * cw;
#ifdef FILES_TEST
    char a[8];
    nf_print("PROMPT Attributes");
    a[0] = 0;
    if (!test_answer(a, 6)) return 0;
    *attrs = (strchr(a, 'R') ? FA_RDONLY : 0) | (strchr(a, 'H') ? FA_HIDDEN : 0) |
             (strchr(a, 'S') ? FA_SYSTEM : 0) | (strchr(a, 'A') ? 0x20 : 0);
    return 1;
#endif
    begin(dlg_tree, w, ch * 7);
    label_at("Set attributes", 2, 0);
    tree[nobj - 1].ob_y = ch / 2;
    add(0, G_STRING, 0, (long)what, 2 * cw, 2 * ch, (strlen(what) > 50 ? 50 : strlen(what)) * cw, ch);
    for (i = 0; i < 4; i++) {
        f[i] = add(0, G_BUTTON, OF_SELECTABLE, (long)names[i], (2 + i * 13) * cw, 3 * ch + ch / 2, 12 * cw, ch + 1);
        if (*attrs & bits[i]) tree[f[i]].ob_state |= OS_SELECTED;
    }
    ok = add(0, G_BUTTON, OF_SELECTABLE | OF_DEFAULT | OF_EXIT, (long)"OK", w - 22 * cw, 5 * ch + ch / 4, 9 * cw, ch + 2);
    add(0, G_BUTTON, OF_SELECTABLE | OF_EXIT, (long)"Cancel", w - 11 * cw, 5 * ch + ch / 4, 9 * cw, ch + 2);
    r = run_tree(0);
    *attrs = 0;
    for (i = 0; i < 4; i++) if (tree[f[i]].ob_state & OS_SELECTED) *attrs |= bits[i];
    return r == ok;
}
