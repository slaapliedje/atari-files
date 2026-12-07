/* Test build only (make test): runs FILESTST.SCR and reports through Hatari's
   NatFeats debug output, so the program can be tested without a mouse. */
#ifdef FILES_TEST
#include "files.h"

void handle_key(short key, short kstate);

/* NatFeats: two illegal opcodes Hatari traps (only safe with --natfeats yes). */
__asm__(".text\n.even\nmy_nf_id:\n\t.dc.w 0x7300\n\trts\nmy_nf_call:\n\t.dc.w 0x7301\n\trts\n");
extern long nf_id(const char *) __asm__("my_nf_id");
extern long nf_call(long id, const char *) __asm__("my_nf_call");

static long nf_stderr;

void nf_print(const char *text)
{
    char line[400];
    if (!nf_stderr) nf_stderr = nf_id("NF_STDERR");
    if (!nf_stderr) return;
    scpy(line, "T: ", sizeof line);
    scat(line, text, sizeof line);
    scat(line, "\n", sizeof line);
    nf_call(nf_stderr, line);
}

int test_real_ui, test_real_exec;
static char *script, *pos;
static char answers[64][MAXPATH];
static int nanswers, next_answer, choices[64], nchoices, next_choice, waiting;

void test_start(void)
{
    char path[MAXPATH];
    long fh, len;
    path_join(path, app_dir, "FILESTST.SCR");
    fh = Fopen(path, 0);
    if (fh < 0) { nf_print("no FILESTST.SCR"); return; }
    len = Fseek(0, fh, 2);
    Fseek(0, fh, 0);
    script = malloc(len + 1);
    len = Fread(fh, len, script);
    script[len < 0 ? 0 : len] = 0;
    Fclose(fh);
    pos = script;
    { char t[MAXPATH + 8]; scpy(t, "START ", sizeof t); scat(t, path, sizeof t); nf_print(t); }
}

int test_answer(char *buf, int maxlen)
{
    if (next_answer >= nanswers) { nf_print("  (no answer queued: cancelled)"); return 0; }
    scpy(buf, answers[next_answer++], maxlen + 1);
    if (!strcmp(buf, "-")) { buf[0] = 0; return 0; }   /* "-" means press Cancel */
    return 1;
}

int test_choice(void)
{
    return next_choice < nchoices ? choices[next_choice++] : 0;
}

static void dump_lister(int i)
{
    Lister *l = &listers[i];
    char line[MAXPATH + 40], num[16];
    int j;
    static const char *modes[] = { "dir", "drives", "find" };
    scpy(line, i == src ? "SRC " : "DST ", sizeof line);
    scat(line, modes[l->mode], sizeof line);
    scat(line, " ", sizeof line);
    scat(line, l->mode == L_FIND ? l->title : l->path, sizeof line);
    fmt_long(num, l->n); scat(line, " n=", sizeof line); scat(line, num, sizeof line);
    fmt_long(num, l->cursor); scat(line, " cursor=", sizeof line); scat(line, num, sizeof line);
    nf_print(line);
    for (j = 0; j < l->n && j < 60; j++) {
        Entry *e = &l->e[j];
        line[0] = ' '; line[1] = e->sel ? '*' : ' '; line[2] = " +><!="[e->mark]; line[3] = ' '; line[4] = 0;
        scat(line, ename(l, e), sizeof line);
        if (e->attr & FA_DIR) scat(line, "\\", sizeof line);
        else { fmt_long(num, e->size); scat(line, " ", sizeof line); scat(line, num, sizeof line); }
        nf_print(line);
    }
}

void test_click(short x, short y, int button, int clicks);

/* What the AES does when an item under title t is chosen: the title stays
   highlighted until the program puts it back. */
static void menu_pick(int t)
{
    short m[8];
    menu_tnormal(menu_tree, t, 0);
    m[0] = MN_SELECTED; m[1] = apid; m[2] = 0; m[3] = t; m[4] = 0; m[5] = m[6] = m[7] = 0;
    appl_write(apid, 16, m);
}
void test_dump(void) { dump_lister(0); dump_lister(1); }

static int hexval(const char *s) { int v = 0; while (*s) { char c = *s++; v = v * 16 + (c <= '9' ? c - '0' : (c | 32) - 'a' + 10); if (*s == ' ') break; } return v; }

