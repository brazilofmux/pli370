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
#include <math.h>
#include <time.h>
#include <sys/time.h>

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

/* --- FIXED DECIMAL ---
 *
 * A FIXED DECIMAL(p,q) variable is packed decimal, as on S/370: p/2+1
 * bytes, two digits a byte, the last byte's low half the sign (C plus,
 * D minus; F and A-F read as their usual signs).  A value is passed as
 * its address and a descriptor, p | q << 8.
 *
 * The arithmetic is on digit arrays, so that a product of two fifteen-
 * digit values, or a quotient scaled to fifteen digits (G 9.4.2.5),
 * is exact before ARITHMETIC-RESULT (G 9.2.4) cuts it to the result's
 * precision: truncated toward zero to q fraction digits, and to p
 * digits in all (the high ones lost, as S/370's AP loses them; the
 * FIXEDOVERFLOW and SIZE conditions are P4's). */

#define DEC_MAX 80

typedef struct {
    int neg;
    int n;                      /* digits used */
    int q;                      /* fraction digits */
    unsigned char d[DEC_MAX];   /* d[0] the least significant */
} Dec;

/* conditions (G 6.5): see "the conditions" below */
#define C_CONVERSION 1
#define C_FIXEDOVERFLOW 2
#define C_OVERFLOW 3
#define C_SIZE 4
#define C_UNDERFLOW 5
#define C_ZERODIVIDE 6
#define C_AREA 7
#define C_ERROR 8
#define C_FINISH 9
#define C_STORAGE 10
void pli_raise(int cond, int oncode, int line, const char *name, const char *detail);
static void raise_error(const char *what, int line);
static int conv_retry(const char **s, int *n, int oncode, int line);

static void dec_trim(Dec *x) {
    while (x->n > 0 && x->d[x->n - 1] == 0) x->n = x->n - 1;
    if (x->n == 0) x->neg = 0;
}

static void dec_unpack(Dec *x, const unsigned char *a, int desc) {
    int p;
    int nb;
    int i;
    int k;
    int s;
    p = desc & 255;
    nb = p / 2 + 1;
    x->q = (desc >> 8) & 255;
    s = a[nb - 1] & 15;
    x->neg = s == 0xD || s == 0xB;
    k = 0;
    for (i = nb - 1; i >= 0; i--) {
        if (i != nb - 1) x->d[k++] = (unsigned char)(a[i] & 15);
        x->d[k++] = (unsigned char)(a[i] >> 4);
    }
    x->n = k < p ? k : p;
    for (i = 0; i < x->n; i++) if (x->d[i] > 9) x->d[i] = 0;
    dec_trim(x);
}

/* x to scale q: drop or add fraction digits (truncation toward 0) */
static void dec_rescale(Dec *x, int q) {
    int i;
    int s;
    if (x->q > q) {
        s = x->q - q;
        for (i = 0; i + s < x->n; i++) x->d[i] = x->d[i + s];
        x->n = x->n > s ? x->n - s : 0;
    } else if (x->q < q) {
        s = q - x->q;
        if (x->n + s > DEC_MAX) s = DEC_MAX - x->n;
        for (i = x->n - 1; i >= 0; i--) x->d[i + s] = x->d[i];
        for (i = 0; i < s; i++) x->d[i] = 0;
        if (x->n > 0) x->n = x->n + s;
    }
    x->q = q;
    dec_trim(x);
}

static void dec_pack(unsigned char *r, int desc, Dec *x) {
    int p;
    int nb;
    int i;
    int k;
    unsigned char dig[DEC_MAX];
    p = desc & 255;
    nb = p / 2 + 1;
    dec_rescale(x, (desc >> 8) & 255);
    for (i = 0; i < 2 * nb; i++) dig[i] = (unsigned char)(i < x->n && i < p ? x->d[i] : 0);
    k = 0;
    for (i = nb - 1; i >= 0; i--) {
        if (i == nb - 1) {
            int nz;
            int j;
            nz = 0;
            for (j = 0; j < p && j < x->n; j++) if (x->d[j]) nz = 1;
            r[i] = (unsigned char)((dig[k++] << 4) | (x->neg && nz ? 0xD : 0xC));
        } else {
            r[i] = (unsigned char)(dig[k] | (dig[k + 1] << 4));
            k = k + 2;
        }
    }
}

static void dec_from_ll(Dec *x, long long v, int q) {
    unsigned long long u;
    x->neg = v < 0;
    u = x->neg ? (unsigned long long)(-(v + 1)) + 1 : (unsigned long long)v;
    x->n = 0;
    while (u) { x->d[x->n++] = (unsigned char)(u % 10); u = u / 10; }
    x->q = q;
}

/* the value truncated to an integer, as a long long (low digits kept) */
static long long dec_to_ll(const Dec *x, int q) {
    long long v;
    int i;
    Dec t;
    t = *x;
    dec_rescale(&t, q);
    v = 0;
    for (i = t.n - 1; i >= 0; i--) v = v * 10 + t.d[i];
    return t.neg ? -v : v;
}

static int mag_cmp(const Dec *a, const Dec *b) {
    int i;
    if (a->n != b->n) return a->n < b->n ? -1 : 1;
    for (i = a->n - 1; i >= 0; i--)
        if (a->d[i] != b->d[i]) return a->d[i] < b->d[i] ? -1 : 1;
    return 0;
}

/* a and b at one scale first */
static void dec_align(Dec *a, Dec *b) {
    int q;
    q = a->q > b->q ? a->q : b->q;
    dec_rescale(a, q);
    dec_rescale(b, q);
}

static void mag_add(Dec *r, const Dec *a, const Dec *b) {
    int i;
    int c;
    int n;
    n = a->n > b->n ? a->n : b->n;
    c = 0;
    for (i = 0; i < n || c; i++) {
        int s;
        if (i >= DEC_MAX) break;
        s = c + (i < a->n ? a->d[i] : 0) + (i < b->n ? b->d[i] : 0);
        r->d[i] = (unsigned char)(s % 10);
        c = s / 10;
    }
    r->n = i;
}

/* |a| >= |b| */
static void mag_sub(Dec *r, const Dec *a, const Dec *b) {
    int i;
    int c;
    c = 0;
    for (i = 0; i < a->n; i++) {
        int s;
        s = a->d[i] - c - (i < b->n ? b->d[i] : 0);
        c = s < 0;
        r->d[i] = (unsigned char)(s < 0 ? s + 10 : s);
    }
    r->n = a->n;
    dec_trim(r);
}

