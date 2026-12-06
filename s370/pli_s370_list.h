/* pli_s370_list.h -- pli370: PL/I (F)'s options from PARM (issue #2)
 * and the compiler's listing on SYSPRINT (issue #3), laid out as F's.
 *
 * The options are F's names, as its listing prints them: separated by
 * commas or blanks, perhaps in parentheses.  SOURCE, LINECNT and FLAG
 * act; XREF, ATR and LIST are taken and shown, their parts of the
 * listing still to come; F's others are taken and shown, doing
 * nothing; anything else is a warning.  MARGINS(m,n) and PREFIX(c,...)
 * stay pli370's own, and SORMGIN=(m,n) is MARGINS by F's name.
 *
 * The listing: a heading on each page; the options; the source, each
 * line with the number of the first statement that begins on it, as
 * F numbers them (pli's PLI_STMT_HOOK), and its line, which the
 * messages on SYSTERM cite; each message under its line, W for a
 * warning, E for an error (PLI_MSG_HOOK); then F's table of the
 * diagnostics by severity, the statistics and the return code.  On MVS
 * it is SYSPRINT (libc370's stdout: without a DD, none); on a host,
 * --list=FILE.  The step's return code is IBM's: 0, 4 warnings, 8
 * errors, 12 a compiler limit, 16 no compile at all. */

#include <time.h>

/* pli_pp.h's, defined after this (a tentative definition, the same) */
static int pl_margin_l, pl_margin_r;

static int pli_opt_source = 1;
static int pli_opt_xref = 0;
static int pli_opt_atr = 0;
static int pli_opt_list = 0;
static int pli_opt_linecnt = 50;
static int pli_opt_flag = 0;          /* FLAGW 0, FLAGE 1, FLAGS 2 */
static char pli_opt_given[256];       /* as PARM gave them, for the listing */

static FILE *pli_lst;                 /* the listing, or 0 */
static int pli_lst_want;              /* on a host, --list=FILE given */
static int pli_lst_done;
static int pli_lst_page;
static int pli_lst_lines;
static char pli_lst_date[24];

static char *pli_lst_src;             /* the source as read, whole */
static int pli_lst_nsrc;
static int *pli_lst_lstart;           /* each line's offset */
static int pli_lst_nline;
static int *pli_lst_stno;             /* each line's first statement number, 0 */
static int pli_lst_nstmt;             /* statements, over every procedure */
static int pli_lst_lastn;

/* LIST: the generated assembler, as it was written (f77_lst_asm_c),
 * each statement's number at its code */
static char *pli_lst_asm;
static int pli_lst_nasm;
static int pli_lst_capasm;
static int pli_lst_asmline;           /* the last statement's line marked */

typedef struct { int line; int sev; char *text; } PliLstMsg;
#define PLI_LST_MAXMSG 2000
static PliLstMsg *pli_lst_msg;
static int pli_lst_nmsg;
static int pli_lst_lost;

/* --- the options ------------------------------------------------------ */

static void pli_opt_shown(const char *w) {
    size_t n;
    n = strlen(pli_opt_given);
    if (n + strlen(w) + 2 >= sizeof pli_opt_given) return;
    if (n) strcat(pli_opt_given, ",");
    strcat(pli_opt_given, w);
}

static int pli_opt_word(const char *w, const char *on, const char *off, int *v) {
    if (strcmp(w, on) == 0) { if (v) *v = 1; return 1; }
    if (off && strcmp(w, off) == 0) { if (v) *v = 0; return 1; }
    return 0;
}

/* KEY=n (or KEY=nK): 1, *v set, when w is one */
static int pli_opt_num(const char *w, const char *key, int *v) {
    size_t n;
    int k;
    n = strlen(key);
    if (strncmp(w, key, n) != 0) return 0;
    w = w + n;
    if (*w < '0' || *w > '9') return 0;
    k = 0;
    while (*w >= '0' && *w <= '9') { k = k * 10 + (*w - '0'); w++; }
    if (*w == 'K') w++;
    if (*w) return 0;
    if (v) *v = k;
    return 1;
}

static void pli_lst_note(int line, int sev, const char *text);

/* One of PL/I (F)'s options (upper case): 1 when it is one */
static int pli_opt_f(const char *w) {
    static const char *const taken[] = {
        "EBCDIC", "BCD", "CHAR60", "CHAR48", "MACRO", "NOMACRO", "SOURCE2", "NOSOURCE2",
        "MACDCK", "NOMACDCK", "COMP", "NOCOMP", "EXTREF", "NOEXTREF", "LOAD", "NOLOAD",
        "DECK", "NODECK", "STMT", "NOSTMT", "EXTDIC", "NOEXTDIC", "NEST", "NONEST",
        "OPLIST", "NOOPLIST", "SYNCHKT", "SYNCHKS", "SYNCHKE", 0 };
    int i;
    int v;
    if (pli_opt_word(w, "SOURCE", "NOSOURCE", &pli_opt_source)) return 1;
    if (pli_opt_word(w, "XREF", "NOXREF", &pli_opt_xref)) return 1;
    if (pli_opt_word(w, "ATR", "NOATR", &pli_opt_atr)) return 1;
    if (pli_opt_word(w, "LIST", "NOLIST", &pli_opt_list)) return 1;
    if (strcmp(w, "FLAGW") == 0) { pli_opt_flag = 0; return 1; }
    if (strcmp(w, "FLAGE") == 0) { pli_opt_flag = 1; return 1; }
    if (strcmp(w, "FLAGS") == 0) { pli_opt_flag = 2; return 1; }
    if (pli_opt_num(w, "LINECNT=", &v)) {
        pli_opt_linecnt = v < 10 ? 10 : v > 999 ? 999 : v;
        return 1;
    }
    if (pli_opt_num(w, "SIZE=", NULL) || pli_opt_num(w, "OPT=", NULL)) return 1;
    for (i = 0; taken[i]; i++)
        if (strcmp(w, taken[i]) == 0) return 1;
    return 0;
}

