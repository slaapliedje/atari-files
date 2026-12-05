/* Strings, paths, globs and number formatting. No stdio, to keep FILES.PRG small. */
#include "files.h"

static int lower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }

int istrcmp(const char *a, const char *b)
{
    while (*a && lower((unsigned char)*a) == lower((unsigned char)*b)) { a++; b++; }
    return lower((unsigned char)*a) - lower((unsigned char)*b);
}

int istrcmp_prefix(const char *s, const char *prefix)
{
    while (*prefix) {
        if (lower((unsigned char)*s) != lower((unsigned char)*prefix)) return 1;
        s++; prefix++;
    }
    return 0;
}

const char *err_text(long code)
{
    switch ((int)code) {
    case -13: return "the disk is write-protected";
    case -33: return "file not found";
    case -34: return "folder not found";
    case -35: return "too many open files";
    case -36: return "access denied (read-only, or in use)";
    case -39: return "not enough memory";
    case -46: return "invalid drive";
    case -48: return "can't move across drives";
    case -1: case -11: return "read error";
    case -10: return "write error (disk full?)";
    default: return "GEMDOS error";
    }
}

char *sdup(const char *s)
{
    char *d = malloc(strlen(s) + 1);
    if (d) strcpy(d, s);
    return d;
}

void scpy(char *dst, const char *src, int size)
{
    if (size <= 0) return;
    while (--size > 0 && *src) *dst++ = *src++;
    *dst = 0;
}

void scat(char *dst, const char *src, int size)
{
    int len = strlen(dst);
    scpy(dst + len, src, size - len);
}

/* '*' any run, '?' one character, [abc] / [a-z] sets; case-insensitive.
   "*.*" also matches names without a dot, as on TOS. */
int glob_match(const char *p, const char *n)
{
    if (p[0] == '*' && p[1] == '.' && p[2] == '*' && p[3] == 0) return 1;
    while (*p) {
        if (*p == '*') {
            while (*p == '*') p++;
            if (!*p) return 1;
            for (; *n; n++) if (glob_match(p, n)) return 1;
            return 0;
        }
        if (!*n) return 0;
        if (*p == '?') { p++; n++; continue; }
        if (*p == '[') {
            int ok = 0, c = lower((unsigned char)*n);
            p++;
            while (*p && *p != ']') {
                int a = lower((unsigned char)*p), b = a;
                if (p[1] == '-' && p[2] && p[2] != ']') { b = lower((unsigned char)p[2]); p += 2; }
                if (c >= a && c <= b) ok = 1;
                p++;
            }
            if (*p == ']') p++;
            if (!ok) return 0;
            n++;
            continue;
        }
        if (lower((unsigned char)*p) != lower((unsigned char)*n)) return 0;
        p++; n++;
    }
    return *n == 0;
}

/* "*.TXT;*.DOC" or "*.txt *.doc" or "*.txt,*.doc" */
int glob_any(const char *patterns, const char *name)
{
    char one[64];
    while (*patterns) {
        int len = 0;
        while (*patterns == ';' || *patterns == ' ' || *patterns == ',') patterns++;
        while (*patterns && *patterns != ';' && *patterns != ' ' && *patterns != ',') {
            if (len < 63) one[len++] = *patterns;
            patterns++;
        }
        one[len] = 0;
        if (len && glob_match(one, name)) return 1;
    }
    return 0;
}

void path_join(char *out, const char *dir, const char *name)
{
    char tmp[MAXPATH];
    scpy(tmp, dir, MAXPATH);
    if (*tmp && tmp[strlen(tmp) - 1] != '\\') scat(tmp, "\\", MAXPATH);
    scat(tmp, name, MAXPATH);
    strcpy(out, tmp);
}

const char *path_base(const char *path)
{
    const char *b = path, *p;
    for (p = path; *p; p++) if ((*p == '\\' || *p == ':') && p[1]) b = p + 1;
    return b;
}

void path_dir(char *out, const char *path)
{
    const char *b = path_base(path);
    int len = b - path;
    if (len >= MAXPATH) len = MAXPATH - 1;
    memmove(out, path, len);
    out[len] = 0;
}

void path_fix(char *path)
{
    int len = strlen(path);
    if (len && path[len - 1] != '\\' && len < MAXPATH - 1) { path[len] = '\\'; path[len + 1] = 0; }
}

static int stat_attr(const char *path, int *attr)
{
    _DTA dta, *old = Fgetdta();
    long r;
    char p[MAXPATH];
    scpy(p, path, MAXPATH);
    if (*p && p[strlen(p) - 1] == '\\') p[strlen(p) - 1] = 0;
    if (strlen(p) == 2 && p[1] == ':') { *attr = FA_DIR; return 1; } /* "C:" */
    Fsetdta(&dta);
    r = Fsfirst(p, FA_DIR | FA_HIDDEN | FA_SYSTEM | FA_RDONLY);
    Fsetdta(old);
    if (r != 0) return 0;
    *attr = dta.dta_attribute;
    return 1;
}

int path_exists(const char *path) { int a; return stat_attr(path, &a); }
int path_is_dir(const char *path) { int a; return stat_attr(path, &a) && (a & FA_DIR); }

char *fmt_long(char *out, long v)
{
    char tmp[20];
    int i = 0, n = 0, neg = v < 0;
    unsigned long u = neg ? -v : v;
    do {
        if (n && n % 3 == 0) tmp[i++] = ',';
        tmp[i++] = '0' + u % 10; u /= 10; n++;
    } while (u);
    if (neg) tmp[i++] = '-';
    n = 0;
    while (i) out[n++] = tmp[--i];
    out[n] = 0;
    return out;
}

static char *fmt_plain(char *out, unsigned long u)
{
    char tmp[12];
    int i = 0, n = 0;
    do { tmp[i++] = '0' + u % 10; u /= 10; } while (u);
    while (i) out[n++] = tmp[--i];
    out[n] = 0;
    return out;
}

/* Fits 7 columns: 1234567, 12345K, 1234M */
char *fmt_size(char *out, long v)
{
    if (v < 10000000L) return fmt_plain(out, v);
    if (v < 1000000000L) { fmt_plain(out, (v + 1023) / 1024); return strcat(out, "K"); }
    fmt_plain(out, (v + 1048575L) / 1048576L);
    return strcat(out, "M");
}

/* GEMDOS dates count years from 1980; shown as YYYY-MM-DD */
char *fmt_date(char *out, unsigned short date)
{
    int y = 1980 + (date >> 9), m = (date >> 5) & 15, d = date & 31;
    out[0] = '0' + y / 1000; out[1] = '0' + y / 100 % 10; out[2] = '0' + y / 10 % 10; out[3] = '0' + y % 10;
    out[4] = '-'; out[5] = '0' + m / 10; out[6] = '0' + m % 10;
    out[7] = '-'; out[8] = '0' + d / 10; out[9] = '0' + d % 10; out[10] = 0;
    return out;
}

int str_has(const char *hay, long len, const char *needle)
{
    long i;
    int nl = strlen(needle), j;
    if (!nl) return 1;
    for (i = 0; i + nl <= len; i++) {
        for (j = 0; j < nl; j++)
            if (lower((unsigned char)hay[i + j]) != lower((unsigned char)needle[j])) break;
        if (j == nl) return 1;
    }
    return 0;
}