static void dec_addsub(Dec *r, Dec a, Dec b, int sub) {
    if (sub) b.neg = !b.neg && b.n > 0;
    dec_align(&a, &b);
    r->q = a.q;
    if (a.neg == b.neg) { mag_add(r, &a, &b); r->neg = a.neg; }
    else if (mag_cmp(&a, &b) >= 0) { mag_sub(r, &a, &b); r->neg = a.neg; }
    else { mag_sub(r, &b, &a); r->neg = b.neg; }
    dec_trim(r);
}

static void dec_mul(Dec *r, const Dec *a, const Dec *b) {
    int i;
    int j;
    int t[2 * DEC_MAX];
    int n;
    n = a->n + b->n;
    if (n > DEC_MAX) n = DEC_MAX;
    for (i = 0; i < n; i++) t[i] = 0;
    for (i = 0; i < a->n; i++)
        for (j = 0; j < b->n && i + j < n; j++) t[i + j] += a->d[i] * b->d[j];
    for (i = 0; i < n; i++) {
        if (i + 1 < n) t[i + 1] += t[i] / 10;
        r->d[i] = (unsigned char)(t[i] % 10);
    }
    r->n = n;
    r->q = a->q + b->q;
    r->neg = a->neg != b->neg;
    dec_trim(r);
}

/* the quotient's integer part, truncated, and the remainder:
 * magnitudes of integers (scales ignored) */
static void mag_divmod(Dec *quo, Dec *rem, const Dec *a, const Dec *b) {
    int i;
    Dec r;
    r.n = 0; r.neg = 0; r.q = 0;
    quo->n = a->n; quo->neg = 0; quo->q = 0;
    for (i = a->n - 1; i >= 0; i--) {
        int k;
        int dgt;
        /* r = r * 10 + a.d[i] */
        if (r.n > 0 || a->d[i]) {
            for (k = r.n; k > 0; k--) r.d[k] = r.d[k - 1];
            r.d[0] = a->d[i];
            r.n = r.n + 1;
            dec_trim(&r);
        }
        dgt = 0;
        while (mag_cmp(&r, b) >= 0) { Dec t; mag_sub(&t, &r, b); r = t; r.q = 0; dgt = dgt + 1; }
        quo->d[i] = (unsigned char)dgt;
    }
    dec_trim(quo);
    *rem = r;
}

/* a / b scaled to rq fraction digits, truncated (G 9.4.2.5) */
static void dec_div(Dec *r, Dec a, Dec b, int rq, int line) {
    int e;
    Dec rem;
    if (b.n == 0) pli_raise(C_ZERODIVIDE, 320, line, NULL, NULL);
    /* value = (A / 10^qa) / (B / 10^qb); r = trunc(A * 10^(rq+qb-qa) / B) */
    e = rq + b.q - a.q;
    a.q = 0;
    b.q = 0;
    if (e >= 0) { a.q = 0; dec_rescale(&a, e); a.q = 0; }
    else { dec_rescale(&b, -e); b.q = 0; }
    mag_divmod(r, &rem, &a, &b);
    r->neg = (a.neg != b.neg) && r->n > 0;
    r->q = rq;
}

/* v = u - w*floor(u/w) (G 9.5.4.49) */
static void dec_mod(Dec *r, Dec u, Dec w, int line) {
    Dec quo;
    Dec rem;
    Dec a;
    Dec b;
    if (w.n == 0) pli_raise(C_ZERODIVIDE, 320, line, NULL, NULL);
    dec_align(&u, &w);
    a = u; b = w;
    a.q = 0; b.q = 0;
    mag_divmod(&quo, &rem, &a, &b);
    rem.q = u.q;
    rem.neg = u.neg && rem.n > 0;
    /* rem has u's sign; floor wants w's */
    if (rem.n > 0 && rem.neg != w.neg) {
        Dec t;
        dec_addsub(&t, rem, w, 0);
        rem = t;
    }
    *r = rem;
}

#define DOP_ADD    0
#define DOP_SUB    1
#define DOP_MUL    2
#define DOP_DIV    3
#define DOP_MOD    4
#define DOP_MAX    5
#define DOP_MIN    6
#define DOP_NEG    7
#define DOP_ABS    8
#define DOP_CEIL   9
#define DOP_FLOOR 10
#define DOP_TRUNC 11
#define DOP_ROUND 12   /* bd: the digit count n */
#define DOP_MOVE  13

static int dec_cmp(Dec a, Dec b) {
    int m;
    dec_align(&a, &b);
    if (a.neg != b.neg) return a.neg ? -1 : 1;
    m = mag_cmp(&a, &b);
    return a.neg ? -m : m;
}

/* r(rd) = a(ad) op b(bd); the line is the statement's, for a message */
void pli_dec(int op, unsigned char *r, int rd, const unsigned char *a, int ad,
             const unsigned char *b, int bd, int line) {
    Dec x;
    Dec y;
    Dec z;
    dec_unpack(&x, a, ad);
    if (op <= DOP_MIN) dec_unpack(&y, b, bd);
    switch (op) {
    case DOP_ADD: dec_addsub(&z, x, y, 0); break;
    case DOP_SUB: dec_addsub(&z, x, y, 1); break;
    case DOP_MUL: dec_mul(&z, &x, &y); break;
    case DOP_DIV: dec_div(&z, x, y, (rd >> 8) & 255, line); break;
    case DOP_MOD: dec_mod(&z, x, y, line); break;
    case DOP_MAX: z = dec_cmp(x, y) >= 0 ? x : y; break;
    case DOP_MIN: z = dec_cmp(x, y) <= 0 ? x : y; break;
    case DOP_NEG: z = x; z.neg = !x.neg && x.n > 0; break;
    case DOP_ABS: z = x; z.neg = 0; break;
    case DOP_CEIL:
    case DOP_FLOOR:
    case DOP_TRUNC: {
        Dec t;
        int frac;
        t = x;
        dec_rescale(&t, 0);
        z = t;
        /* was anything cut off? */
        t.q = 0;
        dec_rescale(&t, x.q);
        frac = dec_cmp(t, x) != 0;
        if (frac && ((op == DOP_CEIL && !x.neg) || (op == DOP_FLOOR && x.neg))) {
            Dec one;
            dec_from_ll(&one, x.neg ? -1 : 1, 0);
            dec_addsub(&z, z, one, 0);
        }
        break;
    }
    case DOP_ROUND: {
        /* half away from zero at n fraction digits (G 9.5.4.61) */
        Dec h;
        int n;
        n = bd;
        z = x;
        if (z.q > n) {
            dec_from_ll(&h, 5, n + 1);
            h.neg = x.neg;
            dec_addsub(&z, x, h, 0);
            dec_rescale(&z, n);
        }
        break;
    }
    default:
        z = x;
        break;
    }
    dec_pack(r, rd, &z);
}