/* The options in s, as PARM gives them: each word handed to item,
 * upper case, its parentheses kept (MARGINS(2,72), SORMGIN=(2,72)) */
static void pli_opt_split(const char *s, void (*item)(char *)) {
    char w[200];
    int n;
    int depth;
    /* PARM=(A,B) arrives as A,B; a PARM of one parenthesized list too */
    for (;;) {
        while (*s == ',' || *s == ' ' || *s == '\'') s++;
        if (!*s) break;
        if (*s == '(' ) {
            /* a list in parentheses: its words, not one word */
            const char *e;
            int d;
            d = 0;
            for (e = s; *e; e++) {
                if (*e == '(') d++;
                else if (*e == ')' && --d == 0) break;
            }
            if (*e == ')' && (e[1] == 0 || e[1] == ',' || e[1] == ' ')) { s++; continue; }
        }
        if (*s == ')') { s++; continue; }
        n = 0;
        depth = 0;
        while (*s && (depth > 0 || (*s != ',' && *s != ' ' && *s != '\''))) {
            if (*s == '(') depth++;
            if (*s == ')') {
                if (depth == 0) break;
                depth--;
            }
            if (n < (int)sizeof w - 1) w[n++] = (char)toupper((unsigned char)*s);
            s++;
        }
        w[n] = 0;
        if (n) item(w);
    }
}

/* --- the listing ------------------------------------------------------ */

static const char *pli_lst_sub;      /* a table's column heads, on each of its pages */

static void pli_lst_heading(void) {
    pli_lst_page = pli_lst_page + 1;
    fprintf(pli_lst, "1PLI370  PL/I FOR MVS 3.8J (ALPHA)%*sDATE %s%*sPAGE %4d\n",
            31, "", pli_lst_date, 20, "", pli_lst_page);
    fprintf(pli_lst, " \n");
    pli_lst_lines = 2;
    if (pli_lst_sub) {
        fprintf(pli_lst, "-%s\n", pli_lst_sub);
        pli_lst_lines = pli_lst_lines + 3;
    }
}

/* One line of the listing, after skip blank lines (0, 1 or 2) */
static void pli_lst_put(int skip, const char *text) {
    if (!pli_lst) return;
    if (pli_lst_page == 0 || pli_lst_lines + 1 + skip > pli_opt_linecnt) pli_lst_heading();
    fprintf(pli_lst, "%c%s\n", skip == 2 ? '-' : skip ? '0' : ' ', text);
    pli_lst_lines = pli_lst_lines + 1 + skip;
}

/* A new page, unless this one has nothing on it but its heading */
static void pli_lst_eject(void) {
    if (pli_lst && pli_lst_lines > 2) pli_lst_lines = pli_opt_linecnt + 1;
}

/* The source as read: kept for the listing, its lines found */
static void pli_lst_source(const char *src, int n) {
    int i;
    int k;
    pli_lst_src = (char *)malloc((size_t)n + 1);
    if (!pli_lst_src) return;
    memcpy(pli_lst_src, src, (size_t)n);
    pli_lst_src[n] = 0;
    pli_lst_nsrc = n;
    k = 1;
    for (i = 0; i < n; i++) if (src[i] == '\n' && i + 1 < n) k = k + 1;
    pli_lst_lstart = (int *)malloc(sizeof(int) * ((size_t)k + 1));
    pli_lst_stno = (int *)calloc((size_t)k + 2, sizeof(int));
    if (!pli_lst_lstart || !pli_lst_stno) { pli_lst_nline = 0; return; }
    pli_lst_lstart[0] = 0;
    k = 1;
    for (i = 0; i < n; i++) if (src[i] == '\n' && i + 1 < n) pli_lst_lstart[k++] = i + 1;
    pli_lst_nline = n ? k : 0;
}

static void pli_lst_note(int line, int sev, const char *text) {
    if (!pli_lst_msg) pli_lst_msg = (PliLstMsg *)malloc(sizeof(PliLstMsg) * PLI_LST_MAXMSG);
    if (!pli_lst_msg) return;
    if (pli_lst_nmsg >= PLI_LST_MAXMSG) { pli_lst_lost = pli_lst_lost + 1; return; }
    pli_lst_msg[pli_lst_nmsg].line = line;
    pli_lst_msg[pli_lst_nmsg].sev = sev;
    pli_lst_msg[pli_lst_nmsg].text = (char *)malloc(strlen(text) + 1);
    if (!pli_lst_msg[pli_lst_nmsg].text) return;
    strcpy(pli_lst_msg[pli_lst_nmsg].text, text);
    pli_lst_nmsg = pli_lst_nmsg + 1;
}

/* pli's hooks (pli_parse.h) */
static void pli_msg_hook(int line, char *kind, char *msg) {
    pli_lst_note(line, strcmp(kind, "warning: ") == 0 ? 4 : 8, msg);
}

static void pli_stmt_hook(int line, int n) {
    if (n != pli_lst_lastn) pli_lst_nstmt = pli_lst_nstmt + 1;
    pli_lst_lastn = n;
    if (line >= 1 && line <= pli_lst_nline && pli_lst_stno && !pli_lst_stno[line])
        pli_lst_stno[line] = n;
}

static void pli_lst_asm_add(int ch) {
    if (pli_lst_nasm >= pli_lst_capasm) {
        int nc;
        char *nb;
        nc = pli_lst_capasm ? pli_lst_capasm * 2 : 1 << 16;
        nb = (char *)realloc(pli_lst_asm, (size_t)nc);
        if (!nb) { f77_lst_asm_on = 0; return; }   /* no storage: no LIST, the code as ever */
        pli_lst_asm = nb;
        pli_lst_capasm = nc;
    }
    pli_lst_asm[pli_lst_nasm++] = (char)ch;
}

/* the back end's every character, with LIST (backend/hir_codegen_s370.h) */
static void f77_lst_asm_c(int ch) { pli_lst_asm_add(ch); }

