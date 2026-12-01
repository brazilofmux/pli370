/* libpli.c -- the PL/I run time for SLOW-32, P1's part: the PRINT
 * file SYSPRINT, list-directed output, the conversion of fixed values
 * to characters, and the character string operations.
 *
 * Stream output follows the standard's model (X3.74-1987, 8.8.2 and
 * 8.8.3): a file has a current column (0 at the start of a line) and
 * line (1 at the top of a page); a linemark is "\n", a pagemark "\f",
 * a carriage return "\r".  What G leaves to the implementation
 * (1.5.2 items 44-46) is PL/I (F)'s, from its IHETAB: LINESIZE 120,
 * PAGESIZE 60, tab positions 25, 49, 73, 97 and 121 -- and 1, which G's
 * PUT-LIST needs to start a line's first item in column 1.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct pli_file {
    int col;        /* symbols on the current line */
    int line;       /* the current line of the page, from 1 */
    int page;       /* PAGENO */
    int linesize;
    int pagesize;
    int print;
    int ntab;
    int tab[8];
    int t;          /* PUT-LIST's t: the next item's tab count */
};

struct pli_file pli_sysprint = { 0, 1, 1, 120, 60, 1, 6, { 1, 25, 49, 73, 97, 121 }, 1 };

static FILE *out_of(struct pli_file *f) { (void)f; return stdout; }

/* --- the stream items (8.8.2.7, 8.8.2.8) --- */

static void put_linemark(struct pli_file *f) {
    putc('\n', out_of(f));
    f->col = 0;
    f->line = f->line + 1;
}

static void put_pagemark(struct pli_file *f) {
    putc('\f', out_of(f));
    f->col = 0;
    f->line = 1;
    f->page = f->page + 1;
}

/* ENDPAGE's standard system action: a new page (P4 adds ON-units) */
static void raise_endpage(struct pli_file *f) {
    put_pagemark(f);
}

static void out_symbol(struct pli_file *f, int c) {
    if (f->col >= f->linesize) {
        if (f->print && f->line == f->pagesize) {
            put_linemark(f);
            raise_endpage(f);
        } else put_linemark(f);
    }
    putc(c, out_of(f));
    f->col = f->col + 1;
}

/* --- SKIP, LINE, PAGE (8.8.3.1, 8.8.2.10, 8.8.2.11) --- */

void pli_put_skip(struct pli_file *f, int w) {
    int k;
    if (w == 0) {
        putc('\r', out_of(f));
        f->col = 0;
        return;
    }
    if (w < 0) w = 1;
    if (!f->print) {
        for (k = 0; k < w; k++) put_linemark(f);
        return;
    }
    if (f->pagesize >= f->line + w || f->line > f->pagesize) {
        for (k = 0; k < w; k++) put_linemark(f);
        return;
    }
    for (k = f->line; k <= f->pagesize; k++) put_linemark(f);
    raise_endpage(f);
}

void pli_put_page(struct pli_file *f) {
    put_pagemark(f);
}

void pli_put_line(struct pli_file *f, int w) {
    int k;
    if (f->col == 0 && f->line == w) return;
    if (f->line < w && w <= f->pagesize) {
        pli_put_skip(f, w - f->line);
        return;
    }
    if ((f->pagesize > f->line && f->line >= w) || (w > f->pagesize && f->pagesize >= f->line)) {
        for (k = f->line; k <= f->pagesize; k++) put_linemark(f);
        raise_endpage(f);
        return;
    }
    pli_put_page(f);
}

/* --- PUT LIST (8.8.2.4) --- */

static void output_tab(struct pli_file *f) {
    int i;
    int tv;
    tv = -1;
    for (i = 0; i < f->ntab; i++)
        if (f->tab[i] > f->col + 1) { tv = f->tab[i]; break; }
    if (tv < 0) return;
    while (f->col < tv - 1) out_symbol(f, ' ');
}

static void tab(struct pli_file *f, int w) {
    int i;
    int n;
    if (w == 0) return;
    n = 0;
    for (i = 0; i < f->ntab; i++)
        if (f->col < f->tab[i] - 1 && f->tab[i] - 1 < f->linesize) n = n + 1;
    if (n >= w) {
        for (i = 0; i < w; i++) output_tab(f);
        return;
    }
    pli_put_skip(f, 1);
    if (f->ntab > 0 && f->tab[0] != 1) output_tab(f);
}

/* PUT-LIST Step 3, once for the statement: no tab before its first
 * item if the column is at a tab position already; every later item
 * tabs once (Step 8). */
void pli_put_list(struct pli_file *f) {
    int i;
    f->t = 1;
    if (!f->print) { f->t = f->col > 0; return; }
    for (i = 0; i < f->ntab; i++)
        if (f->col == f->tab[i] - 1) { f->t = 0; break; }
}

static void put_item(struct pli_file *f, const char *s, int n) {
    int i;
    if (f->print) tab(f, f->t);
    else if (f->t) out_symbol(f, ' ');
    f->t = 1;
    if (n > f->linesize - f->col && f->col != 0) pli_put_skip(f, 1);
    for (i = 0; i < n; i++) out_symbol(f, (unsigned char)s[i]);
}