int pli_dec_cmp(const unsigned char *a, int ad, const unsigned char *b, int bd) {
    Dec x;
    Dec y;
    dec_unpack(&x, a, ad);
    dec_unpack(&y, b, bd);
    return dec_cmp(x, y);
}

/* CONVERT to FIXED BINARY: the fraction truncated (G 9.6.1.2) */
int pli_dec2int(const unsigned char *a, int ad) {
    Dec x;
    dec_unpack(&x, a, ad);
    return (int)dec_to_ll(&x, 0);
}

void pli_int2dec(unsigned char *r, int rd, int v) {
    Dec x;
    dec_from_ll(&x, v, 0);
    dec_pack(r, rd, &x);
}

int pli_dec2char(char *buf, const unsigned char *a, int ad) {
    Dec x;
    int q;
    q = (ad >> 8) & 255;
    dec_unpack(&x, a, ad);
    return fix_chars(buf, dec_to_ll(&x, q), ad & 255, q);
}

void pli_put_dec(struct pli_file *f, const unsigned char *a, int ad) {
    char b[48];
    int n;
    n = pli_dec2char(b, a, ad);
    put_item(f, b, n);
}

/* --- FLOAT ---
 *
 * FLOAT is the machine's: IEEE single for FLOAT BINARY(p <= 21) and
 * FLOAT DECIMAL(p <= 6), double past them (G 1.5.2 item 20).  The run
 * time works in double; the compiler narrows. */

double pli_dec2dbl(const unsigned char *a, int ad) {
    Dec x;
    double v;
    int i;
    dec_unpack(&x, a, ad);
    v = 0;
    for (i = x.n - 1; i >= 0; i--) v = v * 10 + x.d[i];
    for (i = 0; i < x.q; i++) v = v / 10;
    return x.neg ? -v : v;
}

/* CONVERT to FIXED DECIMAL: truncated toward zero at rd's scale */
void pli_dbl2dec(unsigned char *r, int rd, double x) {
    char b[64];
    Dec z;
    int q;
    int i;
    int n;
    q = (rd >> 8) & 255;
    /* the digits exactly enough: %.*f rounds, so one more digit,
     * then cut */
    snprintf(b, sizeof(b), "%.*f", q + 1, x < 0 ? -x : x);
    n = (int)strlen(b);
    z.n = 0;
    z.neg = x < 0;
    z.q = q;
    for (i = n - 2; i >= 0 && z.n < DEC_MAX; i--)
        if (b[i] >= '0' && b[i] <= '9') z.d[z.n++] = (unsigned char)(b[i] - '0');
    dec_trim(&z);
    dec_pack(r, rd, &z);
}

/* CONVERT-TO-CHARACTER of FLOAT DECIMAL(p) (G 9.6.1.5 Case 2): the
 * value to p digits (9.6.1.6), then '-9V.(p-1)9' and '<E>S(k)9'.  The
 * exponent field k is two digits, three when the exponent needs it
 * (IEEE double's reach past 99; G 1.5.2 item 23). */
int pli_flt2char(char *buf, int p, double x) {
    char t[64];
    char d[32];
    char *e;
    int ex;
    int k;
    int n;
    int nd;
    if (p < 1) p = 1;
    if (p > 17) p = 17;
    /* 21 significant digits, then rounded half up at p by hand
     * (G 9.6.1.6: floor(10^(p-e)*|x| + 0.5)) -- printf would round a
     * tie to even */
    snprintf(t, sizeof(t), "%.20e", x < 0 ? -x : x);
    e = strchr(t, 'e');
    ex = e ? atoi(e + 1) : 0;
    nd = 0;
    for (k = 0; t + k < e && nd < 21; k++)
        if (t[k] >= '0' && t[k] <= '9') d[nd++] = t[k];
    if (d[p] >= '5') {
        for (k = p - 1; k >= 0; k--) {
            if (d[k] == '9') d[k] = '0';
            else { d[k] = (char)(d[k] + 1); break; }
        }
        if (k < 0) {
            /* 9.99... rounded to 10.0...: one more power of ten */
            for (k = p - 1; k > 0; k--) d[k] = d[k - 1];
            d[0] = '1';
            ex = ex + 1;
        }
    }
    if (x == 0) ex = 0;
    n = 0;
    buf[n++] = x < 0 ? '-' : ' ';
    buf[n++] = d[0];
    if (p > 1) {
        buf[n++] = '.';
        for (k = 1; k < p; k++) buf[n++] = d[k];
    }
    buf[n++] = 'E';
    buf[n++] = ex < 0 ? '-' : '+';
    if (ex < 0) ex = -ex;
    if (ex >= 100) buf[n++] = (char)('0' + ex / 100);
    buf[n++] = (char)('0' + (ex / 10) % 10);
    buf[n++] = (char)('0' + ex % 10);
    return n;
}

void pli_put_flt(struct pli_file *f, int p, double x) {
    char b[48];
    int n;
    n = pli_flt2char(b, p, x);
    put_item(f, b, n);
}

/* The mathematical built-in functions, in double.  A domain or range
 * difficulty raises ERROR (G App. C item 7). */
#define MF_SQRT  0
#define MF_EXP   1
#define MF_LOG   2
#define MF_LOG2  3
#define MF_LOG10 4
#define MF_SIN   5
#define MF_COS   6
#define MF_TAN   7
#define MF_ASIN  8
#define MF_ACOS  9
#define MF_ATAN 10
#define MF_SINH 11
#define MF_COSH 12
#define MF_TANH 13
#define MF_ATANH 14
#define MF_SIND 15
#define MF_COSD 16
#define MF_TAND 17
#define MF_ATAND 18
#define MF_ATAN2 19
#define MF_ATAND2 20
#define MF_POW  21   /* G 9.4.2.15, y not an integer */
#define MF_POWI 22   /* ... y an integer */
#define MF_ABS  23
#define MF_CEIL 24
#define MF_FLOOR 25
#define MF_TRUNC 26
#define MF_ROUND 27   /* y: the digits */
#define MF_MOD  28
#define MF_MAX  29
#define MF_MIN  30
#define MF_SIGN 31

static const double pli_pi = 3.14159265358979323846;