static int pli_lst_stmt_of(int line);

/* a statement's code begins (HI_LINE): its number, F's * STATEMENT
 * NUMBER, in the listing's copy alone -- SYSPUNCH is the same */
static void pli_lst_asm_mark(int line) {
    char b[80];
    const char *p;
    if (line == pli_lst_asmline) return;
    pli_lst_asmline = line;
    if (pli_lst_nasm > 0 && pli_lst_asm[pli_lst_nasm - 1] != '\n') pli_lst_asm_add('\n');
    snprintf(b, sizeof b, "* STATEMENT NUMBER %5d   (LINE %d)\n", pli_lst_stmt_of(line), line);
    for (p = b; *p; p++) pli_lst_asm_add(*p);
}

/* LIST asked for, and a listing to put it in */
static int pli_lst_wants_asm(void) {
#ifdef __MVS__
    return pli_opt_list;
#else
    return pli_opt_list && pli_lst != 0;
#endif
}

/* The source line a message belongs under: its own, or for included
 * text the line of the %INCLUDE */
static int pli_lst_home(int line) {
    return line >= PL_INCL ? pl_rtline(line) : line;
}

/* The statement number on a line of the source, or the last before */
static int pli_lst_stmt_of(int line) {
    int i;
    if (!pli_lst_stno) return 0;
    for (i = line; i >= 1 && i <= pli_lst_nline; i--)
        if (pli_lst_stno[i]) return pli_lst_stno[i];
    return 0;
}

static int pli_lst_shown(int sev) {
    return sev >= (pli_opt_flag == 0 ? 4 : pli_opt_flag == 1 ? 8 : 12);
}

/* A message's text, folded at 100 columns after lead, the lines after
 * the first under its text */
static void pli_lst_msgtext(int skip, const char *lead, const PliLstMsg *m) {
    char b[240];
    char full[600];
    const char *t;
    int k;
    int ind;
    if (m->line >= PL_INCL)
        snprintf(full, sizeof full, "%s (%.40s line %d)", m->text, pl_incl[m->line - PL_INCL].name,
                 pl_incl[m->line - PL_INCL].line);
    else
        snprintf(full, sizeof full, "%s", m->text);
    ind = (int)strlen(lead);
    t = full;
    do {
        k = (int)strlen(t);
        if (k > 100) {
            k = 100;
            while (k > 40 && t[k] != ' ') k--;
            if (t[k] != ' ') k = 100;
        }
        snprintf(b, sizeof b, "%s%.*s", lead, k, t);
        pli_lst_put(skip, b);
        skip = 0;
        t = t + k;
        while (*t == ' ') t++;
        {
            static char pad[120];
            if (ind > 100) ind = 100;
            memset(pad, ' ', (size_t)ind);
            pad[ind] = 0;
            lead = pad;
        }
    } while (*t);
}

static void pli_lst_options(void) {
    char b[200];
    pli_lst_put(1, "PLI370 OPTIONS SPECIFIED ARE AS FOLLOWS--");
    snprintf(b, sizeof b, "     %s", pli_opt_given[0] ? pli_opt_given : "NONE");
    pli_lst_put(1, b);
    {
        char mg[40];
        mg[0] = 0;
        if (pl_margin_l) snprintf(mg, sizeof mg, ",SORMGIN=(%03d,%03d)", pl_margin_l, pl_margin_r);
        snprintf(b, sizeof b, "*OPTIONS IN EFFECT*     %s,%s,%s,%s,LINECNT=%03d%s,%s%s",
                 pli_opt_source ? "SOURCE" : "NOSOURCE", pli_opt_atr ? "ATR" : "NOATR",
                 pli_opt_xref ? "XREF" : "NOXREF", pli_opt_list ? "LIST" : "NOLIST",
                 pli_opt_linecnt, mg,
                 pli_opt_flag == 0 ? "FLAGW" : pli_opt_flag == 1 ? "FLAGE" : "FLAGS",
                 pl_strict ? ",--STRICT" : "");
    }
    pli_lst_put(2, b);

}

/* --- ATR and XREF: PL/I (F)'s attribute and cross-reference table ----
 *
 * As F prints it (measured on TK5, PARM ATR,XREF): every identifier
 * in F's order; DCL NO., the statement that declares it, blank for
 * one declared implicitly; ********* for a FIXED BINARY given a
 * halfword (F's IEM0764I); the attributes in F's words and order --
 * dimensions, storage class, EXTERNAL, ALIGNED or UNALIGNED, INITIAL,
 * then base and scale, FIXED(p,q) and FLOAT(SINGLE) -- and with XREF
 * the statements it appears in.  Then the aggregate-length table. */

typedef struct {
    Sym *s;
    char *name;
    int dcl;            /* the declaring statement, 0 none */
    char attrs[200];
    int half;           /* a halfword FIXED BINARY: ********* */
} PliXrEnt;

/* a listing to put a table in */
static int pli_lst_want_xr(void) {
#ifdef __MVS__
    return 1;
#else
    return pli_lst != 0;
#endif
}

/* XREF: each appearance pli reports (pli_ref_hook, pli_stmt.h), and
 * the standard files used undeclared, which have no Sym */
typedef struct { Sym *s; int stno; } PliXrRef;
static PliXrRef *pli_xr_ref;
static int pli_xr_nref;
static int pli_xr_capref;
static int pli_xr_sysprint;           /* SYSPRINT used undeclared: its entry's place, +1 */
static int pli_xr_sysin;
static Sym pli_xr_stdfile[2];         /* their stand-ins: SYSPRINT, SYSIN */
static Sym *pli_xr_bif[256];          /* ... and the built-ins used undeclared */
static int pli_xr_nbif;