void pli_put_char(struct pli_file *f, const char *s, int n) {
    if (n < 0) n = 0;
    if (f->print) { put_item(f, s, n); return; }
    {
        /* a non-print file: quoted, quotes doubled */
        char *b;
        int i;
        int k;
        b = malloc((size_t)n * 2 + 3);
        k = 0;
        b[k++] = '\'';
        for (i = 0; i < n; i++) { b[k++] = s[i]; if (s[i] == '\'') b[k++] = '\''; }
        b[k++] = '\'';
        put_item(f, b, k);
        free(b);
    }
}

void pli_put_bit1(struct pli_file *f, int v) {
    char b[4];
    b[0] = '\'';
    b[1] = v ? '1' : '0';
    b[2] = '\'';
    b[3] = 'B';
    put_item(f, b, 4);
}

/* CONVERT-TO-CHARACTER of FIXED DECIMAL(p,q), p >= q >= 0 (9.6.1.5):
 * the pictures '(2)B(p)-9', '-9V.(q)9' for p = q, 'B(n)-9V.(q)9'
 * with n = p-q otherwise.  The digits drift: leading zeros blank, the
 * sign just before the first digit. */
static int fix_chars(char *buf, long long v, int p, int q) {
    char d[40];
    int nd;
    int w;
    int neg;
    unsigned long long u;
    int i;
    int k;
    int ip;    /* drifting integer positions */
    neg = v < 0;
    u = neg ? (unsigned long long)(-(v + 1)) + 1 : (unsigned long long)v;
    nd = 0;
    do { d[nd++] = (char)('0' + u % 10); u = u / 10; } while (u);
    while (nd < q + 1) d[nd++] = '0';     /* the 9 before V, and the fraction */
    if (q == 0) { w = p + 3; ip = p + 1; }
    else if (p == q) { w = q + 3; ip = 2; }
    else { w = (p - q) + 1 + 1 + 1 + q; ip = p - q + 1; }
    for (i = 0; i < w; i++) buf[i] = ' ';
    k = w - 1;
    for (i = 0; i < q; i++) buf[k--] = d[i];
    if (q > 0) buf[k--] = '.';
    for (i = q; i < nd; i++) buf[k--] = d[i];
    if (neg && k >= 0) buf[k--] = '-';
    (void)ip;
    return w;
}

void pli_fix2char(char *buf, int v, int p, int q) {
    fix_chars(buf, v, p, q);
}

void pli_put_fixed(struct pli_file *f, int v, int p, int q) {
    char b[48];
    int n;
    n = fix_chars(b, v, p, q);
    put_item(f, b, n);
}

/* --- character strings --- */

/* dst(1:dlen) = src(1:slen), blank-padded or cut (G 7.x ASSIGN) */
void pli_cmove(char *dst, int dlen, const char *src, int slen) {
    if (slen > dlen) slen = dlen;
    if (slen > 0) memmove(dst, src, (size_t)slen);
    if (dlen > slen) memset(dst + slen, ' ', (size_t)(dlen - slen));
}

/* a VARYING target: its halfword length, then the characters */
void pli_vmove(char *dst, int max, const char *src, int slen) {
    unsigned short n;
    if (slen > max) slen = max;
    if (slen < 0) slen = 0;
    if (slen > 0) memmove(dst + 2, src, (size_t)slen);
    n = (unsigned short)slen;
    memcpy(dst, &n, 2);
}

int pli_cat(char *buf, const char *a, int al, const char *b, int bl) {
    if (al > 0) memmove(buf, a, (size_t)al);
    if (bl > 0) memmove(buf + al, b, (size_t)bl);
    return al + bl;
}

/* the shorter padded with blanks (G 9.4.2.6.1); the collating sequence
 * is the target's character codes */
int pli_ccmp(const char *a, int al, const char *b, int bl) {
    int n;
    int i;
    n = al > bl ? al : bl;
    for (i = 0; i < n; i++) {
        unsigned char x;
        unsigned char y;
        x = i < al ? (unsigned char)a[i] : ' ';
        y = i < bl ? (unsigned char)b[i] : ' ';
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

int pli_index(const char *s, int sl, const char *t, int tl) {
    int i;
    if (tl <= 0 || sl <= 0 || tl > sl) return 0;
    for (i = 0; i + tl <= sl; i++)
        if (memcmp(s + i, t, (size_t)tl) == 0) return i + 1;
    return 0;
}

/* --- the program --- */

void pli_start(void) {
}

/* FINISH, then the end of the program: SYSPRINT's last line ended */
void pli_finish(void) {
    if (pli_sysprint.col > 0) put_linemark(&pli_sysprint);
    fflush(stdout);
}

void pli_stop(void) {
    pli_finish();
    exit(0);
}

/* ERROR's standard system action (G 6.5.4): a comment, FINISH, the end */
static void raise_error(const char *what, int line) {
    fflush(stdout);
    fprintf(stderr, "pli: ERROR condition raised: %s (line %d)\n", what, line);
    pli_finish();
    exit(1);
}

void pli_select_error(int line) { raise_error("no WHEN of the SELECT applies and it has no OTHERWISE", line); }
void pli_no_return(int line) { raise_error("the END of a function procedure was reached", line); }