double pli_math(int fn, double x, double y, int line) {
    double r;
    switch (fn) {
    case MF_SQRT:  if (x < 0) pli_raise(C_ERROR, 1501, line, NULL, "SQRT of a negative value"); return sqrt(x);
    case MF_EXP:   return exp(x);
    case MF_LOG:   if (x <= 0) pli_raise(C_ERROR, 1505, line, NULL, "LOG of a value not positive"); return log(x);
    case MF_LOG2:  if (x <= 0) pli_raise(C_ERROR, 1505, line, NULL, "LOG2 of a value not positive"); return log(x) / log(2.0);
    case MF_LOG10: if (x <= 0) pli_raise(C_ERROR, 1505, line, NULL, "LOG10 of a value not positive"); return log10(x);
    case MF_SIN:   return sin(x);
    case MF_COS:   return cos(x);
    case MF_TAN:   return tan(x);
    case MF_ASIN:  if (x < -1 || x > 1) pli_raise(C_ERROR, 1517, line, NULL, "ASIN outside -1 to 1"); return asin(x);
    case MF_ACOS:  if (x < -1 || x > 1) pli_raise(C_ERROR, 1517, line, NULL, "ACOS outside -1 to 1"); return acos(x);
    case MF_ATAN:  return atan(x);
    case MF_SINH:  return sinh(x);
    case MF_COSH:  return cosh(x);
    case MF_TANH:  return tanh(x);
    case MF_ATANH:
        if (x <= -1 || x >= 1) pli_raise(C_ERROR, 1515, line, NULL, "ATANH outside -1 to 1");
        return 0.5 * log((1 + x) / (1 - x));
    case MF_SIND:  return sin(x * pli_pi / 180);
    case MF_COSD:  return cos(x * pli_pi / 180);
    case MF_TAND:  return tan(x * pli_pi / 180);
    case MF_ATAND: return atan(x) * 180 / pli_pi;
    case MF_ATAN2:
        if (x == 0 && y == 0) pli_raise(C_ERROR, 1511, line, NULL, "ATAN(0,0)");
        return atan2(x, y);
    case MF_ATAND2:
        if (x == 0 && y == 0) pli_raise(C_ERROR, 1511, line, NULL, "ATAND(0,0)");
        return atan2(x, y) * 180 / pli_pi;
    case MF_POW:
        if (x < 0) pli_raise(C_ERROR, 1553, line, NULL, "a negative value to a power not an integer (G 9.4.2.15)");
        if (x == 0 && y <= 0) pli_raise(C_ERROR, 1553, line, NULL, "zero to a power not positive (G 9.4.2.15)");
        return pow(x, y);
    case MF_POWI:
        if (x == 0 && y <= 0) pli_raise(C_ERROR, 1553, line, NULL, "zero to a power not positive (G 9.4.2.15)");
        return pow(x, y);
    case MF_ABS:   return x < 0 ? -x : x;
    case MF_CEIL:  return ceil(x);
    case MF_FLOOR: return floor(x);
    case MF_TRUNC: return x < 0 ? ceil(x) : floor(x);
    case MF_ROUND: {
        /* to y significant decimal digits */
        char b[64];
        int n;
        n = (int)y;
        if (n < 1) n = 1;
        if (n > 17) n = 17;
        snprintf(b, sizeof(b), "%.*e", n - 1, x);
        return strtod(b, NULL);
    }
    case MF_MOD:   /* u - w*floor(u/w) (G 9.5.4.49) */
        if (y == 0) pli_raise(C_ZERODIVIDE, 320, line, NULL, NULL);
        return x - y * floor(x / y);
    case MF_MAX:   return x > y ? x : y;
    case MF_MIN:   return x < y ? x : y;
    }
    r = 0;
    return r;
}

/* --- characters to arithmetic (G 9.6.1.7 Case 3, 9.6.1.8) ---
 *
 * A numeric string: blanks, an optional sign, an arithmetic constant
 * (digits, a point, an exponent), blanks; all blanks is 0.  Anything
 * else raises CONVERSION, whose standard system action (P4 adds
 * ON-units) ends the program. */

void pli_dbl2dec(unsigned char *r, int rd, double x);

static int num_parse(const char *s, int n, Dec *x, double *fv, int *isflt) {
    int i;
    int neg;
    int seen;
    int dot;
    i = 0;
    neg = 0;
    seen = 0;
    dot = 0;
    *isflt = 0;
    x->n = 0; x->q = 0; x->neg = 0;
    while (i < n && s[i] == ' ') i++;
    if (i == n) { *fv = 0; return 1; }
    if (s[i] == '+' || s[i] == '-') { neg = s[i] == '-'; i++; }
    {
        unsigned char dg[DEC_MAX];
        int nd;
        int k;
        nd = 0;
        for (; i < n; i++) {
            if (s[i] >= '0' && s[i] <= '9') {
                seen = 1;
                if (nd == 0 && s[i] == '0' && !dot) continue;   /* leading zeros */
                if (nd < DEC_MAX) dg[nd++] = (unsigned char)(s[i] - '0');
                if (dot) x->q++;
            } else if (s[i] == '.' && !dot) {
                dot = 1;
            } else break;
        }
        if (!seen) return 0;
        for (k = 0; k < nd; k++) x->d[k] = dg[nd - 1 - k];
        x->n = nd;
        x->neg = neg;
        dec_trim(x);
    }
    if (i < n && (s[i] == 'E' || s[i] == 'e')) {
        int e;
        int esign;
        int edig;
        i++;
        esign = 1;
        if (i < n && (s[i] == '+' || s[i] == '-')) { esign = s[i] == '-' ? -1 : 1; i++; }
        e = 0;
        edig = 0;
        while (i < n && s[i] >= '0' && s[i] <= '9') { e = e * 10 + (s[i] - '0'); i++; edig = 1; }
        if (!edig) return 0;
        *isflt = 1;
        {
            double v;
            int k;
            v = 0;
            for (k = x->n - 1; k >= 0; k--) v = v * 10 + x->d[k];
            *fv = (neg ? -v : v) * pow(10.0, (double)(esign * e - x->q));
        }
    }
    while (i < n && s[i] == ' ') i++;
    return i == n;
}

/* CONVERSION (G 9.6.1.7 Case 3.1.2): raised with ONSOURCE the string;
 * on the ON-unit's normal return, tried again with ONSOURCE as it left
 * it */
static void char_num(const char *s, int n, Dec *x, double *fv, int *isflt, int line) {
    while (!num_parse(s, n, x, fv, isflt))
        conv_retry(&s, &n, 612, line);
}

void pli_char2dec(unsigned char *r, int rd, const char *s, int n, int line) {
    Dec x;
    double f;
    int isf;
    char_num(s, n, &x, &f, &isf, line);
    if (isf) { pli_dbl2dec(r, rd, f); return; }
    dec_pack(r, rd, &x);
}

int pli_char2int(const char *s, int n, int line) {
    Dec x;
    double f;
    int isf;
    char_num(s, n, &x, &f, &isf, line);
    if (isf) return (int)f;
    return (int)dec_to_ll(&x, 0);
}

double pli_char2dbl(const char *s, int n, int line) {
    Dec x;
    double f;
    int isf;
    char_num(s, n, &x, &f, &isf, line);
    if (isf) return f;
    {
        double v;
        int k;
        v = 0;
        for (k = x.n - 1; k >= 0; k--) v = v * 10 + x.d[k];
        for (k = 0; k < x.q; k++) v = v / 10;
        return x.neg ? -v : v;
    }
}