static void pli_xr_ref_add(Sym *s, int stno) {
    if (pli_xr_nref >= pli_xr_capref) {
        int nc;
        PliXrRef *nr;
        nc = pli_xr_capref ? pli_xr_capref * 2 : 1024;
        nr = (PliXrRef *)realloc(pli_xr_ref, (size_t)nc * sizeof *nr);
        if (!nr) return;
        pli_xr_ref = nr;
        pli_xr_capref = nc;
    }
    pli_xr_ref[pli_xr_nref].s = s;
    pli_xr_ref[pli_xr_nref].stno = stno;
    pli_xr_nref++;
}

/* pli's: a name written at statement stno.  A based variable's
 * appearance is its pointer's too, as F lists them. */
static void pli_ref_hook(Sym *s, char *name, int line, int stno) {
    Sym *top;
    (void)line;
    if (!pli_opt_xref || !pli_lst_want_xr()) return;
    if (!s) {
        if (!name) return;
        if (strcmp(name, "SYSPRINT") == 0) s = &pli_xr_stdfile[0];
        else if (strcmp(name, "SYSIN") == 0) s = &pli_xr_stdfile[1];
        else {
            /* a built-in used undeclared: listed as F lists it, DCL NO. blank */
            int k;
            for (k = 0; k < pli_xr_nbif; k++)
                if (strcmp(pli_xr_bif[k]->name, name) == 0) break;
            if (k == pli_xr_nbif) {
                Sym *b;
                if (k >= (int)(sizeof pli_xr_bif / sizeof pli_xr_bif[0])) return;
                b = (Sym *)calloc(1, sizeof *b);
                if (!b) return;
                b->name = name;
                b->kind = SK_BUILTIN;
                b->implicit = 1;
                pli_xr_bif[pli_xr_nbif++] = b;
            }
            s = pli_xr_bif[k];
        }
    }
    pli_xr_ref_add(s, stno);
    for (top = s; top->parent; top = top->parent) ;
    if (top->sc == SC_BASED && top->at && top->at->based && top->at->based->k == E_REF && top->at->based->s && top->blk) {
        Sym *p;
        p = lookup(top->blk, top->at->based->s);
        if (p && p != s) pli_xr_ref_add(p, stno);
    }
}

static int pli_xr_refcmp(const void *a, const void *b) {
    const PliXrRef *x;
    const PliXrRef *y;
    x = (const PliXrRef *)a;
    y = (const PliXrRef *)b;
    if (x->s != y->s) return (size_t)x->s < (size_t)y->s ? -1 : 1;
    return x->stno - y->stno;
}

/* the first of s's references, sorted, or -1 */
static int pli_xr_reffind(Sym *s) {
    int lo;
    int hi;
    lo = 0;
    hi = pli_xr_nref;
    while (lo < hi) {
        int mid;
        mid = (lo + hi) / 2;
        if ((size_t)pli_xr_ref[mid].s < (size_t)s) lo = mid + 1; else hi = mid;
    }
    return lo < pli_xr_nref && pli_xr_ref[lo].s == s ? lo : -1;
}

static PliXrEnt *pli_xr;
static int pli_xr_n;
static int pli_xr_cap;

/* F's order (measured: L2 before LV, S2 before SUBSTR): special
 * characters, then digits, then letters */
static int pli_xr_code(int c) {
    if (c >= 'A' && c <= 'Z') return 0x200 + c;
    if (c >= 'a' && c <= 'z') return 0x200 + c - 'a' + 'A';
    if (c >= '0' && c <= '9') return 0x100 + c;
    if (c == '$') return 0x5B;
    if (c == '#') return 0x7B;
    if (c == '@') return 0x7C;
    if (c == '_') return 0x6D;
    return c;
}

static int pli_xr_cmp(const void *a, const void *b) {
    const PliXrEnt *x;
    const PliXrEnt *y;
    const char *p;
    const char *q;
    x = (const PliXrEnt *)a;
    y = (const PliXrEnt *)b;
    for (p = x->name, q = y->name; *p && *q; p++, q++)
        if (pli_xr_code((unsigned char)*p) != pli_xr_code((unsigned char)*q))
            return pli_xr_code((unsigned char)*p) - pli_xr_code((unsigned char)*q);
    if (*p || *q) return *p ? 1 : -1;
    return x->dcl - y->dcl;
}

static void pli_xr_cat(char *b, const char *w) {
    size_t n;
    n = strlen(b);
    if (n + strlen(w) + 2 >= 200) return;
    /* a comma between attributes, none after the dimensions: (10)AUTOMATIC */
    if (n > 0 && !(b[0] == '(' && strchr(b, ')') == b + n - 1)) { b[n++] = ','; b[n] = 0; }
    strcat(b, w);
}

/* base, scale and precision, F's way, from a type */
static void pli_xr_type(char *b, PTy t) {
    char w[40];
    switch (t.k) {
    case TK_FIXBIN: pli_xr_cat(b, "BINARY"); snprintf(w, sizeof w, "FIXED(%d,%d)", t.p, t.q); pli_xr_cat(b, w); break;
    case TK_FIXDEC: pli_xr_cat(b, "DECIMAL"); snprintf(w, sizeof w, "FIXED(%d,%d)", t.p, t.q); pli_xr_cat(b, w); break;
    case TK_FLTBIN:
        pli_xr_cat(b, "BINARY");
        pli_xr_cat(b, t.p <= 21 ? "FLOAT(SINGLE)" : t.p <= 53 ? "FLOAT(DOUBLE)" : "FLOAT(EXTENDED)");
        break;
    case TK_FLTDEC:
        pli_xr_cat(b, "DECIMAL");
        pli_xr_cat(b, t.p <= 6 ? "FLOAT(SINGLE)" : t.p <= 16 ? "FLOAT(DOUBLE)" : "FLOAT(EXTENDED)");
        break;
    case TK_CHAR:
    case TK_BIT:
        if (t.len < 0) strcpy(w, "STRING(*)"); else snprintf(w, sizeof w, "STRING(%d)", t.len);
        pli_xr_cat(b, w);
        pli_xr_cat(b, t.k == TK_CHAR ? "CHARACTER" : "BIT");
        if (t.var) pli_xr_cat(b, "VARYING");
        break;
    case TK_PIC: {
        char w2[80];
        int ch;
        ch = t.pic && (strchr(t.pic, 'X') || strchr(t.pic, 'A'));
        pli_xr_cat(b, ch ? "CHARACTER" : "DECIMAL");
        snprintf(w2, sizeof w2, "PICTURE(%.60s)", t.pic ? t.pic : "");
        pli_xr_cat(b, w2);
        break;
    }
    case TK_PTR: pli_xr_cat(b, "POINTER"); break;
    case TK_OFFSET: pli_xr_cat(b, "OFFSET"); break;
    case TK_AREA: pli_xr_cat(b, "AREA"); break;
    case TK_EVENT: pli_xr_cat(b, "EVENT"); break;
    case TK_LABEL: pli_xr_cat(b, "LABEL"); break;
    case TK_ENTRY: pli_xr_cat(b, "ENTRY"); break;
    case TK_FILE: pli_xr_cat(b, "FILE"); break;
    case TK_STRUCT: pli_xr_cat(b, "STRUCTURE"); break;
    default: break;
    }
}

