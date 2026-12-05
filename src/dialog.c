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

/* ---- progress: drawn once, then updated in place; Esc or Cancel stops ---- */

static short px, py, pw, ph;
static int p_line, p_bar, p_fill, p_cancel, p_active;
static char p_text[64];
static long p_last = -1;

void progress_begin(const char *title)
{
    short w = 50 * cw;
#ifdef FILES_TEST
    nf_print(title);
    p_active = 1;
    return;
#endif
    begin(prog_tree, w, ch * 7);
    add(0, G_STRING, 0, (long)title, 2 * cw, ch / 2, strlen(title) * cw, ch);
    p_text[0] = 0;
    p_line = add(0, G_STRING, 0, (long)p_text, 2 * cw, ch * 2, 46 * cw, ch);
    p_bar = add(0, G_BOX, 0, 0x00011100L, 2 * cw, ch * 3 + ch / 2, 46 * cw, ch);
    p_fill = add(p_bar, G_BOX, 0, 0x00011171L, 0, 0, 0, ch);
    p_cancel = add(0, G_BUTTON, OF_SELECTABLE | OF_EXIT, (long)"Cancel", w - 11 * cw, ch * 5 + ch / 4, 9 * cw, ch + 2);
    tree[nobj - 1].ob_flags |= OF_LASTOB;
    form_center(tree, &px, &py, &pw, &ph);
    form_dial(FMD_START, 0, 0, 0, 0, px, py, pw, ph);
    wind_update(BEG_UPDATE);
    objc_draw(tree, 0, 8, px, py, pw, ph);
    wind_update(END_UPDATE);
    p_active = 1;
    p_last = -1;
    p_dirty = 0;
    tree = dlg_tree;
}

int progress_update(const char *line, long done, long total)
{
    short mx, my, b, k, key, clicks, msg[8], ev;
    long fillw;
    if (!p_active) return 1;
#ifdef FILES_TEST
    (void)line; (void)done; (void)total;
    return 1;
#endif
    wind_update(BEG_UPDATE);
    if (p_dirty || (line && strcmp(line, p_text))) {  /* new text, or another dialog was on top */
        if (line) scpy(p_text, line, 47);
        objc_draw(prog_tree, 0, 8, px, py, pw, ph);
        p_last = -1;
        p_dirty = 0;
    }
    fillw = total > 0 ? (long)prog_tree[p_bar].ob_width * (done > total ? total : done) / total : 0;
    if (fillw != p_last) {
        prog_tree[p_fill].ob_width = fillw;
        objc_draw(prog_tree, p_bar, 2, px, py, pw, ph);
        p_last = fillw;
    }
    wind_update(END_UPDATE);
    ev = evnt_multi(MU_KEYBD | MU_BUTTON | MU_TIMER, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                    msg, 0, &mx, &my, &b, &k, &key, &clicks);
    if ((ev & MU_KEYBD) && (key & 0xff) == 27) return 0;
    if ((ev & MU_BUTTON) && objc_find(prog_tree, 0, 8, mx, my) == p_cancel) return 0;
    return 1;
}

void progress_end(void)
{
    if (!p_active) return;
    p_active = 0;
#ifdef FILES_TEST
    return;
#endif
    form_dial(FMD_FINISH, 0, 0, 0, 0, px, py, pw, ph);
}

/* ---- the Find dialog ---- */

static void label_at(const char *s, short col, short row)
{
    add(0, G_STRING, 0, (long)s, col * cw, row * ch, strlen(s) * cw, ch);
}

int find_form(char *name, char *contains, char *where, char *minsize, char *maxsize, char *days,
              int *subdirs, int *folders)
{
    int f_name, f_sub, f_fold, ok, r;
    short w = 60 * cw;
#ifdef FILES_TEST
    nf_print("PROMPT Find");
    if (!test_answer(name, 44)) return 0;
    test_answer(contains, 44); test_answer(where, 44);
    test_answer(minsize, 6); test_answer(maxsize, 6); test_answer(days, 4);
    r = test_choice(); if (r) *subdirs = r == 1;
    r = test_choice(); if (r) *folders = r == 1;
    return 1;
#endif
    begin(dlg_tree, w, ch * 12);
    label_at("Find files", 2, 0);
    tree[nobj - 1].ob_y = ch / 2;
    label_at("Name:", 2, 2);        f_name = field(0, name, 44, 14 * cw, 2 * ch);
    label_at("Containing:", 2, 3);  field(0, contains, 44, 14 * cw, 3 * ch);
    label_at("In:", 2, 4);          field(0, where, 44, 14 * cw, 4 * ch);
    label_at("(separate with ; for several, * = all hard drives)", 2, 5);
    label_at("Larger than", 2, 6);  field(0, minsize, 6, 14 * cw, 6 * ch);
    label_at("KB  Smaller than", 21, 6); field(0, maxsize, 6, 38 * cw, 6 * ch);
    label_at("KB", 45, 6);
    label_at("Changed in the last", 2, 7); field(0, days, 4, 22 * cw, 7 * ch);
    label_at("days", 27, 7);
    f_sub = add(0, G_BUTTON, OF_SELECTABLE, (long)"Subfolders", 2 * cw, 9 * ch - ch / 4, 14 * cw, ch + 2);
    f_fold = add(0, G_BUTTON, OF_SELECTABLE, (long)"Folders too", 18 * cw, 9 * ch - ch / 4, 14 * cw, ch + 2);
    if (*subdirs) tree[f_sub].ob_state |= OS_SELECTED;
    if (*folders) tree[f_fold].ob_state |= OS_SELECTED;
    ok = add(0, G_BUTTON, OF_SELECTABLE | OF_DEFAULT | OF_EXIT, (long)"Find", w - 22 * cw, 10 * ch + ch / 4, 9 * cw, ch + 2);
    add(0, G_BUTTON, OF_SELECTABLE | OF_EXIT, (long)"Cancel", w - 11 * cw, 10 * ch + ch / 4, 9 * cw, ch + 2);
    r = run_tree(f_name);
    *subdirs = (tree[f_sub].ob_state & OS_SELECTED) != 0;
    *folders = (tree[f_fold].ob_state & OS_SELECTED) != 0;
    return r == ok;
}