/* EVERY and SOME (G 9.5.4.27, .67): every bit 1; some bit 1 */
int pli_every(const unsigned char *a, int n, int some);

/* --- BIT strings ---
 *
 * A bit string is its address and its length in bits, the first bit
 * the high-order bit of the first byte (as on S/370, and as UNSPEC
 * shows it).  Results go to a place the caller gives, its length
 * returned. */

static int bit_get(const unsigned char *a, int i) { return (a[i >> 3] >> (7 - (i & 7))) & 1; }

static void bit_set(unsigned char *a, int i, int v) {
    if (v) a[i >> 3] = (unsigned char)(a[i >> 3] | (0x80 >> (i & 7)));
    else a[i >> 3] = (unsigned char)(a[i >> 3] & ~(0x80 >> (i & 7)));
}

/* & | and exclusive or (G 9.4.2.2, .13, .17): the shorter padded with
 * zero bits on the right */
int pli_bitop(int op, unsigned char *r, const unsigned char *a, int al, const unsigned char *b, int bl) {
    int n;
    int i;
    n = al > bl ? al : bl;
    for (i = 0; i < n; i++) {
        int x;
        int y;
        x = i < al ? bit_get(a, i) : 0;
        y = i < bl ? bit_get(b, i) : 0;
        bit_set(r, i, op == 0 ? (x & y) : op == 1 ? (x | y) : (x ^ y));
    }
    return n;
}

void pli_bitnot(unsigned char *r, const unsigned char *a, int n) {
    int i;
    for (i = 0; i < n; i++) bit_set(r, i, !bit_get(a, i));
}

int pli_bitcat(unsigned char *r, const unsigned char *a, int al, const unsigned char *b, int bl) {
    int i;
    unsigned char *t;
    /* b may be r itself in a chain: through a copy */
    t = malloc((size_t)((al + bl) / 8 + 2));
    for (i = 0; i < al; i++) bit_set(t, i, bit_get(a, i));
    for (i = 0; i < bl; i++) bit_set(t, al + i, bit_get(b, i));
    memcpy(r, t, (size_t)((al + bl + 7) / 8));
    free(t);
    return al + bl;
}

