/* Files for the Atari ST: a Directory Opus style dual-lister file manager. */
#ifndef FILES_H
#define FILES_H

#include <gem.h>
#include <osbind.h>
#include <mint/mintbind.h>
#include <mint/ostruct.h>
#include <stdlib.h>
#include <string.h>

#define VERSION "0.6.2"
#define MAXPATH 256
#define MAXNAME 128

/* ---- system ------------------------------------------------------------ */

extern short vh;                 /* VDI virtual workstation */
extern short cw, ch;              /* system font cell */
extern short scr_w, scr_h;
extern short desk_x, desk_y, desk_w, desk_h;
extern int has_mint, has_magic;   /* long names, Dxreaddir, multitasking AES */
extern int multitask;             /* AES runs other apps alongside us */
extern char app_dir[MAXPATH];     /* where FILES.PRG lives (and FILES.CFG) */

/* ---- entries and listers ----------------------------------------------- */

enum { MARK_NONE, MARK_NEW, MARK_NEWER, MARK_OLDER, MARK_DIFF, MARK_SAME };
enum { L_DIR, L_DRIVES, L_FIND };
enum { SORT_NAME, SORT_SIZE, SORT_DATE, SORT_TYPE, SORT_FOLDER };

typedef struct {
    long name;                 /* offset into the lister's name pool */
    long size;
    unsigned short time, date; /* GEMDOS format */
    unsigned char attr;
    unsigned char sel;
    unsigned char mark;
    unsigned char up;          /* the ".." row: goes to the parent, never selected */
} Entry;

typedef struct {
    int mode;
    char path[MAXPATH];        /* "C:\FOO\" (always ends in \); find: where it started */
    char title[MAXPATH];       /* find: what was searched for */
    Entry *e;
    int n, cap;
    char *pool;
    long pool_used, pool_cap;
    int top, cursor;
    int sort;                  /* SORT_NAME ... */
    GRECT path_r, list_r, bar_r; /* path bar, rows, scrollbar */
} Lister;

extern Lister listers[2];
extern int src;                /* index of SOURCE lister; DEST is 1 - src */
#define SRC (&listers[src])
#define DST (&listers[1 - src])

const char *ename(Lister *l, Entry *e);
int  lister_load(Lister *l, const char *path);
void lister_drives(Lister *l);
void lister_reload(Lister *l);
void lister_clear(Lister *l);
int  lister_add(Lister *l, const char *name, long size, unsigned short time, unsigned short date, int attr);
void lister_sort(Lister *l);
int  lister_count_sel(Lister *l, long *bytes);
void lister_select_glob(Lister *l, const char *globs, int select);
void lister_full_path(Lister *l, Entry *e, char *out);
int  lister_find(Lister *l, const char *name);
int  lister_rows(Lister *l);
int  lister_real_count(Lister *l);   /* entries, not counting ".." */
void lister_scroll_to(Lister *l, int row);
void lister_open(Lister *l, int row, int other);
void lister_parent(Lister *l);
long dir_read(Lister *l, const char *path);
void lister_free(Lister *l);

/* ---- screen ------------------------------------------------------------ */

extern short win;              /* main window */
extern GRECT work;
void layout(void);
void redraw_all(void);
void redraw_lister(Lister *l);
void redraw_status(void);
void redraw_rect(short handle, GRECT *r);
int  intersect(const GRECT *a, GRECT *b);  /* b becomes the overlap; 0 if none */
void handle_message(short *msg);
extern int quit_requested;
void status_message(const char *text);
extern OBJECT *menu_tree;
void set_source(int index);

/* ---- button bank ------------------------------------------------------- */

void bank_layout(GRECT *area, int *height);
void bank_draw(GRECT *clip);
int  bank_hit(short x, short y);  /* button index or -1 */
void bank_flash(int index);
int  bank_track(int index);       /* pressed with the mouse: 1 if released over it */

/* ---- config ------------------------------------------------------------ */

enum { RUN_NORMAL, RUN_OUTPUT, RUN_WAIT };

typedef struct {
    char *label, *command, *right, *key;
    int run;
    unsigned short keycode, keymods; /* parsed key */
} Command;

typedef struct {
    char *name;
    char **globs;
    int nglobs;
    char *open;
} Filetype;

typedef struct {
    int confirm_delete, confirm_copy, copy_dates, show_hidden, parent_entry;
    int columns;
    char *editor;
    char *desktop_inf;
    char *picture_viewer;           /* zView or another; empty: look for zView */          /* where the desktop keeps its program assignments, if not found */
    Command *buttons; int nbuttons;
    Command *hotkeys; int nhotkeys;
    Filetype *types; int ntypes;
} Config;

extern Config cfg;
extern char cfg_path[MAXPATH];
int  config_load(void);       /* writes the default if missing; 0 on error (alert shown) */
Filetype *filetype_for(const char *name);
int  parse_key(const char *text, unsigned short *code, unsigned short *mods);

/* ---- commands ---------------------------------------------------------- */