/* what a procedure returns, as declared or by default (its name's first
 * letter, I to N FIXED BINARY(15), any other FLOAT DECIMAL(6)) */
static void pli_xr_returns(char *b, Attr *r, const char *name) {
    int h;
    h = r ? r->has : 0;
    if (h & (AT_CHAR | AT_BIT)) {
        char w[40];
        if (r->lenx && r->lenx->k == E_NUM && r->lenx->s) {
            snprintf(w, sizeof w, "STRING(%d)", atoi(r->lenx->s));
            pli_xr_cat(b, w);
        } else pli_xr_cat(b, "STRING(*)");
        pli_xr_cat(b, (h & AT_CHAR) ? "CHARACTER" : "BIT");
        if (h & AT_VARYING) pli_xr_cat(b, "VARYING");
        return;
    }
    if (h & AT_POINTER) { pli_xr_cat(b, "POINTER"); return; }
    if (h & (AT_FIXED | AT_FLOAT | AT_BINARY | AT_DECIMAL)) {
        PTy t;
        memset(&t, 0, sizeof t);
        if (h & AT_FIXED) {
            t.k = (h & AT_BINARY) ? TK_FIXBIN : TK_FIXDEC;
            t.p = (h & AT_PREC) ? r->p : (h & AT_BINARY) ? 15 : 5;
            t.q = (h & AT_PREC) ? r->q : 0;
        } else {
            t.k = (h & AT_BINARY) ? TK_FLTBIN : TK_FLTDEC;
            t.p = (h & AT_PREC) ? r->p : (h & AT_BINARY) ? 21 : 6;
        }
        pli_xr_type(b, t);
        return;
    }
    if (name[0] >= 'I' && name[0] <= 'N') pli_xr_cat(b, "BINARY,FIXED(15,0)");
    else pli_xr_cat(b, "DECIMAL,FLOAT(SINGLE)");
}

static int pli_xr_stmt(int line) {
    int h;
    h = pli_lst_home(line);
    return h > 0 ? pli_lst_stmt_of(h) : 0;
}