/* the shorter padded with zeros, compared from the left (G 9.4.2.6.1) */
int pli_bitcmp(const unsigned char *a, int al, const unsigned char *b, int bl) {
    int n;
    int i;
    n = al > bl ? al : bl;
    for (i = 0; i < n; i++) {
        int x;
        int y;
        x = i < al ? bit_get(a, i) : 0;
        y = i < bl ? bit_get(b, i) : 0;
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

/* assignment: cut, or padded with zero bits */
void pli_bitmove(unsigned char *d, int dl, const unsigned char *s, int sl) {
    int i;
    unsigned char t[512];
    unsigned char *u;
    /* the source may overlap the target: through a copy */
    u = sl / 8 + 1 <= (int)sizeof(t) ? t : malloc((size_t)(sl / 8 + 1));
    for (i = 0; i < sl; i++) bit_set(u, i, bit_get(s, i));
    for (i = 0; i < dl; i++) bit_set(d, i, i < sl ? bit_get(u, i) : 0);
    if (u != t) free(u);
}

/* SUBSTR of a bit string: n bits from bit i (from 0), to r */
void pli_bitsub(unsigned char *r, const unsigned char *a, int i, int n) {
    int k;
    for (k = 0; k < n; k++) bit_set(r, k, bit_get(a, i + k));
}

/* CONVERT-TO-ARITHMETIC of a bit string (G 9.6.1.7 Case 2): FIXED
 * BINARY, unsigned; past 32 bits the low ones */
int pli_bit2int(const unsigned char *a, int n) {
    unsigned int v;
    int i;
    v = 0;
    for (i = 0; i < n; i++) v = (v << 1) | (unsigned)bit_get(a, i);
    return (int)v;
}

/* CONVERT-TO-BIT of an integer (G 9.6.1.4 Case 1): |v| in n bits */
void pli_int2bit(unsigned char *r, int v, int n) {
    unsigned int u;
    int i;
    u = v < 0 ? 0u - (unsigned)v : (unsigned)v;
    for (i = n - 1; i >= 0; i--) { bit_set(r, i, (int)(u & 1)); u = u >> 1; }
}

/* CONVERT-TO-CHARACTER of a bit string: '0' and '1' */
void pli_bit2char(char *r, const unsigned char *a, int n) {
    int i;
    for (i = 0; i < n; i++) r[i] = bit_get(a, i) ? '1' : '0';
}

/* CONVERT-TO-BIT of characters (Case 3): 0 and 1 only, else the
 * CONVERSION condition (P4: its standard system action) */
void pli_char2bit(unsigned char *r, const char *s, int n, int line) {
    int i;
    int on;
    on = n;      /* the target's length: the original string's */
    for (;;) {
        for (i = 0; i < n; i++)
            if (s[i] != '0' && s[i] != '1') break;
        if (i == n) break;
        conv_retry(&s, &n, 615, line);
    }
    for (i = 0; i < on; i++) bit_set(r, i, i < n && s[i] == '1');
}

void pli_put_bits(struct pli_file *f, const unsigned char *a, int n) {
    char *b;
    int i;
    b = malloc((size_t)n + 4);
    b[0] = '\'';
    for (i = 0; i < n; i++) b[1 + i] = bit_get(a, i) ? '1' : '0';
    b[n + 1] = '\'';
    b[n + 2] = 'B';
    put_item(f, b, n + 3);
    free(b);
}

int pli_bitindex(const unsigned char *a, int al, const unsigned char *b, int bl) {
    int i;
    int k;
    if (bl <= 0 || bl > al) return 0;
    for (i = 0; i + bl <= al; i++) {
        for (k = 0; k < bl; k++) if (bit_get(a, i + k) != bit_get(b, k)) break;
        if (k == bl) return i + 1;
    }
    return 0;
}

int pli_every(const unsigned char *a, int n, int some) {
    int i;
    for (i = 0; i < n; i++)
        if (bit_get(a, i) == some) return some;
    return !some;
}

/* BOOL(x, y, z) (G 9.5.4.11): bit i is z's bit at 2*x(i) + y(i) */
int pli_bool(unsigned char *r, const unsigned char *a, int al, const unsigned char *b, int bl, int z) {
    int n;
    int i;
    n = al > bl ? al : bl;
    for (i = 0; i < n; i++) {
        int x;
        int y;
        x = i < al ? bit_get(a, i) : 0;
        y = i < bl ? bit_get(b, i) : 0;
        bit_set(r, i, (z >> (3 - (2 * x + y))) & 1);
    }
    return n;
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

/* INDEX, VERIFY, SEARCH with a start (G 9.5.4.37, .83, .62; App. B.8
 * item 14): positions from 1; 0 for none */
int pli_index_from(const char *s, int sl, const char *t, int tl, int start) {
    int r;
    if (start < 1) start = 1;
    if (start > sl) return 0;
    r = pli_index(s + start - 1, sl - start + 1, t, tl);
    return r ? r + start - 1 : 0;
}

/* VERIFY (want 0): the first character not in c; SEARCH (want 1): the
 * first in c */
int pli_verify(const char *s, int sl, const char *c, int cl, int start, int want) {
    int i;
    if (start < 1) start = 1;
    for (i = start - 1; i < sl; i++)
        if ((memchr(c, s[i], (size_t)(cl > 0 ? cl : 0)) != NULL) == want) return i + 1;
    return 0;
}

int pli_tally(const char *s, int sl, const char *t, int tl) {
    int i;
    int n;
    if (sl <= 0 || tl <= 0) return 0;
    n = 0;
    for (i = 0; i + tl <= sl; i++)
        if (memcmp(s + i, t, (size_t)tl) == 0) n = n + 1;
    return n;
}

/* TRANSLATE(s, to, from) (G 9.5.4.78): each character of s found in
 * from (its first place) becomes to's character there, to padded with
 * blanks; from absent (fl < 0) is COLLATE(), every code in order */
void pli_translate(char *r, const char *s, int sl, const char *to, int tl, const char *from, int fl) {
    int i;
    for (i = 0; i < sl; i++) {
        int k;
        unsigned char c;
        c = (unsigned char)s[i];
        if (fl < 0) k = c;
        else {
            const char *p;
            p = memchr(from, c, (size_t)fl);
            k = p ? (int)(p - from) : -1;
        }
        r[i] = k < 0 ? (char)c : (k < tl ? to[k] : ' ');
    }
}

int pli_copy(char *r, const char *s, int sl, int n, int line) {
    int i;
    if (n < 0) raise_error("COPY with a negative count", line);
    for (i = 0; i < n; i++) memmove(r + i * sl, s, (size_t)sl);
    return n * sl;
}

void pli_reverse(char *r, const char *s, int sl) {
    int i;
    char *t;
    t = malloc((size_t)sl + 1);
    for (i = 0; i < sl; i++) t[i] = s[sl - 1 - i];
    memcpy(r, t, (size_t)sl);
    free(t);
}

/* TRIM(s, la, ra) (G 9.5.4.79): leading characters in la, trailing in
 * ra, removed; the result moved to r, its length returned */
int pli_trim(char *r, const char *s, int sl, const char *la, int lal, const char *ra, int ral) {
    int b;
    int e;
    b = 0;
    e = sl;
    while (b < e && memchr(la, s[b], (size_t)lal)) b = b + 1;
    while (e > b && memchr(ra, s[e - 1], (size_t)ral)) e = e - 1;
    memmove(r, s + b, (size_t)(e - b));
    return e - b;
}

/* HIGH(n), LOW(n), COLLATE(): the collating sequence is the target's
 * codes, 0 to 255 (G 1.5.2 item 14) */
void pli_fill(char *r, int n, int c) {
    if (n > 0) memset(r, c, (size_t)n);
}

void pli_collate(char *r) {
    int i;
    for (i = 0; i < 256; i++) r[i] = (char)i;
}

/* DATE, TIME, DATETIME (G 9.5.4.20, .77, .21): yymmdd, hhmmssttt
 * (nine characters: G 1.5.2 item 12), yyyymmddhhmmssttt */
void pli_datetime(char *r, int which) {
    struct timeval tv;
    struct tm *t;
    time_t now;
    char b[32];
    gettimeofday(&tv, NULL);
    now = (time_t)tv.tv_sec;
    t = localtime(&now);
    snprintf(b, sizeof(b), "%04d%02d%02d%02d%02d%02d%03d", t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
             t->tm_hour, t->tm_min, t->tm_sec, (int)(tv.tv_usec / 1000));
    if (which == 0) memcpy(r, b + 2, 6);
    else if (which == 1) memcpy(r, b + 8, 9);
    else memcpy(r, b, 17);
}

/* --- the conditions (G 6.5) --- */

/* One stack holds the established ON-units of every active block (G
 * 6.5.2.1's established-on-unit-lists, the block-state-list's order
 * being the stack's) and a record of every interrupt in progress (its
 * ONCODE and ONSOURCE, what GET-ESTABLISHED-ONVALUE finds).  Each
 * entry has the serial of its block activation (pli_blk_enter, called
 * by a block that can establish ON-units) or of its interrupt; serials
 * grow, so the entries of an activation and of everything after it
 * are the top of the stack, and leaving it -- by its end, a RETURN, a
 * GO TO out, or a longjmp landing in an older one -- cuts the stack
 * back.  An ON-unit is called as an internal procedure, its static
 * link its only argument. */
#define K_ON 1
#define K_INT 2
#define F_SNAP 1
#define F_SYSTEM 2
typedef struct {
    int serial;
    int kind;
    int cond;
    int flags;
    int oncode;
    void *unit;
    void *link;
    char *src;          /* ONSOURCE: the string being converted */
    int srclen;
} OnEnt;
static OnEnt *on_st;
static int on_n;
static int on_cap;
static int on_serial;
static int finishing;

static void on_pop(void) {
    on_n = on_n - 1;
    free(on_st[on_n].src);
}

static int on_push(OnEnt *e) {
    if (on_n == on_cap) {
        on_cap = on_cap ? on_cap * 2 : 32;
        on_st = realloc(on_st, (size_t)on_cap * sizeof(OnEnt));
        if (!on_st) { fprintf(stderr, "pli: no storage for ON-units\n"); exit(1); }
    }
    on_st[on_n] = *e;
    on_n = on_n + 1;
    return on_n - 1;
}

int pli_blk_enter(void) {
    on_serial = on_serial + 1;
    return on_serial;
}

/* the activation ends: its entries and every later one go */
void pli_blk_exit(int serial) {
    while (on_n > 0 && on_st[on_n - 1].serial >= serial) on_pop();
}

/* a GO TO has landed in the activation: the later ones are gone */
void pli_blk_resume(int serial) {
    while (on_n > 0 && on_st[on_n - 1].serial > serial) on_pop();
}

/* ON (G 6.5.2.1): replaces the condition's ON-unit in the activation */
void pli_on(int cond, void *unit, void *link, int serial, int flags) {
    OnEnt e;
    int i;
    for (i = on_n - 1; i >= 0 && on_st[i].serial == serial; i--)
        if (on_st[i].kind == K_ON && on_st[i].cond == cond) {
            on_st[i].unit = unit;
            on_st[i].link = link;
            on_st[i].flags = flags;
            return;
        }
    memset(&e, 0, sizeof(e));
    e.serial = serial;
    e.kind = K_ON;
    e.cond = cond;
    e.unit = unit;
    e.link = link;
    e.flags = flags;
    on_push(&e);
}

/* REVERT (G 6.5.2.2): the activation's ON-unit for it goes */
void pli_revert(int cond, int serial) {
    int i;
    for (i = on_n - 1; i >= 0 && on_st[i].serial == serial; i--)
        if (on_st[i].kind == K_ON && on_st[i].cond == cond) {
            memmove(on_st + i, on_st + i + 1, (size_t)(on_n - i - 1) * sizeof(OnEnt));
            on_n = on_n - 1;
            return;
        }
}

static const char *cond_names[] = {
    "?", "CONVERSION", "FIXEDOVERFLOW", "OVERFLOW", "SIZE", "UNDERFLOW",
    "ZERODIVIDE", "AREA", "ERROR", "FINISH", "STORAGE"
};

static void end_line(void) {
    if (pli_sysprint.col > 0) put_linemark(&pli_sysprint);
    fflush(stdout);
}

/* COMMENT (G 6.5.4.1): on stderr, on a line of its own; SYSPRINT is
 * the program's and is left as it is (its line not ended) */
static void comment(int cond, int oncode, int line, const char *name, const char *detail, const char *what) {
    fflush(stdout);
    if (pli_sysprint.col > 0) fputc('\n', stderr);
    if (cond > 10 || cond < 1) fprintf(stderr, "pli: CONDITION(%s) %s at line %d (ONCODE %d)", name ? name : "?", what, line, oncode);
    else fprintf(stderr, "pli: %s %s at line %d (ONCODE %d)", cond_names[cond], what, line, oncode);
    if (detail) fprintf(stderr, ": %s", detail);
    fputc('\n', stderr);
}

/* the program ends: FINISH (once), SYSPRINT's line, the code.  The
 * FINISH of an ending by a condition has its ONCODE, as PL/I (F)'s
 * and Iron Spring's have; a normal end's is 4 */
static void terminate(int code, int line, int oncode) {
    if (!finishing) {
        finishing = 1;
        pli_raise(C_FINISH, oncode, line, NULL, NULL);
    }
    end_line();
    exit(code);
}

static int err_quiet;     /* ERROR raised by another's system action */

/* SYSTEM-ACTION (G 6.5.4) */
static void system_action(int cond, int oncode, int line, const char *name, const char *detail) {
    switch (cond) {
    case C_FINISH:
        return;
    case C_UNDERFLOW:
        comment(cond, oncode, line, name, detail, "condition raised");
        return;
    case C_ERROR:
    case C_STORAGE:
        /* the implementation's (Case 4): a comment, FINISH, the end */
        if (!(cond == C_ERROR && err_quiet)) comment(cond, oncode, line, name, detail, "condition raised");
        err_quiet = 0;
        terminate(1, line, oncode);
        return;
    default:
        if (cond > 10 || cond < 1) {
            comment(cond, oncode, line, name, detail, "condition raised");
            return;
        }
        comment(cond, oncode, line, name, detail, "condition raised");
        err_quiet = 1;
        pli_raise(C_ERROR, oncode, line, NULL, NULL);
        return;
    }
}

/* every call of an ON-unit, and only this: an internal procedure
 * whose one argument is its static link.  pli370's port replaces it
 * with a shim that gives the unit the PL/I stack's top and floor */
static void pli_call_unit(void *unit, void *link) {
    ((void (*)(void *))unit)(link);
}

/* INTERRUPT (G 6.5.3), its record left on the stack for the caller
 * (conv_retry reads ONSOURCE from it); returns the record's index */
static int interrupt(int cond, int oncode, int line, const char *name, const char *detail, const char *src, int srclen) {
    OnEnt e;
    int at;
    int i;
    memset(&e, 0, sizeof(e));
    e.serial = pli_blk_enter();
    e.kind = K_INT;
    e.cond = cond;
    e.oncode = oncode;
    if (src) {
        e.src = malloc((size_t)(srclen > 0 ? srclen : 1));
        if (!e.src) { fprintf(stderr, "pli: no storage for ONSOURCE\n"); exit(1); }
        memcpy(e.src, src, (size_t)srclen);
        e.srclen = srclen;
    }
    at = on_push(&e);
    for (i = at - 1; i >= 0; i--)
        if (on_st[i].kind == K_ON && on_st[i].cond == cond) break;
    if (i >= 0 && (on_st[i].flags & F_SNAP)) comment(cond, oncode, line, name, detail, "SNAP");
    if (i >= 0 && !(on_st[i].flags & F_SYSTEM)) {
        if (cond != C_ERROR) err_quiet = 0;
        pli_call_unit(on_st[i].unit, on_st[i].link);
        /* a normal return (Step 4) */
        if (cond == C_ERROR || cond == C_FIXEDOVERFLOW || cond == C_OVERFLOW || cond == C_SIZE ||
            cond == C_ZERODIVIDE) {
            comment(cond, oncode, line, name, detail, "ON-unit returned normally (G 6.5.3 Step 4)");
            terminate(1, line, oncode);
        }
    } else system_action(cond, oncode, line, name, detail);
    return at;
}

/* RAISE-CONDITION (G 6.5.1.1): the one way a condition is raised --
 * by SIGNAL, by a check the compiler emits, by the run time, or (on
 * S/370) by a program interrupt */
void pli_raise(int cond, int oncode, int line, const char *name, const char *detail) {
    int at;
    at = interrupt(cond, oncode, line, name, detail, NULL, 0);
    while (on_n > at) on_pop();
}

/* SIGNAL (G 6.5.1.3): enablement is the compiler's to decide */
void pli_signal(int cond, int line, const char *name) {
    static const int codes[] = { 500, 600, 310, 300, 340, 330, 320, 362, 9, 4, 454 };
    if (cond == C_CONVERSION) {
        int at;
        at = interrupt(cond, 600, line, name, NULL, "", 0);
        while (on_n > at) on_pop();
        return;
    }
    pli_raise(cond, cond >= 1 && cond <= 10 ? codes[cond] : 500, line, name, NULL);
}

/* CONVERSION with the string: on a normal return, *s and *n are the
 * ONSOURCE the ON-unit left, to try again (G 9.6.1.7 Case 3.1.2); left
 * as it was, it would fail forever: ERROR, PL/I (F)'s 3799 */
static int conv_retry(const char **s, int *n, int oncode, int line) {
    static char *buf;
    char *nb;
    int at;
    at = interrupt(C_CONVERSION, oncode, line, NULL, "a character string that is not a number", *s, *n);
    nb = malloc((size_t)(on_st[at].srclen > 0 ? on_st[at].srclen : 1));
    if (!nb) { fprintf(stderr, "pli: no storage for ONSOURCE\n"); exit(1); }
    memcpy(nb, on_st[at].src, (size_t)on_st[at].srclen);
    if (on_st[at].srclen == *n && memcmp(nb, *s, (size_t)*n) == 0) {
        free(nb);
        pli_raise(C_ERROR, 3799, line, NULL, "the ON-unit for CONVERSION returned with ONSOURCE as it was");
        while (on_n > at) on_pop();
        return 0;
    }
    *n = on_st[at].srclen;
    while (on_n > at) on_pop();
    free(buf);
    buf = nb;
    *s = buf;
    return 1;
}

/* a float result past the largest finite value (OVERFLOW) or below
 * the smallest normal one (UNDERFLOW, the value then 0): G 9.4.2
 * ARITHMETIC-RESULT, the compiler's test having found it so */
void pli_fltchk(void *p, int isd, int line) {
    double v;
    float f;
    if (isd) memcpy(&v, p, 8);
    else { memcpy(&f, p, 4); v = f; }
    if (v != v || v > (isd ? 1.7976931348623157e308 : 3.4028234663852886e38) ||
        v < -(isd ? 1.7976931348623157e308 : 3.4028234663852886e38)) {
        pli_raise(C_OVERFLOW, 300, line, NULL, NULL);
        return;
    }
    pli_raise(C_UNDERFLOW, 330, line, NULL, NULL);
    if (isd) { v = 0; memcpy(p, &v, 8); }
    else { f = 0; memcpy(p, &f, 4); }
}

/* SIZE (G 9.6.1.2 Step 4) where it is enabled: a value with more
 * integer digits than a FIXED DECIMAL(p,q) target holds, p-q */
static void size_check(Dec *x, int td, int line) {
    int p;
    int q;
    int ip;
    p = td & 255;
    q = (td >> 8) & 255;
    ip = x->n - x->q;      /* x's integer digits, leading zeros trimmed */
    if (ip > p - q) pli_raise(C_SIZE, 340, line, NULL, NULL);
}

void pli_size_dec(const unsigned char *a, int ad, int td, int line) {
    Dec x;
    dec_unpack(&x, a, ad);
    size_check(&x, td, line);
}

void pli_size_int(int v, int td, int line) {
    Dec x;
    unsigned int u;
    memset(&x, 0, sizeof(x));
    u = v < 0 ? 0u - (unsigned int)v : (unsigned int)v;
    while (u) { x.d[x.n++] = (unsigned char)(u % 10); u = u / 10; }
    size_check(&x, td, line);
}

/* the condition built-ins (G 9.5.4.53-56): the interrupt in progress */
static OnEnt *on_current(void) {
    int i;
    for (i = on_n - 1; i >= 0; i--)
        if (on_st[i].kind == K_INT) return &on_st[i];
    return NULL;
}

int pli_oncode(void) {
    OnEnt *e;
    e = on_current();
    return e ? e->oncode : 0;
}

char *pli_onsource(int *len) {
    OnEnt *e;
    e = on_current();
    if (!e || !e->src) { *len = 0; return ""; }
    *len = e->srclen;
    return e->src;
}

/* ONSOURCE as a pseudo-variable (G 7.6.4.2): to its length */
void pli_onsource_set(const char *s, int n, int line) {
    OnEnt *e;
    int k;
    e = on_current();
    if (!e || !e->src) {
        pli_raise(C_ERROR, 3798, line, NULL, "ONSOURCE assigned outside an ON-unit for CONVERSION");
        return;
    }
    for (k = 0; k < e->srclen; k++) e->src[k] = k < n ? s[k] : ' ';
}

/* --- the program --- */

void pli_start(void) {
}

/* the end of the program: SYSPRINT's last line ended */
void pli_finish(void) {
    end_line();
}

/* the main procedure's END or RETURN: FINISH, while it is active
 * (G 6.4.10 Step 1.1, 6.4.11 Step 1.1.2) */
void pli_end_main(int line) {
    if (!finishing) {
        finishing = 1;
        pli_raise(C_FINISH, 4, line, NULL, NULL);
    }
}

/* STOP (G 6.2.1.1) */
void pli_stop(int line) {
    terminate(0, line, 4);
}

/* errors the language makes ERROR conditions, with an ONCODE of the
 * implementation's (3, PL/I (F)'s "source program error") */
static void raise_error(const char *what, int line) {
    pli_raise(C_ERROR, 3, line, NULL, what);
}

/* ALLOCATE and FREE of BASED storage (G 7.3): no storage is the
 * STORAGE condition, whose standard action (P4) ends the program */
void *pli_alloc(int n, int line) {
    void *p;
    p = malloc((size_t)(n > 0 ? n : 1));
    if (!p) pli_raise(C_STORAGE, 454, line, NULL, "no storage for ALLOCATE");
    return p;
}

void pli_free(void *p, int line) {
    if (!p) raise_error("FREE of the null pointer", line);
    free(p);
}

/* AREA (G 7.3, App. A.2 item 2): a word of size, a word of bytes in
 * use, then the bytes; ALLOCATE IN(area) takes from the bytes in turn
 * (word-aligned), raising AREA when they are gone, and FREE IN(area)
 * gives back only the last; EMPTY() is none in use */
void *pli_area_alloc(int *a, int n, int line) {
    int used;
    used = (a[1] + 3) & ~3;
    if (n < 1) n = 1;
    while (used + n > a[0]) {
        /* AREA (G 7.3.2): on the ON-unit's normal return, again */
        pli_raise(C_AREA, 360, line, NULL, "the area is full");
        used = (a[1] + 3) & ~3;
    }
    a[1] = used + n;
    return (char *)(a + 2) + used;
}

void pli_area_free(int *a, char *p, int n, int line) {
    int at;
    at = (int)(p - (char *)(a + 2));
    if (at < 0 || at >= a[0]) raise_error("FREE IN an area the generation is not in", line);
    if (at + n >= a[1]) a[1] = at;
}

void pli_area_init(int *a, int size) {
    a[0] = size;
    a[1] = 0;
}

/* area assignment: the source's generations at the same offsets */
void pli_area_copy(int *d, const int *s, int line) {
    while (s[1] > d[0]) pli_raise(C_AREA, 361, line, NULL, "the target area is too small");
    memmove(d + 2, s + 2, (size_t)s[1]);
    d[1] = s[1];
}

void pli_select_error(int line) { raise_error("no WHEN of the SELECT applies and it has no OTHERWISE", line); }
void pli_no_return(int line) { raise_error("the END of a function procedure was reached", line); }