/* One script line per timer tick, so the screen updates in between. */
int test_step(void)
{
    char line[MAXPATH + 20], *arg;
    int n = 0;
    if (!pos) return 1;
    if (waiting > 0) { waiting--; return 1; }
    while (*pos == '\r' || *pos == '\n') pos++;
    if (!*pos) { nf_print("DONE"); return 0; }
    while (*pos && *pos != '\n' && *pos != '\r' && n < (int)sizeof line - 1) line[n++] = *pos++;
    line[n] = 0;
    if (line[0] == '#') return 1;
    arg = strchr(line, ' ');
    if (arg) *arg++ = 0; else arg = line + n;
    if (!strcmp(line, "echo")) nf_print(arg);
    else if (!strcmp(line, "cmd")) run_command(arg, RUN_NORMAL);
    else if (!strcmp(line, "src")) set_source(arg[0] == 'R' || arg[0] == 'r');
    else if (!strcmp(line, "go")) {
        char path[MAXPATH];
        scpy(path, arg, MAXPATH);
        if (lister_load(SRC, path)) SRC->top = SRC->cursor = 0;
        redraw_lister(SRC);
    }
    else if (!strcmp(line, "sel") || !strcmp(line, "cursor") || !strcmp(line, "open")) {
        int i = lister_find(SRC, arg);
        if (i < 0) { char t[MAXPATH]; scpy(t, "NOT FOUND ", MAXPATH); scat(t, arg, MAXPATH); nf_print(t); }
        else if (line[0] == 's') { SRC->e[i].sel = !SRC->e[i].up; redraw_lister(SRC); }
        else if (line[0] == 'c') { SRC->cursor = i; redraw_lister(SRC); }
        else lister_open(SRC, i, 0);
    }
    else if (!strcmp(line, "answer")) { if (nanswers < 64) scpy(answers[nanswers++], arg, MAXPATH); }
    else if (!strcmp(line, "choice")) { if (nchoices < 64) choices[nchoices++] = atoi(arg); }
    else if (!strcmp(line, "key")) {
        char *second = strchr(arg, ' ');
        int scan = hexval(arg), ascii = second ? hexval(second + 1) : 0, ks = 0;
        char *third = second ? strchr(second + 1, ' ') : 0;
        if (third) ks = atoi(third + 1);
        handle_key((scan << 8) | ascii, ks);
    }
    else if (!strcmp(line, "launch")) {        /* really start a program (others are only logged) */
        static char tail[2] = { 0, 0 };
        shel_write(1, 1, has_magic ? SHW_PARALLEL : 1, arg, tail);
    }
    else if (!strcmp(line, "drop") || !strcmp(line, "dropdd")) {   /* drop X Y [kstate] */
        extern int test_force_dd;
        int x = atoi(arg), y = 0, k = 0;
        char *s2 = strchr(arg, ' ');
        if (s2) { y = atoi(s2 + 1); s2 = strchr(s2 + 1, ' '); if (s2) k = atoi(s2 + 1); }
        if (!strcmp(arg, "dest")) {        /* the middle of DEST's rows, whatever the resolution */
            x = DST->list_r.g_x + DST->list_r.g_w / 2;
            y = DST->list_r.g_y + DST->list_r.g_h - ch;
        }
        test_force_dd = line[4] == 'd';
        drop_files(x, y, k);
        test_force_dd = 0;
    }
    else if (!strcmp(line, "dropwin") || !strcmp(line, "dropwindd")) {   /* onto the top window's middle */
        extern int test_force_dd;
        short h, x, y, w, hh, d;
        wind_get(0, WF_TOP, &h, &d, &d, &d);
        wind_get(h, WF_WORKXYWH, &x, &y, &w, &hh);
        { char t[60]; scpy(t, "TOP WINDOW ", 60); scat(t, h == win ? "files" : "other", 60); nf_print(t); }
        test_force_dd = line[7] == 'd';
        drop_files(x + w / 2, y + hh / 2, 0);
        test_force_dd = 0;
    }
    else if (!strcmp(line, "busy")) {         /* a long fake copy, screenshots every 100 steps */
        short h, d, x, y, w, hh;
        int i, n = atoi(arg) > 0 ? atoi(arg) : 120;
        char t[80], num[12];
        wind_get(0, WF_TOP, &h, &d, &d, &d);
        wind_get(h, WF_CURRXYWH, &x, &y, &w, &hh);
        progress_begin("Copying...");
        for (i = 0; i < n; i++) {
            if (strstr(arg, "menu") && (i == 5 || i == 15)) menu_pick(i == 5 ? 3 : 4);   /* chosen while busy */
            if (i % 100 == 99) { scpy(t, "SHOT busy", 80); fmt_long(num, i / 100 + 1); scat(t, num, 80); nf_print(t); evnt_timer(2500); }
            progress_update(i & 8 ? "big_file.bmp" : "another.tga", i, n);
            evnt_timer(60);
        }
        progress_end();
        wind_get(win, WF_CURRXYWH, &x, &y, &w, &hh);
        scpy(t, "MAIN WINDOW ", 80); fmt_long(num, x); scat(t, num, 80); scat(t, " ", 80);
        fmt_long(num, y); scat(t, num, 80); scat(t, " ", 80); fmt_long(num, w); scat(t, num, 80);
        nf_print(t);
        wind_get(0, WF_TOP, &h, &d, &d, &d);
        wind_get(win, WF_FIRSTXYWH, &x, &y, &w, &hh);
        scpy(t, "TOP ", 80); fmt_long(num, h); scat(t, num, 80); scat(t, " MAIN ", 80); fmt_long(num, win); scat(t, num, 80);
        scat(t, " FIRST ", 80); fmt_long(num, w); scat(t, num, 80); scat(t, "x", 80); fmt_long(num, hh); scat(t, num, 80);
        nf_print(t);
    }
    else if (!strcmp(line, "avopen")) av_open_window(arg);
    else if (!strcmp(line, "winsize")) {      /* winsize X Y W H: uncover part of the desktop */
        void layout(void);
        int v[4] = { 0, 0, 0, 0 }, k = 0;
        char *q = arg;
        while (k < 4 && *q) { v[k++] = atoi(q); while (*q && *q != ' ') q++; while (*q == ' ') q++; }
        wind_set(win, WF_CURRXYWH, v[0], v[1], v[2], v[3]);
        layout();
        redraw_all();
    }
    else if (!strcmp(line, "host")) { char t[MAXPATH]; scpy(t, "HOST ", MAXPATH); scat(t, arg, MAXPATH); nf_print(t); }
    else if (!strcmp(line, "exists")) { char t[MAXPATH]; scpy(t, path_exists(arg) ? "EXISTS " : "MISSING ", MAXPATH); scat(t, arg, MAXPATH); nf_print(t); }
    else if (!strcmp(line, "ui")) test_real_ui = !strcmp(arg, "real");
    else if (!strcmp(line, "append")) {       /* append PATH TEXT: change a file behind Files' back */
        char *text_ = strchr(arg, ' ');
        long fh;
        if (text_) *text_++ = 0;
        fh = Fopen(arg, 1);
        if (fh >= 0) { Fseek(0, fh, 2); Fwrite(fh, strlen(text_ ? text_ : ""), text_ ? text_ : ""); Fwrite(fh, 2, "\r\n"); Fclose(fh); }
    }
    else if (!strcmp(line, "ontop")) {        /* what XaAES/MagiC send when a window is in front again */
        short m[8], top, d;
        wind_get(0, WF_TOP, &top, &d, &d, &d);
        m[0] = 31; m[1] = apid; m[2] = 0; m[3] = top; m[4] = m[5] = m[6] = m[7] = 0;
        appl_write(apid, 16, m);
    }
    else if (!strcmp(line, "exec")) test_real_exec = !strcmp(arg, "real");
    else if (!strcmp(line, "hostafter")) { char t[MAXPATH]; scpy(t, "HOSTAFTER ", MAXPATH); scat(t, arg, MAXPATH); nf_print(t); }
    else if (!strcmp(line, "click")) {        /* click L|R row N|path [right|double] */
        Lister *l = &listers[arg[0] == 'R' || arg[0] == 'r'];
        char *w = strchr(arg, ' ');
        int button = strstr(arg, "right") ? 2 : 1, clicks = strstr(arg, "double") ? 2 : 1;
        short x, y;
        if (w && !strncmp(w + 1, "path", 4)) { x = l->path_r.g_x + 2 * cw; y = l->path_r.g_y + l->path_r.g_h / 2; }   /* on the SOURCE/DEST tag */
        else { x = l->list_r.g_x + l->list_r.g_w / 2; y = l->list_r.g_y + (w ? atoi(w + 5) : 0) * ch + ch / 2; }
        test_click(x, y, button, clicks);
        nf_print(src ? "SRC R" : "SRC L");
    }
    else if (!strcmp(line, "menupick")) menu_pick(atoi(arg));
    else if (!strcmp(line, "menutitles")) {   /* how many titles are left highlighted */
        char t[40], num[12];
        int o, n = 0;
        for (o = menu_tree[2].ob_head; o != 2 && o >= 0; o = menu_tree[o].ob_next)
            if (menu_tree[o].ob_state & OS_SELECTED) { n++; scpy(t, "TITLE ON ", 40); fmt_long(num, o); scat(t, num, 40); nf_print(t); }
        scpy(t, "TITLES SELECTED ", 40); fmt_long(num, n); scat(t, num, 40); nf_print(t);
    }
    else if (!strcmp(line, "dump")) test_dump();
    else if (!strcmp(line, "shot")) { char t[80]; scpy(t, "SHOT ", 80); scat(t, arg, 80); nf_print(t); waiting = 25; }
    else if (!strcmp(line, "wait")) waiting = atoi(arg);
    else if (!strcmp(line, "quit")) { nf_print("DONE"); return 0; }
    else { char t[MAXPATH]; scpy(t, "UNKNOWN ", MAXPATH); scat(t, line, MAXPATH); nf_print(t); }
    return 1;
}
#endif