void run_command(const char *command, int run);
int  selected_paths(char ***out);
void free_paths(char **paths, int n);
int  key_command(short key, short kstate); /* configured hotkey/button key? */
void run_builtin_or_program(const char *text, int run, Lister *l, int row);

/* ---- file operations --------------------------------------------------- */

void op_copy(int move, const char *as);
void op_copy_to(int move, const char *as, const char *dir); /* selection -> dir */
void copy_paths(char **paths, int n, int move, const char *as, const char *dir);
void op_delete(void);
void op_rename(void);
void op_makedir(const char *name);
void op_info(void);
void op_sort(const char *how);
void op_save_list(const char *path);
void op_attrib(void);
void op_touch(const char *date);
int  copy_file(const char *from, const char *to, int keep_date);
int  copy_tree(const char *from, const char *to, int move);
int  delete_tree(const char *path);

/* ---- tools ------------------------------------------------------------- */

void find_files(void);
void locate(void);
void compare_listers(void);
void compare_files(void);
char *load_file(const char *path, long *len);
void reload_listers(void);
int  edit_with_editor(const char *path);   /* 1 if an editor was started */
void compare_report(const char *a, const char *b, char *x, long nx, char *y, long ny);
typedef struct { char *s; int len; unsigned long hash; } Line;
Line *split_lines(char *buf, long len, int *count);   /* CR LF and LF alike */
int  same_line(const Line *a, const Line *b);
void resync(Line *a, int na, int i, Line *b, int nb, int j, int *k1, int *k2);
int  binary_buf(const char *buf, long len);

/* ---- the compare window (cmpview.c) -------------------------------------- */

void cmpview_open(const char *a, const char *b, char *x, long nx, char *y, long ny);  /* takes x, y */
int  cmpview_event(short *msg);
int  cmpview_key(short key, short kstate);
int  cmpview_click(short mx, short my);
void cmpview_close(void);
void cmpview_hide(void);          /* around a single-tasking launch */
void cmpview_show(void);
void sync_folders(void);
void viewer_open(const char *path, int hex);
int  viewer_event(short *msg);     /* handled a message for a viewer window? */
int  viewer_key(short key, short kstate);
void viewer_close_all(void);
int  run_program(const char *prog, const char *tail, int run);
void open_file(const char *path);  /* filetype, desktop's program, text viewer, or ask */
int  looks_like_text(const char *path);

/* ---- desktop: AV protocol, drag and drop ---- */

extern short apid;
extern short av_server;            /* desktop's AES id (AV server), or -1 */
void av_init(void);
void av_exit(void);
int  av_message(short *msg);       /* handled? */
int  av_start_program(const char *path, const char *args); /* desktop opens it */
int  av_open_window(const char *path);
void drag_files(Lister *l);        /* mouse is down and leaving the lister */
void drop_files(short x, short y, short kstate); /* the SOURCE selection, dropped at x,y */
int  desktop_app_for(const char *path, char *app, int *via_av); /* desktop's program for a file */

/* ---- dialogs ----------------------------------------------------------- */

int  prompt(const char *title, const char *label, char *buf, int maxlen);
int  choose(const char *text, const char **buttons, int nbuttons, int def);
int  alertf(int def, const char *buttons, const char *fmt, ...);
void progress_begin(const char *title);
int  progress_update(const char *line, long done, long total); /* 0 = cancelled */
void progress_end(void);

/* ---- utilities --------------------------------------------------------- */

int  glob_match(const char *pattern, const char *name); /* case-insensitive */
int  glob_any(const char *patterns, const char *name);   /* "*.TXT;*.DOC" */
void path_join(char *out, const char *dir, const char *name);
const char *path_base(const char *path);
void path_dir(char *out, const char *path); /* "C:\FOO\BAR.TXT" -> "C:\FOO\" */
void path_fix(char *path);                  /* trailing backslash for dirs */
int  path_is_dir(const char *path);
int  path_exists(const char *path);
char *fmt_long(char *out, long value);      /* 12,345 */
char *fmt_size(char *out, long value);      /* 12345 or 123K or 12M */
char *fmt_date(char *out, unsigned short date);
int  istrcmp(const char *a, const char *b);
int  istrcmp_prefix(const char *s, const char *prefix); /* 0 if s starts with prefix */
const char *err_text(long code);
char *sdup(const char *s);
void scpy(char *dst, const char *src, int size);
void scat(char *dst, const char *src, int size);
int  str_has(const char *hay, long len, const char *needle); /* case-insensitive */

/* ---- test hooks -------------------------------------------------------- */

#ifdef FILES_TEST
void nf_print(const char *text);
void test_start(void);
int  test_step(void);          /* 1 while the script is running */
int  test_answer(char *buf, int maxlen); /* queued prompt answer */
int  test_choice(void);        /* queued button choice, or 0 */
void test_dump(void);
extern int test_real_exec;      /* really start programs (exec real) */
extern int test_real_ui;       /* show real dialogs (and screenshot them) instead of answering */
#endif

#endif