static void pli_xr_add(Sym *s, Sym *top, const char *in) {
    PliXrEnt *e;
    char *b;
    Sym *m;
    if (!s->name || !(isalpha((unsigned char)s->name[0]) || strchr("$#@", s->name[0]))) return;
    {
        const char *c;
        for (c = s->name; *c; c++)
            if (!((*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || strchr("$#@_", *c))) return;
    }
    if (pli_xr_n >= pli_xr_cap) {
        int nc;
        PliXrEnt *nx;
        nc = pli_xr_cap ? pli_xr_cap * 2 : 256;
        nx = (PliXrEnt *)realloc(pli_xr, (size_t)nc * sizeof *nx);
        if (!nx) return;
        pli_xr = nx;
        pli_xr_cap = nc;
    }
    e = &pli_xr[pli_xr_n++];
    memset(e, 0, sizeof *e);
    e->s = s;
    e->name = s->name;
    e->dcl = s->implicit || s == &pli_xr_stdfile[0] || s == &pli_xr_stdfile[1] ? 0 : pli_xr_stmt(s->line);
    b = e->attrs;
    if (s->kind == SK_VAR && !s->iscond && s->ndim > 0) {
        char d[80];
        int i;
        int n;
        n = 0;
        d[n++] = '(';
        for (i = 0; i < s->ndim && n < 60; i++) {
            if (i > 0) d[n++] = ',';
            /* as declared, an expression an asterisk (F's way) */
            if (s->at && i < s->at->ndim) {
                Ast *lo;
                Ast *hi;
                lo = s->at->lo[i];
                hi = s->at->hi[i];
                if (lo) n += snprintf(d + n, sizeof d - (size_t)n, "%.12s:", lo->k == E_NUM && lo->s ? lo->s : "*");
                n += snprintf(d + n, sizeof d - (size_t)n, "%.12s",
                              s->at->dimstar[i] || !hi || hi->k != E_NUM || !hi->s ? "*" : hi->s);
                continue;
            }
            if (s->dyn || s->dimstar || s->ctlstar) { d[n++] = '*'; continue; }
            n += snprintf(d + n, sizeof d - (size_t)n, "%d", s->lo[i] + s->ext[i] - 1);
        }
        d[n++] = ')';
        d[n] = 0;
        strcpy(b, d);
    }
    if (in) { strcat(b, "IN "); strcat(b, in); }
    switch (s->kind) {
    case SK_LABEL:
        pli_xr_cat(b, "STATEMENT LABEL CONSTANT");
        break;
    case SK_PROC:
        if (s->proc && s->proc->k == S_PROC && !s->proc->body) pli_xr_cat(b, "EXTERNAL");
        pli_xr_cat(b, "ENTRY");
        pli_xr_returns(b, s->proc ? s->proc->ret : 0, s->name);
        break;
    case SK_FILE: {
        int f;
        f = s->at ? s->at->fattrs : 0;
        pli_xr_cat(b, "FILE");
        if (!s->at || !(s->at->has & AT_INTERNAL)) pli_xr_cat(b, "EXTERNAL");
        if (f & FA_STREAM) pli_xr_cat(b, "STREAM");
        if (f & FA_RECORD) pli_xr_cat(b, "RECORD");
        if (f & FA_INPUT) pli_xr_cat(b, "INPUT");
        if (f & FA_OUTPUT) pli_xr_cat(b, "OUTPUT");
        if (f & FA_UPDATE) pli_xr_cat(b, "UPDATE");
        if (f & FA_SEQUENTIAL) pli_xr_cat(b, "SEQUENTIAL");
        if (f & FA_DIRECT) pli_xr_cat(b, "DIRECT");
        if (f & FA_KEYED) pli_xr_cat(b, "KEYED");
        if (f & FA_PRINT) pli_xr_cat(b, "PRINT");
        break;
    }
    case SK_BUILTIN:
        /* one used undeclared is a built-in only in a clean compile:
         * with errors it may be a name never declared (GO TO NOWHERE) */
        if (s->implicit && pl_nerr > 0) break;
        pli_xr_cat(b, "GENERIC");
        pli_xr_cat(b, "BUILT-IN FUNCTION");
        break;
    case SK_GENERIC:
        pli_xr_cat(b, "GENERIC");
        break;
    case SK_CONST:
        pli_xr_cat(b, "CONSTANT");
        pli_xr_type(b, s->ty);
        break;
    default:
        if (s->iscond) { pli_xr_cat(b, "CONDITION"); if (s->isext) pli_xr_cat(b, "EXTERNAL"); break; }
        if (top->at && top->at->ctl) pli_xr_cat(b, "CONTROLLED");
        else if (top->sc == SC_STATIC) pli_xr_cat(b, "STATIC");
        else if (top->sc == SC_BASED) {
            char w[60];
            if (top->at && top->at->based && top->at->based->s) {
                snprintf(w, sizeof w, "BASED(%.40s)", top->at->based->s);
                pli_xr_cat(b, w);
            } else pli_xr_cat(b, "BASED");
        } else if (top->sc == SC_PARAM) pli_xr_cat(b, "PARAMETER");
        else if (top->sc == SC_DEFINED) { pli_xr_cat(b, "AUTOMATIC"); pli_xr_cat(b, "DEFINED"); }
        else pli_xr_cat(b, "AUTOMATIC");
        if (top->isext) pli_xr_cat(b, "EXTERNAL");
        if (s->ty.k != TK_STRUCT && s->ty.k != TK_LABEL && s->ty.k != TK_ENTRY && s->ty.k != TK_FILE) {
            int al;
            al = !(s->ty.k == TK_CHAR || s->ty.k == TK_BIT || s->ty.k == TK_PIC);
            if (s->at && (s->at->has & AT_ALIGNED)) al = 1;
            if (s->at && (s->at->has & AT_UNALIGNED)) al = 0;
            pli_xr_cat(b, al ? "ALIGNED" : "UNALIGNED");
        }
        if (s->at && (s->at->has & AT_INIT)) pli_xr_cat(b, "INITIAL");
        if (s->ty.k == TK_FILE) { pli_xr_cat(b, "FILE"); pli_xr_cat(b, "VARIABLE"); }
        else if (s->ty.k == TK_ENTRY) { pli_xr_cat(b, "ENTRY"); pli_xr_cat(b, "VARIABLE"); }
        else if (s->ty.k == TK_LABEL) pli_xr_cat(b, "LABEL");
        else pli_xr_type(b, s->ty);
        e->half = s->ty.k == TK_FIXBIN && s->ty.p <= 15;
        break;
    }
    if (s->ty.k == TK_STRUCT && s->kind == SK_VAR) {
        char chain[200];
        if (in) snprintf(chain, sizeof chain, "%s IN %s", s->name, in);
        else snprintf(chain, sizeof chain, "%s", s->name);
        for (m = s->members; m; m = m->sib) pli_xr_add(m, top, pl_save(chain, (int)strlen(chain)));
    }
}

/* every identifier of the program: its blocks' symbols */
static void pli_xr_collect(void) {
    Blk *b;
    for (b = pl_outer; b; b = b == pl_outer ? blk_all : b->allnext) {
        Sym *s;
        for (s = b->syms; s; s = s->next) {
            if (s->kind == SK_BUILTIN && s->line <= 0) continue;     /* pli's own; F lists those used */
            pli_xr_add(s, s, 0);
        }
    }
    if (pli_xr_nref > 1) qsort(pli_xr_ref, (size_t)pli_xr_nref, sizeof *pli_xr_ref, pli_xr_refcmp);
    {
        int k;
        static char *nm[2] = { "SYSPRINT", "SYSIN" };
        for (k = 0; k < 2; k++) {
            pli_xr_stdfile[k].name = nm[k];
            pli_xr_stdfile[k].kind = SK_FILE;
            if (pli_xr_reffind(&pli_xr_stdfile[k]) >= 0) pli_xr_add(&pli_xr_stdfile[k], &pli_xr_stdfile[k], 0);
        }
        for (k = 0; k < pli_xr_nbif; k++) pli_xr_add(pli_xr_bif[k], pli_xr_bif[k], 0);
    }
    if (pli_xr_n > 1) qsort(pli_xr, (size_t)pli_xr_n, sizeof *pli_xr, pli_xr_cmp);
}

/* a field's text at column col of b, folded after a comma past 130 */
static void pli_xr_field(int skip, char *b, int col, const char *text) {
    const char *p;
    p = text;
    for (;;) {
        int n;
        int room;
        n = (int)strlen(p);
        room = 131 - col;
        if (n > room) {
            int k;
            for (k = room; k > 0 && p[k - 1] != ','; k--) ;
            n = k > 0 ? k : room;
        }
        memset(b + (int)strlen(b), ' ', (size_t)(col - (int)strlen(b)));
        memcpy(b + col, p, (size_t)n);
        b[col + n] = 0;
        pli_lst_put(skip, b);
        p = p + n;
        if (!*p) break;
        skip = 0;
        b[0] = 0;
    }
}

/* the elements of an array by its declared constant bounds; 0 if any is not */
static long pli_xr_cnelem(Sym *s) {
    long n;
    int i;
    n = 1;
    if (!s->at) return 0;
    for (i = 0; i < s->at->ndim; i++) {
        Ast *lo;
        Ast *hi;
        lo = s->at->lo[i];
        hi = s->at->hi[i];
        if (s->at->dimstar[i] || !hi || hi->k != E_NUM || (lo && lo->k != E_NUM)) return 0;
        n = n * (atol(hi->s) - (lo ? atol(lo->s) : 1) + 1);
    }
    return n;
}

static char pli_xr_refs[60000];

static void pli_xr_print(void) {
    char b[300];
    char *refs;
    int i;
    refs = pli_xr_refs;
    pli_xr_collect();
    if (pli_xr_n == 0) return;
    pli_lst_eject();
    pli_lst_put(0, pli_opt_atr && pli_opt_xref ?
                "                                                    ATTRIBUTE AND CROSS-REFERENCE TABLE" :
                pli_opt_atr ? "                                                    ATTRIBUTE TABLE" :
                "                                                    CROSS-REFERENCE TABLE");
    pli_lst_sub = pli_opt_atr && pli_opt_xref ? "DCL NO.         IDENTIFIER                          ATTRIBUTES AND REFERENCES" :
                  pli_opt_atr ? "DCL NO.         IDENTIFIER                          ATTRIBUTES" :
                  "DCL NO.         IDENTIFIER                          REFERENCES";
    pli_lst_put(2, pli_lst_sub);
    for (i = 0; i < pli_xr_n; i++) {
        PliXrEnt *e;
        e = &pli_xr[i];
        memset(b, ' ', 52);
        b[52] = 0;
        if (e->dcl) { char d[16]; int n; n = snprintf(d, sizeof d, "%d", e->dcl); memcpy(b, d, (size_t)n); }
        if (e->half) memcpy(b + 6, "*********", 9);
        memcpy(b + 16, e->name, strlen(e->name) > 35 ? 35 : strlen(e->name));
        {
            int k;
            b[52] = 0;
            for (k = 51; k >= 0 && b[k] == ' '; k--) b[k] = 0;
        }
        refs[0] = 0;
        if (pli_opt_xref) {
            int r;
            int n;
            r = pli_xr_reffind(e->s);
            n = 0;
            for (; r >= 0 && r < pli_xr_nref && pli_xr_ref[r].s == e->s; r++) {
                if (n + 16 >= (int)sizeof pli_xr_refs) { strcpy(refs + n, ",..."); break; }
                n += snprintf(refs + n, sizeof pli_xr_refs - (size_t)n, n ? ",%d" : "%d", pli_xr_ref[r].stno);
            }
        }
        if (pli_opt_atr) {
            pli_xr_field(i == 0 ? 2 : 1, b, 52, e->attrs);
            if (refs[0]) { b[0] = 0; pli_xr_field(0, b, 52, refs); }
        } else if (refs[0]) pli_xr_field(i == 0 ? 2 : 1, b, 52, refs);
        else pli_lst_put(i == 0 ? 2 : 1, b);
    }
    pli_lst_sub = 0;
    /* the aggregate-length table: major structures and arrays not in
     * one; with ATR (F prints none for XREF alone, measured), and only
     * when there is one */
    if (!pli_opt_atr) return;
    {
        int first;
        first = 1;
        for (i = 0; i < pli_xr_n; i++) {
            Sym *s;
            char len[40];
            int k;
            s = pli_xr[i].s;
            if (s->kind != SK_VAR || s->parent || s->iscond) continue;
            if (s->ty.k != TK_STRUCT && s->ndim == 0) continue;
            if (s->sc == SC_DEFINED) strcpy(len, "DEFINED");
            else if (s->at && s->at->ctl && s->ty.k != TK_STRUCT && !s->dynlen && pli_xr_cnelem(s) > 0)
                snprintf(len, sizeof len, "%ld", pli_xr_cnelem(s) * (long)ty_bytes(s->ty));
            else if (s->dyn || s->dimstar || s->dynlen || s->dynlay || s->bdyn) strcpy(len, "ADJUSTABLE");
            else {
                long n;
                n = s->ty.k == TK_STRUCT ? (long)s->size : (long)ty_bytes(s->ty);
                for (k = 0; k < s->ndim; k++) n = n * s->ext[k];
                snprintf(len, sizeof len, "%ld", n);
            }
            memset(b, ' ', 52);
            b[52] = 0;
            {
                char d[16];
                int n;
                n = snprintf(d, sizeof d, "%d", pli_xr[i].dcl);
                if (pli_xr[i].dcl) memcpy(b, d, (size_t)n);
            }
            memcpy(b + 16, s->name, strlen(s->name) > 35 ? 35 : strlen(s->name));
            strcpy(b + 52, len);
            if (first) {
                pli_lst_eject();
                pli_lst_put(0, "                                       AGGREGATE LENGTH TABLE");
                pli_lst_sub = "STATEMENT NO.   IDENTIFIER                          LENGTH IN BYTES";
                pli_lst_put(2, pli_lst_sub);
            }
            pli_lst_put(first ? 2 : 1, b);
            first = 0;
        }
    }
    pli_lst_sub = 0;
}

/* The listing, written once, however the compile ends */
static void pli_lst_finish(int rc) {
    char b[300];
    int i;
    int j;
    int sev;
    int nsev[3];
    if (pli_lst_done) return;
    pli_lst_done = 1;
#ifdef __MVS__
    pli_lst = stdout;
#else
    if (!pli_lst) return;
#endif
    {
        time_t t;
        struct tm *tm;
        t = time(0);
        tm = localtime(&t);
        strcpy(pli_lst_date, "00.000");
        if (tm) snprintf(pli_lst_date, sizeof pli_lst_date, "%02d.%03d", tm->tm_year % 100, tm->tm_yday + 1);
    }
    pli_lst_options();
    if (pli_opt_source && pli_lst_nline > 0) {
        pli_lst_eject();
        pli_lst_put(0, "  STMT   LINE");
        for (i = 1; i <= pli_lst_nline; i++) {
            char num[16];
            int s;
            int e;
            int n;
            s = pli_lst_lstart[i - 1];
            e = s;
            while (e < pli_lst_nsrc && pli_lst_src[e] != '\n') e++;
            n = 0;
            for (j = s; j < e && n < 110; j++) {
                char c;
                c = pli_lst_src[j];
                if (c == '\r') continue;
                b[20 + n] = c == '\t' ? ' ' : c;
                n = n + 1;
            }
            while (n > 0 && b[19 + n] == ' ') n = n - 1;
            b[20 + n] = 0;
            if (pli_lst_stno[i]) snprintf(num, sizeof num, "%6d", pli_lst_stno[i]);
            else strcpy(num, "      ");
            {
                char lead[24];
                snprintf(lead, sizeof lead, "%s %6d       ", num, i);
                memcpy(b, lead, 20);
            }
            pli_lst_put(0, b);
            for (j = 0; j < pli_lst_nmsg; j++) {
                if (pli_lst_home(pli_lst_msg[j].line) != i || !pli_lst_shown(pli_lst_msg[j].sev)) continue;
                pli_lst_msgtext(0, pli_lst_msg[j].sev >= 8 ? "      *** E ***      " : "      *** W ***      ",
                                &pli_lst_msg[j]);
            }
        }
    }
    if (pli_opt_atr || pli_opt_xref) pli_xr_print();
    snprintf(b, sizeof b, "*STATISTICS*     SOURCE RECORDS = %8d,PROG TEXT STMNTS = %8d",
             pli_lst_nline, pli_lst_nstmt);
    pli_lst_put(2, b);
    /* LIST: the generated assembler */
    if (pli_opt_list && pli_lst_nasm > 0) {
        int s;
        pli_lst_eject();
        pli_lst_put(0, "                      *****  G E N E R A T E D    A S S E M B L E R  *****");
        pli_lst_put(0, "");
        s = 0;
        for (i = 0; i <= pli_lst_nasm; i++) {
            if (i == pli_lst_nasm || pli_lst_asm[i] == '\n') {
                int n;
                n = i - s;
                if (n > 130) n = 130;
                if (i > s || i < pli_lst_nasm) {
                    memcpy(b, pli_lst_asm + s, (size_t)n);
                    b[n] = 0;
                    pli_lst_put(b[0] == '*' && strncmp(b, "* STATEMENT NUMBER", 18) == 0 ? 1 : 0, b);
                }
                s = i + 1;
            }
        }
    }
    /* F's table of the diagnostics, by severity */
    nsev[0] = nsev[1] = nsev[2] = 0;
    for (j = 0; j < pli_lst_nmsg; j++) {
        if (!pli_lst_shown(pli_lst_msg[j].sev)) continue;
        nsev[pli_lst_msg[j].sev >= 8 ? 1 : 0]++;
    }
    pli_lst_eject();
    pli_lst_put(1, "COMPILER DIAGNOSTICS.");
    if (nsev[0] + nsev[1] == 0 && rc < 12) pli_lst_put(1, "     NO MESSAGES.");
    for (sev = 4; sev <= 8; sev += 4) {
        int k;
        k = sev == 4 ? 0 : 1;
        if (!nsev[k]) continue;
        pli_lst_put(2, sev == 4 ? " WARNINGS." : " ERRORS.");
        for (j = 0; j < pli_lst_nmsg; j++) {
            int line;
            if ((pli_lst_msg[j].sev >= 8 ? 1 : 0) != k || !pli_lst_shown(pli_lst_msg[j].sev)) continue;
            line = pli_lst_home(pli_lst_msg[j].line);
            if (pli_lst_msg[j].line == 0) snprintf(b, sizeof b, "    PARM                    ");
            else snprintf(b, sizeof b, "    STMT %5d  LINE %5d  ", pli_lst_stmt_of(line), line);
            pli_lst_msgtext(1, b, &pli_lst_msg[j]);
        }
    }
    if (pli_lst_lost) {
        snprintf(b, sizeof b, "     %d MORE MESSAGES, NOT KEPT (SYSTERM HAS THEM ALL)", pli_lst_lost);
        pli_lst_put(1, b);
    }
    if (rc >= 12) {
        pli_lst_put(2, " SEVERE ERRORS.");
        pli_lst_put(1, rc == 12
            ? "     THE COMPILATION STOPPED AT A LIMIT OF THE COMPILER (A PROCEDURE TOO BIG): SYSTERM HAS THE MESSAGE."
            : "     THE COMPILATION COULD NOT BE DONE (NO STORAGE, OR THE SOURCE OR SYSPUNCH NOT TO BE HAD): SYSTERM HAS THE MESSAGE.");
    }
    snprintf(b, sizeof b, "*END OF COMPILATION*     RETURN CODE %d%s", rc,
             rc == 0 ? "" : rc == 4 ? ", WARNINGS" : rc == 8 ? ", ERRORS: NOTHING TO ASSEMBLE" :
             rc == 12 ? ", A COMPILER LIMIT" : ", NO COMPILE");
    pli_lst_put(2, b);
    fflush(pli_lst);
}

/* pli's exit(n) (select.py's macro): the listing finished, then the
 * step's end -- on MVS IBM's return code, pli's 1 being terminal */
static void pli_exit(int n) {
    int rc;
    rc = n == 1 ? 16 : n;
    pli_lst_finish(rc);
#ifdef __MVS__
    (exit)(rc);
#else
    (exit)(n);
#endif
}
